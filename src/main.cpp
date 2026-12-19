/********************************************************************************
*   MIT License
*   
*   Copyright (c) 2023 Derek Yang (@DerekYang2)
*   
*   Permission is hereby granted, free of charge, to any person obtaining a copy
*   of this software and associated documentation files (the "Software"), to deal
*   in the Software without restriction, including without limitation the rights
*   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
*   copies of the Software, and to permit persons to whom the Software is
*   furnished to do so, subject to the following conditions:
*   
*   The above copyright notice and this permission notice shall be included in all
*   copies or substantial portions of the Software.
*   
*   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
*   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
*   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
*   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
*   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
*   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
*   SOFTWARE.
*   
*********************************************************************************/
#define CTYPE_VERSION "v1.0"

/**
 * Future ideas:
 * - Words mode
*/

#include <filesystem>
#include "raylibcustom.h"        
#include <math.h>
#include <chrono>
#include "globals.h"
#include "Theme.h"
#include "ResourceInit.h"
#include "SoundEffects.h"
#include "UIAlloc.h"
#include "Button.h"
#include "ObjectMacros.h"
#include "Stopwatch.h"
#include "ShaderEmbed.h"
#include "WordList.h"
#include "TextGeneration.h"
#include "TextDrawer.h"
#include "IOHandler.h"
#include "StatusHandling.h"
#include "WpmLogger.h"
#include "Graph.h"
#include "Toggle.h"
#include "ToggleGroup.h"
#include "TextPanelV.h"
#include "SettingBar.h"
#include "InputBox.h"
#include "PopupHandler.h"
#include "TestInfo.h"
#include "RectPreview.h"
#include "Settings.h"
#include "UserData.h"
#include "UserPage.h"
#include "ToggleSpawn.h"
#include "FileExplorer.h"
#include "HorizontalGroup.h"
#include "Notification.h"
#include "FontToggle.h"
#include "WindowHelper.h"
#include "PlatformWindow.h"

extern "C" void rlDrawRenderBatchActive(void);

// Init extern variables ------------------------------------------------------------------
Theme theme;
// Window Variables (updated dynamically to match native window client area)
int gameScreenWidth = 1280, gameScreenHeight = 720;
int windowWidth = gameScreenWidth, windowHeight = gameScreenHeight;
bool mouse_focus = true;

// FONT SIZES
FontMeasure font_measure(23, 27, 35, 50);

// GLOBAL VARS
unordered_set<int> scene_ids[SCENE_COUNT];
int scene = START;
int pending_scene = -1;
Vector2 mouse;
int globalFrame; // Frames printed in the game scene
unordered_map<string, Texture> textureOf;
int empty_i = 0;

string generated_chars = "";
/**
 * STATUS:
 * first = 0 -> store correct char
 * first = 1 -> store incorrect char, typed
 * first = 2 -> store incorrect char, not typed
 * first = 3 -> store incorrect char, extra typed
*/
vector<pair<char, char>> char_status;
vector<Word> words;
int word_i = 0;

// Init mt19937 with random seed
mt19937 rng(std::chrono::system_clock::now().time_since_epoch().count());
Font font = { 0 }; // Font: UI font (SDF >32px)
string font_path = "";
float font_spacing;

UIAlloc ui_objects(200);
Shader shader = { 0 };
Shader curve_shader = { 0 };
Vector2 char_dimension[CHAR_MAX + 1];

// HANDLERS
TextDrawer drawer;
IOHandler io_handler[SCENE_COUNT];
WpmLogger wpm_logger;
TestInfo test_info;
TextGenerator text_gen;

bool drawing_block;
float drawing_x, drawing_y;

// settings UI
TogglePanel* behavior_panel;
unordered_map<string, ToggleGroup*> setting_toggle;
vector<InputBox*> input_boxes[SCENE_COUNT];
ThemeToggle* theme_toggle;

StatusCount status_count;

string default_settings;

// END init extern variables ----------------------------------------------------------------
const string SCREENSHOT_FOLDER = "screenshots", FONTS_FOLDER = "fonts";
const string start_label = "default test", settings_label = "settings", about_label = "about", user_label = "user";
string cursor_path = "arrow_cursor";  // For custom cursor
float cursor_height = 22.f;
int cursor_id = MOUSE_CURSOR_DEFAULT;

// Notification handler
Notification* notification;

int max_word_length;
float elapsed;

struct EndStatsSnapshot {
    bool valid = false;
    int wpm_rounded = 0;
    int raw_wpm_rounded = 0;
    int accuracy_rounded = 0;
    int consistency_rounded = 0;
    float wpm_exact = 0.f;
    float raw_wpm_exact = 0.f;
    float accuracy_pct = 0.f;
    float consistency_pct = 0.f;
    float key_consistency_pct = 0.f;
    int test_time = 0;
    StatusCount counts = StatusCount(0, 0, 0, 0);
    string list_name = "";
    bool punctuation = false;
    bool numbers = false;
    bool is_pb = false;
    bool had_prev_pb = false;
    float prev_pb_wpm = 0.f;
    float pb_delta = 0.f;
    float display_pb_wpm = 0.f;
    vector<float> display_pb_curve;
    bool viewing_history = false;
    float crown_x = 0.f;
    float crown_y = 0.f;
    float crown_size = 14.f;
};
static EndStatsSnapshot end_snapshot;
static bool current_test_is_repeated = false;
bool preserve_words_from_settings = false;

// Local UI variables
Button* restart_button;
Graph* graph;
TextPanelV* end_stats;
HorizontalGroup* end_buttons;
SettingBar* setting_bar;
ToggleGroup* taskbar;
PopupHandler* time_popup;
PopupHandler* dictionary_popup;
ToggleSpawn* dictionary_spawn;
TextPanelV* about_panel;
HorizontalGroup* link_buttons;
Scrollbar* about_scrollbar = nullptr;
Rectangle about_boundary = { 0, 0, 0, 0 };
bool about_scrollable = false;

// Window buttons & state
bool close_window = false;
Button* close_button, * minimize_button;
Toggle* fullscreen_toggle;

// test display vars
int display_wpm = 0;
double last_wpm_display_time = -1.0;
float max_wpm = 0, cur_wpm = 0;
int active_target_fps = 60;
double last_fps_sync_time = -1.0;

static void sync_target_fps()
{
    int mon = window_helper_get_active_monitor();
    int hz = GetMonitorRefreshRate(mon);
    int desired = (hz >= 60) ? clamp(hz, 60, 360) : 60;
    if (desired != active_target_fps)
    {
        active_target_fps = desired;
        SetTargetFPS(active_target_fps);
    }
}

// UI DIMENSIONS (recomputed dynamically in relayout)
float wpm_width = 350;
float graph_width = 1300;
float graph_top = 200;
float graph_height = 600;
double mouse_hide_deadline = 0.0;
bool pending_font_relayout = false;

// main local flags
int popup_bg_scene = START;
bool repeat_test = false;
bool pending_screenshot = false;

static void compute_end_layout(float& stats_x, float& graph_x)
{
    float side_margin = clamp(gameScreenWidth * 0.06f, 40.f, 135.f);
    float total_w = min(1650.f, max(380.f, gameScreenWidth - 2.f * side_margin));
    wpm_width = clamp(total_w * 0.215f, 160.f, 350.f);
    graph_width = max(200.f, total_w - wpm_width);

    graph_height = clamp(gameScreenHeight * 0.555f, 180.f, 750.f);
    float max_graph_h = max(180.f, gameScreenHeight - 210.f);
    graph_height = min(graph_height, max_graph_h);
    graph_top = clamp((gameScreenHeight - graph_height - 130.f) * 0.55f, 75.f, 220.f);

    stats_x = (gameScreenWidth - (wpm_width + graph_width)) * 0.5f;
    graph_x = stats_x + wpm_width;
}

