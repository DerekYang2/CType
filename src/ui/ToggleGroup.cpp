#include "ToggleGroup.h"

const float TOGGLE_DELAY = 0.1f;

ToggleGroup::ToggleGroup(float x, float y, float h, int init_idx, vector<string> text_list, bool show_rectangle) : base_h(h), show_rect(show_rectangle)
{
    corner = corner_init = { x, y };
    // init_message = "";
    selected = init_idx;
    // texture = nullptr;
    
    text = deque<string>(text_list.begin(), text_list.end());
    refresh_font_metrics();
    hover.assign(hitbox.size(), false);
}

void ToggleGroup::refresh_font_metrics()
{
    if (!textures.empty() || text.empty() || base_h <= 0.f)
        return;

    float h = base_h;
    if (show_rect)
    {
        font_size = MeasureFontSize(text[0], INT_MAX, h); 
        h += 2 * (h / 15.f);
        padding = MeasureTextEx("o", font_size).x;
    } else
    {
        font_size = MeasureFontSize(text[0], INT_MAX, h);  // No height padding
        padding = 2 * MeasureTextEx("O", font_size).x;  // Only padding for width
    }

    hitbox.clear();
    tot_width = 0;
    float x_pos = corner.x;

    if (show_rect)
    {
        for (const string& str : text)
        {
            const float text_w = MeasureTextEx(str, font_size).x + 2 * padding;
            hitbox.push_back({ x_pos, corner.y, text_w, h });
            tot_width += hitbox.back().width;
            x_pos += hitbox.back().width;
        }
    } else
    {
        for (const string& str : text)
        {
            // If no rectangle, text padding manually handled 
            const float text_w = MeasureTextEx(str, font_size).x;
            hitbox.push_back({ x_pos, corner.y, text_w, h });
            tot_width += hitbox.back().width;
            x_pos += hitbox.back().width + padding;
        }
        // Add padding to total width
        tot_width += padding * ((int)text.size() - 1);
    }
    if (hover.size() != hitbox.size())
        hover.assign(hitbox.size(), false);
}

// all toggle images
ToggleGroup::ToggleGroup(float x, float y, float h, int init_idx, vector<string> texture_paths, vector<string> hints, bool centered, bool show_rectangle) : show_rect(show_rectangle)
{
    tot_width = h * texture_paths.size();
    corner = corner_init = { x , y };
    if (centered)
        corner.x -= tot_width * 0.5f;
    selected = init_idx;
    float x_pos = corner.x;
    for (string& texture_path : texture_paths)
    {
        textures.push_back(&textureOf[texture_path]);
        img_scales.push_back(h * 0.7f / max(textures.back()->height, textures.back()->width));
        hitbox.push_back({ x_pos, y, h, h });
        x_pos += h;
    }
    // add hints to text array
    text = deque<string>(hints.begin(), hints.end());
    hint_alpha.assign(hints.size(), 0);
    hover.assign(hitbox.size(), false);
}

/*
// one starting image
ToggleGroup::ToggleGroup(float x, float y, float h, int init_idx, vector<string> text_list, string init_msg, string img_path, bool show_rectangle) : show_rect(show_rectangle)
{
    corner = corner_init = { x, y };
    init_message = init_msg + " ";
    selected = init_idx;
    texture = &textureOf[img_path];
    img_scale = h / texture->height;
    
    text = deque<string>(text_list.begin(), text_list.end());
    text[0] = " " + text[0];
    for (int i = 0; i < text.size(); i++)
        text[i] = " " + text[i] + " ";
    
    int maxFit = 2;
    font_size = maxFit;
    float padding = h / 15;

    while (true)  //find the max font size that fits
    {
        Vector2 textSize = MeasureTextEx(font, text[0].c_str(), maxFit, maxFit / font_spacing);
        textSize.y /= 1.5;
        if (textSize.y + 2 * padding <= h)
        {
            font_size = maxFit;
        } else
            break;
        maxFit++;
    }

    tot_width = img_scale * texture->width;
    float x_pos = corner.x + tot_width;
    for (string& str : text)
    {
        hitbox.push_back({ x_pos, y, 0, h });
        hitbox.back().width = MeasureTextEx(font, str.c_str(), font_size, font_size / font_spacing).x;
        tot_width += hitbox.back().width;
        x_pos += hitbox.back().width;
    }
} */

