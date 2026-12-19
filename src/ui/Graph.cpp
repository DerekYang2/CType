#include <cfloat>
#include "Graph.h"
#include "ShaderEmbed.h"

extern "C" {
    void rlBegin(int mode);
    void rlEnd(void);
    void rlVertex2f(float x, float y);
    void rlTexCoord2f(float x, float y);
    void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
    void rlSetTexture(unsigned int id);
    bool rlCheckRenderBatchLimit(int vCount);
}

static constexpr int RL_TRIANGLES_MODE = 0x0004;

static int curve_segments(size_t point_count)
{
    return max(8, (int)round(-0.451106 * (double)point_count + 32.7561));
}

static void draw_aa_ribbon(const vector<Vector2>& strip, Color color)
{
    if (strip.size() < 4) return;

    const size_t pair_count = strip.size() / 2;
    const size_t seg_count = pair_count - 1;
    constexpr size_t MAX_SEGS_PER_BATCH = 256;

    auto emit_front_tri = [&](const Vector2& p0, float v0, const Vector2& p1, float v1, const Vector2& p2, float v2) {
        // In Y-down orthographic projection, negative 2D cross product is front-facing CCW in NDC.
        // Flipping folded sharp-peak triangles guarantees backface culling never drops half a quad.
        float cross = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
        if (cross > 0.f)
        {
            rlTexCoord2f(0.0f, v0); rlVertex2f(p0.x, p0.y);
            rlTexCoord2f(0.0f, v2); rlVertex2f(p2.x, p2.y);
            rlTexCoord2f(0.0f, v1); rlVertex2f(p1.x, p1.y);
        } else
        {
            rlTexCoord2f(0.0f, v0); rlVertex2f(p0.x, p0.y);
            rlTexCoord2f(0.0f, v1); rlVertex2f(p1.x, p1.y);
            rlTexCoord2f(0.0f, v2); rlVertex2f(p2.x, p2.y);
        }
    };

    rlSetTexture(0);
    for (size_t start = 0; start < seg_count; start += MAX_SEGS_PER_BATCH)
    {
        size_t chunk = min(MAX_SEGS_PER_BATCH, seg_count - start);
        rlCheckRenderBatchLimit((int)(chunk * 6));
        rlBegin(RL_TRIANGLES_MODE);
        rlColor4ub(color.r, color.g, color.b, color.a);
        for (size_t k = start; k < start + chunk; k++)
        {
            const Vector2& a = strip[2 * k];       // top-left (v = 0)
            const Vector2& b = strip[2 * k + 1];   // bottom-left (v = 1)
            const Vector2& c = strip[2 * k + 2];   // top-right (v = 0)
            const Vector2& d = strip[2 * k + 3];   // bottom-right (v = 1)

            emit_front_tri(c, 0.0f, a, 0.0f, b, 1.0f);
            emit_front_tri(d, 1.0f, c, 0.0f, b, 1.0f);
        }
        rlEnd();
    }
}

Graph::Graph(float x, float y, float w, float h, float thick) : thick(thick)
{
    rect = { floorf(x), floorf(y), max(1.f, roundf(w)), max(1.f, roundf(h)) };
}

void Graph::reset()
{
    for (int t = 0; t <= 1; t++)
    {
        points[t].clear();
        draw_points[t].clear();
        LUTy[t].clear();
        raw_plot[t].clear();
        has_plot[t] = false;
    }
    errors.clear();
    err_bin_counts.clear();
    err_bin_to_marker.clear();
    err_marker_counts.clear();
    raw_errors.clear();
    raw_pb_curve.clear();
    pb_draw_points.clear();
    pb_LUTy.clear();
    has_errors = false;
    draw_segments.clear();
    data_max_v = 0;
    base_max_v = 20;
    max_v = 20;  // cannot be smaller than 20
    pb_wpm = 0;
    pb_line_visible = false;
    max_err = 1;
    show_hint = false;
    error_index = -1;
}

void Graph::set_rect(Rectangle new_rect)
{
    rect = { floorf(new_rect.x), floorf(new_rect.y), max(1.f, roundf(new_rect.width)), max(1.f, roundf(new_rect.height)) };
    rebuild_geometry();
}

void Graph::rebuild_geometry()
{
    for (int t = 0; t <= 1; t++)
    {
        points[t].clear();
        draw_points[t].clear();
        LUTy[t].clear();
    }
    pb_draw_points.clear();
    pb_LUTy.clear();
    draw_segments.clear();
    errors.clear();
    err_bin_counts.clear();
    err_bin_to_marker.clear();
    err_marker_counts.clear();
    show_hint = false;
    error_index = -1;

    if (has_plot[NORMAL])
        build_plot(raw_plot[NORMAL], NORMAL);
    if (has_plot[RAW])
        build_plot(raw_plot[RAW], RAW);
    if (pb_line_visible && raw_pb_curve.size() >= 2)
        build_pb_curve();
    if (has_errors)
        build_errors(raw_errors);
}