static void populate_end_stats()
{
    if (!end_snapshot.valid || end_stats == nullptr) return;
    string char_stat = TextFormat("%d/%d/%d/%d", end_snapshot.counts.correct, end_snapshot.counts.incorrect, end_snapshot.counts.extra, end_snapshot.counts.missing);
    string test_mode_append = "";
    test_mode_append += end_snapshot.punctuation ? "\npunctuation" : "";
    test_mode_append += end_snapshot.numbers ? "\nnumbers" : "";

    string wpm_str = t_s(end_snapshot.wpm_rounded);
    string acc_str = TextFormat("%d%%", end_snapshot.accuracy_rounded);
    string raw_str = t_s(end_snapshot.raw_wpm_rounded);
    string cons_str = TextFormat("%d%%", end_snapshot.consistency_rounded);

    string cropped_list = end_snapshot.list_name;
    if (cropped_list.size() > 20)
        cropped_list = cropped_list.substr(0, 17) + "...";
    string test_type_str = "time " + t_s(end_snapshot.test_time) + "\n" + cropped_list + test_mode_append;

    float stats_x, graph_x;
    compute_end_layout(stats_x, graph_x);
    float stats_wrap_w = max(80.f, wpm_width - 55.f);  // Leave room for Graph left Y-axis labels
    float target_h = graph_height + 20.f;

    auto build_with_scale = [&](float scale_f) {
        int title_sz = max(10, (int)round(font_measure.title() * scale_f));
        int medium_sz = max(10, (int)round(font_measure.medium() * scale_f));
        float extra_large_h = clamp(80.f * scale_f, 16.f, 80.f);
        int extra_large_size = max(14, (int)round(MeasureFontSize("A", INT_MAX, extra_large_h)));

        // Constrain single-token labels and values to stats_wrap_w so numbers never split mid-token
        int fit_wpm = (int)floor(MeasureFontSize(wpm_str, stats_wrap_w));
        int fit_acc = (int)floor(MeasureFontSize(acc_str, stats_wrap_w));
        if (fit_wpm > 0) extra_large_size = min(extra_large_size, fit_wpm);
        if (fit_acc > 0) extra_large_size = min(extra_large_size, fit_acc);

        int fit_raw = (int)floor(MeasureFontSize(raw_str, stats_wrap_w));
        int fit_cons_val = (int)floor(MeasureFontSize(cons_str, stats_wrap_w));
        if (fit_raw > 0) title_sz = min(title_sz, fit_raw);
        if (fit_cons_val > 0) title_sz = min(title_sz, fit_cons_val);

        int fit_cons_lbl = (int)floor(MeasureFontSize("consistency", stats_wrap_w));
        if (fit_cons_lbl > 0) medium_sz = min(medium_sz, fit_cons_lbl);

        int char_stat_sz = min(title_sz, max(10, (int)floor(MeasureFontSize(char_stat, stats_wrap_w))));

        string wpm_hint = TextFormat("%.2f wpm", end_snapshot.wpm_exact);
        if (end_snapshot.is_pb)
        {
            if (end_snapshot.viewing_history)
                wpm_hint = TextFormat("%.2f wpm (PB)", end_snapshot.wpm_exact);
            else
                wpm_hint = end_snapshot.had_prev_pb
                    ? TextFormat("%.2f wpm (new PB! +%.2f)", end_snapshot.wpm_exact, end_snapshot.pb_delta)
                    : TextFormat("%.2f wpm (first PB!)", end_snapshot.wpm_exact);
        } else if (end_snapshot.display_pb_wpm > 0.f)
        {
            wpm_hint = TextFormat("%.2f wpm (PB: %.2f)", end_snapshot.wpm_exact, end_snapshot.display_pb_wpm);
        }

        // Save exact crown coordinates from the final scaled title_sz so it stays aligned on resizes
        float wpm_lbl_w = MeasureTextEx("wpm", (float)title_sz).x;
        end_snapshot.crown_size = clamp((float)title_sz * 0.45f, 10.f, 20.f);
        end_snapshot.crown_x = stats_x + wpm_lbl_w + end_snapshot.crown_size * 0.9f;
        end_snapshot.crown_y = graph_top + (float)title_sz * 0.45f;

        end_stats->set_rect(stats_x, graph_top, stats_wrap_w, target_h, false);
        end_stats->init(
            { {"wpm", title_sz}, {"acc", title_sz}, {"raw", medium_sz}, {"consistency", medium_sz}, {"characters", medium_sz}, {"test type", medium_sz} },
            {
                {wpm_str, extra_large_size},
                {acc_str, extra_large_size},
                {raw_str, title_sz},
                {cons_str, title_sz},
                {char_stat, char_stat_sz},
                {test_type_str, medium_sz}
            },
            {
                wpm_hint,
                TextFormat("%.2f%% characters correct", end_snapshot.accuracy_pct),
                TextFormat("%.2f wpm", end_snapshot.raw_wpm_exact),
                TextFormat("%.2f%% (%.2f%% key)", end_snapshot.consistency_pct, end_snapshot.key_consistency_pct),
                "correct/incorrect/extra/missed",
                end_snapshot.list_name
            }
        );
    };

    float v_scale = clamp(graph_height / 600.f, 0.35f, 1.0f);
    build_with_scale(v_scale);
    float actual_h = end_stats->get_bottom_y() - graph_top;
    if (actual_h > target_h + 1.f && v_scale > 0.35f)
    {
        float adjusted = clamp(v_scale * (target_h / actual_h) * 0.96f, 0.35f, v_scale);
        build_with_scale(adjusted);
    }
}

static void position_start_ui()
{
    float dict_h = font_measure.medium_height;
    float max_dict_y = drawer.get_top_y() - dict_h - 4.f;
    float dict_y = min(drawer.get_top_y() - 2.f * dict_h, max_dict_y);
    if (setting_bar)
    {
        setting_bar->set_max_width(max(280.f, gameScreenWidth - 40.f));
        float bar_w = setting_bar->get_width();
        float bar_half_h = setting_bar->get_height() * 0.5f;
        float bar_cx = gameScreenWidth * 0.5f;
        float bar_left = bar_cx - bar_w * 0.5f;
        float min_bar_top = (bar_left < 135.f) ? 78.f : 54.f;
        // Budget bar and dictionary_spawn strictly above typing text and clear of top-left logo (25..127, 25..75)
        float max_bar_y = max_dict_y - 4.f - bar_half_h;
        if (bar_left < 135.f && (min_bar_top + bar_half_h > max_bar_y))
        {
            // Shift bar right of logo while staying below top-right 50px window controls and inside window bounds
            float shifted_left = 136.f;
            float max_right = (float)gameScreenWidth - 10.f;
            if (shifted_left + bar_w <= max_right)
            {
                bar_cx = shifted_left + bar_w * 0.5f;
                min_bar_top = 54.f;
            }
        }
        float min_bar_y = min(min_bar_top + bar_half_h, max_bar_y);
        float desired_bar_y = min(gameScreenHeight * 0.28f, dict_y - bar_half_h - 14.f);
        float bar_y = clamp(desired_bar_y, min_bar_y, max_bar_y);
        setting_bar->set_pos(bar_cx, bar_y);

        float bar_bottom = bar_y + bar_half_h;
        if (dict_y < bar_bottom + 4.f)
            dict_y = min(max_dict_y, bar_bottom + 4.f);
    }
    if (dictionary_spawn)
        dictionary_spawn->set_pos(gameScreenWidth * 0.5f, dict_y);
    if (restart_button)
    {
        float max_restart_y = taskbar ? (gameScreenHeight - taskbar->get_height() - restart_button->get_height() - 10.f) : (gameScreenHeight - 60.f);
        float restart_y = min(drawer.get_bottom_y() + font_measure.large_height, max_restart_y);
        restart_button->set_pos(0.5f * (gameScreenWidth - font_measure.large_height), max(drawer.get_bottom_y() + 8.f, restart_y));
    }
}

