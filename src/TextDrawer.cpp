#include "globals.h"
#include "TextDrawer.h"
#include "WpmLogger.h"
#include "Settings.h"

static float compute_side_padding()
{
    constexpr float max_line_width = 1520.f; // matches 1920 - 2*200
    float min_side_pad = clamp(gameScreenWidth * 0.1f, 30.f, 200.f);
    float avail_width = max(200.f, gameScreenWidth - 2.f * min_side_pad);
    float line_width = min(avail_width, max_line_width);
    return max(20.f, (gameScreenWidth - line_width) * 0.5f);
}

TextDrawer::TextDrawer() { }

TextDrawer::TextDrawer(string font_path, float fontSize, float font_spacing) 
{
    font = load_font("fonts/" + font_path);
    spacing = font_spacing;
    font_size = fontSize;
    offset = offset_x = offset_vel = vel_target = 0;
    // calculating char dimensions
    for (char c = ' '; c <= '~'; c++)
    {
        string str(1, c);
        char_dimension[c] = MeasureTextEx(font, str.c_str(), font_size, font_size / spacing);
    }
    cursor_h = char_dimension['I'].y;
    relayout();
}

TextDrawer::TextDrawer(Font draw_font, float fontSize, float spacing)
{
    font = draw_font;
    this->spacing = font_spacing;
    font_size = fontSize;
    offset = offset_x = offset_vel = vel_target = 0;
    float spacing_x = MeasureTextEx("ab", font_size).x - MeasureTextEx("b", font_size).x - MeasureTextEx("a", font_size).x;
    // calculating char dimensions
    for (char c = ' '; c <= '~'; c++)
    {
        string str(1, c);
        char_dimension[c] = MeasureTextEx(str, font_size);
        char_dimension[c].x += spacing_x;
    }
    cursor_h = char_dimension['I'].y;
    relayout();
}

void TextDrawer::relayout()
{
    padding = compute_side_padding();
    center = gameScreenWidth * 0.5f;
    bottom_y = (gameScreenHeight + cursor_h) * 0.5f;
    top_y = bottom_y - cursor_h;
    if (!is_tape_mode)
        top_y -= 1.5f * char_dimension['I'].y;

    newlines.clear();
    newlines.push_back(-1);  // before first char
    if (!is_tape_mode && (!char_status.empty() || !generated_chars.empty()))
    {
        while (true)
        {
            int fp = next_foldpoint();
            if (fp <= newlines.back() + 1)
                break;
            if ((int)char_status.size() - 1 >= fp)
            {
                newlines.push_back(fp - 1);
            } else
            {
                break;
            }
        }
    }
    cursor_pos = { -1, -1 };
}

int TextDrawer::next_foldpoint()
{
    // Draw current row
    float x_pos = padding;
    const int row_start = newlines.back() + 1;
    int prev_space = newlines.back();
    for (int i = row_start; i < (int)char_status.size(); i++)
    {
        string char_str(1, char_status[i].second);
        if (char_str == " " && i == row_start)
            continue;  // Leading fold space is not drawn and cannot be folded onto again
        Vector2 dimension = char_dimension[char_status[i].second];
        // check remaining 
        float remain = gameScreenWidth - padding - (x_pos + dimension.x);
        if (remain < 0 && char_str != " ")  // need to fold 
        {
            if (prev_space > row_start)
                return prev_space;
            return max(row_start + 1, i);
        }
        if (char_str == " ") prev_space = i;
        x_pos += dimension.x;
    }

    int extra_i = 1;
    // search in future
    for (int i = empty_i; i < (int)generated_chars.size(); i++)
    {
        int abs_idx = (int)char_status.size() - 1 + extra_i;
        string char_str(1, generated_chars[i]);
        if (char_str == " " && abs_idx == row_start)
        {
            extra_i++;
            continue;
        }
        Vector2 dimension = char_dimension[generated_chars[i]];
        // check remaining 
        float remain = gameScreenWidth - padding - (x_pos + dimension.x);
        if (remain < 0 && char_str != " ")  // need to fold 
        {
            if (prev_space > row_start)
                return prev_space;
            return max(row_start + 1, abs_idx);
        }
        if (char_str == " ") prev_space = abs_idx;
        x_pos += dimension.x;
        extra_i++;
    }
    return (int)char_status.size() + max(0, (int)generated_chars.size() - empty_i);
}