void Graph::fillLUT_map(const vector<Vector2>& centerline, unordered_map<int, float>& target_lut)
{
    target_lut.clear();
    if (centerline.empty()) return;
    target_lut[(int)roundf(centerline[0].x)] = clamp(centerline[0].y, rect.y, rect.y + rect.height);
    for (int i = 1; i < (int)centerline.size(); i++)
    {
        float x0 = centerline[i - 1].x;
        float x1 = centerline[i].x;
        float dx = x1 - x0;
        int x_start = (int)floorf(x0) + 1;
        int x_end = (int)floorf(x1);
        for (int x = x_start; x <= x_end; x++)
        {
            if (!target_lut.contains(x))
            {
                if (fabsf(dx) > 1e-6f)
                {
                    float y_val = centerline[i - 1].y + ((float)x - x0) * (centerline[i].y - centerline[i - 1].y) / dx;
                    target_lut[x] = clamp(y_val, rect.y, rect.y + rect.height);
                } else
                {
                    target_lut[x] = clamp(centerline[i].y, rect.y, rect.y + rect.height);
                }
            }
        }
    }
    int last_x = (int)roundf(centerline.back().x);
    if (!target_lut.contains(last_x))
        target_lut[last_x] = clamp(centerline.back().y, rect.y, rect.y + rect.height);
}

void Graph::fillLUT(const vector<Vector2>& centerline, int wpm_type)
{
    fillLUT_map(centerline, LUTy[wpm_type]);
}

void Graph::build_pb_curve()
{
    pb_draw_points.clear();
    pb_LUTy.clear();
    // Apply the same visibility rule as the PB pill: skip curve if PB sits above max_v so clamped fake values never draw
    if (!pb_line_visible || raw_pb_curve.size() < 2 || max_v <= 0.f || rect.width <= 1.f || pb_wpm > max_v + 1e-3f)
        return;

    vector<Vector2> pts;
    pts.reserve(raw_pb_curve.size());
    float gap = rect.width / (float)(raw_pb_curve.size() - 1);
    float x_pos = rect.x;
    for (size_t i = 0; i < raw_pb_curve.size(); i++)
    {
        pts.push_back({ x_pos, rect.y + rect.height * (1.f - raw_pb_curve[i] / max_v) });
        x_pos += gap;
    }

    PiecewiseCubic curve(curve_segments(raw_pb_curve.size()));
    curve.Interpolate(pts);
    vector<Vector2> centerline = curve.GetDrawingPoints();
    for (auto& pt : centerline)
        pt.y = clamp(pt.y, rect.y, rect.y + rect.height);

    fillLUT_map(centerline, pb_LUTy);
    float pb_thick = curve_shader_ready ? (thick * 0.78f + 0.9f) : (thick * 0.72f);
    pb_draw_points = curve.applyThickness(centerline, pb_thick);
}

void Graph::apply_pb_headroom()
{
    max_v = base_max_v;
    // Match Monkeytype's +20 WPM headroom rule and ensure visible PB curve peaks are never clamped
    float pb_peak = pb_wpm;
    for (float v : raw_pb_curve)
        pb_peak = max(pb_peak, v);
    if (pb_line_visible && pb_peak > 0.f && (pb_wpm <= data_max_v + 20.f || pb_wpm <= base_max_v + 1e-3f))
    {
        float pb_ceil = ceilf((pb_peak + 20.f) / 10.f) * 10.f;
        if (pb_ceil > max_v)
            max_v = pb_ceil;
    }
}

void Graph::config_max(vector<float>& plot_points, int wpm_type)
{
    if (plot_points.empty()) return;
    float min_val = INT_MAX, max_val = INT_MIN;
    for (float& v : plot_points)
    {
        min_val = min(min_val, v), max_val = max(max_val, v);
    }
    data_max_v = max(data_max_v, max_val);
    min_val = max(min_val, max_val * 0.1f);  // keep max_val at least * 1.1
    if (wpm_type == NORMAL)
    {
        base_max_v = max(base_max_v, max_val + min_val); // same distance from 0-min and max-top
    } else {
        base_max_v = max(base_max_v, max_val * 1.1f); // if raw, max_v is just max value with a bit of padding
    }
    apply_pb_headroom();
}