void relayout(int w, int h)
{
    if (w <= 0 || h <= 0) return;
    gameScreenWidth = w;
    gameScreenHeight = h;

    // Global chrome
    if (close_button) close_button->set_pos(gameScreenWidth - 50, 0);
    if (fullscreen_toggle) fullscreen_toggle->set_pos(gameScreenWidth - 100, 0);
    if (minimize_button) minimize_button->set_pos(gameScreenWidth - 150, 0);
    if (taskbar)
        taskbar->set_pos(gameScreenWidth * 0.5f - taskbar->get_width() * 0.5f, gameScreenHeight - taskbar->get_height());

    // START & TEST
    if (char_dimension['i'].x > 0 && !text_gen.list_name().empty())
        text_gen.generate_text(max(200, (int)((is_tape_mode ? 2 : 4) * ceil(gameScreenWidth / char_dimension['i'].x))));
    drawer.relayout();
    position_start_ui();

    // POPUPS
    if (time_popup)
        time_popup->relayout(gameScreenWidth * 0.5f, gameScreenHeight * 0.5f, (float)gameScreenWidth, (float)gameScreenHeight);
    if (dictionary_popup)
        dictionary_popup->relayout(gameScreenWidth * 0.5f, gameScreenHeight * 0.5f, (float)gameScreenWidth, (float)gameScreenHeight);

    // END
    float stats_x, graph_x;
    compute_end_layout(stats_x, graph_x);
    if (graph)
        graph->set_rect({ graph_x, graph_top, graph_width, graph_height });
    if (end_stats)
    {
        if (end_snapshot.valid)
            populate_end_stats();
        else
            end_stats->set_rect(stats_x, graph_top, max(80.f, wpm_width - 55.f), graph_height + 20);
    }
    if (end_buttons)
        end_buttons->set_center(gameScreenWidth * 0.5f, 0.5f * (gameScreenHeight + (graph_top + graph_height)));

    // ABOUT
    if (about_panel && link_buttons && about_scrollbar)
    {
        link_buttons->set_max_width(max(280.f, gameScreenWidth - 80.f));
        float link_h = link_buttons->get_height();
        float link_left = gameScreenWidth * 0.5f - link_buttons->get_width() * 0.5f;
        float min_link_top = (link_left < 135.f) ? 80.f : 54.f;
        float link_top = max(min_link_top, clamp(gameScreenHeight * 0.08f, 54.f, 80.f));
        link_buttons->set_center(gameScreenWidth * 0.5f, link_top + link_h * 0.5f);

        float about_pad_x = clamp(gameScreenWidth * 0.1f, 32.f, 200.f);
        float about_w = min(1520.f, max(280.f, gameScreenWidth - 2.f * about_pad_x));
        float about_x = (gameScreenWidth - about_w) * 0.5f;
        float content_top = link_top + link_h + 20.f;
        float taskbar_h = taskbar ? taskbar->get_height() : 75.f;
        float content_bottom = gameScreenHeight - taskbar_h - 14.f;
        about_boundary = { about_x, content_top, about_w, max(80.f, content_bottom - content_top) };

        about_panel->set_width(about_w);
        about_panel->set_pos(about_boundary.x, about_boundary.y);

        float total_h = max(about_boundary.height, about_panel->get_height() + 24.f);
        about_scrollable = (about_panel->get_height() + 24.f > about_boundary.height + 1.f);
        constexpr float bar_w = 10.f;
        about_scrollbar->reconfigure(gameScreenWidth - bar_w / 3.f, about_boundary.y, bar_w, about_boundary.height, about_boundary.height, total_h);
    }

    // SETTINGS & USER
    relayout_settings();
    relayout_user_page();
}

void on_font_changed()
{
    // Defer UI reflow until after the current scene input loop completes so shifting hitboxes never double-trigger a click
    pending_font_relayout = true;
}

static void apply_pending_font_relayout()
{
    if (!pending_font_relayout) return;
    pending_font_relayout = false;
    ui_objects.refresh_font_metrics();
    if (end_buttons != nullptr) end_buttons->refresh_font_metrics();
    if (time_popup != nullptr) time_popup->refresh_font_metrics();
    if (dictionary_popup != nullptr) dictionary_popup->refresh_font_metrics();
    if (restart_button != nullptr) restart_button->refresh_font_metrics();
    if (scene != TEST)
        drawer = TextDrawer(font, font_measure.large());
    relayout(gameScreenWidth, gameScreenHeight);
}

static bool sync_window_layout()
{
    int cur_w = GetScreenWidth();
    int cur_h = GetScreenHeight();
    if (cur_w <= 0 || cur_h <= 0)
        return false;
    if (cur_w != gameScreenWidth || cur_h != gameScreenHeight)
    {
        relayout(cur_w, cur_h);
    }
    window_helper_record_normal_bounds(cur_w, cur_h);
    return true;
}

void init_test()
{
    load_sound_effects(SOUNDS_FOLDER + "/" + sound_toggle->get_selected());
    drawer = TextDrawer(font, font_measure.large());
    reset_IOHandler(TEST);
    // reset variables
    status_count = StatusCount(0, 0, 0, 0);
    elapsed = 0;
    word_i = 0;
    empty_i = 0;
    wpm_logger.reset();
    char_status.clear();
    
    if (repeat_test)
        current_test_is_repeated = true;
    else if (!preserve_words_from_settings)
        current_test_is_repeated = false;

    bool reuse_words = repeat_test || preserve_words_from_settings;
    repeat_test = false;
    preserve_words_from_settings = false;
    if (reuse_words && !words.empty())  // Keep words on repeat or when returning from Settings
    {
        for (auto& word : words)
        {
            word.reset();
        }
    } else  // Regenerate text
    {
        words.clear();
        generated_chars = "";
        text_gen.set_punctuation(setting_bar->is_toggled("punctuation"));
        text_gen.set_numbers(setting_bar->is_toggled("numbers"));
        text_gen.set_list(dictionary_spawn->get_selected());
        // Keep picker label and persisted setting aligned with active dictionary (including after keyboard-only popup confirm)
        dictionary_spawn->set_selected(text_gen.list_name());
        data_json["dictionary"] = RSJresource(json_quote(text_gen.list_name()));
        text_gen.generate_text(max(200, (int)((is_tape_mode ? 2 : 4) * ceil(gameScreenWidth / max(1.f, char_dimension['i'].x)))));
    }
    drawer.relayout();
    position_start_ui();
}

// scene switch functions
void switch_start()
{
    pending_scene = START;
    taskbar->set_selected(start_label);
}

void switch_settings()
{
    pending_scene = SETTINGS;
    taskbar->set_selected(settings_label);
}

void switch_about()
{
    pending_scene = ABOUT;
    taskbar->set_selected(about_label);
}

void switch_user()
{
    pending_scene = USER;
    taskbar->set_selected(user_label);
}

void switch_popup()
{
    if (scene != POPUP)
        popup_bg_scene = scene;
    pending_scene = POPUP;
}

void start_test()
{
    test_info.init(stoi(setting_bar->group_selected()));
    data_json["test time"] = test_info.time;
    data_json["custom time"] = stoi(setting_bar->custom_input());
    record_test_started();
    
    wpm_logger.start();
    scene = TEST;
    display_wpm = 0;
    cur_wpm = 0;
    max_wpm = 0;
    mouse_hide_deadline = 0.0;  // make disappear
    last_wpm_display_time = -1.0;
}

