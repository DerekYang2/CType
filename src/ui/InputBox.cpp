#include "InputBox.h"

/**
 * TODO: add double click = highlight token (delimiter = ' ')
*/

InputBox::InputBox(float x, float y, float width, float height, string default_text, bool numeric, function<string(string)> formatFunc) : default_text(default_text), text(default_text), numeric(numeric), format_func(formatFunc)
{
    const float padding = max(width, height) * 0.05f * 0.5f;
    rect = Rectangle(x, y, width, height);
    outer_rect = Rectangle(x - padding, y - padding, width + 2 * padding, height + 2 * padding);
    font_size = MeasureFontSize("|", 1000, rect.height);
    active = false;
    last_active_time = -10.0;
    invalid_until_time = -10.0;
    text_idx = (int)text.size() - 1;
    left_next_repeat_time = 0.0;
    right_next_repeat_time = 0.0;
    left_held = false;
    right_held = false;
    // space between chars
    spacing_x = MeasureTextEx("ab", font_size).x - MeasureTextEx("b", font_size).x - MeasureTextEx("a", font_size).x;
    // selection to none
    select_start = -2;
    select_end = -2;
    selecting = false;
}

void InputBox::set_range(int minv, int maxv)
{
    min_v = minv;
    max_v = maxv;
}

int InputBox::get_index(float pos_x)
{
    // search index (floor) 
    float width_sum = 0;
    int idx = (int)text.size() - 1;  // set to last
    for (int i = 0; i < text_w.size(); i++)
    {
        width_sum += text_w[i];
        if (rect.x + width_sum > pos_x)
        {
            // check whether to take i-1 or i
            if (pos_x >= rect.x + width_sum - 0.5f*text_w[i])  // right half
            {
                idx = i;
            } else
            {
                idx = i - 1;
            }
            break;
        }
    }
    return idx;
}

bool InputBox::update_special(char c)
{
    if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))
    {
        if (c == 'a')  // select all
        {
            selecting = false;
            select_start = -1;
            select_end = (int)text.size() - 1;
            return true;
        } else if (c == 'v') // paste
        {
            const char* clipboard = GetClipboardText();
            if (clipboard == NULL)
                return true;
            string clipboard_str = clipboard;
            for (char c : clipboard_str)
            {
                char ch = ' ';
                if (' ' <= c && c <= '~')
                    ch = c;
                push_char_util(ch);
            }
            return true;
        } else if (c == 'c') // copy
        {
            int left_i = min(select_start, select_end) + 1, right_i = max(select_start, select_end);
            if (left_i <= right_i)
                SetClipboardText(substrI(text, left_i, right_i).c_str());
            else
                SetClipboardText("");
            return true;
        } else if (c == 'x')  // cut
        {
            text = "";
            text_idx = -1;
            selecting = false;
            select_start = select_end = -1;
            return true;
        }
    }
    return false;
}

void InputBox::unfocus()
{
    select_start = select_end = -1;
    
    if (numeric)   // make sure valid entry 
    {
        int val = 0;
        bool invalid = false;
        try
        {
            val = stoi(text);
        }
        catch (...)
        {
            invalid = true;
        }
        if (val < min_v || val > max_v)
            invalid = true;
        
        if (!invalid)  // format
            text = to_string(val);
        else
            text = default_text;
        text_idx = (int)text.size() - 1;
    }
    
    active = false;
}

void InputBox::focus()
{
    active = true;
}

