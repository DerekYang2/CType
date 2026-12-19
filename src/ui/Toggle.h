#pragma once

#include "globals.h"
#include "Stopwatch.h"
#include "UIObject.h"

class Toggle: public UIObject
{
    Rectangle hitbox = { 0, 0, 0, 0 };
    bool hover = false;
    float vx = 0, cx = 0, rad = 0;  // cx = circle center
    string text = "";
    Texture* texture = nullptr, *texture_off = nullptr;
    float font_size = 0;
    float img_scale = 1, img_scale_off = 1;
    float space_width = 0;  // space between text and icon
    Stopwatch pressWatch;  
    // store time of last pressed
    bool on = false;
    bool pressed = false; 
    public:
    // Toggle radio button
    Toggle(float x, float y, float w, float h, bool initState);
    // Toggle icon and text
    Toggle(float x, float y, float h, bool initState, string toggle_text = "", string img_path = "");
    // Toggle two icons, scaled into a square
    Toggle(float x, float y, float h, bool initState, Texture *texture_on, Texture *texture_off);

    void set_pos(float x, float y) override;
    void refresh_font_metrics() override;
    void set_x(float x);
    void flip();
    void set_state(bool state);
    void clear_hover() { hover = false; }
    void update();
    void draw();
    float get_width();
    float get_height();
    string get_text();
    bool toggled();
    bool was_pressed();
};

