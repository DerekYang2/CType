#include "Textbox.h"

Textbox::Textbox(float x, float y, float width, float height, string text_str, float fontSize, Color col, bool wrapping, string hintStr) : text(text_str), font_size(fontSize), color(col), wrapping(wrapping), hint(hintStr)
{
    og_text = text;
    raw_text = text;
    wrap_width = width;
    box_height = height;
    rect.x = x;
    rect.y = y;
    corner_init = { x, y };
    if (wrapping)
    {
        text = fold(raw_text, wrap_width);
        Vector2 dimension = MeasureTextEx(text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    } else
    {
        font_size = MeasureFontSize(raw_text, wrap_width, box_height);
        Vector2 dimension = MeasureTextEx(raw_text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    }
}

Textbox::Textbox(float x, float y, float width, float height, string text_str, float fontSize, string themeColor, bool wrapping, string hintStr) : text(text_str), font_size(fontSize), theme_color(themeColor), wrapping(wrapping), hint(hintStr)
{
    og_text = text;
    raw_text = text;
    wrap_width = width;
    box_height = height;
    rect.x = x;
    rect.y = y;
    corner_init = { x, y };
    if (wrapping)
    {
        text = fold(raw_text, wrap_width);
        Vector2 dimension = MeasureTextEx(text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    } else
    {
        font_size = MeasureFontSize(raw_text, wrap_width, box_height);
        Vector2 dimension = MeasureTextEx(raw_text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    }
}

Textbox::Textbox(float x, float y, float width, string text, Color col) : text(text), color(col), wrapping(false)
{
    og_text = text;
    raw_text = text;
    wrap_width = width;
    box_height = INT_MAX;
    rect.x = x;
    rect.y = y;
    corner_init = { x, y };
    rect.width = width;
    font_size = MeasureFontSize(raw_text, width);
    rect.height = MeasureTextEx(raw_text, font_size).y;
}

void Textbox::update()
{
    const bool hover = CheckCollisionPointRec(mouse, rect);
    const float alpha_step = 6.0f * frame_dt();
    if (hover)
    {
        hint_alpha = clamp(hint_alpha + alpha_step, 0.f, HINT_ALPHA);
    } else
    {
        hint_alpha = clamp(hint_alpha - alpha_step, 0.f, HINT_ALPHA);
    }
}

void Textbox::draw()
{
    if (theme_color == "background") color = theme.background;
    else if (theme_color == "main") color = theme.main;
    else if (theme_color == "sub") color = theme.sub;
    else if (theme_color == "sub_alt") color = theme.sub_alt;
    else if (theme_color == "text") color = theme.text;
    else if (theme_color == "error") color = theme.error;
    else if (theme_color == "error_extra") color = theme.error_extra;
    DrawTextAlign(text, rect.x, rect.y, font_size, color);
}

void Textbox::draw_hint()
{
    if (hint.empty()) return;
    const float hint_font_size = font_measure.small();
    const float padding = MeasureTextEx("o", hint_font_size).x;
    const Vector2 text_dim = MeasureTextEx(hint, hint_font_size);
    const Vector2 hint_dim { text_dim.x + 2 * padding, text_dim.y + padding };
    float hint_cx = clamp(rect.x + 0.5f * rect.width, hint_dim.x * 0.5f + 4.f, max(hint_dim.x * 0.5f + 4.f, (float)gameScreenWidth - hint_dim.x * 0.5f - 4.f));
    DrawRectangleRoundedAlign({ hint_cx, rect.y - padding * 0.5f, hint_dim.x, hint_dim.y}, 0.4f, 5, rgba(15, 15, 15, hint_alpha), CENTER, BOTTOM);
    if (hint_alpha * 2 >= HINT_ALPHA)  // if alpha is half of max, draw text 
        DrawTextAlign(hint, hint_cx, rect.y - padding * 0.5f - hint_dim.y * 0.5f, hint_font_size, WHITE, CENTER, CENTER);
}

void Textbox::set_pos(float x, float y)
{
    rect.x = x;
    rect.y = y;
    corner_init = { x, y };
}

void Textbox::set_offset(float dx, float dy)
{
    rect.x = corner_init.x + dx;
    rect.y = corner_init.y + dy;
}

void Textbox::set_width(float width)
{
    wrap_width = max(40.f, width);
    if (wrapping)
    {
        text = fold(raw_text, wrap_width);
        Vector2 dimension = MeasureTextEx(text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    } else
    {
        font_size = MeasureFontSize(raw_text, wrap_width, box_height);
        Vector2 dimension = MeasureTextEx(raw_text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    }
}

void Textbox::refresh_font_metrics()
{
    if (wrap_width > 0.f)
        set_width(wrap_width);
}

void Textbox::set_var_str(vector<string> strs)
{
    raw_text = og_text;  // reset to original
    // search for %s and replace with str
    for (auto& str : strs)
    {
        if (!replace(raw_text, "%s", str))  // if replacement failed, break
            break;
    }
    
    if (wrapping)  // fold text and resize height
    {
        text = fold(raw_text, wrap_width);
        Vector2 dimension = MeasureTextEx(text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    } else   // fold text and resize 
    {
        text = raw_text;
        font_size = MeasureFontSize(text, wrap_width, box_height);
        Vector2 dimension = MeasureTextEx(text, font_size);
        rect.width = dimension.x;
        rect.height = dimension.y;
    }
}

Rectangle Textbox::get_rect()
{
    return rect;
}

float Textbox::get_width()
{
    return rect.width;
}

float Textbox::get_height()
{
    return rect.height;
}

string Textbox::fold(string str, float max_width)
{
    max_width = max(max_width, 40.f);
    int prev_space = 0;
    int start_pos = 0;
    string fold_str = "";
    for (int i = 0; i < (int)str.length(); )
    {
        if (str[i] == '\n')
        {
            fold_str += substrI(str, start_pos, i);
            start_pos = i + 1;
            prev_space = start_pos;
            i = start_pos;
            continue;
        }
        // Advance to the end byte of the current UTF-8 codepoint so substrings never split a multibyte sequence
        int cp_end = i;
        while (cp_end + 1 < (int)str.length() && (((unsigned char)str[cp_end + 1] & 0xC0) == 0x80))
            cp_end++;

        float remain = max_width - MeasureTextEx(substrI(str, start_pos, cp_end), font_size).x;
        if (remain < 0)
        {
            // Fold at previous space if available, else break cleanly before this codepoint (or after it if it is the first codepoint on the line)
            int fold_pos = (prev_space > start_pos) ? prev_space : ((i > start_pos) ? (i - 1) : cp_end);
            fold_str += substrI(str, start_pos, fold_pos);
            fold_str += "\n";
            start_pos = fold_pos + 1;
            prev_space = start_pos;
            i = start_pos;
            continue;
        }
        if (str[i] == ' ')
            prev_space = cp_end;
        i = cp_end + 1;
    }
    // final line
    if (start_pos < (int)str.length())
        fold_str += substrE(str, start_pos, str.length());
    return fold_str;
}
