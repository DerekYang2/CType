#include "UserPage.h"
#include "Graph.h"
#include "Scrollbar.h"
#include "Notification.h"
#include "FileExplorer.h"
#include "Settings.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>

extern Notification* notification;

Rectangle user_boundary = { 0, 0, 0, 0 };
bool user_scrollable = false;

namespace {

Scrollbar* user_scrollbar = nullptr;
float user_content_x = 100.f;
float user_content_w = 1000.f;
float user_header_y = 80.f;
float user_total_h = 400.f;

// PB grid filters (default to English + no punct/nums, matching Monkeytype's PB tables)
string pb_dict_filter = "english";
int pb_punct_filter = 0; // 0 = off, 1 = on, 2 = any
int pb_nums_filter = 0;  // 0 = off, 1 = on, 2 = any

// History & chart filters
int hist_time_filter = 0;  // 0 = all, 5, 15, 30, 60, 120, -1 = custom
int hist_date_filter = 0;  // 0 = all, 1 = day, 2 = week, 3 = month
bool hist_pb_only = false;
int hist_punct_filter = 2; // 0 = off, 1 = on, 2 = any
int hist_nums_filter = 2;  // 0 = off, 1 = on, 2 = any
string hist_dict_filter = "all";

vector<string> available_dicts;
vector<const TestHistoryEntry*> filtered_newest; // newest first for table
vector<const TestHistoryEntry*> filtered_chrono; // oldest first for progress chart

// Cached aggregate metrics
float avg_wpm_all = 0.f, avg_wpm_10 = 0.f;
float avg_acc_all = 0.f, avg_cons_all = 0.f;
float highest_wpm_all = 0.f;

// Two-click reset confirmation timer
double reset_arm_time = -10.0;
bool user_allow_mouse_this_frame = false;

// Deferred tooltip drawn last above all masks/elements
bool has_tooltip = false;
Vector2 tooltip_anchor = { 0, 0 };
vector<string> tooltip_lines;

struct ChipItem {
    Rectangle rect;
    string label;
    float font_size;
    bool active;
    bool clip_to_boundary;
    std::function<void()> on_click;
};

struct UserLayoutMetrics {
    float pinned_header_h = 56.f;
    float summary_h = 0.f;
    int summary_cols = 6;
    float summary_card_h = 126.f;
    float pb_header_h = 44.f;
    bool pb_chips_wrapped = false;
    float pb_grid_h = 0.f;
    int pb_cols = 5;
    float pb_card_h = 138.f;
    float chart_header_h = 42.f;
    bool chart_legend_wrapped = false;
    float chart_h = 250.f;
    float hist_header_h = 78.f;
    bool hist_chips_wrapped = false;
    float table_hdr_h = 48.f;
    float row_h = 50.f;
    float card_gap = 14.f;
    float section_gap = 34.f;
};

struct UserPageFrameLayout {
    UserLayoutMetrics m;
    float y_summary = 0.f;
    float y_pb_header = 0.f;
    float y_pb_grid = 0.f;
    float y_chart_header = 0.f;
    float y_chart = 0.f;
    float y_hist_header = 0.f;
    float y_table_hdr = 0.f;
    float y_table_rows = 0.f;
    vector<ChipItem> scroll_chips; // PB + History filter chips (inside user_boundary)
    vector<ChipItem> header_chips; // Pinned top-right actions (outside user_boundary)
};

static string format_duration_hms(int64_t total_sec)
{
    if (total_sec < 0) total_sec = 0;
    int64_t hrs = total_sec / 3600;
    int64_t mins = (total_sec % 3600) / 60;
    int64_t secs = total_sec % 60;
    return TextFormat("%02lld:%02lld:%02lld", (long long)hrs, (long long)mins, (long long)secs);
}

static string format_short_date(int64_t ts)
{
    if (ts <= 0) return "-";
    std::time_t t = (std::time_t)ts;
    std::tm* tm_info = std::localtime(&t);
    if (!tm_info) return "-";
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", tm_info);
    return string(buf);
}

static string tri_label(const string& prefix, int mode)
{
    if (mode == 0) return prefix + ": off";
    if (mode == 1) return prefix + ": on";
    return prefix + ": any";
}

static void refresh_available_dicts()
{
    std::set<string> s;
    s.insert("english");
    for (const auto& pb : get_all_personal_bests())
        if (!pb.dictionary.empty()) s.insert(pb.dictionary);
    for (const auto& e : get_test_history())
        if (!e.dictionary.empty()) s.insert(e.dictionary);
    available_dicts.assign(s.begin(), s.end());
}

static string next_dict_option(const string& cur, bool include_all)
{
    vector<string> opts;
    if (include_all) opts.push_back("all");
    for (const string& d : available_dicts) opts.push_back(d);
    if (opts.empty()) return "all";
    for (size_t i = 0; i < opts.size(); i++)
    {
        if (opts[i] == cur)
            return opts[(i + 1) % opts.size()];
    }
    return opts[0];
}

static void rebuild_filtered_data()
{
    const auto& hist = get_test_history();
    refresh_available_dicts();

    avg_wpm_all = avg_wpm_10 = avg_acc_all = avg_cons_all = highest_wpm_all = 0.f;
    if (!hist.empty())
    {
        double sw = 0.0, sa = 0.0, sc = 0.0;
        for (const auto& e : hist)
        {
            sw += e.wpm;
            sa += e.acc;
            sc += e.consistency;
            if (e.wpm > highest_wpm_all) highest_wpm_all = e.wpm;
        }
        avg_wpm_all = (float)(sw / (double)hist.size());
        avg_acc_all = (float)(sa / (double)hist.size());
        avg_cons_all = (float)(sc / (double)hist.size());

        size_t n10 = min((size_t)10, hist.size());
        double sw10 = 0.0;
        for (size_t i = hist.size() - n10; i < hist.size(); i++)
            sw10 += hist[i].wpm;
        avg_wpm_10 = (float)(sw10 / (double)n10);
    }
    for (const auto& pb : get_all_personal_bests())
    {
        if (pb.wpm > highest_wpm_all) highest_wpm_all = pb.wpm;
    }

    int64_t now_ts = (int64_t)std::time(nullptr);
    filtered_chrono.clear();
    for (const auto& e : hist)
    {
        if (hist_pb_only && !e.is_pb) continue;
        if (hist_dict_filter != "all" && e.dictionary != hist_dict_filter) continue;
        if (hist_punct_filter == 0 && e.punctuation) continue;
        if (hist_punct_filter == 1 && !e.punctuation) continue;
        if (hist_nums_filter == 0 && e.numbers) continue;
        if (hist_nums_filter == 1 && !e.numbers) continue;

        if (hist_time_filter > 0 && e.time != hist_time_filter) continue;
        if (hist_time_filter == -1)
        {
            if (e.time == 5 || e.time == 15 || e.time == 30 || e.time == 60 || e.time == 120)
                continue;
        }
        if (hist_date_filter != 0)
        {
            if (e.timestamp <= 0) continue;
            int64_t age = max((int64_t)0, now_ts - e.timestamp);
            if (hist_date_filter == 1 && age > 86400) continue;
            if (hist_date_filter == 2 && age > 86400 * 7) continue;
            if (hist_date_filter == 3 && age > 86400 * 30) continue;
        }
        filtered_chrono.push_back(&e);
    }

    filtered_newest.assign(filtered_chrono.rbegin(), filtered_chrono.rend());
}

static bool find_filtered_pb(int duration, PersonalBestEntry& out)
{
    bool found = false;
    for (const auto& pb : get_all_personal_bests())
    {
        if (pb.time != duration) continue;
        if (pb_dict_filter != "all" && pb.dictionary != pb_dict_filter) continue;
        if (pb_punct_filter == 0 && pb.punctuation) continue;
        if (pb_punct_filter == 1 && !pb.punctuation) continue;
        if (pb_nums_filter == 0 && pb.numbers) continue;
        if (pb_nums_filter == 1 && !pb.numbers) continue;
        if (!found || pb.wpm > out.wpm)
        {
            out = pb;
            found = true;
        }
    }
    return found;
}

static vector<string> build_hist_chip_labels()
{
    string time_lbl = (hist_time_filter == 0) ? "time: all" : (hist_time_filter == -1 ? "time: custom" : TextFormat("time: %ds", hist_time_filter));
    const char* date_names[] = { "date: all", "date: 24h", "date: 7d", "date: 30d" };
    string hd_lbl = "dict: " + (hist_dict_filter.size() > 10 ? hist_dict_filter.substr(0, 8) + ".." : hist_dict_filter);
    return {
        time_lbl,
        date_names[hist_date_filter],
        "pb only",
        hd_lbl,
        tri_label("punct", hist_punct_filter),
        tri_label("nums", hist_nums_filter)
    };
}

static float measure_chip_rows_height(const vector<string>& labels, float chip_fs, float chip_h, float pad_x, float start_x_offset, float max_w)
{
    float fx = start_x_offset;
    int rows = 1;
    for (const string& lbl : labels)
    {
        float w = MeasureTextEx(lbl, chip_fs).x + pad_x;
        if (fx + w > max_w && fx > 0.f)
        {
            fx = 0.f;
            rows++;
        }
        fx += w + 8.f;
    }
    return rows * chip_h + max(0, rows - 1) * 8.f;
}

static UserLayoutMetrics compute_metrics()
{
    UserLayoutMetrics m;
    const float body_fs = font_measure.medium();
    const float section_fs = font_measure.large();
    const float title_fs = font_measure.title();

    float title_w = MeasureTextEx("User Profile", title_fs).x;
    float btn_fs = body_fs * 0.94f;
    vector<string> hdr_btn_labels = { "export csv", "data folder", "confirm reset" };
    float hdr_inline_h = measure_chip_rows_height(hdr_btn_labels, btn_fs, 38.f, 24.f, title_w + 24.f, user_content_w);
    if (hdr_inline_h <= 40.f)
    {
        m.pinned_header_h = 56.f;
    } else
    {
        float hdr_below_h = measure_chip_rows_height(hdr_btn_labels, btn_fs, 38.f, 24.f, 0.f, user_content_w);
        m.pinned_header_h = 54.f + hdr_below_h + 6.f;
    }

    m.summary_cols = (user_content_w >= 1420.f) ? 6 : ((user_content_w >= 660.f) ? 3 : 2);
    int summary_rows = ceil_div(6, m.summary_cols);
    m.summary_h = summary_rows * m.summary_card_h + max(0, summary_rows - 1) * m.card_gap;

    float pb_title_w = MeasureTextEx("Personal Bests", section_fs).x;
    float pb_chip_fs = body_fs * 0.92f;
    string d_lbl = "dict: " + (pb_dict_filter.size() > 12 ? pb_dict_filter.substr(0, 10) + ".." : pb_dict_filter);
    vector<string> pb_chip_labels = { d_lbl, tri_label("punct", pb_punct_filter), tri_label("nums", pb_nums_filter) };
    float pb_inline_h = measure_chip_rows_height(pb_chip_labels, pb_chip_fs, 36.f, 22.f, pb_title_w + 22.f, user_content_w);
    if (pb_inline_h <= 38.f)
    {
        m.pb_chips_wrapped = false;
        m.pb_header_h = 44.f;
    } else
    {
        m.pb_chips_wrapped = true;
        float pb_below_h = measure_chip_rows_height(pb_chip_labels, pb_chip_fs, 36.f, 22.f, 0.f, user_content_w);
        m.pb_header_h = 46.f + pb_below_h + 4.f;
    }

    m.pb_cols = (user_content_w >= 1020.f) ? 5 : ((user_content_w >= 540.f) ? 3 : 2);
    int pb_rows = ceil_div(5, m.pb_cols);
    m.pb_grid_h = pb_rows * m.pb_card_h + max(0, pb_rows - 1) * m.card_gap;

    m.chart_h = clamp(gameScreenHeight * 0.28f, 210.f, 300.f);
    {
        float chart_title_w = MeasureTextEx("WPM Progress", section_fs).x;
        float leg_fs = font_measure.small() * 0.94f;
        float leg_w = MeasureTextEx("avg 10", leg_fs).x + MeasureTextEx("pb history", leg_fs).x + MeasureTextEx("wpm", leg_fs).x + 96.f;
        if (chart_title_w + 20.f + leg_w <= user_content_w)
        {
            m.chart_legend_wrapped = false;
            m.chart_header_h = 42.f;
        } else
        {
            m.chart_legend_wrapped = true;
            m.chart_header_h = 72.f;
        }
    }

    string hdr = TextFormat("Test History (%d)", (int)filtered_newest.size());
    float hdr_w = MeasureTextEx(hdr, section_fs).x;
    float chip_fs = body_fs * 0.92f;
    vector<string> hist_labels = build_hist_chip_labels();
    float inline_h = measure_chip_rows_height(hist_labels, chip_fs, 36.f, 22.f, hdr_w + 24.f, user_content_w);
    if (inline_h <= 38.f)
    {
        m.hist_chips_wrapped = false;
        m.hist_header_h = 44.f;
    } else
    {
        m.hist_chips_wrapped = true;
        float below_h = measure_chip_rows_height(hist_labels, chip_fs, 36.f, 22.f, 0.f, user_content_w);
        m.hist_header_h = 46.f + below_h + 6.f;
    }
    return m;
}

static float compute_total_content_height(const UserLayoutMetrics& m)
{
    float h = 14.f;
    h += m.summary_h + m.section_gap;
    h += m.pb_header_h + 12.f + m.pb_grid_h + m.section_gap;
    h += m.chart_header_h + 10.f + m.chart_h + m.section_gap;
    h += m.hist_header_h + 12.f + m.table_hdr_h;
    size_t rows = max((size_t)1, filtered_newest.size());
    h += (float)rows * m.row_h + 44.f;
    return h;
}

static void sync_scrollbar()
{
    if (!user_scrollbar) return;
    UserLayoutMetrics m = compute_metrics();
    user_total_h = compute_total_content_height(m);
    float total_h = max(user_boundary.height, user_total_h);
    user_scrollable = (user_total_h > user_boundary.height + 1.f);
    constexpr float bar_w = 10.f;
    user_scrollbar->reconfigure(gameScreenWidth - bar_w / 3.f, user_boundary.y, bar_w, user_boundary.height, user_boundary.height, total_h);
}

static UserPageFrameLayout build_frame_layout()
{
    UserPageFrameLayout fl;
    fl.m = compute_metrics();
    const float scroll_y = user_scrollbar ? user_scrollbar->get_offset() : 0.f;
    const float body_fs = font_measure.medium();
    const float section_fs = font_measure.large();

    float y = user_boundary.y + 12.f + scroll_y;
    fl.y_summary = y;
    y += fl.m.summary_h + fl.m.section_gap;

    fl.y_pb_header = y;
    {
        float chip_h = 36.f;
        float chip_fs = body_fs * 0.92f;
        string d_lbl = "dict: " + (pb_dict_filter.size() > 12 ? pb_dict_filter.substr(0, 10) + ".." : pb_dict_filter);
        string p_lbl = tri_label("punct", pb_punct_filter);
        string n_lbl = tri_label("nums", pb_nums_filter);
        float w_n = MeasureTextEx(n_lbl, chip_fs).x + 22.f;
        float w_p = MeasureTextEx(p_lbl, chip_fs).x + 22.f;
        float w_d = MeasureTextEx(d_lbl, chip_fs).x + 22.f;

        auto on_pb_nums = [] { pb_nums_filter = (pb_nums_filter + 1) % 3; sync_scrollbar(); };
        auto on_pb_punct = [] { pb_punct_filter = (pb_punct_filter + 1) % 3; sync_scrollbar(); };
        auto on_pb_dict = [] { pb_dict_filter = next_dict_option(pb_dict_filter, true); sync_scrollbar(); };

        if (!fl.m.pb_chips_wrapped)
        {
            float cx = user_content_x + user_content_w;
            float cy = y + 4.f;
            cx -= w_n;
            fl.scroll_chips.push_back({ { cx, cy, w_n, chip_h }, n_lbl, chip_fs, pb_nums_filter != 0, true, on_pb_nums });
            cx -= (w_p + 8.f);
            fl.scroll_chips.push_back({ { cx, cy, w_p, chip_h }, p_lbl, chip_fs, pb_punct_filter != 0, true, on_pb_punct });
            cx -= (w_d + 8.f);
            fl.scroll_chips.push_back({ { cx, cy, w_d, chip_h }, d_lbl, chip_fs, pb_dict_filter != "english", true, on_pb_dict });
        } else
        {
            float cx = user_content_x;
            float cy = y + 46.f;
            auto place_pb_chip = [&](const string& lbl, float w, bool active, std::function<void()> fn) {
                if (cx + w > user_content_x + user_content_w && cx > user_content_x)
                {
                    cx = user_content_x;
                    cy += chip_h + 8.f;
                }
                fl.scroll_chips.push_back({ { cx, cy, w, chip_h }, lbl, chip_fs, active, true, std::move(fn) });
                cx += w + 8.f;
            };
            place_pb_chip(d_lbl, w_d, pb_dict_filter != "english", on_pb_dict);
            place_pb_chip(p_lbl, w_p, pb_punct_filter != 0, on_pb_punct);
            place_pb_chip(n_lbl, w_n, pb_nums_filter != 0, on_pb_nums);
        }
    }
    y += fl.m.pb_header_h + 12.f;

    fl.y_pb_grid = y;
    y += fl.m.pb_grid_h + fl.m.section_gap;

    fl.y_chart_header = y;
    y += fl.m.chart_header_h + 10.f;

    fl.y_chart = y;
    y += fl.m.chart_h + fl.m.section_gap;

    fl.y_hist_header = y;
    {
        string hdr = TextFormat("Test History (%d)", (int)filtered_newest.size());
        float chip_h = 36.f;
        float chip_fs = body_fs * 0.92f;
        float fx = !fl.m.hist_chips_wrapped ? (user_content_x + MeasureTextEx(hdr, section_fs).x + 24.f) : user_content_x;
        float fy = !fl.m.hist_chips_wrapped ? (y + 4.f) : (y + 46.f);

        auto add_hist_chip = [&](const string& lbl, bool active, std::function<void()> fn) {
            float w = MeasureTextEx(lbl, chip_fs).x + 22.f;
            if (fx + w > user_content_x + user_content_w && fx > user_content_x)
            {
                fx = user_content_x;
                fy += chip_h + 8.f;
            }
            fl.scroll_chips.push_back({ { fx, fy, w, chip_h }, lbl, chip_fs, active, true, [fn = std::move(fn)] {
                fn();
                rebuild_filtered_data();
                sync_scrollbar();
            } });
            fx += w + 8.f;
        };

        string time_lbl = (hist_time_filter == 0) ? "time: all" : (hist_time_filter == -1 ? "time: custom" : TextFormat("time: %ds", hist_time_filter));
        add_hist_chip(time_lbl, hist_time_filter != 0, [] {
            const int order[] = { 0, 5, 15, 30, 60, 120, -1 };
            for (int k = 0; k < 7; k++)
                if (order[k] == hist_time_filter) { hist_time_filter = order[(k + 1) % 7]; break; }
        });

        const char* date_names[] = { "date: all", "date: 24h", "date: 7d", "date: 30d" };
        add_hist_chip(date_names[hist_date_filter], hist_date_filter != 0, [] { hist_date_filter = (hist_date_filter + 1) % 4; });
        add_hist_chip("pb only", hist_pb_only, [] { hist_pb_only = !hist_pb_only; });

        string hd_lbl = "dict: " + (hist_dict_filter.size() > 10 ? hist_dict_filter.substr(0, 8) + ".." : hist_dict_filter);
        add_hist_chip(hd_lbl, hist_dict_filter != "all", [] { hist_dict_filter = next_dict_option(hist_dict_filter, true); });
        add_hist_chip(tri_label("punct", hist_punct_filter), hist_punct_filter != 2, [] { hist_punct_filter = (hist_punct_filter + 1) % 3; });
        add_hist_chip(tri_label("nums", hist_nums_filter), hist_nums_filter != 2, [] { hist_nums_filter = (hist_nums_filter + 1) % 3; });
    }
    y += fl.m.hist_header_h + 12.f;

    fl.y_table_hdr = y;
    y += fl.m.table_hdr_h;
    fl.y_table_rows = y;

    // Pinned header action chips
    {
        float hdr_mid_y = user_header_y + 28.f;
        float btn_h = 38.f;
        float btn_fs = body_fs * 0.94f;
        bool reset_armed = (GetTime() - reset_arm_time <= 3.0);
        string reset_lbl = reset_armed ? "confirm reset" : "reset stats";
        string csv_lbl = "export csv";
        string dir_lbl = "data folder";
        float w_rst = MeasureTextEx(reset_lbl, btn_fs).x + 24.f;
        float w_dir = MeasureTextEx(dir_lbl, btn_fs).x + 24.f;
        float w_csv = MeasureTextEx(csv_lbl, btn_fs).x + 24.f;

        auto do_export = [] {
            string csv_path = "data/history_export.csv";
            if (export_history_csv(csv_path, filtered_newest))
                notification->spawn_notification("success", "exported data/history_export.csv", 3, &textureOf["user"]);
            else
                notification->spawn_notification("error", "failed to export csv", 3, &textureOf["user"]);
        };
        auto do_dir = [] { open_path("data"); };
        auto do_reset = [] {
            double now = GetTime();
            if (now - reset_arm_time <= 3.0)
            {
                reset_arm_time = -10.0;
                if (reset_user_history_and_pbs())
                {
                    pb_dict_filter = "english";
                    pb_punct_filter = 0;
                    pb_nums_filter = 0;
                    hist_dict_filter = "all";
                    hist_time_filter = 0;
                    hist_date_filter = 0;
                    hist_pb_only = false;
                    hist_punct_filter = 2;
                    hist_nums_filter = 2;
                    rebuild_filtered_data();
                    relayout_user_page();
                    notification->spawn_notification("notice", "history and personal bests cleared", 3, &textureOf["user"]);
                } else
                {
                    notification->spawn_notification("error", "failed to clear history files", 3, &textureOf["user"]);
                }
            } else
            {
                reset_arm_time = now;
                notification->spawn_notification("notice", "click reset again within 3s to confirm", 3, &textureOf["user"]);
            }
        };

        if (fl.m.pinned_header_h <= 60.f)
        {
            float bx = user_content_x + user_content_w;
            float by = hdr_mid_y - btn_h * 0.5f;
            bx -= w_rst;
            fl.header_chips.push_back({ { bx, by, w_rst, btn_h }, reset_lbl, btn_fs, reset_armed, false, do_reset });
            bx -= (w_dir + 8.f);
            fl.header_chips.push_back({ { bx, by, w_dir, btn_h }, dir_lbl, btn_fs, false, false, do_dir });
            bx -= (w_csv + 8.f);
            fl.header_chips.push_back({ { bx, by, w_csv, btn_h }, csv_lbl, btn_fs, false, false, do_export });
        } else
        {
            float bx = user_content_x;
            float by = user_header_y + 54.f;
            auto place_hdr_btn = [&](const string& lbl, float w, bool active, std::function<void()> fn) {
                if (bx + w > user_content_x + user_content_w && bx > user_content_x)
                {
                    bx = user_content_x;
                    by += btn_h + 8.f;
                }
                fl.header_chips.push_back({ { bx, by, w, btn_h }, lbl, btn_fs, active, false, std::move(fn) });
                bx += w + 8.f;
            };
            place_hdr_btn(csv_lbl, w_csv, false, do_export);
            place_hdr_btn(dir_lbl, w_dir, false, do_dir);
            place_hdr_btn(reset_lbl, w_rst, reset_armed, do_reset);
        }
    }
    return fl;
}

static void draw_chip_visual(const ChipItem& chip, bool allow_mouse)
{
    if (chip.clip_to_boundary && !CheckCollisionRecs(chip.rect, user_boundary))
        return;
    bool hovered = allow_mouse && (!chip.clip_to_boundary || CheckCollisionPointRec(mouse, user_boundary)) && CheckCollisionPointRec(mouse, chip.rect);
    Color bg = hovered ? theme.text : (chip.active ? theme.main : theme.sub_alt);
    Color fg = (hovered || chip.active) ? theme.background : theme.sub;
    DrawRectangleRounded(chip.rect, 0.35f, 4, bg);
    DrawTextAlign(chip.label, chip.rect.x + chip.rect.width * 0.5f, chip.rect.y + chip.rect.height * 0.5f, chip.font_size, fg, CENTER, CENTER);
}

static void draw_deferred_tooltip()
{
    if (!has_tooltip || tooltip_lines.empty()) return;
    float fs = font_measure.small();
    float pad = 10.f;
    float line_gap = 5.f;
    float max_allowed_w = max(180.f, (float)gameScreenWidth - 36.f);

    // Shrink font slightly if a long tooltip line would overflow narrow 640px windows
    float max_w = 0.f;
    for (const string& ln : tooltip_lines)
        max_w = max(max_w, MeasureTextEx(ln, fs).x);
    if (max_w > max_allowed_w)
    {
        fs = max(12.f, fs * (max_allowed_w / max_w));
        max_w = 0.f;
        for (const string& ln : tooltip_lines)
            max_w = max(max_w, MeasureTextEx(ln, fs).x);
    }

    float total_h = pad * 2.f;
    vector<float> line_hs;
    for (const string& ln : tooltip_lines)
    {
        Vector2 d = MeasureTextEx(ln, fs);
        line_hs.push_back(d.y);
        total_h += d.y;
    }
    if (tooltip_lines.size() > 1)
        total_h += line_gap * (float)(tooltip_lines.size() - 1);

    float box_w = min((float)gameScreenWidth - 16.f, max_w + pad * 2.f);
    float box_x = clamp(tooltip_anchor.x + 14.f, 8.f, max(8.f, (float)gameScreenWidth - box_w - 8.f));
    float box_y = tooltip_anchor.y - total_h - 10.f;
    if (box_y < 8.f)
        box_y = min(tooltip_anchor.y + 18.f, max(8.f, (float)gameScreenHeight - total_h - 8.f));

    DrawRectangleRounded({ box_x, box_y, box_w, total_h }, 0.15f, 6, rgba(15, 15, 15, 0.95f));
    float y = box_y + pad;
    for (size_t i = 0; i < tooltip_lines.size(); i++)
    {
        Color c = (i == 0) ? WHITE : rgba(215, 215, 215, 1.0f);
        DrawTextAlign(tooltip_lines[i], box_x + pad, y, fs, c, LEFT, TOP);
        y += line_hs[i] + line_gap;
    }
}

} // namespace