void InputBox::update()
{
    const double now = GetTime();
    bool colliding = CheckCollisionPointRec(mouse, rect);
    if (colliding)
        set_cursor(MOUSE_CURSOR_IBEAM);

    // place before active for direct carry through
    if (!active)
    {
        if (colliding && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        {
            active = true;
            last_active_time = now;
        }
    }
    if (active)
    {
        if (!colliding && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            active = false;
        if (IsKeyPressed(KEY_ENTER))
            active = false;
        if (!active)  // switching out of focus
        {
            unfocus();
            return;
        }
        
        // HANDLE LEFT OR RIGHT KEY PRESS (exact wall-clock 0.5s hold delay + 60/sec repeat)
        auto step_arrow = [&](int key, bool& held, double& next_rep, int delta) {
            if (IsKeyPressed(key))
            {
                held = true;
                next_rep = now + 0.5;
                int next_idx = text_idx + delta;
                if (next_idx >= -1 && next_idx < (int)text.size())
                {
                    last_active_time = now;
                    text_idx = next_idx;
                    select_start = select_end = text_idx;
                }
            } else if (IsKeyDown(key))
            {
                if (!held)
                {
                    held = true;
                    next_rep = now + 0.5;
                } else if (now >= next_rep)
                {
                    int ticks = 0;
                    while (now >= next_rep && ticks < 4)
                    {
                        next_rep += (1.0 / 60.0);
                        int next_idx = text_idx + delta;
                        if (next_idx >= -1 && next_idx < (int)text.size())
                        {
                            last_active_time = now;
                            text_idx = next_idx;
                            select_start = select_end = text_idx;
                        }
                        ticks++;
                    }
                    if (now >= next_rep)
                        next_rep = now + (1.0 / 60.0);
                }
            } else
            {
                held = false;
            }
        };
        step_arrow(KEY_LEFT, left_held, left_next_repeat_time, -1);
        step_arrow(KEY_RIGHT, right_held, right_next_repeat_time, 1);

        // HANDLE CARET CLICK
        // update char measurements
        text_w.clear();
        for (int i = 0; i < text.size(); i++)
            text_w.push_back(MeasureTextEx(string(1, text[i]), font_size).x + spacing_x);

        int cur_idx = get_index(mouse.x);
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        {
            last_active_time = now;
            // search index (floor) 
            text_idx = cur_idx;
            select_start = text_idx;
            selecting = true;
        }
        // UPDATE SELECT
        if (selecting)
        {
            select_end = cur_idx;
            if (!IsMouseButtonDown(MOUSE_LEFT_BUTTON))
            {
                selecting = false;
            }
        }
    }
}

void InputBox::update_keyboard()
{
    if (!active) return;
    const double now = GetTime();
    if (!IsMouseButtonDown(MOUSE_LEFT_BUTTON))
        selecting = false;
    if (IsKeyPressed(KEY_ENTER))
    {
        active = false;
        unfocus();
        return;
    }

    auto step_arrow = [&](int key, bool& held, double& next_rep, int delta) {
        if (IsKeyPressed(key))
        {
            held = true;
            next_rep = now + 0.5;
            int next_idx = text_idx + delta;
            if (next_idx >= -1 && next_idx < (int)text.size())
            {
                last_active_time = now;
                text_idx = next_idx;
                select_start = select_end = text_idx;
            }
        } else if (IsKeyDown(key))
        {
            if (!held)
            {
                held = true;
                next_rep = now + 0.5;
            } else if (now >= next_rep)
            {
                int ticks = 0;
                while (now >= next_rep && ticks < 4)
                {
                    next_rep += (1.0 / 60.0);
                    int next_idx = text_idx + delta;
                    if (next_idx >= -1 && next_idx < (int)text.size())
                    {
                        last_active_time = now;
                        text_idx = next_idx;
                        select_start = select_end = text_idx;
                    }
                    ticks++;
                }
                if (now >= next_rep)
                    next_rep = now + (1.0 / 60.0);
            }
        } else
        {
            held = false;
        }
    };
    step_arrow(KEY_LEFT, left_held, left_next_repeat_time, -1);
    step_arrow(KEY_RIGHT, right_held, right_next_repeat_time, 1);
}

void InputBox::draw()
{
    if (active)
    {
        const double now = GetTime();
        const double invalid_rem = invalid_until_time - now;
        float offset_x = 0;
        if (invalid_rem > 0.0)
        {
            float elapsed_60 = (float)((0.25 - invalid_rem) * 60.0);
            offset_x = 0.2f * elapsed_60 * sin(2.f * elapsed_60) + sin(now * 90);
        }
        rect.x += offset_x, outer_rect.x += offset_x;
        
        DrawRectangleRounded(outer_rect, 0.3f, 7, theme.sub_alt);
        // DRAW OUTLINE
        DrawRectangleRoundedLines(outer_rect, 0.3f, 9, 2, invalid_rem > 0.0 ? theme.error : theme.main);

        // DRAW SELECTION (strictly bounded and skipped when collapsed)
        int max_idx = (int)text.size() - 1;
        int select_l = clamp(min(select_start, select_end), -1, max_idx);
        int select_r = clamp(max(select_start, select_end), -1, max_idx);
        if (select_l < select_r)
        {
            float x_left = rect.x;
            float select_width = 0;
            for (int i = 0; i <= select_l; i++)
                x_left += MeasureTextEx(string(1, text[i]), font_size).x + spacing_x;
            for (int i = select_l + 1; i <= select_r; i++)
                select_width += MeasureTextEx(string(1, text[i]), font_size).x + spacing_x;
            DrawRectangleAlign(x_left, rect.y + rect.height, select_width, rect.height, theme.main, LEFT, BOTTOM);
        }

        // DRAW TEXT
        float x_left = rect.x;
        for (int i = 0; i < (int)text.size(); i++)
        {
            Color text_col = (select_l < select_r && select_l < i && i <= select_r) ? theme.background : theme.main;
            string char_str = string(1, text[i]);
            DrawTextAlign(char_str, x_left, rect.y + rect.height, font_size, text_col, LEFT, BOTTOM);
            x_left += MeasureTextEx(char_str, font_size).x + spacing_x;
        }
        
        // DRAW CURSOR (exact 0.5s steady after input, then 1 Hz blink)
        double since_active = now - last_active_time;
        bool cursor_on = (since_active < 0.5) || ((((int)floor((since_active - 0.5) * 2.0)) & 1) != 0);
        if (select_l == select_r && cursor_on)
        {
            float cursor_x = rect.x + MeasureTextEx(substrI(text, 0, text_idx), font_size).x;
            DrawRectangleRoundedAlign(Rectangle(cursor_x, rect.y + rect.height, 3, rect.height), 0.8f, 4, theme.caret, LEFT, BOTTOM);
        }
        
        rect.x -= offset_x, outer_rect.x -= offset_x;  // unoffset
    } else
    {
        DrawRectangleRounded(outer_rect, 0.3f, 12, theme.sub_alt);
        // DRAW TEXT
        DrawTextAlign(text, rect.x, rect.y + rect.height, font_size, theme.main, LEFT, BOTTOM);
    }
}

// do not format
string InputBox::get_number()
{
    string str = text;
  
    if (numeric)
    {
        // check if val is invalid 
        int val = 0;
        bool invalid = false;
        try
        {
            val = stoi(str);
        }
        catch (...)
        {
            invalid = true;
        }
        if (val < min_v || val > max_v)
            invalid = true;

        if (str == "default" || invalid)
            str = default_text;
    }
    return str;
}

string InputBox::get_text()
{
    string str = text;
    
    if (format_func != NULL)
    {
        if (numeric)
        {
            // check if val is invalid 
            int val = 0;
            bool invalid = false;
            try
            {
                val = stoi(str);
            }
            catch (...)
            {
                invalid = true;
            }
            if (val < min_v || val > max_v)
                invalid = true;
            
            // format with func
            if (invalid)
            {
                str = "invalid";
            } else
            {
                str = format_func(str);
            } 
            
            if (str == "default")
                str = default_text;
        }
    }
    return str;
}

void InputBox::push_char(char c)
{
    if (active)
    {
        if (update_special(c))  // if special key, do not add character
            return;
        push_char_util(c);
    }
}

void InputBox::pop_char()
{
    if (active)
    {
        last_active_time = GetTime();
        if (select_start != select_end)  // current selection
        {
            int select_l = min(select_start, select_end), select_r = max(select_start, select_end);
            string before = (select_l >= 0) ? substrI(text, 0, select_l) : "";
            string after = (select_r + 1 < (int)text.size()) ? text.substr(select_r + 1) : "";
            text = before + after;
            text_idx = select_l;
            
            selecting = false;
            select_start = select_end = text_idx;
        } else if (text_idx >= 0) // text idx can become -1
        {
            string after_text = (text_idx + 1 < (int)text.size()) ? text.substr(text_idx + 1) : "";
            text = substrI(text, 0, text_idx - 1) + after_text;
            text_idx--;
            select_start = select_end = text_idx;
        }
    }
}

void InputBox::set_IOHandler(int sceneId)
{
    input_boxes[sceneId].push_back(this);
}

float InputBox::get_width()
{
    return rect.width;
}

float InputBox::get_height()
{
    return rect.height;
}

Vector2 InputBox::get_pos()
{
    return Vector2(rect.x, rect.y);
}

bool InputBox::is_numeric()
{
    return numeric;
}

void InputBox::set_pos(float x, float y)
{
    const float padding = max(rect.width, rect.height) * 0.05f * 0.5f;
    rect = Rectangle(x, y, rect.width, rect.height);
    outer_rect = Rectangle(x - padding, y - padding, rect.width + 2 * padding, rect.height + 2 * padding);
}

void InputBox::push_char_util(char c)
{
    if (active)
    {
        if (select_start != select_end)  // current selection, first delete 
        {
            int select_l = min(select_start, select_end), select_r = max(select_start, select_end);
            string before = (select_l >= 0) ? substrI(text, 0, select_l) : "";
            string after = (select_r + 1 < text.size()) ? text.substr(select_r + 1) : "";
            text = before + after;
            text_idx = select_l;
            
            selecting = false;
            select_start = select_end = -1;
        }
        if (numeric)
        {
            if (c < '0' || c > '9')  // if not a digit
            {
                if (c != '-')  // keep negative signs
                    return;
                else if (text_idx != -1)  // if negative sign but not first char, then ignore
                    return;
            }
        }
        if (MeasureTextEx(text + c, font_size).x <= rect.width)
        {
            string after_text = (text_idx + 1 < text.size()) ? text.substr(text_idx + 1) : "";  
            text = substrI(text, 0, text_idx) + c + after_text;
            text_idx++;
            select_start = select_end = text_idx;
            last_active_time = GetTime();
        } else
        {
            invalid_until_time = GetTime() + 0.25;
        }
    }
}
