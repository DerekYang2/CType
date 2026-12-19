#include "TextPanelV.h"

TextPanelV::TextPanelV(float x, float y, float w, float h) : fixed_height(true), x(x), y(y), w(w), h(h), base_x(x), base_y(y), gap(0)
{
}

TextPanelV::TextPanelV(float x, float y, float w, float h, vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, bool value_priority) : stored_value_priority(value_priority), fixed_height(true), x(x), y(y), w(w), h(h), base_x(x), base_y(y), gap(0)
{
    labels = labels_list, values = values_list;
    assert(labels_list.size() == values_list.size());
    rebuild();
}

TextPanelV::TextPanelV(float x, float y, float w, vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, bool value_priority) : stored_value_priority(value_priority), fixed_height(false), x(x), y(y), w(w), h(0), base_x(x), base_y(y), gap(0)
{
    assert(labels_list.size() == values_list.size());
    labels = labels_list, values = values_list;
    rebuild();
}

void TextPanelV::apply_positions()
{
    x = base_x + offset_x;
    y = base_y + offset_y;
    float y_pos = y;
    for (int i = 0; i < (int)label_text.size() && i < (int)value_text.size(); i++)
    {
        label_text[i].set_pos(x, y_pos);
        y_pos += label_text[i].get_height();
        value_text[i].set_pos(x, y_pos);
        y_pos += value_text[i].get_height() + gap;
    }
}

void TextPanelV::rebuild()
{
    label_text.clear(), value_text.clear();
    if (labels.empty()) return;

    float tot_height = 0;
    for (int i = 0; i < labels.size(); i++)
    {
        label_text.push_back(Textbox(0, 0, w, INT_MAX, labels[i].first, labels[i].second, "sub", true));
        tot_height += label_text.back().get_height();
    }
    for (int i = 0; i < values.size(); i++)
    {
        string hint_str = (i < (int)stored_hints.size()) ? stored_hints[i] : "";
        value_text.push_back(Textbox(0, 0, w, INT_MAX, values[i].first, values[i].second, stored_value_priority ? "main" : "text", true, hint_str));
        tot_height += value_text.back().get_height();
    }

    if (fixed_height)
    {
        gap = (labels.size() > 1) ? max(4.f, (h - tot_height) / (labels.size() - 1)) : 0.f;
    } else
    {
        gap = font_measure.title_height;
        h = tot_height + gap * ((int)labels.size() - 1);
    }

    apply_positions();
}

void TextPanelV::init(vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, vector<string> hints, bool value_priority)
{
    labels = labels_list, values = values_list;
    stored_hints = hints;
    stored_value_priority = value_priority;
    assert(labels_list.size() == values_list.size());
    rebuild();
}

void TextPanelV::refresh_font_metrics()
{
    rebuild();
}

void TextPanelV::update()
{
    for (auto & textbox : label_text)
    {
        textbox.update();
    }
    for (auto & textbox : value_text)
    {
        textbox.update();
    }
}

void TextPanelV::draw()
{
    for (int i = 0; i < labels.size(); i++)
    {
        label_text[i].draw();
        value_text[i].draw();
    }
}

void TextPanelV::draw_hint()
{
    for (int i = 0; i < labels.size(); i++)
    {
        label_text[i].draw_hint();
        value_text[i].draw_hint();
    }
}

void TextPanelV::set_pos(float x2, float y2)
{
    base_x = x2;
    base_y = y2;
    apply_positions();
}

void TextPanelV::set_offset(float dx, float dy)
{
    offset_x = dx;
    offset_y = dy;
    apply_positions();
}

void TextPanelV::set_rect(float x2, float y2, float w2, float h2, bool should_rebuild)
{
    base_x = x2;
    base_y = y2;
    offset_x = 0.f;
    offset_y = 0.f;
    x = x2;
    y = y2;
    w = max(80.f, w2);
    h = max(80.f, h2);
    fixed_height = true;
    if (should_rebuild)
        rebuild();
}

float TextPanelV::get_bottom_y() const
{
    if (value_text.empty())
        return y + h;
    Rectangle last = const_cast<Textbox&>(value_text.back()).get_rect();
    return max(y + h, last.y + last.height);
}

void TextPanelV::set_width(float w2)
{
    w = max(120.f, w2);
    rebuild();
}

float TextPanelV::get_width()
{
    return w;
}

float TextPanelV::get_height()
{
    return h;
}