void end_test()
{
    wpm_logger.end();
    // Clamp final duration in timed mode to exact test_info.time so 60 FPS frame jitter does not skew WPM
    float exact_duration = (wpm_logger.get_elapsed() >= (float)test_info.time) ? (float)test_info.time : max(0.01f, wpm_logger.get_elapsed());
    FinalCharStats final_chars = wpm_logger.compute_final_char_stats();
    auto round2 = [](float v) { return std::isfinite(v) ? roundf(v * 100.f) / 100.f : 0.f; };
    float wpm_exact = round2(WpmLogger::wpm_from_stats(final_chars, exact_duration));
    float raw_exact = round2(WpmLogger::raw_wpm_from_stats(final_chars, exact_duration));
    float acc_pct = round2(100.f * wpm_logger.accuracy());

    test_info.push_final(wpm_exact, raw_exact);
    float cons_pct = round2(test_info.consistency_pct());
    float key_cons_pct = round2(test_info.key_consistency_pct());

    scene = END;

    StatusCount final_status_count = {
        final_chars.display_correct(),
        final_chars.display_incorrect(),
        final_chars.missed_chars,
        final_chars.extra_chars
    };

    TestHistoryEntry entry;
    entry.timestamp = (int64_t)std::time(nullptr);
    entry.wpm = wpm_exact;
    entry.raw = raw_exact;
    entry.acc = acc_pct;
    entry.consistency = cons_pct;
    entry.key_consistency = key_cons_pct;
    entry.chars[0] = final_status_count.correct;
    entry.chars[1] = final_status_count.incorrect;
    entry.chars[2] = final_status_count.extra;
    entry.chars[3] = final_status_count.missing;
    entry.time = test_info.time;
    entry.dictionary = text_gen.list_name();
    entry.punctuation = text_gen.get_punctuation();
    entry.numbers = text_gen.get_numbers();
    entry.repeated = current_test_is_repeated;
    if (test_info.time <= 120)
    {
        entry.chart_wpm = test_info.wpm_record;
        entry.chart_raw = test_info.raw_wpm_record;
        entry.chart_err = wpm_logger.error_log;
    }

    RecordTestOutcome outcome = record_completed_test(entry);

    end_snapshot.valid = true;
    end_snapshot.wpm_rounded = (int)roundf(wpm_exact);
    end_snapshot.raw_wpm_rounded = (int)roundf(raw_exact);
    end_snapshot.accuracy_rounded = (int)roundf(acc_pct);
    end_snapshot.consistency_rounded = (int)roundf(cons_pct);
    end_snapshot.wpm_exact = wpm_exact;
    end_snapshot.raw_wpm_exact = raw_exact;
    end_snapshot.accuracy_pct = acc_pct;
    end_snapshot.consistency_pct = cons_pct;
    end_snapshot.key_consistency_pct = key_cons_pct;
    end_snapshot.test_time = test_info.time;
    end_snapshot.counts = final_status_count;
    end_snapshot.list_name = entry.dictionary;
    end_snapshot.punctuation = entry.punctuation;
    end_snapshot.numbers = entry.numbers;
    end_snapshot.is_pb = outcome.is_pb;
    end_snapshot.had_prev_pb = outcome.had_prev_pb;
    end_snapshot.prev_pb_wpm = outcome.prev_pb_wpm;
    end_snapshot.pb_delta = outcome.pb_delta;
    end_snapshot.display_pb_wpm = outcome.had_prev_pb ? outcome.prev_pb_wpm : 0.f;
    end_snapshot.display_pb_curve = outcome.had_prev_pb ? downsample_for_graph(outcome.prev_pb_curve, 120) : vector<float>{};
    end_snapshot.viewing_history = false;

    test_info.update_graph(graph);
    graph->set_pb_line(end_snapshot.display_pb_wpm, show_pb_line, end_snapshot.display_pb_curve);
    populate_end_stats();

    if (!outcome.saved_ok)
    {
        notification->spawn_notification("error", "failed to save test history", 3, &textureOf["user"]);
    } else if (outcome.is_pb)
    {
        string msg = outcome.had_prev_pb
            ? TextFormat("new personal best! +%.2f wpm", outcome.pb_delta)
            : TextFormat("new personal best! %.1f wpm", wpm_exact);
        notification->spawn_notification("success", msg, 3, &textureOf["user"]);
    }
}

void open_history_entry_in_end(const TestHistoryEntry& entry)
{
    PersonalBestEntry pb;
    bool has_pb = get_personal_best(entry.time, entry.dictionary, entry.punctuation, entry.numbers, pb);

    end_snapshot.valid = true;
    end_snapshot.wpm_rounded = (int)roundf(entry.wpm);
    end_snapshot.raw_wpm_rounded = (int)roundf(entry.raw);
    end_snapshot.accuracy_rounded = (int)roundf(entry.acc);
    end_snapshot.consistency_rounded = (int)roundf(entry.consistency);
    end_snapshot.wpm_exact = entry.wpm;
    end_snapshot.raw_wpm_exact = entry.raw;
    end_snapshot.accuracy_pct = entry.acc;
    end_snapshot.consistency_pct = entry.consistency;
    end_snapshot.key_consistency_pct = entry.key_consistency;
    end_snapshot.test_time = entry.time;
    end_snapshot.counts = { entry.chars[0], entry.chars[1], entry.chars[3], entry.chars[2] };
    end_snapshot.list_name = entry.dictionary;
    end_snapshot.punctuation = entry.punctuation;
    end_snapshot.numbers = entry.numbers;
    end_snapshot.is_pb = entry.is_pb;
    end_snapshot.had_prev_pb = has_pb;
    end_snapshot.prev_pb_wpm = has_pb ? pb.wpm : 0.f;
    end_snapshot.pb_delta = 0.f;
    end_snapshot.display_pb_wpm = has_pb ? pb.wpm : 0.f;
    end_snapshot.display_pb_curve = has_pb ? downsample_for_graph(pb.chart_wpm, 120) : vector<float>{};
    end_snapshot.viewing_history = true;

    graph->reset();
    graph->set_time((float)entry.time);
    vector<float> plot_wpm = downsample_for_graph(entry.chart_wpm, 120);
    vector<float> plot_raw = downsample_for_graph(entry.chart_raw, 120);
    vector<float> plot_err = entry.chart_err;
    if (!plot_wpm.empty() && !plot_raw.empty())
    {
        graph->config_max(plot_wpm);
        graph->config_max(plot_raw, RAW);
        graph->set_plot(plot_wpm, NORMAL);
        graph->set_plot(plot_raw, RAW);
        graph->set_error(plot_err);
        graph->set_pb_line(end_snapshot.display_pb_wpm, show_pb_line, end_snapshot.display_pb_curve);
    }
    populate_end_stats();
    mouse_hide_deadline = GetTime() + 5.0;
    mouse_focus = true;
    ShowCursor();
    scene = END;
}

static void capture_end_screenshot()
{
    std::error_code ec;
    std::filesystem::create_directories(SCREENSHOT_FOLDER, ec);

    string file_name = SCREENSHOT_FOLDER + "/Screenshot_" + UnixTimeToDateString(unix_time) + ".png";
    replace(file_name.begin(), file_name.end(), ' ', '_');
    replace(file_name.begin(), file_name.end(), ':', '-');

    rlDrawRenderBatchActive();
    Image img = LoadImageFromScreen();
    if (img.data != nullptr)
    {
        Rectangle g_rect = graph->get_rect();
        float stats_x = g_rect.x - wpm_width;
        float content_bottom = max(g_rect.y + g_rect.height + 55.f, end_stats ? (end_stats->get_bottom_y() + 20.f) : 0.f);
        float crop_x = clamp(stats_x - 40.f, 0.f, (float)img.width - 1.f);
        float crop_y = clamp(g_rect.y - 40.f, 0.f, (float)img.height - 1.f);
        float crop_r = clamp(g_rect.x + g_rect.width + 65.f, crop_x + 1.f, (float)img.width);
        float crop_b = clamp(content_bottom, crop_y + 1.f, (float)img.height);
        Rectangle crop_rect = { crop_x, crop_y, crop_r - crop_x, crop_b - crop_y };
        ImageCrop(&img, crop_rect);
        bool saved = ExportImage(img, file_name.c_str());
        UnloadImage(img);
        if (saved)
            notification->spawn_notification("success", "saved to screenshots folder", 3, &textureOf["image"]);
        else
            notification->spawn_notification("error", "failed to save screenshot", 3, &textureOf["image"]);
    } else
    {
        notification->spawn_notification("error", "failed to capture screen", 3, &textureOf["image"]);
    }
}

