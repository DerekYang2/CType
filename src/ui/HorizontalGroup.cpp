#include "HorizontalGroup.h"

HorizontalGroup::HorizontalGroup() {}

HorizontalGroup::HorizontalGroup(float cx, float cy, float padding, vector<UIObject*> objects, bool show_rect): objects(objects), cx(cx), cy(cy), padding(padding), base_padding(padding), tot_width(0), max_height(0), tot_height(0), show_rect(show_rect)
{
    layout_children();
}

void HorizontalGroup::refresh_font_metrics()
{
    for (UIObject* obj : objects)
        if (obj != nullptr) obj->refresh_font_metrics();
    layout_children();
}

void HorizontalGroup::layout_children()
{
    tot_width = 0, max_height = 0, tot_height = 0;
    if (objects.empty()) return;

    float objs_width = 0;
    for (UIObject* obj : objects)
    {
        objs_width += obj->get_width();
        max_height = max(max_height, obj->get_height());
    }

    const float min_pad = 6.f;
    if (max_width_limit > 0.f)
    {
        float needed = objs_width + (objects.size() + 1) * base_padding;
        if (needed > max_width_limit)
            padding = clamp((max_width_limit - objs_width) / (float)(objects.size() + 1), min_pad, base_padding);
        else
            padding = base_padding;
    } else
    {
        padding = base_padding;
    }

    float single_row_w = objs_width + (objects.size() + 1) * padding;
    if (max_width_limit <= 0.f || single_row_w <= max_width_limit + 0.5f)
    {
        tot_width = single_row_w;
        tot_height = max_height + padding;
        float x_pos = cx - tot_width * 0.5f + padding;
        for (UIObject* obj : objects)
        {
            obj->set_pos(x_pos, cy - obj->get_height() * 0.5f);
            x_pos += obj->get_width() + padding;
        }
        return;
    }

    // Multi-row wrapped layout when single row exceeds max_width_limit
    padding = min_pad;
    const float row_gap = 6.f;
    const float max_inner_w = max(120.f, max_width_limit - 2.f * padding);

    vector<vector<UIObject*>> rows;
    vector<float> row_widths, row_heights;
    for (UIObject* obj : objects)
    {
        float w = obj->get_width();
        float h = obj->get_height();
        if (rows.empty() || row_widths.back() + padding + w > max_inner_w)
        {
            rows.push_back({ obj });
            row_widths.push_back(w);
            row_heights.push_back(h);
        } else
        {
            rows.back().push_back(obj);
            row_widths.back() += padding + w;
            row_heights.back() = max(row_heights.back(), h);
        }
    }

    float max_row_w = 0.f;
    float sum_row_h = 0.f;
    for (size_t r = 0; r < rows.size(); r++)
    {
        max_row_w = max(max_row_w, row_widths[r]);
        sum_row_h += row_heights[r];
    }
    float content_h = sum_row_h + (rows.size() > 1 ? (rows.size() - 1) * row_gap : 0.f);
    tot_width = max_row_w + 2.f * padding;
    tot_height = content_h + 2.f * padding;

    float y_pos = cy - content_h * 0.5f;
    for (size_t r = 0; r < rows.size(); r++)
    {
        float x_pos = cx - row_widths[r] * 0.5f;
        for (UIObject* obj : rows[r])
        {
            obj->set_pos(x_pos, y_pos + (row_heights[r] - obj->get_height()) * 0.5f);
            x_pos += obj->get_width() + padding;
        }
        y_pos += row_heights[r] + row_gap;
    }
}

void HorizontalGroup::update()
{
    for (UIObject* obj : objects)
    {
        obj->update();
    }
}

void HorizontalGroup::draw()
{
    if (show_rect)
        DrawRectangleRoundedAlign(cx, cy, tot_width, tot_height, 0.3f, roundedSegments(tot_height), theme.sub_alt, CENTER, CENTER);
    for (UIObject* obj : objects)
    {
        obj->draw();
    }
}

void HorizontalGroup::draw_hint()
{
    for (UIObject* obj : objects)
    {
        obj->draw_hint();
    }
}

void HorizontalGroup::set_pos(float x, float y)
{
    cx = x + 0.5f * get_width(), cy = y + 0.5f * get_height();
    layout_children();
}

void HorizontalGroup::set_center(float new_cx, float new_cy)
{
    cx = new_cx;
    cy = new_cy;
    layout_children();
}

void HorizontalGroup::set_max_width(float max_w)
{
    max_width_limit = max(120.f, max_w);
    layout_children();
}

float HorizontalGroup::get_width()
{
    return tot_width;
}

float HorizontalGroup::get_height()
{
    return tot_height;
}
