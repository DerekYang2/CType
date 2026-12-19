#pragma once 
#include "globals.h"
#include "UIObject.h"

class InputBox : public UIObject {
    bool active;
    Rectangle rect, outer_rect;
    int font_size;
    string default_text, text;
    vector<float> text_w;
    bool numeric;
    double invalid_until_time;  // blocked input, either full box or numeric fail (GetTime() deadline)
    int min_v, max_v;
    double last_active_time;
    int text_idx;
    double left_next_repeat_time, right_next_repeat_time;
    bool left_held, right_held;
    float spacing_x;
    function<string(string)> format_func;
    // selection points 
    int select_start, select_end;  // select start is exclusive, end is inclusive
    bool selecting;
    int get_index(float pos_x);
    bool update_special(char c);  // returns true if special key press, trl+a, ctrl+v, etc
    void push_char_util(char c);  // no special characters to prevent infinite recursion on ctrl v
    public:
    InputBox(float x, float y, float width, float height, string default_text, bool numeric, function<string(string)> formatFunc = NULL);
    void set_range(int minv, int maxv);
    void update() override;
    void update_keyboard();
    void draw() override;
    void unfocus();
    void focus();
    void set_pos(float x, float y) override;
    string get_text();
    string get_number();
    void push_char(char c);
    void pop_char();
    void set_IOHandler(int sceneId);
    float get_width();
    float get_height();
    Vector2 get_pos();
    bool is_numeric();
};

extern vector<InputBox*> input_boxes[SCENE_COUNT];