void ToggleGroup::update()
{
    if (hover.size() != hitbox.size())
        hover.assign(hitbox.size(), false);
    pressed = false;
    // just in case collisionrec can result in two hovers
    int hover_idx = -1;
    Rectangle active_bounds = has_custom_bounds ? bounds : Rectangle{ 0, 0, (float)gameScreenWidth, (float)gameScreenHeight };
    // Only check hover if mouse is in bounds
    if (CheckCollisionPointRec(mouse, active_bounds))
    {
        for (int i = 0; i < hitbox.size(); i++)
        {
            if (CheckCollisionPointRec(mouse, hitbox[i])) hover_idx = i;
        }
    }
    for (int i = 0; i < hitbox.size(); i++)
        if (i != hover_idx)
            hover[i] = false;
    if (hover_idx != -1)
    {
        hover[hover_idx] = true;
        // set all other hint alpha to 0 
        const float alpha_step = 6.0f * frame_dt();
        if (!textures.empty())
        {
            for (int i = 0; i < hint_alpha.size(); i++)
                if (i != hover_idx)
                    hint_alpha[i] = 0.f;
            hint_alpha[hover_idx] = clamp(hint_alpha[hover_idx] + alpha_step, 0.f, HINT_ALPHA);  // increase current alpha
        }

        set_cursor(MOUSE_CURSOR_POINTING_HAND);
        //cursor_path = "link_cursor";
    } else if (!textures.empty())   // no hover idx
    {
        const float alpha_step = 6.0f * frame_dt();
        for (int i = 0; i < hint_alpha.size(); i++)  // decrease alpha
            hint_alpha[i] = clamp(hint_alpha[i] - alpha_step, 0.f, HINT_ALPHA);
    }

    for (int i = 0; i < hitbox.size(); i++)
    {
        if (hover[i] && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && pressWatch.s() > TOGGLE_DELAY)
        {
            pressWatch.start();
            selected = i;
            pressed = true;
        }
    }
}

void ToggleGroup::draw()
{
    if (textures.empty())
    {
        //DrawRectangle(corner.x, corner.y, tot_width, hitbox[0].height, BLACK);
        float x_pos = corner.x;
/*         if (texture != nullptr)
        {
            DrawTextureEx(*texture, corner, 0, img_scale, theme.main);
            x_pos += texture->width * img_scale;
        } */

        const float stroke_w = 1.f;
        for (int i = 0; i < hitbox.size(); i++)
        {

            if (show_rect)
            {
                /**
                 * hover: rect - text, text - bg
                 * selected: rect - main, text - bg
                 * non selected: rect - sub-alt, text - text
                 * on click, button expands and blinks sub color
                */
                Color rect_col, text_col;
                if (hover[i])
                {
                    rect_col = theme.text;
                    text_col = theme.background;
                } else if (i == selected)
                {
                    rect_col = theme.main;
                    text_col = theme.background;
                } else
                {
                    rect_col = theme.sub_alt;
                    text_col = theme.text;
                }
                bool pressed = (i == selected && pressWatch.s() < TOGGLE_DELAY);
                if (pressed) 
                    rect_col = theme.sub;  // blink sub when click
                float border = (i == selected)? stroke_w : 0;
                DrawRectangleRoundedAlign(x_pos + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, hitbox[i].width + 2 * border + 2 * pressed, hitbox[i].height + 2 * border + 2 * pressed, 0.5f, 5, rect_col, CENTER, CENTER);
                DrawTextAlign(text[i], x_pos + hitbox[i].width*0.5f, hitbox[i].y + hitbox[i].height * 0.5f, font_size, text_col, CENTER, CENTER);
                x_pos += hitbox[i].width;
            } else
            {
                Color text_col;
                if (hover[i])
                {
                    text_col = theme.text; 
                } else if (i == selected)
                {
                    text_col = theme.main;
                } else
                {
                    text_col = theme.sub;
                }
                if (i == selected && pressWatch.s() < TOGGLE_DELAY)  // just pressed 
                    text_col = theme.sub;  // blink sub when click
                // X left align, y center
                DrawTextAlign(text[i], x_pos, hitbox[i].y + hitbox[i].height * 0.5f, font_size, text_col, LEFT, CENTER);
                x_pos += hitbox[i].width + padding;
            }
        }
    } else
    {
        float img_h = hitbox[0].height;
        for (int i = 0; i < textures.size(); i++)
        {
            Color col = (hover[i] || i == selected) ? theme.main : theme.sub;
            if (i == selected && pressWatch.s() < TOGGLE_DELAY) col = theme.sub;  // blink off when click
            DrawTexturePro(*textures[i], { 0, 0, (float)textures[i]->width, (float)textures[i]->height },
            { corner.x + (i + 0.5f) * img_h, corner.y + 0.5f * img_h, textures[i]->width * img_scales[i], textures[i]->height * img_scales[i] },
            { textures[i]->width * img_scales[i] * 0.5f, textures[i]->height * img_scales[i] * 0.5f }, 0, col);
        }
    }
}