void draw_crown_icon(float cx, float cy, float size, Color col)
{
    float w = size * 1.25f;
    float h = size * 0.85f;
    float left = cx - w * 0.5f;
    float right = cx + w * 0.5f;
    float top = cy - h * 0.5f;
    float bot = cy + h * 0.5f;
    float base_y = bot - h * 0.22f;

    DrawTriangle({ left, base_y }, { left + w * 0.36f, base_y }, { left + w * 0.06f, top + h * 0.16f }, col);
    DrawTriangle({ left + w * 0.20f, base_y }, { right - w * 0.20f, base_y }, { cx, top }, col);
    DrawTriangle({ right - w * 0.36f, base_y }, { right, base_y }, { right - w * 0.06f, top + h * 0.16f }, col);
    DrawRectangleRounded({ left + w * 0.04f, base_y - h * 0.06f, w * 0.92f, h * 0.28f }, 0.45f, 4, col);
}

void init_user_page()
{
    if (!user_scrollbar)
        user_scrollbar = new Scrollbar(gameScreenWidth - 10.f / 3.f, 150.f, 10.f, 400.f, 400.f, 400.f);
    relayout_user_page();
}

void relayout_user_page()
{
    float pad_x = clamp(gameScreenWidth * 0.06f, 24.f, 100.f);
    user_content_w = min(1520.f, max(280.f, gameScreenWidth - 2.f * pad_x));
    user_content_x = (gameScreenWidth - user_content_w) * 0.5f;

    float min_top = (user_content_x < 135.f) ? 80.f : 56.f;
    user_header_y = max(min_top, clamp(gameScreenHeight * 0.07f, 56.f, 84.f));

    UserLayoutMetrics m = compute_metrics();
    float taskbar_h = taskbar ? taskbar->get_height() : 75.f;
    float top_y = user_header_y + m.pinned_header_h + 14.f;
    float bottom_y = gameScreenHeight - taskbar_h - 16.f;
    user_boundary = { user_content_x, top_y, user_content_w, max(100.f, bottom_y - top_y) };
    sync_scrollbar();
}

