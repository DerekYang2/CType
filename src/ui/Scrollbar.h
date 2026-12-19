#pragma once
#include "globals.h"
#include "UIObject.h"

/**
 * Vertical only for now
 * TODO: space and arrow key for moving up and down
 * Similar to holding key or backspace, once held for certain amount of time, then scroll at const velocity
*/
class Scrollbar : public UIObject {
    float offset = 0;
    Rectangle bar;
    float thumb_h, screen_h, total_h;
    bool hover = false, drag = false;
    float click_offset;
    list<UIObject*> children;  // UIObjects bound to scrollbar

    public:
    // By default, x is right aligned rather than usual left
    // h = actual height of scrollbar, screen height is the height of the screen, total height is the height of the full scrollable content
    Scrollbar(float x, float y, float w, float h, float screen_h, float total_h, list<UIObject*> children = {});
    void update() override;
    void draw() override;
    void shift(float dx, float dy);
    void set_pos(float x2, float y2) override;
    void reconfigure(float x, float y, float w, float h, float new_screen_h, float new_total_h);
    void add_child(UIObject* child);
    float get_offset();
    bool is_dragging() const { return drag; }
    void cancel_drag() { drag = false; }
    float offset_at(float y);
    Rectangle bounding_box();
    Rectangle thumb_rect();

};