void update_mouse()
{
    Vector2 old_mouse = mouse;
    mouse = GetMousePosition();

    if (scene == TEST || scene == END)
    {
        const double now = GetTime();
        if (mouse != old_mouse)
        {
            if (!mouse_focus)  // refocus mouse
            {
                mouse_focus = true;
                ShowCursor();
            }
            mouse_hide_deadline = now + 5.0;
        }
        if (mouse_focus && now >= mouse_hide_deadline)  // unfocus mouse
        {
            mouse_focus = false;
            HideCursor();
        }
    } else
    {
        if (!mouse_focus)
        {
            mouse_focus = true;
            ShowCursor();
        }
    }
}

void update_start(bool allow_mouse_ui)
{
    position_start_ui();

    if (IsKeyPressed(KEY_ESCAPE))
    {
        switch_settings();
        return;
    }
    if ((quick_restart && IsKeyPressed(KEY_TAB)) || (allow_mouse_ui && setting_bar->needs_update()) || (dictionary_spawn->get_selected() != text_gen.list_name()))  // restart test 
    {
        data_json["punctuation"] = (int)setting_bar->is_toggled("punctuation");
        data_json["numbers"] = (int)setting_bar->is_toggled("numbers");
        init_test();
        notification->spawn_notification("notice", "test reloaded", 2, &textureOf["reload"]);
        return;
    }
    
    if (IsKeyPressed())  // press any key except for space to start
    {
        if (setting_toggle["strict space"]->get_selected() == "on" || !IsKeyPressed(KEY_SPACE))
        {
            start_test();
            notification->kill();
        }
    }
} 

void update_test(bool allow_mouse_ui)
{
    text_gen.generate_text(max(200, (int)((is_tape_mode ? 2 : 3) * ceil(gameScreenWidth / max(1.f, char_dimension['i'].x)))));
    wpm_logger.update();
    test_info.update();
    elapsed = wpm_logger.get_elapsed();

    cur_wpm = wpm_logger.wpm();
    max_wpm = max(max_wpm, cur_wpm);
    
    double now_t = GetTime();
    if (now_t - last_wpm_display_time >= 0.25)  // update live wpm display 4x/sec regardless of refresh rate
    {
        display_wpm = round(cur_wpm);
        last_wpm_display_time = now_t;
    }
    
    if (elapsed >= test_info.time)
    {
        end_test();
        return;
    }

    // Only activate button if cursor is on screen and not dragging window
    if (allow_mouse_ui && !IsCursorHidden())
        restart_button->update();

    // Restart test
    if (quick_restart && IsKeyPressed(KEY_TAB))  
    {
        switch_start();
        notification->spawn_notification("notice", "test reloaded", 2, &textureOf["reload"]);
    }

    // Play sound on key press
    if (IsKeyPressed() || IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_RIGHT_SHIFT))
    {
        play_sound();
    }
}

void update_about() {
    if (about_scrollable && about_scrollbar)
        about_scrollbar->update();
}

void update_user(bool allow_mouse_ui) {
    update_user_page(allow_mouse_ui);
}

void update_taskbar()
{
    if (taskbar->was_pressed())
    {
        int taskbar_scene = -1;
        if (taskbar->get_selected() == start_label)
        {
            taskbar_scene = START;
        } else if (taskbar->get_selected() == settings_label)
        {
            taskbar_scene = SETTINGS;
        } else if (taskbar->get_selected() == about_label)
        {
            taskbar_scene = ABOUT;
        } else if (taskbar->get_selected() == user_label)
        {
            taskbar_scene = USER;
        }

        if (taskbar_scene != scene)  // taskbar scene changed
        {
            pending_scene = taskbar_scene;
        }
    }
}

void update_end()
{
    if (quick_restart && IsKeyPressed(KEY_TAB))
        switch_start();
    else if (end_snapshot.viewing_history && IsKeyPressed(KEY_ESCAPE))
        switch_user();
}

// Top-right window controls run before scene UI using exclusive half-open X ranges so adjacent buttons never double-trigger
static bool update_window_chrome(bool blocked)
{
    bool client_drag_in_progress = (IsMouseButtonDown(MOUSE_LEFT_BUTTON) || IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) && !IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    if (blocked || client_drag_in_progress)
    {
        close_button->clear_hover();
        minimize_button->clear_hover();
        fullscreen_toggle->clear_hover();
        if (!window_helper_is_pending_fullscreen() && fullscreen_toggle->toggled() != IsWindowFullscreen())
            fullscreen_toggle->set_state(IsWindowFullscreen());
        return false;
    }

    float w = (float)gameScreenWidth;
    bool over_buttons = (mouse.x >= w - 150.f && mouse.x <= w && mouse.y >= 0.f && mouse.y < 50.f);
    if (over_buttons)
    {
        if (mouse.x < w - 100.f)
        {
            minimize_button->update();
            fullscreen_toggle->clear_hover();
            close_button->clear_hover();
        } else if (mouse.x < w - 50.f)
        {
            minimize_button->clear_hover();
            fullscreen_toggle->update();
            close_button->clear_hover();
            if (fullscreen_toggle->was_pressed())
                window_helper_set_fullscreen(fullscreen_toggle->toggled());
        } else
        {
            minimize_button->clear_hover();
            fullscreen_toggle->clear_hover();
            close_button->update();
        }
    } else
    {
        close_button->clear_hover();
        minimize_button->clear_hover();
        fullscreen_toggle->clear_hover();
    }

    // Keep toggle icon synced if OS/shortcut exited fullscreen externally
    if (!window_helper_is_pending_fullscreen() && fullscreen_toggle->toggled() != IsWindowFullscreen())
    {
        fullscreen_toggle->set_state(IsWindowFullscreen());
    }
    return over_buttons;
}

static void apply_mouse_cursor()
{
    // Only call SetMouseCursor on change to avoid allocating a new GLFW cursor object every frame
    static int prev_cursor_id = MOUSE_CURSOR_DEFAULT;
    if (cursor_id != prev_cursor_id)
    {
        SetMouseCursor(cursor_id);
        prev_cursor_id = cursor_id;
    }
}

void draw_taskbar()
{
    Rectangle taskbar_rect = taskbar->bounding_box();
    float padding = taskbar_rect.width * 0.05f;
    taskbar_rect.x -= padding, taskbar_rect.width += 2 * padding;
    taskbar_rect.height *= 2;  // goes off screen
    DrawRectangleRounded(taskbar_rect, 0.15f, 5, theme.sub_alt);

    // Draw selected index
    int index = taskbar->selected_index();
    float icon_w = taskbar->get_height();
    float x = taskbar_rect.x + padding + icon_w * (index + 0.5f);  // taskbar height = width since square
    DrawRectangleRoundedAlign(x, gameScreenHeight, icon_w * 0.4f, icon_w * 0.1f, 1.f, 5, theme.main, CENTER, CENTER);

    // Redraw in front
    taskbar->draw();
    taskbar->draw_hint();
}

void draw_start()
{
    ClearBackground(theme.background);
    drawer.draw();
    if (((int)floor(GetTime() * 2.0)) & 1)  // blink at 1 Hz (0.5s on / 0.5s off) regardless of refresh rate
    {
        drawer.draw_caret();
    }
    draw_taskbar();
}

