#pragma once
#include "globals.h"
#include "UIObject.h"
#include "PiecewiseCubic.h"

#define NORMAL 0
#define RAW 1

class Graph : public UIObject
{
    vector<Vector2> points[2],
                    draw_points[2],  // draw points for triangle strip 
                    pb_draw_points,
                    errors;
    vector<int> err_bin_counts;
    vector<int> err_bin_to_marker;
    vector<int> err_marker_counts;
    vector<float> raw_plot[2];
    vector<float> raw_pb_curve;
    vector<float> raw_errors;
    bool has_plot[2] = { false, false };
    bool has_errors = false;
    vector<vector<Vector2>> draw_segments;
    unordered_map<int, float> LUTy[2];  // lookup table for y values 
    unordered_map<int, float> pb_LUTy;
    Rectangle rect;
    float data_max_v = 0;
    float base_max_v = 20;
    float max_v = 20;
    float pb_wpm = 0;
    bool pb_line_visible = false;
    void apply_pb_headroom();
    void fillLUT_map(const vector<Vector2>& centerline, unordered_map<int, float>& target_lut);
    void build_pb_curve();
    int max_err = 1;
    float thick;
    int grid_y_step = 10;
    float time = 15;
    // graph hints
    bool show_hint = false;
    int wpm_hint = 0, instant_hint = 0, errors_hint = 0;
    int error_index = -1;
    void fillLUT(const vector<Vector2>& centerline, int wpm_type);
    void build_plot(const vector<float>& plot_points, int wpm_type);
    void build_errors(const vector<float>& error_list);
    void rebuild_geometry();
    
    public:
    Graph(float x, float y, float w, float h, float thick);
    void reset();
    void set_rect(Rectangle new_rect);
    Rectangle get_rect() const { return rect; }
    void config_max(vector<float>& plot_points, int wpm_type = NORMAL);  // call on both lists to calculate the max value 
    void init_polygon(vector<Vector2>&& curve_p);
    void set_plot(vector<float>& plot_points, int wpm_type = NORMAL);
    void set_error(vector<float> & error_list);
    void set_pb_line(float pb_value, bool visible, const vector<float>& pb_curve = {});
    void update() override;
    void clear_hover();
    void draw_hint();
    void draw() override;
    void set_time(float t);
    float get_width();
    float pos_to_value(float position, float max_val);
};
extern Graph* graph;
extern void draw_aa_curve_ribbon(const vector<Vector2>& pts, float thick, Color color, bool smooth_cubic, Rectangle clip_bounds);
