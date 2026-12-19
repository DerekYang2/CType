#pragma once
#include <cstdint>
#include "UIAlloc.h"
#include "jsonparser.h"

struct PersonalBestEntry {
    int time = 0;
    string dictionary = "english";
    bool punctuation = false;
    bool numbers = false;
    float wpm = 0.f;
    float raw = 0.f;
    float acc = 0.f;
    float consistency = 0.f;
    int64_t timestamp = 0;
    vector<float> chart_wpm;
};

struct TestHistoryEntry {
    int64_t timestamp = 0;
    float wpm = 0.f;
    float raw = 0.f;
    float acc = 0.f;
    float consistency = 0.f;
    float key_consistency = 0.f;
    int chars[4] = { 0, 0, 0, 0 }; // correct, incorrect, extra, missed (Monkeytype order)
    int time = 15;
    string dictionary = "english";
    bool punctuation = false;
    bool numbers = false;
    bool is_pb = false;
    bool repeated = false;
    vector<float> chart_wpm;
    vector<float> chart_raw;
    vector<float> chart_err;
};

struct UserSummaryStats {
    int tests_started = 0;
    int tests_completed = 0;
    int64_t total_time_seconds = 0;
};

struct RecordTestOutcome {
    bool is_pb = false;
    bool had_prev_pb = false;
    float prev_pb_wpm = 0.f;
    float pb_delta = 0.f;
    vector<float> prev_pb_curve;
    bool saved_ok = true;
};

// EXTERNALS
extern UIAlloc ui_objects;
extern string DATA_PATH;
extern string HISTORY_PATH;
extern RSJresource data_json;

extern void load_user_data();
extern bool write_user_data();

extern void record_test_started();
extern bool get_personal_best(int time, const string& dict, bool punct, bool nums, PersonalBestEntry& out);
extern const vector<PersonalBestEntry>& get_all_personal_bests();
extern RecordTestOutcome record_completed_test(TestHistoryEntry entry);
extern const vector<TestHistoryEntry>& get_test_history();
extern const UserSummaryStats& get_user_summary();
extern bool export_history_csv(const string& out_path, const vector<const TestHistoryEntry*>& rows);
extern bool reset_user_history_and_pbs();
