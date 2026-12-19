#pragma once
#include "Graph.h"

extern double monkeytype_kogasa(double cov);
extern double compute_cov(const vector<double>& sample);
extern vector<float> downsample_for_graph(const vector<float>& src, size_t max_points);

struct TestInfo {
    int time = 15;
    int next_sample_sec = 1;
    // Per-second cumulative WPM and cumulative raw WPM (for END graph), plus per-second burst speed (for kogasa consistency)
    vector<float> wpm_record, raw_wpm_record, burst_per_second;
    TestInfo();
    void init(int test_time);
    void update();
    void push_final(float final_wpm_exact, float final_raw_exact);
    float consistency_pct() const;
    float key_consistency_pct() const;
    void update_graph(Graph* graph);
};
extern TestInfo test_info;