void Graph::set_pb_line(float pb_value, bool visible, const vector<float>& pb_curve)
{
    float prev_max_v = max_v;
    pb_wpm = max(0.f, pb_value);
    pb_line_visible = visible && (pb_wpm > 0.f);
    raw_pb_curve = pb_curve;
    apply_pb_headroom();
    if (fabsf(max_v - prev_max_v) > 1e-3f)
        rebuild_geometry();
    else
        build_pb_curve();
}

void Graph::init_polygon(vector<Vector2> &&curve_p)
{
    draw_segments.clear();
    if (curve_p.size() < 2) return;
    // make sure curve doesn't cross out of the bottom 
    for (int i = 0; i < (int)curve_p.size(); i++)
    {
        if (curve_p[i].y > rect.y + rect.height)
        {
            curve_p[i].y = rect.y + rect.height;
        }
    }
    // get all ranges of strictly increasing/decreasing
    const float max_contiguous = 100;
    bool decreasing = curve_p[0].y > curve_p[1].y;
    int st = 0;
    for (int i = 1; i < (int)curve_p.size(); i++)
    {
        if (decreasing)
        {
            if (curve_p[i].y < curve_p[i-1].y)  // not decreasing (note operator is flipped because y is inverse)
            {
                decreasing = false;
                draw_segments.push_back(vector<Vector2>());
                draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
                draw_segments.back().push_back({ curve_p[i - 1].x, rect.y + rect.height });
                for (int j = i - 1; j >= st; j--)
                {
                    draw_segments.back().push_back(curve_p[j]);
                }
                st = i - 1;
            } else if (curve_p[i-1].x - curve_p[st].x >= max_contiguous) // too wide
            {
                draw_segments.push_back(vector<Vector2>());
                draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
                draw_segments.back().push_back({ curve_p[i - 1].x, rect.y + rect.height });
                for (int j = i - 1; j >= st; j--)
                {
                    draw_segments.back().push_back(curve_p[j]);
                }
                st = i - 1;
            }
        } else
        {
            if (curve_p[i].y >= curve_p[i-1].y)  // decreasing
            {
                decreasing = true;
                draw_segments.push_back(vector<Vector2>());
                draw_segments.back().push_back({curve_p[i-1].x, rect.y + rect.height});
                for (int j = i-1; j >= st; j--)
                {
                    draw_segments.back().push_back(curve_p[j]);
                }
                draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
                st = i - 1;
            } else if (curve_p[i-1].x - curve_p[st].x >= max_contiguous) // too wide
            {
                draw_segments.push_back(vector<Vector2>());
                draw_segments.back().push_back({curve_p[i-1].x, rect.y + rect.height});
                for (int j = i-1; j >= st; j--)
                {
                    draw_segments.back().push_back(curve_p[j]);
                }
                draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
                st = i - 1;
            }
        }
    }
    // last range 
    if (decreasing)
    {
        draw_segments.push_back(vector<Vector2>());
        draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
        draw_segments.back().push_back({ curve_p.back().x, rect.y + rect.height });
        for (int i = (int)curve_p.size() - 1; i >= st; i--)
        {
            draw_segments.back().push_back(curve_p[i]);
        }
    } else
    {
        draw_segments.push_back(vector<Vector2>());
        draw_segments.back().push_back({ curve_p.back().x, rect.y + rect.height });
        for (int i = (int)curve_p.size() - 1; i >= st; i--)
        {
            draw_segments.back().push_back(curve_p[i]);
        }
        draw_segments.back().push_back({ curve_p[st].x, rect.y + rect.height });
    }
}

