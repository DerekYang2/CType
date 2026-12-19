#pragma once
#include "globals.h"
#include "Stopwatch.h"
/**
 * WPM: ((number of chars typed in correct words)/5) / sec_back
 * words / sec_back * 60 = wpm
*/

struct FinalCharStats {
    int correct_word_chars = 0;
    int correct_spaces = 0;
    int all_correct_chars = 0;
    int spaces = 0;
    int incorrect_chars = 0;
    int extra_chars = 0;
    int missed_chars = 0;

    int display_correct() const { return correct_word_chars + correct_spaces; }
    // Matches Monkeytype commit 06d5d2f: include spaces after incorrect words in displayed incorrect count
    int display_incorrect() const { return incorrect_chars + (spaces - correct_spaces); }
};

struct WpmLogger {
    Stopwatch watch;
    float elapsed;
    int total_good;  // number of correct chars typed in any situation
    int total_typed;
    int good; // number of chars typed in correct words (normal)
    int bucket_keypresses;  // keypresses accumulated in current 1-second bucket
    double last_key_time_s;
    vector<double> key_spacings_ms;
    vector<float> error_log;
    list<char> contribution;
    int prev_word_i;
    void reset();
    WpmLogger();
    void start();
    void push_error();  // Call for bad empty_i++
    void push_char(bool good_char);  // Only call for every good empty_i++
    int take_bucket_keypresses();
    FinalCharStats compute_final_char_stats() const;
    static float wpm_from_stats(const FinalCharStats& s, float duration_s);
    static float raw_wpm_from_stats(const FinalCharStats& s, float duration_s);
    float wpm(); // live normal wpm
    float raw_wpm();  // O(1) live keypress rate for TextDrawer scroll speed
    float final_wpm(float duration_s) const;
    float final_raw_wpm(float duration_s) const;
    float accuracy();
    void update();
    void end();
    float get_elapsed();
};

extern WpmLogger wpm_logger;