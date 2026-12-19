#pragma once
#include "ToggleGroup.h"
#include "Theme.h"
extern const int THEME_PER_ROW;
class ThemeToggle : public ToggleGroup {
    float item_h;
    int cols = 4;
    void layout_items();
    public:
    ThemeToggle(float x, float y, float w, float h, string init_theme);
    void update() override;
    void draw() override;
    void refresh_font_metrics() override {}
    void set_width(float w);
    Rectangle bounding_box() override;
    float get_width() override;
    float get_height() override;
    string get_selected() override;
};