void Graph::build_plot(const vector<float>& plot_points, int wpm_type)
{
    if (plot_points.empty()) return;
    vector<float> safe_points = plot_points;
    if (safe_points.size() == 1)
        safe_points.push_back(safe_points[0]);

    points[wpm_type].clear();
    draw_points[wpm_type].clear();
    LUTy[wpm_type].clear();

    float gap = rect.width / (safe_points.size() - 1);

    // transform points into rectangle graph
    float x_pos = rect.x;
    for (int i = 0; i < (int)safe_points.size(); i++)
    {
        points[wpm_type].push_back({ x_pos, rect.y + rect.height * (1.f - safe_points[i] / max_v) });
        x_pos += gap;
    }

    // calculate interpolation curve array
    PiecewiseCubic curve(curve_segments(safe_points.size()));
    curve.Interpolate(points[wpm_type]);

    const float ribbon_thick = curve_shader_ready ? (thick + 1.0f) : thick;
    vector<Vector2> centerline = curve.GetDrawingPoints();
    for (auto& pt : centerline)
        pt.y = clamp(pt.y, rect.y, rect.y + rect.height);

    fillLUT(centerline, wpm_type);
    draw_points[wpm_type] = curve.applyThickness(centerline, ribbon_thick);
    if (wpm_type == RAW)
        init_polygon(std::move(centerline));

    if (wpm_type == NORMAL)  // only need to do once
    {
        float min_label_gap = max(18.f, font_measure.small_height * 1.15f);
        int target_lines = clamp((int)floorf(rect.height / min_label_gap), 3, 10);
        float raw_step = max_v / target_lines;
        if (raw_step < 1.5f) grid_y_step = 1;
        else if (raw_step < 3.5f) grid_y_step = 2;
        else if (raw_step < 7.5f) grid_y_step = 5;
        else if (raw_step < 15.f) grid_y_step = 10;
        else grid_y_step = max(10, 10 * (int)round(raw_step / 10.f));

        // Bump up only when rounding down violates min_label_gap (e.g. at 640x480)
        float min_step = max_v * min_label_gap / max(1.f, rect.height);
        if ((float)grid_y_step < min_step)
        {
            if (min_step <= 1.f) grid_y_step = 1;
            else if (min_step <= 2.f) grid_y_step = 2;
            else if (min_step <= 5.f) grid_y_step = 5;
            else if (min_step <= 10.f) grid_y_step = 10;
            else grid_y_step = 10 * (int)ceilf(min_step / 10.f);
        }
    }
}

void Graph::set_plot(vector<float>& plot_points, int wpm_type)
{
    assert(!plot_points.empty());
    raw_plot[wpm_type] = plot_points;
    has_plot[wpm_type] = true;
    build_plot(raw_plot[wpm_type], wpm_type);
}

void Graph::build_errors(const vector<float>& error_list)
{
    errors.clear();
    err_bin_counts.clear();
    err_bin_to_marker.clear();
    err_marker_counts.clear();
    max_err = 1;
    if (rect.width <= 1.f || time <= 1.f) return;

    // Fixed time-based bin count (matches original 1300px / 10px = 130 bins) so resizing never changes error counts or drops final-bin errors
    constexpr int NUM_BINS = 130;
    err_bin_counts.assign(NUM_BINS, 0);
    err_bin_to_marker.assign(NUM_BINS, -1);
    const float span = time - 1.f;
    for (float err_t : error_list)
    {
        if (err_t < 1.f || err_t > time) continue;
        int bin = clamp((int)floorf(((err_t - 1.f) / span) * NUM_BINS), 0, NUM_BINS - 1);
        err_bin_counts[bin]++;
    }

    max_err = 0;
    for (int err : err_bin_counts)
        max_err = max(max_err, err);
    max_err++;  // just a bit of space at top
    if (max_err > 9)
        max_err = (int)round(ceil((float)max_err / 10) * 10);  // round up to nearest 10 multiple

    for (int i = 0; i < NUM_BINS; i++)
    {
        if (err_bin_counts[i] > 0)
        {
            float x_pos = rect.x + ((float)i / (float)NUM_BINS) * rect.width;
            err_bin_to_marker[i] = (int)errors.size();
            err_marker_counts.push_back(err_bin_counts[i]);
            errors.push_back({ x_pos, rect.y + rect.height * (1.f - (float)err_bin_counts[i] / max_err) });
        }
    }
}

void Graph::set_error(vector<float>& error_list)
{
    raw_errors = error_list;
    has_errors = true;
    build_errors(raw_errors);
}

void Graph::clear_hover()
{
    show_hint = false;
    errors_hint = 0;
    error_index = -1;
}