void ToggleGroup::draw_hint()
{
    if (textures.empty()) return;
    float img_w = hitbox[0].width;
    const float hint_font_size = font_measure.small();
    const float padding = MeasureTextEx("o", hint_font_size).x;
    for (int i = 0; i < hint_alpha.size(); i++)
    {
        const Vector2 text_dim = MeasureTextEx(text[i], hint_font_size);
        const Vector2 hint_dim { text_dim.x + 2 * padding, text_dim.y + padding };
        DrawRectangleRoundedAlign({ corner.x + (i + 0.5f) * img_w, corner.y - padding * 0.5f, hint_dim.x, hint_dim.y }, 0.4f, 5, rgba(15, 15, 15, hint_alpha[i]), CENTER, BOTTOM);
        if (hint_alpha[i] * 2 >= HINT_ALPHA)  // if alpha is half of max, draw text
            DrawTextAlign(text[i], corner.x + (i + 0.5f) * img_w, corner.y - padding * 0.5f - hint_dim.y * 0.5f, hint_font_size, WHITE, CENTER, CENTER);
    }
}

string ToggleGroup::get_selected()
{
    if (text.empty() || selected < 0 || selected >= (int)text.size())
        return "";
    return trim(text[selected]);
}

int ToggleGroup::selected_index()
{
    return selected;
}

void ToggleGroup::set_selected(string str)
{
    for (int i = 0; i < text.size(); i++)
    {
        if (trim(text[i]) == trim(str))
        {
            selected = i;
            pressed = true;
        }
    }
}

Rectangle ToggleGroup::bounding_box()
{
    return Rectangle(corner.x, corner.y, tot_width, hitbox[0].height);
}

float ToggleGroup::get_width()
{
    return tot_width;
}

float ToggleGroup::get_height()
{
    return hitbox[0].height;
}

float ToggleGroup::space_width()
{
    return padding;
}

void ToggleGroup::set_padding(float new_padding)
{
    if (show_rect || !textures.empty())
        return;
    padding = max(4.f, new_padding);
    tot_width = 0.f;
    float x_pos = corner.x;
    for (int i = 0; i < (int)hitbox.size(); i++)
    {
        hitbox[i].x = x_pos;
        tot_width += hitbox[i].width;
        x_pos += hitbox[i].width + padding;
    }
    if (hitbox.size() > 1)
        tot_width += padding * ((int)hitbox.size() - 1);
}

void ToggleGroup::layout_grid(float width, float item_h, int max_cols, int& out_cols)
{
    out_cols = clamp((int)floor(width / 260.f), 1, max_cols);
    float rect_w = (width - (out_cols - 1) * padding) / out_cols;
    for (int i = 0; i < (int)hitbox.size(); i++)
    {
        int col = i % out_cols, row = i / out_cols;
        hitbox[i].x = corner.x + col * (padding + rect_w);
        hitbox[i].y = corner.y + row * item_h + (row + 1) * padding;
        hitbox[i].width = rect_w;
        hitbox[i].height = item_h;
    }
}

vector<int> ToggleGroup::build_grid_draw_order(Rectangle vis_bounds, int& out_hover_idx) const
{
    vector<int> index_order;
    out_hover_idx = -1;
    for (int i = 0; i < (int)hitbox.size(); i++)
    {
        if (!CheckCollisionRecs(hitbox[i], vis_bounds))
            continue;
        if (i < (int)hover.size() && hover[i])
            out_hover_idx = i;
        else if (i != selected)
            index_order.push_back(i);
    }
    if (out_hover_idx != -1 && out_hover_idx != selected)
        index_order.push_back(out_hover_idx);
    if (selected >= 0 && selected < (int)hitbox.size() && CheckCollisionRecs(hitbox[selected], vis_bounds))
        index_order.push_back(selected);
    return index_order;
}

void ToggleGroup::set_pos(float x, float y)
{
    float shift_x = x - corner.x, shift_y = y - corner.y;
    corner.x += shift_x, corner.y += shift_y;
    for (int i = 0; i < hitbox.size(); i++)
        hitbox[i].x += shift_x, hitbox[i].y += shift_y;
    corner_init = { x, y };
}

bool ToggleGroup::was_pressed()
{
    return pressed;
}

void ToggleGroup::set_offset(float dx, float dy)
{
    float shift_x = (corner_init.x + dx) - corner.x, shift_y = (corner_init.y + dy) - corner.y;
    corner.x += shift_x, corner.y += shift_y;
    for (int i = 0; i < hitbox.size(); i++)
        hitbox[i].x += shift_x, hitbox[i].y += shift_y;
}

float ToggleGroup::get_font_size()
{
    return font_size;
}

void ToggleGroup::set_bounds(Rectangle rect)
{
    bounds = rect;
    has_custom_bounds = true;
}
