#include "ThemeToggle.h"

const int THEME_PER_ROW = 4;

ThemeToggle::ThemeToggle(float x, float y, float w, float h, string init_theme) : ToggleGroup(x, y, h, 0, {"anything"}, true), item_h(h)
{
    tot_width = w;
    text.clear();
    for (auto& [key, value] : theme_map) text.push_back(key);
    sort(text.begin(), text.end());
    selected = text.empty() ? -1 : 0;
    for (int i = 0; i < (int)text.size(); i++)
    {
        if (text[i] == init_theme) selected = i;
    }
    font_size = MeasureFontSize("A", INT_MAX, h/1.5f);

    hitbox.clear();
    for (int i = 0; i < text.size(); i++)
        hitbox.push_back({ 0, 0, 0, h });
    hover.assign(hitbox.size(), false);

    padding = h / 5;
    layout_items();
}

void ThemeToggle::layout_items()
{
    layout_grid(tot_width, item_h, THEME_PER_ROW, cols);
}

void ThemeToggle::set_width(float w)
{
    tot_width = max(120.f, w);
    layout_items();
}

void ThemeToggle::draw()
{
    const float stroke_w = 3.f;
    Rectangle active_bounds = has_custom_bounds ? bounds : Rectangle{ 0, 0, (float)gameScreenWidth, (float)gameScreenHeight };
    Rectangle vis_bounds = { active_bounds.x - 40.f, active_bounds.y - 30.f, active_bounds.width + 80.f, active_bounds.height + 60.f };

    int hover_idx = -1;
    vector<int> index_order = build_grid_draw_order(vis_bounds, hover_idx);

    for (int i : index_order)
    {
        Color rect_col, text_col;
        rect_col = theme_map[text[i]].background;
        text_col = theme_map[text[i]].main;

        bool pressed = (i == selected && pressWatch.s() < TOGGLE_DELAY);

        // 8 * border for width so that width is extra elongated (makes it easy to see if selected/hover)
        float border = (i == selected || hover[i]) ? (stroke_w) : 0;
        DrawRectangleRoundedAlign(hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, hitbox[i].width + 8 * border + 2 * pressed, hitbox[i].height + 2 * border + 2 * pressed, 0.4f, 5, rect_col, CENTER, CENTER);
        float draw_fs = font_size;
        if (MeasureTextEx(text[i], draw_fs).x > hitbox[i].width * 0.85f)
            draw_fs = MeasureFontSize(text[i], max(10.f, hitbox[i].width * 0.85f), hitbox[i].height * 0.75f);

        if (i == selected)
        {
            DrawRectangleRoundedLinesAlign(hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, hitbox[i].width + 8 * border + 2 * pressed, hitbox[i].height + 2 * border + 2 * pressed, 0.4f, 5, stroke_w, text_col, CENTER, CENTER);
            // Draw preview caret (1 Hz blink regardless of refresh rate)
            if (((int)floor(GetTime() * 2.0)) & 1)
            {
                float cursor_h = MeasureTextEx("|", draw_fs).y;
                DrawRectangleRounded(Rectangle(hitbox[i].x + 0.5f * (hitbox[i].width + MeasureTextEx(text[i], draw_fs).x), hitbox[i].y + 0.5f * (hitbox[i].height - cursor_h), 3, cursor_h), 0.8f, 4, theme_map[text[i]].caret);
            }
        }
        if (i == selected || i == hover_idx)
        {
            float right_x = hitbox[i].x + hitbox[i].width + 4 * border + pressed;
            // Draw 3 preview squares
            constexpr float rect_w = 21, rect_pad = rect_w / 3;
            DrawRectangleRoundedAlign(right_x - rect_pad, hitbox[i].y + hitbox[i].height * 0.5f, rect_w, rect_w, 0.4f, 4, theme_map[text[i]].text, RIGHT, CENTER);
            DrawRectangleRoundedAlign(right_x - rect_w - 2*rect_pad, hitbox[i].y + hitbox[i].height * 0.5f, rect_w, rect_w, 0.4f, 4, theme_map[text[i]].sub, RIGHT, CENTER);
            DrawRectangleRoundedAlign(right_x - 2*rect_w - 3*rect_pad, hitbox[i].y + hitbox[i].height * 0.5f, rect_w, rect_w, 0.4f, 4, theme_map[text[i]].main, RIGHT, CENTER);
        }
        DrawTextAlign(text[i], hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, draw_fs, text_col, CENTER, CENTER);
    }
}

void ThemeToggle::update()
{
    ToggleGroup::update();
    if (was_pressed() && selected >= 0 && selected < (int)text.size())
    {
        init_theme(text[selected]);
    }
}

Rectangle ThemeToggle::bounding_box()
{
    return Rectangle(corner.x, corner.y, tot_width, get_height());
}

string ThemeToggle::get_selected()
{
    if (text.empty() || selected < 0 || selected >= (int)text.size())
        return "";
    return text[selected];
}

float ThemeToggle::get_width()
{
    return tot_width;
}

float ThemeToggle::get_height()
{
    if (hitbox.empty()) return 0.f;
    float h = hitbox[0].height;
    float pad = h / 5;
    int tot_rows = ceil_div((int)hitbox.size(), cols);
    return tot_rows * h + (tot_rows + 1) * pad;
}