void Graph::update()
{
    show_hint = false;
    const float min_dist = 12;          // 2D radius for selecting markers away from curves
    const float direct_marker_dist = 6; // visible half-extent of the drawn 4x12 rotated 'x' marker
    bool near_curve = false;

    if (CheckCollisionPointRec(mouse, rect) && mouse_focus && !LUTy[NORMAL].empty() && !LUTy[RAW].empty())
    {
        int mx = (int)round(mouse.x);
        if (LUTy[NORMAL].contains(mx) && LUTy[RAW].contains(mx))
        {
            float normal_y = LUTy[NORMAL][mx];
            float instant_y = LUTy[RAW][mx];
            float min_dy = min(abs(mouse.y - normal_y), abs(mouse.y - instant_y));
            if (pb_line_visible && pb_LUTy.contains(mx))
                min_dy = min(min_dy, abs(mouse.y - pb_LUTy[mx]));
            near_curve = (min_dy <= rect.height * 0.2f);
            float closest_err_d2 = FLT_MAX;
            for (auto& [x_p, y_p] : errors)
            {
                float dx = x_p - mouse.x;
                float dy = y_p - mouse.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < closest_err_d2)
                    closest_err_d2 = d2;
            }
            if (near_curve || (closest_err_d2 <= min_dist * min_dist))  // if close to curve or error point
                show_hint = true;
        }
    }
        
    errors_hint = 0;
    error_index = -1;  // reset to nothing
    if (show_hint)
    {
        set_cursor(MOUSE_CURSOR_POINTING_HAND);
        if (!errors.empty())
        {
            // When hovering a curve, require direct intersection with the visible marker (6px) to override the exact time bin;
            // when hovering away from curves, keep the wider 12px 2D hit radius so isolated markers stay easy to select.
            float hit_radius = near_curve ? direct_marker_dist : min_dist;
            int best_2d_idx = -1;
            float best_2d_dist2 = hit_radius * hit_radius;
            for (int i = 0; i < (int)errors.size(); i++)
            {
                float dx = errors[i].x - mouse.x;
                float dy = errors[i].y - mouse.y;
                float d2 = dx * dx + dy * dy;
                if (d2 <= best_2d_dist2)
                {
                    best_2d_dist2 = d2;
                    best_2d_idx = i;
                }
            }
            if (best_2d_idx != -1)
            {
                errors_hint = err_marker_counts[best_2d_idx];
                error_index = best_2d_idx;
            } else if (!err_bin_counts.empty() && rect.width > 1.f)
            {
                // For curve hover, look up the cursor's exact normalized time bin so resizing never borrows errors from neighboring intervals
                int num_bins = (int)err_bin_counts.size();
                int bin = clamp((int)floorf(((mouse.x - rect.x) / rect.width) * num_bins), 0, num_bins - 1);
                errors_hint = err_bin_counts[bin];
                error_index = err_bin_to_marker[bin];
            }
        }
    }
}