void TextDrawer::draw()
{
    const float dt = frame_dt();
    constexpr float accel_factor_60hz = 0.3f;
    const float smooth_alpha = exp_lerp_alpha(accel_factor_60hz, dt);

    // Fixed-timestep (240 Hz) coupled tape-scroll simulation + interpolation so trajectory is identical from 20 FPS to 360 FPS
    constexpr float SIM_DT = 1.f / 240.f;
    const float sim_vel_alpha = exp_lerp_alpha(accel_factor_60hz, SIM_DT);
    float wpm = 0.8f * max(80.f, wpm_logger.raw_wpm());
    float secperchar = 1.0f / (wpm * 5.0f / 60.0f);  // predicted seconds to type a char
    float tau_fwd = max(1.f / 60.f, secperchar);
    float tau_back = max(1.f / 60.f, secperchar / 3.f);

    sim_accum = min(sim_accum + dt, SIM_DT * 16.f);
    while (sim_accum >= SIM_DT)
    {
        prev_offset_x = offset_x;
        vel_target = offset_x / ((offset_x >= 0.f) ? tau_fwd : tau_back);
        offset_vel += (vel_target - offset_vel) * sim_vel_alpha;
        offset_x -= offset_vel * SIM_DT;
        if (fabsf(offset_x) < 0.01f && fabsf(offset_vel) < 0.5f)
        {
            offset_x = 0.f;
            prev_offset_x = 0.f;
            offset_vel = 0.f;
        }
        sim_accum -= SIM_DT;
    }
    float interp = clamp(sim_accum / SIM_DT, 0.f, 1.f);
    offset = prev_offset_x + (offset_x - prev_offset_x) * interp;
    
    if (is_tape_mode)
    {
        float left_most = center + offset;
        const float a_offset = 100;
        const float fall_off = max(1.f, padding);
        Color col;
        for (int i = char_status.size() - 1; i >= 0 && left_most >= 0; i--)
        {
            string char_str(1, char_status[i].second);
            Vector2 dimension = char_dimension[char_status[i].second];
            left_most -= dimension.x;

            if (left_most > center || char_status[i].first == MISSING)
                col = theme.sub;
            else if (char_status[i].first == CORRECT)
                col = theme.text;
            else if (char_status[i].first == INCORRECT)
                col = theme.error;
            else  // extra word 
                col = theme.error_extra;
            if (left_most < fall_off)
            {
                float d = max(0.f, left_most);
                col.a = a_offset * (d * d / (fall_off * fall_off));
            }

            if (char_str != " ")
                DrawTextEx(font, char_str, { left_most, bottom_y - dimension.y }, font_size, font_size / spacing, col, 1.0f);
            if (char_status[i].first == MISSING)
            {
                DrawLineEx({ left_most, bottom_y }, { left_most + dimension.x, bottom_y }, 2, theme.error);
            }
        }
        float right_most = center + offset;
        for (int i = empty_i; i < generated_chars.size() && right_most <= gameScreenWidth + 2 * char_dimension['w'].x; i++)
        {
            string char_str(1, generated_chars[i]);
            Vector2 dimension = char_dimension[generated_chars[i]];
            float dist_edge = gameScreenWidth - (right_most + dimension.x);
            col = theme.sub; 
            if (dist_edge < fall_off)
            {
                float d = max(0.f, dist_edge);
                col.a = a_offset * (d * d / (fall_off * fall_off));
            }
            if (char_str != " ")
                DrawTextEx(font, char_str, { right_most, bottom_y - dimension.y }, font_size, font_size / spacing, col, 1.0f);
            right_most += dimension.x;
        }
        cursor_pos = cursor_target = { center, bottom_y - cursor_h };

    } else
    {
        // check if past foldpoint (deletions) — use while because Backspace can delete a multi-row skipped word at once
        while (newlines.size() > 1 && (int)char_status.size() - 1 <= newlines.back())
        {
            newlines.pop_back();
        }
        int foldpoint = next_foldpoint();
        // calculate next foldpoint — use while so skipping a multi-row word folds cleanly in one frame
        while ((int)char_status.size() - 1 >= foldpoint && foldpoint > newlines.back() + 1)
        {
            newlines.push_back(foldpoint - 1);  // newline is right before foldpoint
            foldpoint = next_foldpoint();
        }

        float current_bottom = bottom_y - 1.5f * char_dimension['I'].y;
        bool first_row = newlines.size() < 2;
        // draw previous row
        if (!first_row)
        {
            Color col;
            float x_pos = padding;
            for (int i = newlines[newlines.size() - 2] + 1; i <= newlines[newlines.size() - 1]; i++)
            {
                string char_str(1, char_status[i].second);
                Vector2 dimension = char_dimension[char_status[i].second];
                if (char_status[i].first == MISSING)
                    col = theme.sub;
                else if (char_status[i].first == CORRECT)
                    col = theme.text;
                else if (char_status[i].first == INCORRECT)
                    col = theme.error;
                else  // extra word 
                    col = theme.error_extra;

                if (char_str != " ")
                    DrawTextAlign(char_status[i].second, x_pos, current_bottom, font_size, col, LEFT, BOTTOM);
                if (char_status[i].first == MISSING)
                {
                    DrawLineEx({ x_pos, current_bottom }, { x_pos + dimension.x, current_bottom }, 2, theme.error);
                }
                if (!(char_str == " " && i == newlines[newlines.size() - 2] + 1))  // do not draw first space
                    x_pos += dimension.x;
            }
        } 

        // Draw current row
        if (!first_row)
            current_bottom = bottom_y;
        Color col;
        float x_pos = padding;
        for (int i = newlines.back() + 1; i < char_status.size(); i++)
        {
            string char_str(1, char_status[i].second);
            Vector2 dimension = char_dimension[char_status[i].second];

            if (char_status[i].first == MISSING)
                col = theme.sub;
            else if (char_status[i].first == CORRECT)
                col = theme.text;
            else if (char_status[i].first == INCORRECT)
                col = theme.error;
            else  // extra word 
                col = theme.error_extra;

            if (char_str != " ")
                DrawTextAlign(char_status[i].second, x_pos, current_bottom, font_size, col, LEFT, BOTTOM);
            if (char_status[i].first == MISSING)
            {
                DrawLineEx({ x_pos, current_bottom }, { x_pos + dimension.x, current_bottom }, 2, theme.error);
            }
            if (!(char_str == " " && i == newlines.back() + 1))  // do not draw if first space
                x_pos += dimension.x;
        }
        cursor_target = { x_pos, current_bottom - cursor_h };
        if (cursor_pos.x == -1)  // not init yet 
            cursor_pos = cursor_target;
        else
            cursor_pos += smooth_alpha * (cursor_target - cursor_pos);
            
        int foldpoint_relative = min((int)generated_chars.size(), max(empty_i, empty_i + foldpoint - ((int)char_status.size())));
        // Draw remaining current row
        for (int i = empty_i; i < foldpoint_relative; i++)
        {
            string char_str(1, generated_chars[i]);
            Vector2 dimension = char_dimension[generated_chars[i]];
            if (char_str != " ")
                DrawTextAlign(char_str, x_pos, current_bottom, font_size, theme.sub, LEFT, BOTTOM);
            x_pos += dimension.x;
        }

        // Draw next row 
        // find endpoint (matching next_foldpoint: ignore leading fold space and fold on overflowing non-space)
        int endpoint = (int)generated_chars.size();
        int prev_space = -1;
        x_pos = padding;
        for (int i = foldpoint_relative; i < (int)generated_chars.size(); i++)
        {
            string char_str(1, generated_chars[i]);
            if (char_str == " " && i == foldpoint_relative)
                continue;
            Vector2 dimension = char_dimension[generated_chars[i]];
            // check remaining 
            float remain = gameScreenWidth - padding - (x_pos + dimension.x);
            if (remain < 0 && char_str != " ")
            {
                endpoint = (prev_space > foldpoint_relative) ? prev_space : max(foldpoint_relative + 1, i);
                break;
            }
            if (char_str == " ")
                prev_space = i;
            x_pos += dimension.x;
        }

        current_bottom = first_row ? bottom_y : bottom_y + 1.5f * char_dimension['I'].y;
        
        x_pos = padding;
        for (int i = foldpoint_relative; i < endpoint; i++)
        {
            string char_str(1, generated_chars[i]);
            Vector2 dimension = char_dimension[generated_chars[i]];
            // check if in padding range
            if (x_pos + dimension.x > gameScreenWidth - padding)
                break;
            if (char_str != " ")
                DrawTextAlign(char_str, x_pos, current_bottom, font_size, theme.sub, LEFT, BOTTOM);
            if (!(char_str == " " && i == foldpoint_relative))  // do not draw if first space
                x_pos += dimension.x;
        }
        // next future row at the beginning of test
        if (first_row && endpoint >= 0 && endpoint < (int)generated_chars.size())
        {
            current_bottom = bottom_y + 1.5f * char_dimension['I'].y;
            int start_point = endpoint;  // start point for next row
            // find endpoint (matching next_foldpoint)
            endpoint = (int)generated_chars.size();
            prev_space = -1;
            x_pos = padding;
            for (int i = start_point; i < (int)generated_chars.size(); i++)
            {
                string char_str(1, generated_chars[i]);
                if (char_str == " " && i == start_point)
                    continue;
                Vector2 dimension = char_dimension[generated_chars[i]];
                // check remaining 
                float remain = gameScreenWidth - padding - (x_pos + dimension.x);
                if (remain < 0 && char_str != " ")
                {
                    endpoint = (prev_space > start_point) ? prev_space : max(start_point + 1, i);
                    break;
                }
                if (char_str == " ")
                    prev_space = i;
                x_pos += dimension.x;
            }
            x_pos = padding;
            for (int i = start_point; i < endpoint; i++)
            {
                string char_str(1, generated_chars[i]);
                Vector2 dimension = char_dimension[generated_chars[i]];
                // check if in padding range
                if (x_pos + dimension.x > gameScreenWidth - padding)
                    break;
                if (char_str != " ")
                    DrawTextAlign(char_str, x_pos, current_bottom, font_size, theme.sub, LEFT, BOTTOM);
                if (!(char_str == " " && i == start_point))  // do not draw if first space
                    x_pos += dimension.x;
            }
        }
    }
}

