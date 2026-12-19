#include "SettingBar.h"

/**
 * store popuphandler
 * if toggleGroup PRESSED = custom, activate popuphandler
 * if toggle group selected = custom, return popuphandler input value
*/

SettingBar::SettingBar(float center_x, float center_y, vector<Toggle*> toggle_list, ToggleGroup* toggleGroup, PopupHandler* popupHandler) : cx(center_x), cy(center_y), toggles(toggle_list), toggle_group(toggleGroup), popup_handler(popupHandler)
{
    h = toggle_group->get_height();
    base_space_width = toggleGroup->space_width();
    base_group_padding = toggleGroup->space_width();
    space_width = base_space_width;
    for (auto t : toggles)
        toggle_map[trim(t->get_text())] = t;

    layout();
}

void SettingBar::refresh_font_metrics()
{
    for (Toggle* t : toggles)
        if (t != nullptr) t->refresh_font_metrics();
    if (toggle_group != nullptr)
    {
        toggle_group->refresh_font_metrics();
        h = toggle_group->get_height();
        base_space_width = toggle_group->space_width();
        base_group_padding = toggle_group->space_width();
        space_width = base_space_width;
    }
    layout();
}

void SettingBar::layout()
{
    float toggles_raw_w = 0.f;
    for (auto t : toggles)
        toggles_raw_w += t->get_width();

    auto single_row_total = [&](float sp, float group_w) {
        return toggles_raw_w + toggles.size() * sp + 2.f * sp + sp * 0.3f + group_w + sp;
    };

    toggle_group->set_padding(base_group_padding);
    float natural_w = single_row_total(base_space_width, toggle_group->get_width());

    if (max_width_limit <= 0.f || natural_w <= max_width_limit + 0.5f)
    {
        stacked = false;
        space_width = base_space_width;
        tot_width = natural_w;
        tot_height = h + space_width;
    } else
    {
        float min_space = max(6.f, base_space_width * 0.55f);
        float min_group_pad = max(8.f, base_group_padding * 0.55f);
        toggle_group->set_padding(min_group_pad);
        float min_single_w = single_row_total(min_space, toggle_group->get_width());

        if (min_single_w <= max_width_limit + 0.5f)
        {
            stacked = false;
            float t = clamp((max_width_limit - min_single_w) / max(1.f, natural_w - min_single_w), 0.f, 1.f);
            space_width = min_space + t * (base_space_width - min_space);
            toggle_group->set_padding(min_group_pad + t * (base_group_padding - min_group_pad));
            tot_width = single_row_total(space_width, toggle_group->get_width());
            tot_height = h + space_width;
        } else
        {
            // Two-row compact stack so punctuation, numbers, and custom duration stay clickable at 640px wide
            stacked = true;
            space_width = max(10.f, base_space_width * 0.75f);
            float max_inner = max(200.f, max_width_limit - 2.f * space_width);

            toggle_group->set_padding(base_group_padding);
            if (toggle_group->get_width() > max_inner)
            {
                float group_pad = base_group_padding;
                while (group_pad > 6.f && toggle_group->get_width() > max_inner)
                {
                    group_pad = max(6.f, group_pad - 2.f);
                    toggle_group->set_padding(group_pad);
                }
            }

            float row1_gap = space_width;
            float row1_w = toggles_raw_w + (toggles.size() > 1 ? (toggles.size() - 1) * row1_gap : 0.f);
            if (row1_w > max_inner && toggles.size() > 1)
            {
                row1_gap = max(6.f, (max_inner - toggles_raw_w) / (float)(toggles.size() - 1));
                row1_w = toggles_raw_w + (toggles.size() - 1) * row1_gap;
            }
            float row2_w = toggle_group->get_width();
            tot_width = max(row1_w, row2_w) + 2.f * space_width;
            float v_pad = 3.f;
            float sep_h = 2.f;
            tot_height = 2.f * h + 4.f * v_pad + sep_h;

            float row1_y = cy - tot_height * 0.5f + v_pad;
            float x_pos = cx - row1_w * 0.5f;
            for (auto toggle : toggles)
            {
                toggle->set_pos(x_pos, row1_y);
                x_pos += toggle->get_width() + row1_gap;
            }
            float row2_y = cy + sep_h * 0.5f + v_pad;
            toggle_group->set_pos(cx - row2_w * 0.5f, row2_y);
            return;
        }
    }

    float x_pos = cx - tot_width * 0.5f;
    float toggle_span = 0;
    for (auto toggle : toggles)
    {
        toggle_span += toggle->get_width() + space_width;
    }
    separator_x = x_pos + toggle_span + space_width;
    for (auto toggle : toggles)
    {
        x_pos += space_width;
        toggle->set_pos(x_pos, cy - h * 0.5f);
        x_pos += toggle->get_width();
    }
    x_pos += 2 * space_width + space_width * 0.3f;
    toggle_group->set_pos(x_pos, cy - h * 0.5f);
}

void SettingBar::set_pos(float center_x, float center_y)
{
    cx = center_x;
    cy = center_y;
    layout();
}

void SettingBar::set_max_width(float max_w)
{
    max_width_limit = max(240.f, max_w);
    layout();
}

float SettingBar::get_width()
{
    return tot_width;
}

float SettingBar::get_height()
{
    return tot_height;
}

void SettingBar::update()
{
    for (auto& [label, toggle] : toggle_map)
        toggle->update();
    toggle_group->update();
    popup_handler->update();
    if (toggle_group->was_pressed() && toggle_group->get_selected() == "custom")  // if custom pressed
    {
        popup_handler->set_active();
        // need to switch scene to popup
        switch_popup();
    }
}

void SettingBar::draw()
{
    float padding = space_width / 2;  // also equal to y padding
    DrawRectangleRoundedAlign(cx, cy, tot_width, tot_height, 0.3f, 4, theme.sub_alt, CENTER, CENTER); 
    if (stacked)
    {
        float sep_h = max(2.f, space_width * 0.15f);
        DrawRectangleAlign(cx, cy, max(40.f, tot_width - 2.f * space_width), sep_h, theme.background, CENTER, CENTER);
    } else
    {
        DrawRectangleAlign(separator_x, cy, space_width * 0.3f, h + padding * 0.8f, theme.background, LEFT, CENTER);
    }
    for (auto& [label, toggle] : toggle_map)
        toggle->draw();
    toggle_group->draw();
}

bool SettingBar::needs_update()
{
    bool recent_update = false;  // Does not include the toggle group (these toggles such as time do not require a test refresh)
    for (auto& [label, toggle] : toggle_map)
        recent_update |= toggle->was_pressed();
    return recent_update;
}

bool SettingBar::is_toggled(string str)
{
    auto it = toggle_map.find(str);
    if (it == toggle_map.end())
        return false;
    return it->second->toggled();
}

string SettingBar::custom_input()
{
    return popup_handler->is_numeric() ? popup_handler->input_number() : popup_handler->input_text();
}

string SettingBar::group_selected()
{
    string ret = toggle_group->get_selected();
    if (ret == "custom")
    {
        ret = custom_input();
    }
    return ret;
}