void Graph::draw_hint()
{
    if (!show_hint || !mouse_focus || !CheckCollisionPointRec(mouse, rect)) return;
    int mx = (int)round(mouse.x);
    if (!LUTy[NORMAL].contains(mx) || !LUTy[RAW].contains(mx)) return;
    float normal_y = LUTy[NORMAL][mx];
    float instant_y = LUTy[RAW][mx];
    string time_str = convertSeconds(1 + (time - 1) * (mouse.x - rect.x) / rect.width, time);
    if (time < 60)
        time_str = TextFormat("%.1f", 1 + (time - 1) * (mouse.x - rect.x) / rect.width);
    string wpm_str = t_s((int)round(pos_to_value(normal_y, max_v)));
    string instant_str = t_s((int)round(pos_to_value(instant_y, max_v)));
    string error_str = t_s(errors_hint);
    bool show_pb_row = pb_line_visible && pb_LUTy.contains(mx);
    string pb_str = show_pb_row ? t_s((int)round(pos_to_value(pb_LUTy[mx], max_v))) : "";
    float hint_fs = font_measure.small();
    float time_h = MeasureTextEx(time_str, hint_fs).y, normal_h = MeasureTextEx(wpm_str, hint_fs).y, instant_h = MeasureTextEx(instant_str, hint_fs).y, error_h = MeasureTextEx(error_str, hint_fs).y;
    float pb_h = show_pb_row ? MeasureTextEx(pb_str, hint_fs).y : 0.f;
    
    float text_max_w = max({ MeasureTextEx("wpm  " + wpm_str, hint_fs).x, MeasureTextEx("raw  " + instant_str, hint_fs).x, MeasureTextEx("errors  " + error_str, hint_fs).x });
    if (show_pb_row)
        text_max_w = max(text_max_w, MeasureTextEx("pb  " + pb_str, hint_fs).x);
    float padding = 0.25f * MeasureTextEx("I", hint_fs).y;
    float box_height = 6 * padding + time_h + normal_h + instant_h + error_h + (show_pb_row ? (pb_h + padding) : 0.f);
    float square_len = MeasureTextEx("1", hint_fs).y;
    float space_w = MeasureTextEx(" ", hint_fs).x;

    Vector2 hint_offset;
    float offset_amt = 2 * padding;
    Rectangle hint_box = { 0, 0, text_max_w + 4 * padding + square_len + space_w, box_height};
    if (ceil(mouse.x - hint_box.width - offset_amt) >= rect.x)  // if box right align fits
    {
        hint_offset = { -offset_amt, offset_amt };
        if (normal_y - hint_box.height + hint_offset.y < rect.y) // top-right corner
        {
            hint_box.x = mouse.x - hint_box.width + hint_offset.x, hint_box.y = normal_y + hint_offset.y;
        } else // bottom_right corner
        {
            hint_offset = { -offset_amt, -offset_amt };
            hint_box.x = mouse.x - hint_box.width + hint_offset.x, hint_box.y = normal_y - hint_box.height + hint_offset.y;
        }
    } else
    {
        hint_offset = { offset_amt, offset_amt };
        if (normal_y - hint_box.height + hint_offset.y < rect.y) // top-left corner
        {
            hint_box.x = mouse.x + hint_offset.x, hint_box.y = normal_y + hint_offset.y;
        } else // bottom_left corner
        {
            hint_offset = { offset_amt, -offset_amt };
            hint_box.x = mouse.x + hint_offset.x, hint_box.y = normal_y - hint_box.height + hint_offset.y;
        }
    }

    hint_box.x = clamp(hint_box.x, 4.f, max(4.f, (float)gameScreenWidth - hint_box.width - 4.f));
    hint_box.y = clamp(hint_box.y, 4.f, max(4.f, (float)gameScreenHeight - hint_box.height - 4.f));

    DrawRectangleRounded(hint_box, 0.1f, 7, rgba(15, 15, 15, 0.95f));
    float ypos = padding;
    DrawTextAlign(time_str, hint_box.x + 2 * padding, hint_box.y + ypos, hint_fs, WHITE), ypos += time_h;
    ypos += padding;

    DrawRectangle(hint_box.x + 2 * padding, hint_box.y + ypos, square_len, square_len, theme.main);
    DrawTextAlign("wpm", hint_box.x + 2 * padding + square_len + space_w, hint_box.y + ypos, hint_fs, WHITE);
    DrawTextAlign(wpm_str, hint_box.x + hint_box.width - 2 * padding, hint_box.y + ypos, hint_fs, WHITE, RIGHT);
    ypos += normal_h + padding;

    if (show_pb_row)
    {
        DrawRectangle(hint_box.x + 2 * padding, hint_box.y + ypos, square_len, square_len, ColorNewAlpha(theme.text, 180));
        DrawTextAlign("pb", hint_box.x + 2 * padding + square_len + space_w, hint_box.y + ypos, hint_fs, WHITE);
        DrawTextAlign(pb_str, hint_box.x + hint_box.width - 2 * padding, hint_box.y + ypos, hint_fs, WHITE, RIGHT);
        ypos += pb_h + padding;
    }
    
    DrawRectangle(hint_box.x + 2 * padding, hint_box.y + ypos, square_len, square_len, theme.sub);
    DrawTextAlign("raw", hint_box.x + 2*padding + square_len + space_w, hint_box.y + ypos, hint_fs, WHITE);
    DrawTextAlign(instant_str, hint_box.x + hint_box.width - 2 * padding, hint_box.y + ypos, hint_fs, WHITE, RIGHT);
    ypos += instant_h + padding;
    
    DrawRectangle(hint_box.x + 2 * padding, hint_box.y + ypos, square_len, square_len, theme.error);
    DrawTextAlign("errors", hint_box.x + 2*padding + square_len + space_w, hint_box.y + ypos, hint_fs, WHITE);
    DrawTextAlign(error_str, hint_box.x + hint_box.width - 2 * padding, hint_box.y + ypos, hint_fs, WHITE, RIGHT);
}