void on_enter_user_page()
{
    reset_arm_time = -10.0;
    if (user_scrollbar)
        user_scrollbar->cancel_drag();
    rebuild_filtered_data();
    relayout_user_page();
}

void update_user_page(bool allow_mouse)
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        if (user_scrollbar)
            user_scrollbar->cancel_drag();
        switch_start();
        return;
    }

    if (allow_mouse && user_scrollable && user_scrollbar)
        user_scrollbar->update();

    bool dragging_scroll = (user_scrollbar != nullptr && user_scrollbar->is_dragging());
    user_allow_mouse_this_frame = allow_mouse && !dragging_scroll;
    if (!user_allow_mouse_this_frame)
        return;

    // Immediate same-frame hit-testing & action dispatch (zero 1-frame cursor or filter lag)
    UserPageFrameLayout fl = build_frame_layout();
    bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

    // 1. Pinned header buttons take top priority
    for (const auto& chip : fl.header_chips)
    {
        if (CheckCollisionPointRec(mouse, chip.rect))
        {
            set_cursor(MOUSE_CURSOR_POINTING_HAND);
            if (clicked && chip.on_click)
                chip.on_click();
            return;
        }
    }

    // 2. Scrollable content chips & clickable history rows inside user_boundary
    if (!CheckCollisionPointRec(mouse, user_boundary))
        return;

    for (const auto& chip : fl.scroll_chips)
    {
        if (CheckCollisionRecs(chip.rect, user_boundary) && CheckCollisionPointRec(mouse, chip.rect))
        {
            set_cursor(MOUSE_CURSOR_POINTING_HAND);
            if (clicked && chip.on_click)
                chip.on_click();
            return;
        }
    }

    if (!filtered_newest.empty())
    {
        int total_rows = (int)filtered_newest.size();
        int first_vis = max(0, (int)floorf((user_boundary.y - fl.y_table_rows) / fl.m.row_h) - 1);
        int last_vis = min(total_rows - 1, (int)ceilf((user_boundary.y + user_boundary.height - fl.y_table_rows) / fl.m.row_h) + 1);
        for (int i = first_vis; i <= last_vis; i++)
        {
            Rectangle rr = { user_content_x, fl.y_table_rows + i * fl.m.row_h, user_content_w, fl.m.row_h };
            if (!CheckCollisionPointRec(mouse, rr)) continue;
            const TestHistoryEntry* e = filtered_newest[i];
            if (!e->chart_wpm.empty() && e->chart_wpm.size() == e->chart_raw.size())
            {
                set_cursor(MOUSE_CURSOR_POINTING_HAND);
                if (clicked)
                {
                    TestHistoryEntry owned_copy = *e;
                    open_history_entry_in_end(owned_copy);
                }
            }
            return;
        }
    }
}

