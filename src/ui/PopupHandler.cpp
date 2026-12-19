#include "PopupHandler.h"

PopupHandler::PopupHandler(float x, float y, float width, float height, Textbox* title, Textbox* description, InputBox* input_box, Button* button)
    : base_width(width), base_height(height), title(title), description(description), input_box(input_box), button(button)
{
    active = return_call = false;
    if (button != nullptr)
    {
        button->attach_trigger([&] {
            return_call = true;
        });
    }
    relayout(x, y, (float)gameScreenWidth, (float)gameScreenHeight);
}

PopupHandler::PopupHandler(float x, float y, float width, float toggle_height, int rows, Textbox* title, Textbox* description, Button* button, vector<string> options, string init_option)
    : base_width(width), toggle_h(toggle_height), base_rows(rows), title(title), description(description), input_box(nullptr), button(button)
{
    active = return_call = false;
    panel = new VerticalToggle(x, y, width, toggle_height, rows, options, init_option);
    if (button != nullptr)
    {
        button->attach_trigger([&] {
            return_call = true;
        });
    }
    relayout(x, y, (float)gameScreenWidth, (float)gameScreenHeight);
}

void PopupHandler::relayout(float cx, float cy, float max_w, float max_h)
{
    float popup_w = min(base_width, max(280.f, max_w - 40.f));

    if (panel == nullptr)
    {
        float popup_h = min(base_height, max(260.f, max_h - 40.f));
        if (description != nullptr)
            description->set_width(max(200.f, popup_w - 80.f));

        rect = Rectangle(cx - popup_w * 0.5f, cy - popup_h * 0.5f, popup_w, popup_h);

        float c_x = rect.x + rect.width * 0.5f;
        int non_null = 0;
        float height_sum = 0;
        if (title != nullptr) height_sum += title->get_height(), non_null++;
        if (input_box != nullptr) height_sum += input_box->get_height(), non_null++;
        if (description != nullptr) height_sum += description->get_height(), non_null++;
        if (button != nullptr) height_sum += button->get_height(), non_null++;
        float y_gap = max(8.f, (rect.height - height_sum) / (non_null + 1));
        float y_pos = rect.y + y_gap;

        if (title != nullptr)
            title->set_pos(c_x - title->get_width() * 0.5f, y_pos), y_pos += y_gap + title->get_height();
        if (input_box != nullptr)
            input_box->set_pos(c_x - input_box->get_width() * 0.5f, y_pos), y_pos += y_gap + input_box->get_height();
        if (description != nullptr)
            description->set_pos(c_x - description->get_width() * 0.5f, y_pos), y_pos += y_gap + description->get_height();
        if (button != nullptr)
            button->set_pos(c_x - button->get_width() * 0.5f, y_pos), y_pos += y_gap + button->get_height();
    } else
    {
        float padding = min(toggle_h, max(16.f, max_h * 0.04f));
        if (description != nullptr)
            description->set_width(max(200.f, popup_w - 2.f * panel->get_padding()));

        float fixed_h = padding;
        if (title != nullptr) fixed_h += title->get_height() + padding;
        if (description != nullptr) fixed_h += description->get_height() + padding;
        fixed_h += padding; // panel bottom gap
        if (button != nullptr) fixed_h += button->get_height() + padding;

        float avail_panel_h = max(toggle_h * 3.f, max_h - 40.f - fixed_h);
        int rows = clamp((int)floor(avail_panel_h / toggle_h), 3, base_rows);
        panel->set_size(popup_w, rows);

        float height_sum = fixed_h + panel->get_height();
        rect = Rectangle(cx - popup_w * 0.5f, cy - height_sum * 0.5f, popup_w, height_sum);

        float c_x = rect.x + rect.width * 0.5f;
        float y_pos = rect.y + padding;
        if (title != nullptr)
            title->set_pos(c_x - title->get_width() * 0.5f, y_pos), y_pos += title->get_height() + padding;
        if (description != nullptr)
            description->set_pos(rect.x + panel->get_padding(), y_pos), y_pos += description->get_height() + padding;
        panel->set_pos(c_x - panel->get_width() * 0.5f, y_pos), y_pos += panel->get_height() + padding;
        if (button != nullptr)
            button->set_pos(c_x - button->get_width() * 0.5f, y_pos), y_pos += button->get_height() + padding;
    }
}

void PopupHandler::update()
{
    if (active)
    {
        if (input_box != nullptr)
            input_box->update();
        if (panel != nullptr)
            panel->update();
        if (button != nullptr)
            button->update();
        if (description != nullptr)
        {
            if (input_box != nullptr)
                description->set_var_str({ input_box->get_text() });
            if (panel != nullptr)
                description->set_var_str({ panel->get_selected() });
        }
        if ((!CheckCollisionPointRec(mouse, rect) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) || IsKeyPressed(KEY_ENTER))
        {
            return_call = true;
        }
    }
    if (return_call)
    {
        if (button != nullptr)
            button->reset();
        if (input_box != nullptr)
            input_box->unfocus();
        active = return_call = false;
        scene = init_id;
    }
}

void PopupHandler::update_keyboard()
{
    if (active)
    {
        if (input_box != nullptr)
            input_box->update_keyboard();
        if (description != nullptr)
        {
            if (input_box != nullptr)
                description->set_var_str({ input_box->get_text() });
            if (panel != nullptr)
                description->set_var_str({ panel->get_selected() });
        }
        if (IsKeyPressed(KEY_ENTER))
            return_call = true;
    }
    if (return_call)
    {
        if (button != nullptr)
            button->reset();
        if (input_box != nullptr)
            input_box->unfocus();
        active = return_call = false;
        scene = init_id;
    }
}

void PopupHandler::draw()
{
    if (active)
    {
        DrawRectangleRounded(rect, 0.1f, 10, theme.background);
        if (title != nullptr)
            title->draw();
        if (input_box != nullptr)
            input_box->draw();
        if (panel != nullptr)
            panel->draw();
        if (description != nullptr)
            description->draw();
        if (button != nullptr)
            button->draw();
    }
}

void PopupHandler::set_active()
{
    active = true;
    init_id = scene;
    if (input_box != nullptr)
        input_box->focus();
}

void PopupHandler::refresh_font_metrics()
{
    if (title != nullptr) title->refresh_font_metrics();
    if (description != nullptr) description->refresh_font_metrics();
    if (button != nullptr) button->refresh_font_metrics();
}

string PopupHandler::input_text()
{
    if (input_box != nullptr)
        return input_box->get_text();
    return "";
}

string PopupHandler::get_selected()
{
    if (panel != nullptr)
        return panel->get_selected();
    return "";
}

void PopupHandler::set_selected(const string& option)
{
    if (panel != nullptr)
        panel->set_selected(option);
}

string PopupHandler::input_number()
{
    return input_box->get_number();
}

bool PopupHandler::is_numeric()
{
    return input_box->is_numeric();
}

bool PopupHandler::needs_update()
{
    if (panel != nullptr)
        return panel->was_pressed();
    return false;
}