void draw_test()
{
    ClearBackground(theme.background);

    if (setting_toggle["show wpm"]->get_selected() == "on")
    {
        const string time_text = " " + convertSeconds((int)round(test_info.time - elapsed), test_info.time) + " ",
                     wpm_text = TextFormat("% 3d", display_wpm);
        const float time_percent = elapsed / test_info.time, dash_percent = (cur_wpm / (1.1f * max_wpm + 10));
        drawer.draw_time(time_text, wpm_text, time_percent, dash_percent, !is_tape_mode);
    }
    // DRAW TYPING TEST TEXT
    drawer.draw();
    
    if (io_handler[TEST].active_cursor())
    {
        drawer.draw_caret();
    }
    if (!IsCursorHidden() && elapsed >= 0.5f)
    {
        restart_button->draw();
        restart_button->draw_hint();
    }
}

void draw_end()
{
    ClearBackground(theme.background);
}

void draw_about()
{
    ClearBackground(theme.background);
}

static void draw_about_borders()
{
    DrawRectangle(0, 0, gameScreenWidth, about_boundary.y, theme.background);
    DrawRectangleAlign(0, gameScreenHeight, gameScreenWidth, max(0.f, gameScreenHeight - (about_boundary.y + about_boundary.height)), theme.background, LEFT, BOTTOM);
    if (link_buttons)
        link_buttons->draw();
    draw_taskbar();
    if (about_scrollable && about_scrollbar)
        about_scrollbar->draw();
    if (link_buttons)
        link_buttons->draw_hint();
}

void draw_user()
{
    ClearBackground(theme.background);
}

static void draw_scene(int s)
{
    if (s == START)
    {
        draw_start();
    } else if (s == TEST)
    {
        draw_test();
    } else if (s == END)
    {
        draw_end();
    } else if (s == SETTINGS)
    {
        draw_settings();
    } else if (s == ABOUT)
    {
        draw_about();
    } else if (s == USER)
    {
        draw_user();
    }

    for (const int id : scene_ids[s])
    {
        ui_objects[id]->draw();
    }

    // Draw PB crown next to WPM label on END screen (coordinates computed inside populate_end_stats)
    if (s == END && end_snapshot.valid && end_snapshot.is_pb)
    {
        draw_crown_icon(end_snapshot.crown_x, end_snapshot.crown_y, end_snapshot.crown_size, theme.main);
    }

    // Capture END screenshot before action buttons, hover tooltips, debug overlays, or notifications draw
    if (s == END && pending_screenshot)
    {
        pending_screenshot = false;
        capture_end_screenshot();
    }

    if (s == END && end_buttons != nullptr)
        end_buttons->draw();

    for (const int id : scene_ids[s])
    {
        ui_objects[id]->draw_hint();
    }
    if (s == END && end_buttons != nullptr)
        end_buttons->draw_hint();
    if (s == SETTINGS)
    {
        draw_borders();
    } else if (s == ABOUT)
    {
        draw_about_borders();
    } else if (s == USER)
    {
        draw_user_page();
    }
}

void global_draw()
{
    close_button->draw();
    minimize_button->draw();
    fullscreen_toggle->draw();
    if (scene != POPUP)
    {
        DrawTextAlign(CTYPE_VERSION, 10, gameScreenHeight - 10, font_measure.small(), theme.sub, LEFT, BOTTOM);  // Draw version
    }
}

void draw_logo()
{
    DrawTextureEx(textureOf["logo"], {25, 25}, 0, 50.f / textureOf["logo"].height, theme.main);
}

void set_icon()
{
    Image icon_img = { 0 }; 
    icon_img.format = LOGO_ICON_FORMAT; 
    icon_img.width = LOGO_ICON_WIDTH; 
    icon_img.height = LOGO_ICON_HEIGHT; 
    icon_img.data = LOGO_ICON_DATA; 
    icon_img.mipmaps = 1;
    Image imCopy = ImageCopy(icon_img);
    ImageColorTint(&imCopy, theme.main);
    SetWindowIcon(imCopy);
    UnloadImage(imCopy);
}