void draw_user_page()
{
    ClearBackground(theme.background);
    has_tooltip = false;
    tooltip_lines.clear();

    const bool allow_mouse = user_allow_mouse_this_frame;
    const UserPageFrameLayout fl = build_frame_layout();
    const UserLayoutMetrics& m = fl.m;
    const float gap = m.card_gap;

    const float small_fs = font_measure.small();
    const float body_fs = font_measure.medium();
    const float section_fs = font_measure.large();
    const float title_fs = font_measure.title();

    // -------------------------------------------------------------------------
    // 1. Summary Stat Cards
    // -------------------------------------------------------------------------
    const UserSummaryStats& sum = get_user_summary();
    struct SummaryCardData { string label, value, sub; };
    const bool has_hist = !get_test_history().empty();
    int completed_count = max(sum.tests_completed, (int)get_test_history().size());
    vector<SummaryCardData> cards = {
        { "tests completed", t_s(completed_count), TextFormat("started: %d", max(sum.tests_started, completed_count)) },
        { "time typing", format_duration_hms(sum.total_time_seconds), "total elapsed" },
        { "avg wpm", has_hist ? TextFormat("%.1f", avg_wpm_all) : "-", has_hist ? TextFormat("last 10: %.1f", avg_wpm_10) : "no tests yet" },
        { "avg accuracy", has_hist ? TextFormat("%.1f%%", avg_acc_all) : "-", "all recorded" },
        { "avg consistency", has_hist ? TextFormat("%.1f%%", avg_cons_all) : "-", "kogasa scale" },
        { "highest wpm", (has_hist || highest_wpm_all > 0.f) ? TextFormat("%.1f", highest_wpm_all) : "-", "all modes" }
    };

    float card_w = (user_content_w - (m.summary_cols - 1) * gap) / (float)m.summary_cols;
    for (int i = 0; i < (int)cards.size(); i++)
    {
        int col = i % m.summary_cols;
        int row = i / m.summary_cols;
        Rectangle r = { user_content_x + col * (card_w + gap), fl.y_summary + row * (m.summary_card_h + gap), card_w, m.summary_card_h };
        if (!CheckCollisionRecs(r, user_boundary)) continue;

        DrawRectangleRounded(r, 0.15f, 6, theme.sub_alt);
        float inner_card_w = max(20.f, r.width - 36.f);
        float lbl_fs = min(body_fs * 0.94f, MeasureFontSize(cards[i].label, inner_card_w, body_fs * 0.94f));
        float val_fs = min(title_fs * 0.85f, MeasureFontSize(cards[i].value, inner_card_w, 40.f));
        float sub_fs = min(small_fs, MeasureFontSize(cards[i].sub, inner_card_w, small_fs));
        DrawTextAlign(cards[i].label, r.x + 18.f, r.y + 14.f, lbl_fs, theme.sub, LEFT, TOP);
        DrawTextAlign(cards[i].value, r.x + 18.f, r.y + r.height * 0.52f, val_fs, theme.main, LEFT, CENTER);
        DrawTextAlign(cards[i].sub, r.x + 18.f, r.y + r.height - 14.f, sub_fs, theme.sub, LEFT, BOTTOM);
    }

    // -------------------------------------------------------------------------
    // 2. Personal Bests (5s, 15s, 30s, 60s, 120s)
    // -------------------------------------------------------------------------
    if (fl.y_pb_header + m.pb_header_h >= user_boundary.y - 40.f && fl.y_pb_header <= user_boundary.y + user_boundary.height + 40.f)
        DrawTextAlign("Personal Bests", user_content_x, fl.y_pb_header + 22.f, section_fs, theme.text, LEFT, CENTER);

    const int pb_durations[5] = { 5, 15, 30, 60, 120 };
    float pb_w = (user_content_w - (m.pb_cols - 1) * gap) / (float)m.pb_cols;
    for (int i = 0; i < 5; i++)
    {
        int col = i % m.pb_cols;
        int row = i / m.pb_cols;
        Rectangle r = { user_content_x + col * (pb_w + gap), fl.y_pb_grid + row * (m.pb_card_h + gap), pb_w, m.pb_card_h };
        if (!CheckCollisionRecs(r, user_boundary)) continue;

        PersonalBestEntry pb;
        bool has_pb = find_filtered_pb(pb_durations[i], pb);
        bool hovered = allow_mouse && CheckCollisionPointRec(mouse, user_boundary) && CheckCollisionPointRec(mouse, r);

        DrawRectangleRounded(r, 0.15f, 6, theme.sub_alt);
        if (hovered && has_pb)
            DrawRectangleRoundedLines(r, 0.15f, 6, 2.f, theme.main);

        string dur_lbl = TextFormat("%d seconds", pb_durations[i]);
        float inner_pb_w = max(20.f, r.width - 24.f);
        float dur_fs = min(body_fs * 0.92f, MeasureFontSize(dur_lbl, inner_pb_w, body_fs * 0.92f));
        DrawTextAlign(dur_lbl, r.x + r.width * 0.5f, r.y + 15.f, dur_fs, theme.sub, CENTER, TOP);
        string wpm_lbl = has_pb ? TextFormat("%.0f", roundf(pb.wpm)) : "-";
        float wpm_fs = min(title_fs, MeasureFontSize(wpm_lbl, inner_pb_w, 48.f));
        DrawTextAlign(wpm_lbl, r.x + r.width * 0.5f, r.y + r.height * 0.52f, wpm_fs, has_pb ? theme.main : theme.sub, CENTER, CENTER);
        string acc_lbl = has_pb ? TextFormat("%.1f%%", pb.acc) : "-";
        float acc_fs = min(body_fs * 0.92f, MeasureFontSize(acc_lbl, inner_pb_w, body_fs * 0.92f));
        DrawTextAlign(acc_lbl, r.x + r.width * 0.5f, r.y + r.height - 15.f, acc_fs, theme.sub, CENTER, BOTTOM);

        if (hovered && has_pb)
        {
            has_tooltip = true;
            tooltip_anchor = mouse;
            tooltip_lines = {
                TextFormat("%ds PB - %.2f wpm", pb.time, pb.wpm),
                TextFormat("raw: %.2f   acc: %.2f%%   cons: %.1f%%", pb.raw, pb.acc, pb.consistency),
                pb.dictionary + (pb.punctuation ? " +punct" : "") + (pb.numbers ? " +nums" : ""),
                format_short_date(pb.timestamp)
            };
        }
    }

    // -------------------------------------------------------------------------
    // 3. WPM Progress Chart (smooth PiecewiseCubic + curve_shader analytical AA)
    // -------------------------------------------------------------------------
    if (fl.y_chart_header + m.chart_header_h >= user_boundary.y - 40.f && fl.y_chart_header <= user_boundary.y + user_boundary.height + 40.f)
    {
        float title_y = m.chart_legend_wrapped ? (fl.y_chart_header + 20.f) : (fl.y_chart_header + m.chart_header_h * 0.5f);
        DrawTextAlign("WPM Progress", user_content_x, title_y, section_fs, theme.text, LEFT, CENTER);
        float fs = small_fs * 0.94f;
        if (!m.chart_legend_wrapped)
        {
            float lx = user_content_x + user_content_w;
            float ly = fl.y_chart_header + m.chart_header_h * 0.5f;
            lx -= MeasureTextEx("avg 10", fs).x;
            DrawTextAlign("avg 10", lx, ly, fs, theme.sub, LEFT, CENTER);
            DrawRectangle((int)(lx - 20.f), (int)(ly - 2.f), 12, 3, theme.sub);
            lx -= 38.f + MeasureTextEx("pb history", fs).x;
            DrawTextAlign("pb history", lx, ly, fs, theme.text, LEFT, CENTER);
            DrawRectangle((int)(lx - 20.f), (int)(ly - 2.f), 12, 3, ColorNewAlpha(theme.text, 215));
            lx -= 38.f + MeasureTextEx("wpm", fs).x;
            DrawTextAlign("wpm", lx, ly, fs, theme.main, LEFT, CENTER);
            DrawCircle((int)(lx - 12.f), (int)ly, 4.5f, theme.main);
        } else
        {
            float ly = fl.y_chart_header + 54.f;
            float total_leg_w = MeasureTextEx("wpm", fs).x + MeasureTextEx("pb history", fs).x + MeasureTextEx("avg 10", fs).x + 96.f;
            if (total_leg_w > user_content_w)
                fs = max(12.f, fs * (user_content_w / max(1.f, total_leg_w)));
            float lx = user_content_x + 12.f;
            DrawCircle((int)(lx - 6.f), (int)ly, 4.5f, theme.main);
            DrawTextAlign("wpm", lx + 6.f, ly, fs, theme.main, LEFT, CENTER);
            lx += MeasureTextEx("wpm", fs).x + 36.f;
            DrawRectangle((int)(lx - 18.f), (int)(ly - 2.f), 12, 3, ColorNewAlpha(theme.text, 215));
            DrawTextAlign("pb history", lx, ly, fs, theme.text, LEFT, CENTER);
            lx += MeasureTextEx("pb history", fs).x + 36.f;
            DrawRectangle((int)(lx - 18.f), (int)(ly - 2.f), 12, 3, theme.sub);
            DrawTextAlign("avg 10", lx, ly, fs, theme.sub, LEFT, CENTER);
        }
    }

    Rectangle chart_outer = { user_content_x, fl.y_chart, user_content_w, m.chart_h };
    if (CheckCollisionRecs(chart_outer, user_boundary))
    {
        DrawRectangleRounded(chart_outer, 0.08f, 6, theme.sub_alt);
        if (filtered_chrono.empty())
        {
            const string empty_msg = "Complete a typing test to start tracking your progress.";
            float empty_fs = min(small_fs, MeasureFontSize(empty_msg, max(40.f, chart_outer.width - 28.f), small_fs));
            DrawTextAlign(empty_msg, chart_outer.x + chart_outer.width * 0.5f, chart_outer.y + chart_outer.height * 0.5f, max(12.f, empty_fs), theme.sub, CENTER, CENTER);
        } else
        {
            Rectangle plot = {
                floorf(chart_outer.x + 58.f),
                floorf(chart_outer.y + 20.f),
                max(80.f, floorf(chart_outer.width - 82.f)),
                max(60.f, floorf(chart_outer.height - 42.f))
            };
            bool too_dark = luma(theme.background) < 40;
            Color grid_col = too_dark ? rgba(255, 255, 255, 0.18f) : rgba(0, 0, 0, 0.18f);

            float max_w = 20.f;
            for (const auto* e : filtered_chrono)
                max_w = max(max_w, e->wpm);
            max_w = ceilf((max_w * 1.12f) / 10.f) * 10.f;

            // Crisp 1px border & horizontal ticks
            DrawRectangleRec({ plot.x, plot.y, plot.width, 1.f }, grid_col);
            DrawRectangleRec({ plot.x, plot.y + plot.height - 1.f, plot.width, 1.f }, grid_col);
            DrawRectangleRec({ plot.x, plot.y + 1.f, 1.f, max(0.f, plot.height - 2.f) }, grid_col);
            DrawRectangleRec({ plot.x + plot.width - 1.f, plot.y + 1.f, 1.f, max(0.f, plot.height - 2.f) }, grid_col);

            int ticks = 4;
            for (int t = 0; t <= ticks; t++)
            {
                float frac = (float)t / (float)ticks;
                float py = floorf(plot.y + plot.height * (1.f - frac));
                if (t > 0 && t < ticks)
                    DrawRectangleRec({ plot.x + 1.f, py, max(0.f, plot.width - 2.f), 1.f }, grid_col);
                DrawTextAlign(t_s((int)roundf(max_w * frac)), plot.x - 10.f, py, small_fs * 0.92f, theme.sub, RIGHT, CENTER);
            }

            size_t n = filtered_chrono.size();
            vector<size_t> draw_indices;
            if (n <= 240)
            {
                draw_indices.reserve(n);
                for (size_t i = 0; i < n; i++) draw_indices.push_back(i);
            } else
            {
                draw_indices.reserve(256);
                size_t stride = max((size_t)1, n / 220);
                for (size_t i = 0; i < n; i++)
                    if (i == 0 || i == n - 1 || (i % stride == 0) || filtered_chrono[i]->is_pb)
                        draw_indices.push_back(i);
            }

            vector<float> run_pb(n, 0.f);
            vector<float> run_avg10(n, 0.f);
            float cur_pb = 0.f;
            double win_sum = 0.0;
            for (size_t i = 0; i < n; i++)
            {
                float w = filtered_chrono[i]->wpm;
                if (!filtered_chrono[i]->repeated && w > cur_pb)
                    cur_pb = w;
                run_pb[i] = cur_pb;
                win_sum += w;
                if (i >= 10) win_sum -= filtered_chrono[i - 10]->wpm;
                run_avg10[i] = (float)(win_sum / (double)min(i + 1, (size_t)10));
            }

            // Inner X padding keeps first/last points cleanly off the left/right frame borders
            float pad_x = clamp(plot.width * 0.04f, 22.f, 44.f);
            float inner_w = max(1.f, plot.width - 2.f * pad_x);
            auto pt_for = [&](size_t idx, float wpm_val) -> Vector2 {
                float fx = (n == 1) ? 0.5f : ((float)idx / (float)(n - 1));
                float fy = clamp(wpm_val / max_w, 0.f, 1.f);
                return { plot.x + pad_x + fx * inner_w, plot.y + plot.height * (1.f - fy) };
            };

            vector<Vector2> wpm_pts, pb_step_pts, avg_pts;
            wpm_pts.reserve(draw_indices.size());
            pb_step_pts.reserve(draw_indices.size() * 2);
            avg_pts.reserve(draw_indices.size());
            for (size_t idx : draw_indices)
            {
                wpm_pts.push_back(pt_for(idx, filtered_chrono[idx]->wpm));
                if (run_pb[idx] > 0.f)
                {
                    Vector2 cur_pb_pt = pt_for(idx, run_pb[idx]);
                    if (!pb_step_pts.empty() && fabsf(cur_pb_pt.y - pb_step_pts.back().y) > 0.5f)
                        pb_step_pts.push_back({ cur_pb_pt.x, pb_step_pts.back().y });
                    pb_step_pts.push_back(cur_pb_pt);
                }
                avg_pts.push_back(pt_for(idx, run_avg10[idx]));
            }

            // Render avg 10 & WPM with smooth PiecewiseCubic AA ribbons, and PB history as a strictly monotonic stepped AA ribbon
            if (avg_pts.size() >= 3)
                draw_aa_curve_ribbon(avg_pts, 2.6f, ColorNewAlpha(theme.sub, 230), true, plot);
            if (pb_step_pts.size() >= 2)
                draw_aa_curve_ribbon(pb_step_pts, 2.4f, ColorNewAlpha(theme.text, 200), false, plot);
            if (wpm_pts.size() >= 2)
                draw_aa_curve_ribbon(wpm_pts, 3.2f, theme.main, true, plot);

            // WPM scatter dots + nearest hover detection
            int hovered_idx = -1;
            float best_d2 = 16.f * 16.f;
            bool mouse_in_plot = allow_mouse && CheckCollisionPointRec(mouse, user_boundary) && CheckCollisionPointRec(mouse, plot);
            for (size_t idx : draw_indices)
            {
                Vector2 p = pt_for(idx, filtered_chrono[idx]->wpm);
                bool is_pb_pt = filtered_chrono[idx]->is_pb;
                if (is_pb_pt)
                {
                    DrawCircleV(p, 5.5f, theme.main);
                    DrawCircleV(p, 3.2f, theme.text);
                } else
                {
                    DrawCircleV(p, 4.f, theme.main);
                }
                if (mouse_in_plot)
                {
                    float dx = p.x - mouse.x, dy = p.y - mouse.y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < best_d2)
                    {
                        best_d2 = d2;
                        hovered_idx = (int)idx;
                    }
                }
            }

            if (hovered_idx != -1)
            {
                const TestHistoryEntry* e = filtered_chrono[hovered_idx];
                Vector2 p = pt_for((size_t)hovered_idx, e->wpm);
                DrawCircleLines((int)roundf(p.x), (int)roundf(p.y), 8.5f, theme.text);
                has_tooltip = true;
                tooltip_anchor = mouse;
                tooltip_lines = {
                    TextFormat("Test #%d - %.2f wpm%s", hovered_idx + 1, e->wpm, e->is_pb ? " (PB)" : ""),
                    TextFormat("raw: %.2f   acc: %.1f%%   cons: %.1f%%", e->raw, e->acc, e->consistency),
                    TextFormat("time %ds - %s%s%s", e->time, e->dictionary.c_str(), e->punctuation ? " +punct" : "", e->numbers ? " +nums" : ""),
                    format_short_date(e->timestamp)
                };
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. History Header, Scrollable Chips, and Virtualized Table
    // -------------------------------------------------------------------------
    if (fl.y_hist_header + m.hist_header_h >= user_boundary.y - 40.f && fl.y_hist_header <= user_boundary.y + user_boundary.height + 40.f)
        DrawTextAlign(TextFormat("Test History (%d)", (int)filtered_newest.size()), user_content_x, fl.y_hist_header + 20.f, section_fs, theme.text, LEFT, CENTER);

    for (const auto& chip : fl.scroll_chips)
        draw_chip_visual(chip, allow_mouse);

    const bool wide_table = (user_content_w >= 960.f);
    const float col_pb   = 0.014f;
    const float col_wpm  = 0.052f;
    const float col_raw  = wide_table ? 0.140f : 0.175f;
    const float col_acc  = wide_table ? 0.228f : 0.300f;
    const float col_cons = wide_table ? 0.328f : 0.435f;
    const float col_chr  = 0.422f;
    const float col_mode = wide_table ? 0.585f : 0.555f;
    const float col_date = wide_table ? 0.785f : 0.745f;

    // Fit row font size comfortably up to font_measure.medium() while staying strictly inside column spans at all widths
    float rfs = body_fs * 0.96f;
    float w_wpm_col = max(30.f, user_content_w * (col_raw - col_wpm) - 8.f);
    float w_acc_col = max(30.f, user_content_w * (col_cons - col_acc) - 8.f);
    float w_date_col = max(50.f, user_content_w * (1.f - col_date) - 10.f);
    rfs = min(rfs, MeasureFontSize("160.0", w_wpm_col, body_fs));
    rfs = min(rfs, MeasureFontSize("100.0%", w_acc_col, body_fs));
    rfs = min(rfs, MeasureFontSize(wide_table ? "2026-12-18 14:30" : "2026-12-18", w_date_col, body_fs));
    if (wide_table)
    {
        float w_chr_col = max(40.f, user_content_w * (col_mode - col_chr) - 10.f);
        rfs = min(rfs, MeasureFontSize("999/99/9/9", w_chr_col, body_fs));
    }
    rfs = max(13.f, rfs);

    Rectangle hdr_rect = { user_content_x, fl.y_table_hdr, user_content_w, m.table_hdr_h };
    if (CheckCollisionRecs(hdr_rect, user_boundary))
    {
        DrawRectangleRounded(hdr_rect, 0.2f, 4, theme.sub_alt);
        float hy = hdr_rect.y + hdr_rect.height * 0.5f;
        float hfs = rfs;
        DrawTextAlign("wpm",  user_content_x + user_content_w * col_wpm,  hy, hfs, theme.sub, LEFT, CENTER);
        DrawTextAlign("raw",  user_content_x + user_content_w * col_raw,  hy, hfs, theme.sub, LEFT, CENTER);
        DrawTextAlign("acc",  user_content_x + user_content_w * col_acc,  hy, hfs, theme.sub, LEFT, CENTER);
        DrawTextAlign("cons", user_content_x + user_content_w * col_cons, hy, hfs, theme.sub, LEFT, CENTER);
        if (wide_table)
            DrawTextAlign("chars", user_content_x + user_content_w * col_chr, hy, hfs, theme.sub, LEFT, CENTER);
        DrawTextAlign("mode", user_content_x + user_content_w * col_mode, hy, hfs, theme.sub, LEFT, CENTER);
        DrawTextAlign("date", user_content_x + user_content_w * col_date, hy, hfs, theme.sub, LEFT, CENTER);
    }

    if (filtered_newest.empty())
    {
        Rectangle empty_r = { user_content_x, fl.y_table_rows, user_content_w, m.row_h * 1.4f };
        if (CheckCollisionRecs(empty_r, user_boundary))
            DrawTextAlign("No matching tests recorded.", empty_r.x + empty_r.width * 0.5f, empty_r.y + empty_r.height * 0.5f, small_fs, theme.sub, CENTER, CENTER);
    } else
    {
        int total_rows = (int)filtered_newest.size();
        int first_vis = max(0, (int)floorf((user_boundary.y - fl.y_table_rows) / m.row_h) - 1);
        int last_vis = min(total_rows - 1, (int)ceilf((user_boundary.y + user_boundary.height - fl.y_table_rows) / m.row_h) + 1);

        float mode_avail_w = max(40.f, user_content_w * (col_date - col_mode) - 10.f);
        float w_chr_col_vis = max(40.f, user_content_w * (col_mode - col_chr) - 10.f);
        float w_raw_col = max(30.f, user_content_w * (col_acc - col_raw) - 8.f);
        float w_cons_col = max(30.f, user_content_w * ((wide_table ? col_chr : col_mode) - col_cons) - 8.f);
        for (int i = first_vis; i <= last_vis; i++)
        {
            const TestHistoryEntry* e = filtered_newest[i];
            Rectangle rr = { user_content_x, fl.y_table_rows + i * m.row_h, user_content_w, m.row_h };
            if (!CheckCollisionRecs(rr, user_boundary)) continue;

            bool has_chart = !e->chart_wpm.empty() && e->chart_wpm.size() == e->chart_raw.size();
            bool hovered = allow_mouse && CheckCollisionPointRec(mouse, user_boundary) && CheckCollisionPointRec(mouse, rr);

            if (hovered)
                DrawRectangleRounded(rr, 0.15f, 4, ColorNewAlpha(theme.sub, 55));
            else if (i % 2 == 1)
                DrawRectangleRec(rr, ColorNewAlpha(theme.sub_alt, 130));

            float ry = rr.y + rr.height * 0.5f;
            if (e->is_pb)
                draw_crown_icon(user_content_x + user_content_w * col_pb + 9.f, ry, 15.f, theme.main);

            string wpm_s = TextFormat("%.1f", e->wpm);
            string raw_s = TextFormat("%.1f", e->raw);
            string acc_s = TextFormat("%.1f%%", e->acc);
            string cons_s = TextFormat("%.0f%%", roundf(e->consistency));
            DrawTextAlign(wpm_s, user_content_x + user_content_w * col_wpm, ry, max(10.f, min(rfs, MeasureFontSize(wpm_s, w_wpm_col, rfs))), theme.main, LEFT, CENTER);
            DrawTextAlign(raw_s, user_content_x + user_content_w * col_raw, ry, max(10.f, min(rfs, MeasureFontSize(raw_s, w_raw_col, rfs))), theme.text, LEFT, CENTER);
            DrawTextAlign(acc_s, user_content_x + user_content_w * col_acc, ry, max(10.f, min(rfs, MeasureFontSize(acc_s, w_acc_col, rfs))), theme.text, LEFT, CENTER);
            DrawTextAlign(cons_s, user_content_x + user_content_w * col_cons, ry, max(10.f, min(rfs, MeasureFontSize(cons_s, w_cons_col, rfs))), theme.sub, LEFT, CENTER);

            if (wide_table)
            {
                string ch_str = TextFormat("%d/%d/%d/%d", e->chars[0], e->chars[1], e->chars[2], e->chars[3]);
                float ch_fs = max(10.f, min(rfs * 0.94f, MeasureFontSize(ch_str, w_chr_col_vis, rfs * 0.94f)));
                DrawTextAlign(ch_str, user_content_x + user_content_w * col_chr, ry, ch_fs, theme.sub, LEFT, CENTER);
            }

            string mode_str = TextFormat("%ds %s%s%s", e->time, e->dictionary.c_str(), e->punctuation ? " @" : "", e->numbers ? " #" : "");
            float mode_fs = rfs * 0.94f;
            while (mode_str.size() > 4 && MeasureTextEx(mode_str, mode_fs).x > mode_avail_w)
                mode_str = mode_str.substr(0, mode_str.size() - 3) + "..";
            DrawTextAlign(mode_str, user_content_x + user_content_w * col_mode, ry, mode_fs, theme.text, LEFT, CENTER);

            string date_str = format_short_date(e->timestamp);
            if (!wide_table && date_str.size() >= 10) date_str = date_str.substr(0, 10);
            DrawTextAlign(date_str, user_content_x + user_content_w * col_date, ry, rfs * 0.92f, theme.sub, LEFT, CENTER);

            if (hovered)
            {
                has_tooltip = true;
                tooltip_anchor = mouse;
                tooltip_lines = {
                    TextFormat("%.2f wpm   raw %.2f   acc %.2f%%   cons %.2f%% (%.1f%% key)", e->wpm, e->raw, e->acc, e->consistency, e->key_consistency),
                    TextFormat("chars (c/i/e/m): %d/%d/%d/%d   mode: %ds %s%s%s%s", e->chars[0], e->chars[1], e->chars[2], e->chars[3], e->time, e->dictionary.c_str(), e->punctuation ? " +punct" : "", e->numbers ? " +nums" : "", e->repeated ? " (repeat)" : ""),
                    format_short_date(e->timestamp) + (has_chart ? "   [click to view graph]" : "")
                };
            }
        }
    }

    // -------------------------------------------------------------------------
    // Top & Bottom Viewport Masks + Pinned Header + Taskbar + Scrollbar + Tooltip
    // -------------------------------------------------------------------------
    DrawRectangle(0, 0, gameScreenWidth, (int)user_boundary.y, theme.background);
    DrawRectangleAlign(0, gameScreenHeight, gameScreenWidth, max(0.f, gameScreenHeight - (user_boundary.y + user_boundary.height)), theme.background, LEFT, BOTTOM);

    DrawTextAlign("User Profile", user_content_x, user_header_y + 28.f, title_fs, theme.main, LEFT, CENTER);
    for (const auto& chip : fl.header_chips)
        draw_chip_visual(chip, allow_mouse);

    draw_taskbar();
    if (user_scrollable && user_scrollbar)
        user_scrollbar->draw();
    draw_deferred_tooltip();
}

void cleanup_user_page()
{
    delete user_scrollbar;
    user_scrollbar = nullptr;
}
