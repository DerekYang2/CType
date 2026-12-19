#pragma once 
#include "Utils.h"

class HorizontalGroup : public UIObject {
    vector<UIObject*> objects;
    float cx, cy, padding, base_padding, tot_width, max_height, tot_height;
    float max_width_limit = 0.f;
    bool show_rect;
    void layout_children();

    public:
    HorizontalGroup();
    HorizontalGroup(float cx, float cy, float padding, vector<UIObject*> objects, bool show_rect = true);
    void update() override;
    void draw() override;
    void draw_hint() override;
    void set_pos(float x, float y) override;  // x,y are corners, not center
    void refresh_font_metrics() override;
    void set_center(float new_cx, float new_cy);
    void set_max_width(float max_w);
    float get_width() override;
    float get_height() override;
};