void Graph::draw()
{
    bool too_dark = luma(theme.background) < 40;
    Color line_col = too_dark ? rgba(255, 255, 255, 0.3) : rgba(0, 0, 0, 0.3);

    // Draw outer 1px border as integer-aligned 1px quads so 4x MSAA keeps all 4 edges razor sharp
    DrawRectangleRec({ rect.x, rect.y, rect.width, 1.f }, line_col);
    DrawRectangleRec({ rect.x, rect.y + rect.height - 1.f, rect.width, 1.f }, line_col);
    DrawRectangleRec({ rect.x, rect.y + 1.f, 1.f, max(0.f, rect.height - 2.f) }, line_col);
    DrawRectangleRec({ rect.x + rect.width - 1.f, rect.y + 1.f, 1.f, max(0.f, rect.height - 2.f) }, line_col);

    float grid_font_sz = font_measure.small();
    // DRAW y-grid using exact integer tick steps (prevents float drift, duplicate 0s, and dropped top ticks)
    if (grid_y_step > 0 && max_v > 0.f)
    {
        for (int step = 0; (float)(step * grid_y_step) <= max_v + 1e-4f; step++)
        {
            int y_v = step * grid_y_step;
            float y = rect.y + rect.height * (1.f - (float)y_v / max_v);
            float py = floorf(y);
            if (py > rect.y && py < rect.y + rect.height - 1.f)
                DrawRectangleRec({ rect.x + 1.f, py, max(0.f, rect.width - 2.f), 1.f }, line_col);
            DrawTextAlign(t_s(y_v), rect.x - 10, y, grid_font_sz, theme.sub, RIGHT, CENTER);
        }
    }

    int err_steps = (max_err <= 9) ? max(1, max_err) : 10;
    float err_font_sz = grid_font_sz;
    float err_avail_w = (float)gameScreenWidth - (rect.x + rect.width + 14.f);
    if (err_avail_w > 8.f && MeasureTextEx(t_s(max_err), err_font_sz).x > err_avail_w)
        err_font_sz = MeasureFontSize(t_s(max_err), err_avail_w, font_measure.small_height);
    for (int i = 0; i <= err_steps; i++)
    {
        float frac = (float)i / (float)err_steps;
        float y = rect.y + rect.height * (1.f - frac);
        int y_v = (int)roundf(max_err * frac);
        DrawTextAlign(t_s(y_v), rect.x + rect.width + 10, y, err_font_sz, theme.sub, LEFT, CENTER);
    }

    // Draw x-axis (scale sec_gap using widest-digit sample so proportional fonts never overlap)
    int sec_gap = max(1, (int)round(time / 15.f));
    string wide_sample(max((size_t)1, t_s((int)time).size()), '8');
    float max_label_w = MeasureTextEx(wide_sample, grid_font_sz).x + 12.f;
    float time_span = max(1.f, time - 1.f);
    if (rect.width > 1.f && max_label_w > 1.f)
    {
        int min_gap_for_width = (int)ceilf(max_label_w * time_span / rect.width);
        sec_gap = max(sec_gap, max(1, min_gap_for_width));
    }
    float x_gap = rect.width * (sec_gap / time_span);
    if (x_gap > 1.f)
    {
        int sec = 1;
        for (float x = rect.x; x <= rect.x + rect.width + 0.5f; x += x_gap)
        {
            float px = floorf(x);
            if (px > rect.x && px < rect.x + rect.width - 1.f)
                DrawRectangleRec({ px, rect.y + 1.f, 1.f, max(0.f, rect.height - 2.f) }, line_col);
            DrawTextAlign(t_s(min((int)time, sec)), x, rect.y + rect.height + 10, grid_font_sz, theme.sub, CENTER, TOP);
            sec += sec_gap;
        }
    }

    // RAW curve polygon
    for (vector<Vector2>& segment : draw_segments)
        DrawTriangleFan(&segment[0], segment.size(), too_dark ? rgba(255, 255, 255, 0.07) : rgba(0, 0, 0, 0.15));

    // Analytical curve-only AA for RAW, optional PB history curve, and NORMAL curves (leaves 1px grid lines crisp)
    Color pb_curve_col = ColorNewAlpha(theme.text, 165);
    bool has_pb_curve = pb_line_visible && pb_draw_points.size() >= 4;
    if (curve_shader_ready)
    {
        BeginShaderMode(curve_shader);
        draw_aa_ribbon(draw_points[RAW], theme.sub);
        if (has_pb_curve)
            draw_aa_ribbon(pb_draw_points, pb_curve_col);
        draw_aa_ribbon(draw_points[NORMAL], theme.main);
        EndShaderMode();
    } else
    {
        if (draw_points[RAW].size() >= 3)
            DrawTriangleStrip(&draw_points[RAW][0], draw_points[RAW].size(), theme.sub);
        if (has_pb_curve)
            DrawTriangleStrip(&pb_draw_points[0], pb_draw_points.size(), pb_curve_col);
        if (draw_points[NORMAL].size() >= 3)
            DrawTriangleStrip(&draw_points[NORMAL][0], draw_points[NORMAL].size(), theme.main);
    }

    // Optional Personal Best reference:
    // - When PB's actual second-by-second curve is drawn, keep the graph clean (no middle floating box; just a subtle inline label at the curve end)
    // - Fallback horizontal dashed line + compact Monkeytype-style pill only when no PB curve exists (e.g. >120s tests)
    if (pb_line_visible && pb_wpm > 0.f && max_v > 0.f && pb_wpm <= max_v + 1e-3f)
    {
        float pb_y = floorf(rect.y + rect.height * (1.f - pb_wpm / max_v));
        pb_y = clamp(pb_y, rect.y + 1.f, rect.y + rect.height - 2.f);
        if (has_pb_curve)
        {
            string pb_tag = TextFormat("pb %.0f", roundf(pb_wpm));
            float pb_fs = max(14.f, font_measure.small() * 0.9f);
            float tag_y = clamp(pb_y - 10.f, rect.y + 10.f, max(rect.y + 10.f, rect.y + rect.height - 14.f));
            DrawTextAlign(pb_tag, rect.x + rect.width - 8.f, tag_y, pb_fs, ColorNewAlpha(theme.text, 175), RIGHT, CENTER);
        } else
        {
            Color pb_dash_col = ColorNewAlpha(theme.sub, 120);
            constexpr float dash_w = 10.f, gap_w = 6.f;
            for (float dx = rect.x + 2.f; dx < rect.x + rect.width - 2.f; dx += dash_w + gap_w)
            {
                float seg_w = min(dash_w, (rect.x + rect.width - 2.f) - dx);
                if (seg_w > 0.f)
                    DrawRectangleRec({ dx, pb_y, seg_w, 1.f }, pb_dash_col);
            }

            string pb_label = TextFormat("PB: %.1f", pb_wpm);
            float pb_fs = max(14.f, font_measure.small() * 0.88f);
            Vector2 lbl_dim = MeasureTextEx(pb_label, pb_fs);
            float pill_w = lbl_dim.x + 14.f;
            float pill_h = lbl_dim.y + 4.f;
            float pill_x = rect.x + (rect.width - pill_w) * 0.5f;
            float pill_y = clamp(pb_y - pill_h * 0.5f, rect.y + 4.f, max(rect.y + 4.f, rect.y + rect.height - pill_h - 4.f));
            DrawRectangleRounded({ pill_x, pill_y, pill_w, pill_h }, 0.35f, 4, theme.sub);
            DrawTextAlign(pb_label, pill_x + pill_w * 0.5f, pill_y + pill_h * 0.5f, pb_fs, theme.background, CENTER, CENTER);
        }
    }

    const bool hover_active = show_hint && mouse_focus && CheckCollisionPointRec(mouse, rect);
    // Draw circle points
    if (hover_active)
    {
        int mx = (int)round(mouse.x);
        if (LUTy[RAW].contains(mx))
            DrawCircle(mouse.x, LUTy[RAW][mx], 5, theme.sub);
        if (pb_line_visible && pb_LUTy.contains(mx))
            DrawCircleLines((int)roundf(mouse.x), (int)roundf(pb_LUTy[mx]), 5.f, theme.text);
        if (LUTy[NORMAL].contains(mx))
            DrawCircle(mouse.x, LUTy[NORMAL][mx], 5, theme.main);
    }
    // error points 
    for (int i = 0; i < (int)errors.size(); i++)
    {
        float stroke = 4.f;
        Color col = ColorNewAlpha(theme.error, 0.7f * 255);
        if (i == error_index && hover_active)
        {
            stroke += sinf((float)(GetTime() * 2.0 * PI));
            col.a = 255;
        }
        
        DrawRectanglePro({ errors[i].x, errors[i].y, stroke, 3 * stroke }, { stroke * 0.5f, 3 * stroke * 0.5f }, 45, col);
        DrawRectanglePro({ errors[i].x, errors[i].y, stroke, 3 * stroke }, { stroke * 0.5f, 3 * stroke * 0.5f }, 45 + 90, col);
    }
}

