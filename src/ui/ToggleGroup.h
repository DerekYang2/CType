#pragma once
#include "globals.h"
#include "Stopwatch.h"
#include "UIObject.h"
extern const float TOGGLE_DELAY;
class ToggleGroup : public UIObject {
    protected:
    Rectangle bounds{ 0, 0, (float)gameScreenWidth, (float)gameScreenHeight };
    bool has_custom_bounds = false;
    Vector2 corner, corner_init;
    deque<Rectangle> hitbox;
    deque<string> text;
    deque<bool> hover;
    deque<float> hint_alpha;
    // Texture* texture;
    vector<Texture*> textures;
    vector<float> img_scales;
    // string init_message;
    float font_size;
    float base_h = 0.f;
    float img_scale;
    float tot_width;
    float padding = 0;
    bool pressed;
    int selected = 0;
    Stopwatch pressWatch;
    bool show_rect;
    void layout_grid(float width, float item_h, int max_cols, int& out_cols);
    vector<int> build_grid_draw_order(Rectangle vis_bounds, int& out_hover_idx) const;
    public:
    ToggleGroup(float x, float y, float h, int init_idx, vector<string> text_list, bool show_rectangle = false);
    ToggleGroup(float x, float y, float h, int init_idx, vector<string> texture_paths, vector<string> hints, bool centered = false, bool show_rectangle = false);
    //ToggleGroup(float x, float y, float h, int init_idx, vector<string> text_list, string init_msg, string img_path, bool show_rectangle = false);
    virtual void draw_hint() override;
    virtual void draw() override;
    virtual void update() override;
    virtual string get_selected();
    int selected_index();
    virtual void set_selected(string str);
    virtual Rectangle bounding_box();
    virtual float get_width() override;
    virtual float get_height() override;
    float space_width();
    void set_padding(float new_padding);
    virtual void set_pos(float x, float y) override;
    virtual void set_offset(float dx, float dy) override;
    virtual void refresh_font_metrics() override;
    void set_bounds(Rectangle rect);
    virtual bool was_pressed();
    float get_font_size();
};