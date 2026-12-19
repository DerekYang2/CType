#pragma once
#include "ToggleGroup.h"

extern const int FONT_PER_ROW;
extern void init_font(string font_path);

class FontToggle : public ToggleGroup {
    vector<string> display_text;
    vector<Font> fonts;
    vector<bool> font_loaded;
    vector<float> cached_font_sizes;
    float item_h;
    int cols = 4;
    void load_preview_font(int idx);
    void unload_preview_font(int idx);
    void layout_items();
    void sync_selected_to_active_font();
    public:
    FontToggle(float x, float y, float w, float h, string init_font);
    ~FontToggle() override;
    void update() override;
    void draw() override;
    void refresh_font_metrics() override {}
    void set_width(float w);
    void unload_previews();
    Rectangle bounding_box() override;
    float get_width() override;
    float get_height() override;
    string get_selected() override;
};