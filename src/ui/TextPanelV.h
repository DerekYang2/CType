#pragma once
#include "Utils.h"
#include "UIObject.h"
#include "Textbox.h"
class TextPanelV : public UIObject
{
    deque<Textbox> label_text, value_text;
    vector<pair<string, int>> labels, values;
    vector<string> stored_hints;
    bool stored_value_priority = true;
    bool fixed_height = true;
    float x, y, w, h;
    float base_x, base_y;
    float offset_x = 0.f, offset_y = 0.f;
    float gap;
    void rebuild();
    void apply_positions();
    public:
    TextPanelV(float x, float y, float w, float h);
    TextPanelV(float x, float y, float w, float h, vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, bool value_priority = true);
    TextPanelV(float x, float y, float w, vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, bool value_priority = true);
    void init(vector<pair<string, int>> labels_list, vector<pair<string, int>> values_list, vector<string> hints = {}, bool value_priority = true);  // value priority = true -> value text will be main instead of text
    void update() override;
    void draw() override;
    void draw_hint() override;
    void set_pos(float x2, float y2) override;
    void set_offset(float dx, float dy) override;
    void refresh_font_metrics() override;
    void set_rect(float x2, float y2, float w2, float h2, bool should_rebuild = true);
    void set_width(float w2);
    float get_bottom_y() const;
    float get_width() override;
    float get_height() override;
};