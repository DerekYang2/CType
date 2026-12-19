#pragma once
#include "UIObject.h"
#include "Textbox.h"
#include "InputBox.h"
#include "Button.h"
#include "VerticalToggle.h"

class PopupHandler : public UIObject {
    bool active, return_call;
    int init_id;
    Rectangle rect;
    float base_width = 500;
    float base_height = 500;
    float toggle_h = 40;
    int base_rows = 10;
    Textbox* title = nullptr;
    Textbox* description = nullptr;
    InputBox* input_box = nullptr; /*or*/ VerticalToggle* panel = nullptr;
    Button* button = nullptr;

    public:
    // Title, description, input textbox, return button
    PopupHandler(float x, float y, float width, float height, Textbox* title, Textbox* description, InputBox* input_box, Button* button);  // x,y centered by default
    // Title, description, vertical toggle panel, return button
    PopupHandler(float x, float y, float width, float toggle_height, int rows, Textbox* title, Textbox* description, Button* button, vector<string> options, string init_option);
    void update();
    void update_keyboard();
    void draw();
    void relayout(float cx, float cy, float max_w, float max_h);
    void refresh_font_metrics() override;
    void set_active();
    string input_text();
    string get_selected();
    void set_selected(const string& option);
    string input_number();
    bool is_numeric();
    bool needs_update();
};