void Graph::set_time(float t)
{
    time = t;
}

float Graph::get_width()
{
    return rect.width;
}

float Graph::pos_to_value(float position, float max_val)
{
    return max_val * ((rect.y + rect.height) - position) / rect.height;
}

void draw_aa_curve_ribbon(const vector<Vector2>& pts, float thick, Color color, bool smooth_cubic, Rectangle clip_bounds)
{
    if (pts.size() < 2) return;

    vector<Vector2> centerline;
    PiecewiseCubic curve(curve_segments(pts.size()));
    if (smooth_cubic && pts.size() >= 3)
    {
        vector<Vector2> mutable_pts = pts;
        curve.Interpolate(mutable_pts);
        centerline = curve.GetDrawingPoints();
        for (auto& p : centerline)
        {
            p.x = clamp(p.x, clip_bounds.x, clip_bounds.x + clip_bounds.width);
            p.y = clamp(p.y, clip_bounds.y, clip_bounds.y + clip_bounds.height);
        }
    } else
    {
        centerline = pts;
    }

    const float ribbon_thick = curve_shader_ready ? (thick + 1.0f) : thick;
    vector<Vector2> strip = curve.applyThickness(centerline, ribbon_thick);
    if (strip.size() < 4) return;

    if (curve_shader_ready)
    {
        BeginShaderMode(curve_shader);
        draw_aa_ribbon(strip, color);
        EndShaderMode();
    } else
    {
        DrawTriangleStrip(&strip[0], (int)strip.size(), color);
    }
}
