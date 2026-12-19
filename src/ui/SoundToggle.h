#pragma once
#include "SoundEffects.h"
#include "ToggleGroup.h"

extern const int SOUND_PER_ROW;

class SoundToggle : public ToggleGroup {
    deque<string> sample_paths;
    Sound preview_sound = { 0 };
    int preview_index = -1;
    float item_h;
    int cols = 4;
    void layout_items();
    public:
    SoundToggle(float x, float y, float w, float h, string init_folder);
    ~SoundToggle() override;
    void update() override;
    void draw() override;
    void refresh_font_metrics() override {}
    void set_width(float w);
    void unload_preview();
    Rectangle bounding_box() override;
    float get_width() override;
    float get_height() override;
    string get_selected() override;
};