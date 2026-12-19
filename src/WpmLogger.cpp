#include "WpmLogger.h"

WpmLogger::WpmLogger() : watch()
{
    reset();
}

void WpmLogger::reset()
{
    total_good = 0;
    total_typed = 0;
    elapsed = 0;
    good = 0;
    bucket_keypresses = 0;
    last_key_time_s = -1.0;
    key_spacings_ms.clear();
    prev_word_i = 0;
    contribution.clear();
    contribution.push_back(0); // start with 0 on first word
    error_log.clear();
}

void WpmLogger::start()
{
    watch.start();
}

void WpmLogger::end()
{
    watch.freeze();
    elapsed = watch.s();
}

static void record_key_timing(double now_s, double& last_key_time_s, vector<double>& key_spacings_ms)
{
    if (last_key_time_s >= 0.0)
    {
        double diff_ms = (now_s - last_key_time_s) * 1000.0;
        if (diff_ms >= 0.0)
            key_spacings_ms.push_back(diff_ms);
    }
    last_key_time_s = now_s;
}

void WpmLogger::push_char(bool good_char)
{
    double now_s = watch.s();
    elapsed = (float)now_s;
    total_typed++;
    bucket_keypresses++;
    record_key_timing(now_s, last_key_time_s, key_spacings_ms);

    if (good_char)  // if at least current char is correct
    {
        total_good++;
    } else  // if current char is incorrect
    {
        error_log.push_back(elapsed);
    }
}

void WpmLogger::push_error()
{
    double now_s = watch.s();
    elapsed = (float)now_s;
    total_typed++;
    bucket_keypresses++;
    record_key_timing(now_s, last_key_time_s, key_spacings_ms);
    error_log.push_back(elapsed);
}

int WpmLogger::take_bucket_keypresses()
{
    int count = bucket_keypresses;
    bucket_keypresses = 0;
    return count;
}

FinalCharStats WpmLogger::compute_final_char_stats() const
{
    FinalCharStats s;
    if (words.empty()) return s;
    int last_idx = min(word_i, (int)words.size() - 1);

    for (int i = 0; i <= last_idx; i++)
    {
        const string& target = words[i].word;
        const string& typed = words[i].typed;
        const bool is_completed = (i < last_idx);

        if (!is_completed && typed.empty())
            continue;

        if (typed == target)
        {
            s.correct_word_chars += (int)target.size();
            s.all_correct_chars += (int)target.size();
            if (is_completed)
                s.correct_spaces++;
        } else if (typed.size() >= target.size())
        {
            for (size_t c = 0; c < target.size(); c++)
            {
                if (typed[c] == target[c])
                    s.all_correct_chars++;
                else
                    s.incorrect_chars++;
            }
            s.extra_chars += (int)(typed.size() - target.size());
        } else
        {
            int ok = 0, err = 0;
            for (size_t c = 0; c < typed.size(); c++)
            {
                if (typed[c] == target[c])
                    ok++;
                else
                    err++;
            }
            s.all_correct_chars += ok;
            s.incorrect_chars += err;

            if (!is_completed)
            {
                // Timed mode: partial error-free last word counts toward net WPM and untyped tail is not missed
                if (err == 0)
                    s.correct_word_chars += ok;
            } else
            {
                s.missed_chars += (int)(target.size() - typed.size());
            }
        }

        if (is_completed)
            s.spaces++;
    }
    return s;
}

void WpmLogger::update()
{
    elapsed = watch.s();  // update elapsed

    // update total_good 
    if (word_i < prev_word_i)  // deleted
    {
        int del_amt = prev_word_i - word_i + 1;  // +1 to delete word_i too
        while (del_amt--)
        {
            good -= contribution.back();
            contribution.pop_back();
        }
        // reload word_i
        contribution.push_back(words[word_i].contribution());
        good += contribution.back();
    } else
    {
        // clear prev_word_i 
        good -= contribution.back();
        contribution.pop_back();
        // reload prev_word_i to word_i
        for (int i = prev_word_i; i <= word_i; i++)
        {
            contribution.push_back(words[i].contribution());
            good += contribution.back();
        }
    }
    prev_word_i = word_i;
}

float WpmLogger::wpm_from_stats(const FinalCharStats& s, float duration_s)
{
    if (duration_s <= 0.001f) return 0.f;
    return 12.f * (float)(s.correct_word_chars + s.correct_spaces) / duration_s;
}

float WpmLogger::raw_wpm_from_stats(const FinalCharStats& s, float duration_s)
{
    if (duration_s <= 0.001f) return 0.f;
    return 12.f * (float)(s.all_correct_chars + s.spaces + s.incorrect_chars + s.extra_chars) / duration_s;
}

float WpmLogger::raw_wpm()
{
    if (elapsed <= 1.f) return 0.f;
    return 12.f * (float)total_typed / elapsed;
}

float WpmLogger::final_wpm(float duration_s) const
{
    return wpm_from_stats(compute_final_char_stats(), duration_s);
}

float WpmLogger::final_raw_wpm(float duration_s) const
{
    return raw_wpm_from_stats(compute_final_char_stats(), duration_s);
}

/**
 * FORMULA:
 * 60 * (good / 5) / seconds passed
 * 60 * (number of chars in correct words/5) / seconds passed -> assuming average 5 chars per word
*/
float WpmLogger::wpm()
{
    if (elapsed <= 1) return 0;  // too early
    return 12 * (float)good / elapsed;  // 60 / 5 -> 12
}

float WpmLogger::accuracy()
{
    if (total_typed <= 0) return 1.0f;
    return (float)total_good / (float)total_typed;
}

float WpmLogger::get_elapsed()
{
    return elapsed;
}