#include "WpmLogger.h"
#include "TestInfo.h"
#include <cmath>

TestInfo::TestInfo() {}

// Monkeytype's kogasa consistency sigmoid (packages/util/src/numbers.ts)
double monkeytype_kogasa(double cov)
{
    if (!std::isfinite(cov) || cov < 0.0)
        return 0.0;
    double c3 = cov * cov * cov;
    double c5 = c3 * cov * cov;
    double val = 100.0 * (1.0 - std::tanh(cov + c3 / 3.0 + c5 / 5.0));
    if (!std::isfinite(val))
        return 0.0;
    return clamp(val, 0.0, 100.0);
}

double compute_cov(const vector<double>& sample)
{
    if (sample.empty())
        return -1.0;
    double sum = 0.0;
    for (double x : sample)
        sum += x;
    double mean = sum / (double)sample.size();
    if (mean <= 1e-6)
        return -1.0;
    double sq_diff = 0.0;
    for (double x : sample)
    {
        double d = x - mean;
        sq_diff += d * d;
    }
    double stdev = std::sqrt(sq_diff / (double)sample.size());
    return stdev / mean;
}

vector<float> downsample_for_graph(const vector<float>& src, size_t max_points)
{
    if (src.size() <= max_points || max_points < 2)
        return src;
    vector<float> out;
    out.reserve(max_points);
    for (size_t i = 0; i < max_points; i++)
    {
        double pos = ((double)i / (double)(max_points - 1)) * (double)(src.size() - 1);
        size_t idx0 = (size_t)std::floor(pos);
        size_t idx1 = min(src.size() - 1, idx0 + 1);
        double frac = pos - (double)idx0;
        out.push_back((float)(src[idx0] * (1.0 - frac) + src[idx1] * frac));
    }
    return out;
}

void TestInfo::init(int test_time)
{
    time = max(1, test_time);
    next_sample_sec = 1;
    wpm_record.clear();
    raw_wpm_record.clear();
    burst_per_second.clear();
}

void TestInfo::update()
{
    float elapsed = wpm_logger.get_elapsed();
    // Flush one bucket per elapsed whole second (matching Monkeytype's 1s test-timer)
    if (next_sample_sec <= time && elapsed >= (float)next_sample_sec)
    {
        FinalCharStats s = wpm_logger.compute_final_char_stats();
        while (next_sample_sec <= time && elapsed >= (float)next_sample_sec)
        {
            int count = wpm_logger.take_bucket_keypresses();
            burst_per_second.push_back(roundf((float)count * 12.f));
            wpm_record.push_back(WpmLogger::wpm_from_stats(s, (float)next_sample_sec));
            raw_wpm_record.push_back(WpmLogger::raw_wpm_from_stats(s, (float)next_sample_sec));
            next_sample_sec++;
        }
    }
}

void TestInfo::push_final(float final_wpm_exact, float final_raw_exact)
{
    FinalCharStats s = wpm_logger.compute_final_char_stats();
    // Flush any remaining final second(s) up to time
    while (next_sample_sec <= time)
    {
        int count = wpm_logger.take_bucket_keypresses();
        burst_per_second.push_back(roundf((float)count * 12.f));
        bool is_last = (next_sample_sec == time);
        wpm_record.push_back(is_last ? final_wpm_exact : WpmLogger::wpm_from_stats(s, (float)next_sample_sec));
        raw_wpm_record.push_back(is_last ? final_raw_exact : WpmLogger::raw_wpm_from_stats(s, (float)next_sample_sec));
        next_sample_sec++;
    }
    if (!wpm_record.empty())
        wpm_record.back() = final_wpm_exact;
    if (!raw_wpm_record.empty())
        raw_wpm_record.back() = final_raw_exact;
    // Guarantee at least 2 points for PiecewiseCubic on edge-case 1s durations
    if (wpm_record.size() == 1)
    {
        wpm_record.push_back(wpm_record[0]);
        raw_wpm_record.push_back(raw_wpm_record[0]);
    }
}

float TestInfo::consistency_pct() const
{
    if (burst_per_second.empty())
        return 0.f;
    vector<double> samples;
    samples.reserve(burst_per_second.size());
    for (float v : burst_per_second)
        samples.push_back((double)v);
    double cov = compute_cov(samples);
    if (cov < 0.0)
        return 0.f;
    return (float)monkeytype_kogasa(cov);
}

float TestInfo::key_consistency_pct() const
{
    // Match Monkeytype test-logic.ts: slice off final key spacing before computing kogasa(cov)
    if (wpm_logger.key_spacings_ms.size() < 2)
        return 0.f;
    vector<double> trimmed(wpm_logger.key_spacings_ms.begin(), wpm_logger.key_spacings_ms.end() - 1);
    if (trimmed.empty())
        return 0.f;
    double cov = compute_cov(trimmed);
    if (cov < 0.0)
        return 0.f;
    return (float)monkeytype_kogasa(cov);
}

void TestInfo::update_graph(Graph* graph)
{
    graph->reset();
    graph->set_time((float)time);
    vector<float> plot_wpm = downsample_for_graph(wpm_record, 120);
    vector<float> plot_raw = downsample_for_graph(raw_wpm_record, 120);
    graph->config_max(plot_wpm);
    graph->config_max(plot_raw, RAW);
    graph->set_plot(plot_wpm, NORMAL);
    graph->set_plot(plot_raw, RAW);
    graph->set_error(wpm_logger.error_log);
}