void init()
{
    load_sdf_shader();
    load_curve_shader();

    init_raw_data;
    for (auto& [key, texture] : textureOf)
    {
        SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    }
    init_dictionary_names();
    load_user_data();
    init_settings();
    set_icon();

    // Notification
    notification = new Notification(10, font_measure.medium());

    // Get selected test time and other user data
    string selected_time = data_json["test time"].as<string>();
    string custom_time = data_json["custom time"].as<string>();
    bool punctuation_on = data_json["punctuation"].as<int>();
    bool numbers_on = data_json["numbers"].as<int>();
    string selected_dictionary = data_json["dictionary"].as<string>();

    // Window UI
    close_button = new Button(gameScreenWidth - 50, 0, 50, &textureOf["exit_icon"], [] {close_window = true;});
    fullscreen_toggle = new Toggle(gameScreenWidth - 100, 0, 50, false, &textureOf["unfullscreen"], &textureOf["fullscreen"]);
    minimize_button = new Button(gameScreenWidth - 150, 0, 50, &textureOf["minimise_icon"], [] {MinimizeWindow();});

    // STARTING UI ---------------------------------------------------------------
    // custom time popup
    Textbox* p_title = new Textbox(0, 0, 450, font_measure.title_height, "Test Duration", 15, "main", false);
    Textbox* p_description = new Textbox(0, 0, 400, 50, "Enter a custom duration in seconds, between 2 and 10000.\nCustom duration is:\n%s", font_measure.medium(), "sub", true);
    Button* p_button = new Button(0, 0, 200, font_measure.title_height, "Ok", nullptr);
    InputBox* input_box = new InputBox(0, 0, 380, font_measure.large_height, custom_time, true, [](string s) -> string {
        try
        {
            string formatted = format_time(s);
            if (formatted.size() <= 2) formatted += "s";
            return formatted;
        }
        catch (...)
        {
            return "default";
        }
    });
    input_box->set_range(2, 10000);
    input_box->set_IOHandler(POPUP);
    
    time_popup = new PopupHandler(gameScreenWidth * 0.5f, gameScreenHeight * 0.5f, 500, 500, p_title, p_description, input_box, p_button);
    ui_objects.alloc(time_popup, POPUP);
    
    const float bar_h = font_measure.medium_height * 1.15f;
    Toggle* punctuation = new Toggle(0, 300, bar_h, punctuation_on, "punctuation", "at_icon");
    Toggle* numbers = new Toggle(0, 300, bar_h, numbers_on, "numbers", "hashtag_icon");
    const vector<string> options = { "5", "15", "30", "60", "120", "custom" };
    ToggleGroup* time_toggles = new ToggleGroup(0, 300, bar_h, 0, options);
    if (find(options.begin(), options.end(), selected_time) == options.end())
        time_toggles->set_selected("custom");
    else
        time_toggles->set_selected(selected_time);
    
    setting_bar = new SettingBar(gameScreenWidth * 0.5f, 300, { punctuation, numbers }, time_toggles, time_popup);
    ui_objects.alloc(setting_bar, START);

    // List of dictionaries
    unordered_set<string> in_list;
    vector<string> english_list = { "english", "english 1k", "english 5k", "english 10k", "english 25k", "english 450k", "english commonly misspelled", "english contractions", "english doubleletter" };
    english_list.erase(std::remove_if(english_list.begin(), english_list.end(), [](string str) { return !word_list.contains(str);}), english_list.end());
    in_list.insert(english_list.begin(), english_list.end());

    vector<string> code_list;
    for (auto& [key, value] : word_list)
    {
        if (starts_with(key, "code "))
        {
            code_list.push_back(key);
            in_list.insert(key);
        }
    }
    sort(code_list.begin(), code_list.end());
    
    vector<string> other_list;
    for (auto& [key, value] : word_list)
    {
        if (!in_list.contains(key))
            other_list.push_back(key);
    }
    sort(other_list.begin(), other_list.end());
    vector<string> dictionary_names;
    dictionary_names.insert(dictionary_names.end(), english_list.begin(), english_list.end());
    dictionary_names.insert(dictionary_names.end(), other_list.begin(), other_list.end());
    dictionary_names.insert(dictionary_names.end(), code_list.begin(), code_list.end());

    // Dictionary panel
    p_title = new Textbox(0, 0, 450, font_measure.title_height, "Select Language", 15, "main", false);
    p_description = new Textbox(0, 0, 600, 50, "Dictionary directory: " + absolute_path(DICTIONARY_FOLDER) + "\nCurrently selected: \n%s", font_measure.small(), "sub", true);
    p_button = new Button(0, 0, 200, font_measure.title_height, "Ok", nullptr);
    dictionary_popup = new PopupHandler(gameScreenWidth * 0.5f, gameScreenHeight * 0.5f, 700, 40, 10, p_title, p_description, p_button, dictionary_names, selected_dictionary);
    ui_objects.alloc(dictionary_popup, POPUP);

    // dictionary panel spawner
    drawer = TextDrawer(font, font_measure.large());  // Create drawer to compute button positions
    dictionary_spawn = new ToggleSpawn(gameScreenWidth * 0.5f, drawer.get_top_y() - 2*font_measure.medium_height, font_measure.medium_height, dictionary_popup, &textureOf["globe"]);
    ui_objects.alloc(dictionary_spawn, START);

    const float taskbar_height = 75;
    taskbar = new ToggleGroup(gameScreenWidth * 0.5f, gameScreenHeight - taskbar_height, taskbar_height, 0, { "keyboard", "settings_icon", "user", "info"}, { start_label, settings_label, user_label, about_label}, true);
    ui_objects.alloc(taskbar, {START, SETTINGS, USER, ABOUT});

    // TEST UI ---------------------------------------------------------------
    restart_button = new Button(0.5f * (gameScreenWidth - font_measure.large_height), drawer.get_bottom_y() + font_measure.large_height, font_measure.large_height, &textureOf["reload"], [] {
        switch_start();
        notification->spawn_notification("notice", "test reloaded", 2, &textureOf["reload"]);
    }, "restart test");
    ui_objects.alloc(restart_button, START);  // Auto handled in start scene, manually handled in test scene

    // ENDING UI ---------------------------------------------------------------
    Button* new_button = new Button(0, 0, font_measure.large_height, &textureOf["next"], [&] {
        switch_start();
    }, "new test");
    Button* repeat_button = new Button(0, 0, font_measure.large_height, &textureOf["reload"], [&] {
        if (end_snapshot.viewing_history)
        {
            switch_user();
        } else
        {
            repeat_test = true;
            switch_start();
        }
    }, "repeat test / back");

    float stats_x, graph_x;
    compute_end_layout(stats_x, graph_x);
    graph = new Graph(graph_x, graph_top, graph_width, graph_height, 4), ui_objects.alloc(graph, END);
    end_stats = new TextPanelV(stats_x, graph_top, max(80.f, wpm_width - 55.f), graph_height + 20), ui_objects.alloc(end_stats, END);

    Button* screenshot_button = new Button(0, 0, font_measure.large_height, &textureOf["image"], [&] {
        if (!notification->is_alive())
        {
            pending_screenshot = true;
        }
    }, "save screenshot");

    Button* pb_toggle_button = new Button(0, 0, font_measure.large_height, "PB", [&] {
        if (setting_toggle.contains("show pb line"))
        {
            string next_state = show_pb_line ? "off" : "on";
            setting_toggle["show pb line"]->set_selected(next_state);
            if (graph != nullptr)
                graph->set_pb_line(end_snapshot.display_pb_wpm, show_pb_line, end_snapshot.display_pb_curve);
            notification->spawn_notification("notice", show_pb_line ? "pb line shown" : "pb line hidden", 1.5, &textureOf["user"]);
        }
    }, "toggle personal best curve");
    pb_toggle_button->sub_text_style = true;

    end_buttons = new HorizontalGroup(gameScreenWidth * 0.5f, 0.5f * (gameScreenHeight + (graph_top + graph_height)), font_measure.large_height, { new_button, repeat_button, screenshot_button, pb_toggle_button }, true);
    // Drawn manually after screenshot capture in draw_scene(END) so buttons never appear inside saved PNGs
    
    // ABOUT UI ---------------------------------------------------------------
    const float ABOUT_PADDING = 200;
    about_panel = new TextPanelV(ABOUT_PADDING, ABOUT_PADDING, max(300.f, gameScreenWidth - 2 * ABOUT_PADDING),
    {
        {"About", font_measure.title()}, {"Stats & Profile", font_measure.large()}, {"Word Set", font_measure.large()}, {"Keybinds", font_measure.large()}, {"Customization", font_measure.large()},
    },
    {
        {"CType " CTYPE_VERSION ": Minimalistic Typing Test in C/C++ with native-resolution dynamic window resizing, local test history, personal bests, and Monkeytype-compatible scoring.", font_measure.medium()},
        {"Net WPM, final-state raw WPM, keypress accuracy, character counts (correct/incorrect/extra/missed), and 1-second burst Kogasa consistency (+ key consistency) follow Monkeytype's scoring formulas. Completed runs save locally to data/history.jsonl and data/user_data.json, with CSV export and chart replay in the User Profile tab. Toggle your personal best curve on the results graph via the PB button or Settings.", font_measure.medium()},
        {"By default, the 'english' dictionary contains the 200 most common English words. Dictionary files are located in: " + absolute_path(DICTIONARY_FOLDER) + ". These dictionaries match those used in Monkeytype.", font_measure.medium()},
        {"tab - restart test\nescape - toggle settings, or return from profile / history review\ntop bar - drag to move window, double-click to maximize/restore, drag edges to resize", font_measure.medium()},
        {"Buttons above link to folders containing fonts, languages, themes, screenshots, and sounds. Valid custom files placed in those folders are discovered automatically.\nOnly .ttf fonts are supported (.ttc collections are not supported). Common system .ttf fonts installed on your OS are also detected automatically.\nCSS theme files are scanned for color tokens rather than full CSS parsing.\nSound packs use .wav files inside subfolders of sounds/.\nDictionary files currently support standard ASCII.", font_measure.medium()}
    }, false);
    Button* github_button = new Button(0, 0, font_measure.large_height, "github", [] {
        OpenURL("https://github.com/DerekYang2/CType");
    }, "https://github.com/DerekYang2/CType");
    Button * reveal_explorer = new Button(0, 0, font_measure.large_height, "file explorer", [] {
        open_path(current_dir()); 
    }, "application location");
    Button * fonts_reveal = new Button(0, 0, font_measure.large_height, "fonts", [] {
        open_path(FONTS_FOLDER);
    }, "fonts folder (.ttf)");
    Button* languages_reveal = new Button(0, 0, font_measure.large_height, "languages", [] {
        open_path(DICTIONARY_FOLDER);
    }, "languages folder (.json)");
    Button* themes_reveal = new Button(0, 0, font_measure.large_height, "themes", [] {
        open_path(THEMES_FOLDER);
    }, "themes folder (.css)");
    Button* screenshot_reveal = new Button(0, 0, font_measure.large_height, "screenshots", [] {
        open_path(SCREENSHOT_FOLDER);
    }, "saved screenshots folder");
    Button* sounds_reveal = new Button(0, 0, font_measure.large_height, "sounds", [] {
        open_path(SOUNDS_FOLDER);
    }, "keyboard sounds folder (.wav)");
    
    link_buttons = new HorizontalGroup(0, 0, font_measure.large_height, { github_button, reveal_explorer, fonts_reveal, languages_reveal, themes_reveal, screenshot_reveal, sounds_reveal}, true);

    ui_objects.alloc(about_panel, ABOUT);
    ui_objects.alloc(link_buttons, ABOUT);
    about_scrollbar = new Scrollbar(gameScreenWidth - 10.f / 3.f, 150.f, 10.f, 400.f, 400.f, 400.f, { about_panel });

    init_user_page();

    reset_IOHandler(POPUP);
    relayout(gameScreenWidth, gameScreenHeight);
}

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Anchor relative asset/data paths to the executable's directory (UTF-16 safe on Windows) so CType stays portable regardless of launch cwd
    if (!platform_chdir_to_executable_dir())
    {
        const char* app_dir = GetApplicationDirectory();
        if (app_dir != nullptr && app_dir[0] != '\0')
        {
            if (!ChangeDirectory(app_dir))
                cout << "Warning: failed to anchor working directory to application folder" << endl;
        }
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_WINDOW_UNDECORATED);

    InitWindow(windowWidth, windowHeight, "CType");
    window_helper_init(windowWidth, windowHeight);
    MaximizeWindow();
    SetWindowMinSize(640, 480);
    InitAudioDevice();

    SetTargetFPS(active_target_fps);
    sync_target_fps();
    SetExitKey(KEY_NULL);

    if (GetScreenWidth() > 0 && GetScreenHeight() > 0)
    {
        gameScreenWidth = GetScreenWidth();
        gameScreenHeight = GetScreenHeight();
    }

    init();
    init_test();

    float frame_time = 1;
    double last_debug_time = -1.0;
    Stopwatch frame_timer, application_timer;
    application_timer.start();

    //--------------------------------------------------------------------------------------
    // Main game loop
    while (!WindowShouldClose() && !close_window)
    {
        frame_timer.start();
        //----------------------------------------------------------------------------------
        window_helper_tick_pending_fullscreen();
        sync_window_layout();
        if (GetTime() - last_fps_sync_time >= 0.5)
        {
            last_fps_sync_time = GetTime();
            sync_target_fps();
        }

        update_mouse();
        set_cursor(MOUSE_CURSOR_DEFAULT);

        bool narrow_right_edge =
            (scene == SETTINGS && mouse.y >= boundary.y && mouse.y <= boundary.y + boundary.height) ||
            (scene == ABOUT && about_scrollable && mouse.y >= about_boundary.y && mouse.y <= about_boundary.y + about_boundary.height) ||
            (scene == USER && user_scrollable && mouse.y >= user_boundary.y && mouse.y <= user_boundary.y + user_boundary.height);
        bool on_resize_edge = false;
        bool window_interacting = window_helper_update_drag_resize(scene != POPUP, narrow_right_edge, on_resize_edge);

        // Give top-right window controls exclusive ownership of their hitboxes before scene UI updates
        bool over_win_buttons = update_window_chrome(window_interacting || on_resize_edge);

        // Update pending scene
        int prev_scene = scene;
        if (pending_scene != -1)
        {
            scene = pending_scene;
            if (scene == START)
                init_test();
            else if (scene == USER)
                on_enter_user_page();
        }
        pending_scene = -1;

        if (prev_scene == SETTINGS && scene != SETTINGS)
        {
            release_settings_assets();
        }

        // Update alloc
        ui_objects.update();
        // Update
        globalFrame++;
        update_rect_preview();

        bool allow_scene_mouse = !window_interacting && !on_resize_edge && !over_win_buttons;
        if (allow_scene_mouse)
        {
            // Update UI objects (mouse-interactive controls paused during borderless window drag/resize or chrome hover)
            for (const int id : scene_ids[scene])
            {
                ui_objects[id]->update();
            }
            if (scene == END && end_buttons != nullptr)
                end_buttons->update();
            update_taskbar();
            
            if (scene == SETTINGS)
            {
                update_settings();
            } else if (scene == ABOUT)
            {
                update_about();
            }
        } else
        {
            if (scene == SETTINGS && IsKeyPressed(KEY_ESCAPE))
            {
                preserve_words_from_settings = true;
                switch_start();
            } else if (scene == POPUP)
            {
                if (time_popup) time_popup->update_keyboard();
                if (dictionary_popup) dictionary_popup->update_keyboard();
            } else if (scene == END && graph)
            {
                graph->clear_hover();
            }
        }

        // must run after scene UI so start transitions into test directly and keyboard shortcuts still work over chrome
        if (scene == START)
        {
            update_start(allow_scene_mouse);  // must be called before test so first char press carries into test
        }

        // Advance elapsed sampling boundaries and enforce TEST deadline BEFORE processing new keystrokes
        if (scene == TEST)
        {
            wpm_logger.update();
            test_info.update();
            if (wpm_logger.get_elapsed() >= (float)test_info.time)
            {
                end_test();
            } else
            {
                io_handler[TEST].update();
                update_test(allow_scene_mouse);
            }
        } else
        {
            io_handler[scene].update();
        }
        if (scene == END)
        {
            update_end();
        }
        if (scene == USER)
        {
            update_user(allow_scene_mouse);
        }

        apply_pending_font_relayout();
        apply_mouse_cursor();

        // Re-sync layout right before drawing so synchronous resizes render with matching layout (0-frame lag)
        if (!sync_window_layout())
        {
            BeginDrawing();
            EndDrawing();
            continue;
        }

        //----------------------------------------------------------------------------------
        // Draw directly to the native window framebuffer (4x MSAA active, zero upscaling)
        // SDF shader activates strictly inside DrawTextEx for >30px SDF text so icons, shapes, and <=30px bitmap text stay crisp
        BeginDrawing();

        if (scene == POPUP)
        {
            draw_scene(popup_bg_scene);
            DrawRectangle(0, 0, gameScreenWidth, gameScreenHeight, rgba(0, 0, 0, 0.5f));
            for (const int id : scene_ids[POPUP])
                ui_objects[id]->draw();
            for (const int id : scene_ids[POPUP])
                ui_objects[id]->draw_hint();
        } else
        {
            draw_scene(scene);
        }

        if (setting_toggle["debug mode"]->get_selected() == "on")
        {
            int max_fps = (frame_time > 0.001f) ? (int)(1000.0 / frame_time) : 0;
            DrawText(TextFormat("FPS: %d/%d | MAX: %d | FRAME: %.2fms | %dx%d", GetFPS(), active_target_fps, max_fps, frame_time, gameScreenWidth, gameScreenHeight), 0, gameScreenHeight - 30, 25, BLACK);
        }

        draw_rect_preview();

        if (scene == START || scene == TEST || scene == END || scene == USER)
            notification->draw();

        global_draw();
        draw_logo();

        if (GetTime() - last_debug_time >= 0.5)
        {
            last_debug_time = GetTime();
            frame_time = frame_timer.ms();
        }
        EndDrawing();
        //--------------------------------------------------------------------------------------
    }
    // De-Initialization
    //--------------------------------------------------------------------------------------
    write_settings();                   // update settings file
    write_user_data();
    release_settings_assets();
    unload_sound_effects();
    if (font.texture.id != 0 || font.glyphs != nullptr) UnloadFont(font);
    unload_crisp_bitmap_fonts();
    for (auto& [path, texture] : textureOf)
        UnloadTexture(texture);
    delete about_scrollbar;
    about_scrollbar = nullptr;
    cleanup_user_page();
    UnloadShader(shader);
    if (curve_shader_ready)
        UnloadShader(curve_shader);
    CloseWindow();                      // Close window and OpenGL context
    CloseAudioDevice();
    //--------------------------------------------------------------------------------------
    refresh_themes();
    return 0;
}