void TextDrawer::draw_time(string time_text, string wpm_text, float time_percent, float dash_percent, bool left_align)
{
    float text_width = MeasureTextEx(time_text, font_size).x;
    float clock_r = char_dimension['0'].y * 0.4f;

    float info_h = char_dimension['I'].y;
    float info_x = (left_align ? padding + text_width + 2 * clock_r : center), info_y = top_y - 1.5f * info_h;

    // DRAW TIME
    DrawTextAlign(time_text, info_x, info_y, font_size, theme.main, RIGHT, CENTER);

    // DRAW TIME CLOCK
    DrawCircleSector(info_x - text_width - clock_r, info_y, clock_r * 0.86f, 180 - time_percent * 360, 180, theme.main);
    DrawRing(info_x - text_width - clock_r, info_y, clock_r, clock_r * 0.85f, theme.main);

    // DRAW DASHBOARD 
    float dash_x = info_x + char_dimension[' '].x + clock_r;  // center x of dashboard
    DrawRing(dash_x, info_y, clock_r, clock_r * 0.85f, 45, 315, theme.main);
    DrawCircle(dash_x, info_y, clock_r * 0.2f, theme.main);
    const float gap_a = 45;  // 2 * gap_a  = dashboard gap
    float angle = (90 + gap_a) + ((450 - gap_a) - (90 + gap_a)) * dash_percent;
    DrawLineEx({ dash_x - clock_r * 0.4f * cosa(angle), info_y - clock_r * 0.4f * sina(angle) }, { dash_x + clock_r * cosa(angle), info_y + clock_r * sina(angle) }, 2, theme.main);
    // DRAW WPM
    DrawTextAlign(wpm_text, dash_x + clock_r, info_y, font_size, theme.main, LEFT, CENTER);
}

void TextDrawer::draw_caret()
{
    DrawRectangleRounded(Rectangle(cursor_pos.x, cursor_pos.y, 3, cursor_h), 1.f, 4, theme.caret);
}

void TextDrawer::add_offset(float x)
{
    offset_x += x;
    prev_offset_x += x;
}

float TextDrawer::get_top_y()
{
    float bottom = bottom_y;
    if (!is_tape_mode)
    {
        bottom -= 1.5f * char_dimension['I'].y;
    }
    return bottom - cursor_h;
}

float TextDrawer::get_bottom_y()
{
    if (!is_tape_mode)
    {
        return bottom_y + 1.5f * char_dimension['I'].y;
    } else
    {
        return bottom_y;
    }
}
