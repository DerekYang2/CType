#pragma once
#include "globals.h"
#include "Toggle.h"
#include "ToggleGroup.h"
#include "PopupHandler.h"

class SettingBar : public UIObject {
    float cx, cy, h, tot_width, tot_height, space_width, base_space_width, base_group_padding;
    float max_width_limit = 0.f;
    float separator_x = 0.f;
    bool stacked = false;
    vector<Toggle*> toggles;
    unordered_map<string, Toggle*> toggle_map;
    ToggleGroup* toggle_group;
    PopupHandler* popup_handler;
    void layout();
    public:
    SettingBar(float center_x, float center_y, vector<Toggle*> toggles, ToggleGroup* toggleGroup, PopupHandler* popupHandler);
    void set_pos(float center_x, float center_y) override;
    void refresh_font_metrics() override;
    void set_max_width(float max_w);
    float get_width() override;
    float get_height() override;
    void update();
    void draw();
    bool needs_update();
    bool is_toggled(string str);
    string group_selected();
    string custom_input();
};

extern SettingBar* setting_bar;