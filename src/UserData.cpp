#include "globals.h"
#include "TogglePanel.h"
#include "UserData.h"
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>

string DATA_PATH = "data/user_data.json";
string HISTORY_PATH = "data/history.jsonl";
RSJresource data_json;

static vector<PersonalBestEntry> personal_bests;
static UserSummaryStats summary_stats;
static vector<TestHistoryEntry> history_cache;
static bool history_loaded = false;
static bool user_data_writable = true;

static float round2(float v)
{
    if (!std::isfinite(v) || v < 0.f) return 0.f;
    return roundf(v * 100.f) / 100.f;
}

static string trim_ws(const string& s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

static string fmt_f2(float v)
{
    if (!std::isfinite(v)) v = 0.f;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << v;
    return oss.str();
}

static string csv_escape(const string& s)
{
    bool needs_quote = (s.find_first_of(",\"\r\n") != string::npos);
    if (!needs_quote) return s;
    string out = "\"";
    for (char c : s)
    {
        if (c == '"') out += "\"\"";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

static string serialize_history_line(const TestHistoryEntry& e)
{
    std::ostringstream oss;
    oss << "{"
        << "\"ts\":" << e.timestamp
        << ",\"wpm\":" << fmt_f2(e.wpm)
        << ",\"raw\":" << fmt_f2(e.raw)
        << ",\"acc\":" << fmt_f2(e.acc)
        << ",\"cons\":" << fmt_f2(e.consistency)
        << ",\"key_cons\":" << fmt_f2(e.key_consistency)
        << ",\"chars\":[" << e.chars[0] << "," << e.chars[1] << "," << e.chars[2] << "," << e.chars[3] << "]"
        << ",\"time\":" << e.time
        << ",\"dict\":" << json_quote(e.dictionary)
        << ",\"punct\":" << (e.punctuation ? 1 : 0)
        << ",\"nums\":" << (e.numbers ? 1 : 0)
        << ",\"is_pb\":" << (e.is_pb ? 1 : 0)
        << ",\"repeated\":" << (e.repeated ? 1 : 0);

    // Save compact chart points only for tests <= 120s (matches Monkeytype's >122s cap)
    if (e.time <= 120 && !e.chart_wpm.empty() && e.chart_wpm.size() == e.chart_raw.size())
    {
        oss << ",\"cw\":[";
        for (size_t i = 0; i < e.chart_wpm.size(); i++)
        {
            if (i > 0) oss << ",";
            oss << (int)roundf(e.chart_wpm[i]);
        }
        oss << "],\"cr\":[";
        for (size_t i = 0; i < e.chart_raw.size(); i++)
        {
            if (i > 0) oss << ",";
            oss << (int)roundf(e.chart_raw[i]);
        }
        oss << "],\"ce\":[";
        for (size_t i = 0; i < e.chart_err.size(); i++)
        {
            if (i > 0) oss << ",";
            oss << fmt_f2(e.chart_err[i]);
        }
        oss << "]";
    }
    oss << "}";
    return oss.str();
}

static bool parse_history_line(const string& line, TestHistoryEntry& out)
{
    string trimmed = trim_ws(line);
    if (trimmed.size() < 2 || trimmed.front() != '{' || trimmed.back() != '}')
        return false;

    RSJresource obj(trimmed);
    if (obj.type() != RSJ_OBJECT)
        return false;
    // Require core fields so empty/corrupt JSON objects cannot produce bogus history rows
    if (!obj["ts"].exists() || !obj["wpm"].exists() || !obj["time"].exists())
        return false;

    out = TestHistoryEntry();
    out.timestamp = (int64_t)std::strtoll(obj["ts"].as<string>("0").c_str(), nullptr, 10);
    double wpm_d = obj["wpm"].as<double>(-1.0);
    double raw_d = obj["raw"].as<double>(0.0);
    double acc_d = obj["acc"].as<double>(0.0);
    double cons_d = obj["cons"].as<double>(0.0);
    double kcons_d = obj["key_cons"].as<double>(0.0);
    int t_val = obj["time"].as<int>(0);
    if (!std::isfinite(wpm_d) || wpm_d < 0.0 || !std::isfinite(raw_d) || raw_d < 0.0 ||
        !std::isfinite(acc_d) || acc_d < 0.0 || acc_d > 100.0 ||
        !std::isfinite(cons_d) || cons_d < 0.0 || cons_d > 100.0 ||
        !std::isfinite(kcons_d) || kcons_d < 0.0 || kcons_d > 100.0 || t_val < 1)
        return false;

    out.wpm = round2((float)wpm_d);
    out.raw = round2((float)raw_d);
    out.acc = round2((float)acc_d);
    out.consistency = round2((float)cons_d);
    out.key_consistency = round2((float)kcons_d);

    auto ch = obj["chars"].as_array();
    for (int i = 0; i < 4 && i < (int)ch.size(); i++)
        out.chars[i] = max(0, ch[i].as<int>(0));

    out.time = t_val;
    out.dictionary = obj["dict"].as<string>("english");
    out.punctuation = obj["punct"].as<int>(0) != 0;
    out.numbers = obj["nums"].as<int>(0) != 0;
    out.is_pb = obj["is_pb"].as<int>(0) != 0;
    out.repeated = obj["repeated"].as<int>(0) != 0;

    if (obj["cw"].exists() && obj["cr"].exists())
    {
        auto cw = obj["cw"].as_array();
        auto cr = obj["cr"].as_array();
        if (cw.size() >= 2 && cw.size() == cr.size())
        {
            out.chart_wpm.reserve(cw.size());
            out.chart_raw.reserve(cr.size());
            for (size_t i = 0; i < cw.size(); i++)
            {
                double vw = cw[i].as<double>(0.0);
                double vr = cr[i].as<double>(0.0);
                out.chart_wpm.push_back((std::isfinite(vw) && vw >= 0.0) ? (float)vw : 0.f);
                out.chart_raw.push_back((std::isfinite(vr) && vr >= 0.0) ? (float)vr : 0.f);
            }
            if (obj["ce"].exists())
            {
                auto ce = obj["ce"].as_array();
                out.chart_err.reserve(ce.size());
                for (size_t i = 0; i < ce.size(); i++)
                {
                    double ve = ce[i].as<double>(-1.0);
                    if (std::isfinite(ve) && ve >= 0.0)
                        out.chart_err.push_back((float)ve);
                }
            }
        }
    }
    return true;
}

static void sync_json_from_state()
{
    std::ostringstream sum_oss;
    sum_oss << "{ \"tests_started\": " << summary_stats.tests_started
            << ", \"tests_completed\": " << summary_stats.tests_completed
            << ", \"total_time_seconds\": " << summary_stats.total_time_seconds << " }";
    data_json["stats_summary"] = RSJresource(sum_oss.str());

    std::ostringstream pb_oss;
    pb_oss << "[";
    for (size_t i = 0; i < personal_bests.size(); i++)
    {
        const auto& pb = personal_bests[i];
        if (i > 0) pb_oss << ",";
        pb_oss << "{ \"time\": " << pb.time
               << ", \"dict\": " << json_quote(pb.dictionary)
               << ", \"punct\": " << (pb.punctuation ? 1 : 0)
               << ", \"nums\": " << (pb.numbers ? 1 : 0)
               << ", \"wpm\": " << fmt_f2(pb.wpm)
               << ", \"raw\": " << fmt_f2(pb.raw)
               << ", \"acc\": " << fmt_f2(pb.acc)
               << ", \"cons\": " << fmt_f2(pb.consistency)
               << ", \"ts\": " << pb.timestamp;
        if (pb.time <= 120 && pb.chart_wpm.size() >= 2)
        {
            pb_oss << ", \"cw\": [";
            for (size_t k = 0; k < pb.chart_wpm.size(); k++)
            {
                if (k > 0) pb_oss << ",";
                pb_oss << (int)roundf(pb.chart_wpm[k]);
            }
            pb_oss << "]";
        }
        pb_oss << " }";
    }
    pb_oss << "]";
    data_json["personal_bests"] = RSJresource(pb_oss.str());
}

static bool pb_backfill_attempted = false;

void load_user_data()
{
    pb_backfill_attempted = false;
    RSJresource default_json(
    R"(
    { 
        "dictionary" : "english", 
        "punctuation" : 0, 
        "numbers" : 0, 
        "custom time" : 15, 
        "test time" : 30,
        "stats_summary" : {
            "tests_started" : 0,
            "tests_completed" : 0,
            "total_time_seconds" : 0
        },
        "personal_bests" : []
    }  
    )");

    user_data_writable = true;
    namespace fs = std::filesystem;
    std::error_code exist_ec;
    bool file_exists = fs::exists(DATA_PATH, exist_ec);
    if (exist_ec)
    {
        // Indeterminate filesystem status: never overwrite a potentially valid profile
        user_data_writable = false;
        data_json = default_json;
    } else if (!file_exists)
    {
        write_text_atomic(DATA_PATH, default_json.as_str());
        data_json = default_json;
    } else
    {
        string raw = readFile(DATA_PATH);
        std::error_code sz_ec;
        auto fsz = fs::file_size(DATA_PATH, sz_ec);
        if (sz_ec || (raw.empty() && fsz > 0))
        {
            // Transient read/stat failure on an existing file: refuse to clobber disk
            user_data_writable = false;
            data_json = default_json;
        } else
        {
            data_json = RSJresource(raw);
            if (data_json.type() != RSJ_OBJECT)
            {
                if (!raw.empty())
                    write_text_atomic(DATA_PATH + ".corrupt.bak", raw);
                data_json = default_json;
            }
        }
    }

    // Fill any missing top-level preferences from defaults
    auto data_json_map = data_json.as_map<string>();
    for (auto& [key, value] : default_json.as_map<string>())
    {
        if (!data_json_map.contains(key))
            data_json[key] = default_json[key];
    }

    // Normalize numeric duration preferences so malformed strings (e.g. "custom time": "invalid") cannot crash stoi()
    int custom_t = data_json["custom time"].as<int>(0);
    if (custom_t < 2 || custom_t > 10000)
        data_json["custom time"] = 15;
    int test_t = data_json["test time"].as<int>(0);
    if (test_t < 2 || test_t > 10000)
        data_json["test time"] = 30;

    // Load summary counters
    summary_stats = UserSummaryStats();
    if (data_json["stats_summary"].exists() && data_json["stats_summary"].type() == RSJ_OBJECT)
    {
        auto& s = data_json["stats_summary"];
        summary_stats.tests_started = max(0, s["tests_started"].as<int>(0));
        summary_stats.tests_completed = max(0, s["tests_completed"].as<int>(0));
        summary_stats.total_time_seconds = max((int64_t)0, (int64_t)std::strtoll(s["total_time_seconds"].as<string>("0").c_str(), nullptr, 10));
    }

    // Load personal bests
    personal_bests.clear();
    if (data_json["personal_bests"].exists())
    {
        for (auto& item : data_json["personal_bests"].as_array())
        {
            if (item.type() != RSJ_OBJECT) continue;
            PersonalBestEntry pb;
            pb.time = item["time"].as<int>(0);
            pb.dictionary = item["dict"].as<string>("english");
            pb.punctuation = item["punct"].as<int>(0) != 0;
            pb.numbers = item["nums"].as<int>(0) != 0;
            double wpm_d = item["wpm"].as<double>(0.0);
            double raw_d = item["raw"].as<double>(0.0);
            double acc_d = item["acc"].as<double>(0.0);
            double cons_d = item["cons"].as<double>(0.0);
            if (!std::isfinite(wpm_d) || wpm_d <= 0.0) continue;
            pb.wpm = round2((float)wpm_d);
            pb.raw = (std::isfinite(raw_d) && raw_d >= 0.0) ? round2((float)raw_d) : 0.f;
            pb.acc = (std::isfinite(acc_d)) ? clamp(round2((float)acc_d), 0.f, 100.f) : 0.f;
            pb.consistency = (std::isfinite(cons_d)) ? clamp(round2((float)cons_d), 0.f, 100.f) : 0.f;
            pb.timestamp = (int64_t)std::strtoll(item["ts"].as<string>("0").c_str(), nullptr, 10);
            if (item["cw"].exists())
            {
                auto cw = item["cw"].as_array();
                if (cw.size() >= 2)
                {
                    pb.chart_wpm.reserve(cw.size());
                    for (size_t k = 0; k < cw.size(); k++)
                    {
                        double v = cw[k].as<double>(0.0);
                        pb.chart_wpm.push_back((std::isfinite(v) && v >= 0.0) ? (float)v : 0.f);
                    }
                }
            }
            if (pb.time > 0 && pb.wpm > 0.f)
                personal_bests.push_back(std::move(pb));
        }
    }

    history_cache.clear();
    history_loaded = false;
}

bool write_user_data()
{
    if (!user_data_writable)
        return false;
    sync_json_from_state();
    return write_text_atomic(DATA_PATH, data_json.as_str());
}

void record_test_started()
{
    summary_stats.tests_started++;
}

static PersonalBestEntry* find_pb_mutable(int time, const string& dict, bool punct, bool nums)
{
    for (auto& pb : personal_bests)
    {
        if (pb.time == time && pb.dictionary == dict && pb.punctuation == punct && pb.numbers == nums)
            return &pb;
    }
    return nullptr;
}

static void backfill_pb_curves_from_history()
{
    if (pb_backfill_attempted) return;
    pb_backfill_attempted = true;

    bool need_backfill = false;
    for (const auto& pb : personal_bests)
    {
        if (pb.time <= 120 && pb.chart_wpm.size() < 2)
        {
            need_backfill = true;
            break;
        }
    }
    if (!need_backfill) return;

    const auto& hist = get_test_history();
    bool updated = false;
    for (auto& pb : personal_bests)
    {
        if (pb.time > 120 || pb.chart_wpm.size() >= 2) continue;
        const long pb_wpm_hundredths = lroundf(round2(pb.wpm) * 100.f);
        const TestHistoryEntry* matched = nullptr;
        int match_count = 0;

        for (const auto& e : hist)
        {
            if (e.time != pb.time || e.dictionary != pb.dictionary || e.punctuation != pb.punctuation || e.numbers != pb.numbers)
                continue;
            if (e.repeated || e.chart_wpm.size() < 2) continue;
            if (lroundf(round2(e.wpm) * 100.f) != pb_wpm_hundredths) continue;

            if (pb.timestamp > 0)
            {
                if (e.timestamp != pb.timestamp) continue;
            } else
            {
                // Legacy PBs without timestamps must match an unambiguous recorded PB run
                if (!e.is_pb) continue;
            }
            matched = &e;
            match_count++;
        }

        if (match_count == 1 && matched != nullptr)
        {
            pb.chart_wpm = matched->chart_wpm;
            updated = true;
        }
    }
    if (updated)
        write_user_data();
}

bool get_personal_best(int time, const string& dict, bool punct, bool nums, PersonalBestEntry& out)
{
    backfill_pb_curves_from_history();
    const PersonalBestEntry* pb = find_pb_mutable(time, dict, punct, nums);
    if (!pb) return false;
    out = *pb;
    return true;
}

const vector<PersonalBestEntry>& get_all_personal_bests()
{
    return personal_bests;
}

RecordTestOutcome record_completed_test(TestHistoryEntry entry)
{
    backfill_pb_curves_from_history();
    // Canonicalize scores to 2-decimal precision before PB comparison, storage, and display
    entry.wpm = round2(entry.wpm);
    entry.raw = round2(entry.raw);
    entry.acc = round2(entry.acc);
    entry.consistency = round2(entry.consistency);
    entry.key_consistency = round2(entry.key_consistency);

    RecordTestOutcome outcome;
    summary_stats.tests_completed++;
    summary_stats.total_time_seconds += max(0, entry.time);

    PersonalBestEntry* existing = find_pb_mutable(entry.time, entry.dictionary, entry.punctuation, entry.numbers);
    if (existing != nullptr)
    {
        outcome.had_prev_pb = true;
        outcome.prev_pb_wpm = round2(existing->wpm);
        outcome.prev_pb_curve = existing->chart_wpm;
    }

    // PB eligibility: non-repeated completed test with positive canonical WPM strictly beating stored PB
    if (!entry.repeated && entry.wpm > 0.f)
    {
        if (existing == nullptr || entry.wpm > outcome.prev_pb_wpm + 0.005f)
        {
            outcome.is_pb = true;
            outcome.pb_delta = existing ? round2(entry.wpm - outcome.prev_pb_wpm) : entry.wpm;
            entry.is_pb = true;

            if (existing != nullptr)
            {
                existing->wpm = entry.wpm;
                existing->raw = entry.raw;
                existing->acc = entry.acc;
                existing->consistency = entry.consistency;
                existing->timestamp = entry.timestamp;
                existing->chart_wpm = (entry.time <= 120) ? entry.chart_wpm : vector<float>{};
            } else
            {
                PersonalBestEntry pb;
                pb.time = entry.time;
                pb.dictionary = entry.dictionary;
                pb.punctuation = entry.punctuation;
                pb.numbers = entry.numbers;
                pb.wpm = entry.wpm;
                pb.raw = entry.raw;
                pb.acc = entry.acc;
                pb.consistency = entry.consistency;
                pb.timestamp = entry.timestamp;
                pb.chart_wpm = (entry.time <= 120) ? entry.chart_wpm : vector<float>{};
                personal_bests.push_back(std::move(pb));
            }
        }
    }

    bool hist_ok = append_line_utf8(HISTORY_PATH, serialize_history_line(entry));
    if (hist_ok && history_loaded)
        history_cache.push_back(std::move(entry));

    bool profile_ok = write_user_data();
    outcome.saved_ok = hist_ok && profile_ok;
    return outcome;
}

const vector<TestHistoryEntry>& get_test_history()
{
    if (!history_loaded)
    {
        history_cache.clear();
        string raw = readFile(HISTORY_PATH);
        if (!raw.empty())
        {
            std::istringstream iss(raw);
            string line;
            while (std::getline(iss, line))
            {
                TestHistoryEntry entry;
                if (parse_history_line(line, entry))
                    history_cache.push_back(std::move(entry));
            }
        }
        history_loaded = true;
    }
    return history_cache;
}

const UserSummaryStats& get_user_summary()
{
    return summary_stats;
}

bool export_history_csv(const string& out_path, const vector<const TestHistoryEntry*>& rows)
{
    std::ostringstream oss;
    oss << "timestamp,date,wpm,raw,accuracy,consistency,key_consistency,correct,incorrect,extra,missed,time,dictionary,punctuation,numbers,is_pb,repeated\n";
    for (const TestHistoryEntry* e : rows)
    {
        if (!e) continue;
        string date_str = (e->timestamp > 0) ? UnixTimeToDateString((std::time_t)e->timestamp) : "";
        oss << e->timestamp << ","
            << csv_escape(date_str) << ","
            << fmt_f2(e->wpm) << ","
            << fmt_f2(e->raw) << ","
            << fmt_f2(e->acc) << ","
            << fmt_f2(e->consistency) << ","
            << fmt_f2(e->key_consistency) << ","
            << e->chars[0] << "," << e->chars[1] << "," << e->chars[2] << "," << e->chars[3] << ","
            << e->time << ","
            << csv_escape(e->dictionary) << ","
            << (e->punctuation ? "true" : "false") << ","
            << (e->numbers ? "true" : "false") << ","
            << (e->is_pb ? "true" : "false") << ","
            << (e->repeated ? "true" : "false") << "\n";
    }
    return write_text_atomic(out_path, oss.str());
}

bool reset_user_history_and_pbs()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    string backup_path = HISTORY_PATH + ".reset.bak";
    bool moved_history = false;
    bool history_exists = fs::exists(HISTORY_PATH, ec);
    if (ec)
        return false;
    if (history_exists)
    {
        std::error_code rm_ec;
        fs::remove(backup_path, rm_ec);
        fs::rename(HISTORY_PATH, backup_path, ec);
        if (ec)
            return false;
        moved_history = true;
    }

    auto prev_pbs = personal_bests;
    auto prev_sum = summary_stats;
    bool prev_writable = user_data_writable;
    personal_bests.clear();
    summary_stats = UserSummaryStats();
    user_data_writable = true;
    pb_backfill_attempted = false;

    if (!write_user_data())
    {
        // Roll back both memory and history file so a failed reset never loses history
        personal_bests = std::move(prev_pbs);
        summary_stats = prev_sum;
        user_data_writable = prev_writable;
        if (moved_history)
        {
            std::error_code restore_ec;
            fs::rename(backup_path, HISTORY_PATH, restore_ec);
        }
        return false;
    }

    if (moved_history)
    {
        std::error_code cleanup_ec;
        fs::remove(backup_path, cleanup_ec);
    }
    history_cache.clear();
    history_loaded = true;
    return true;
}
