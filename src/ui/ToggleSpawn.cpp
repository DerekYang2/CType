#include "ToggleSpawn.h"

ToggleSpawn::ToggleSpawn(float c_x, float y, float height, PopupHandler* popup, Texture* texture) : hitbox{ 0, y, 0, height }, popup(popup), texture(texture)
{
    cx = c_x;  // Center x
    current_label = popup->get_selected();
    button = new Button(0, 0, hitbox.height, current_label, texture, [=] {
        popup->set_active();
        switch_popup();
    });
    hitbox.width = button->get_width();
    hitbox.x = cx - hitbox.width * 0.5f;
    // Set button position
    button->set_pos(hitbox.x, hitbox.y);
}

void ToggleSpawn::update()
{
    // Update trigger button if not already on POPUP
    if (scene != POPUP)
        button->update();
    // Sync button text whenever popup selection changed
    string selected = popup->get_selected();
    if (selected != current_label)
    {
        current_label = selected;
        button->set_text(current_label);
        hitbox.width = button->get_width();
        hitbox.x = cx - hitbox.width * 0.5f;
        button->set_pos(hitbox.x, hitbox.y);
    }
}

void ToggleSpawn::draw()
{
    button->draw();
}

void ToggleSpawn::set_pos(float x2, float y2)
{
    cx = x2;
    hitbox.x = cx - hitbox.width * 0.5f;
    hitbox.y = y2;
    // Set button position
    button->set_pos(hitbox.x, hitbox.y);
}

void ToggleSpawn::refresh_font_metrics()
{
    if (button == nullptr) return;
    button->refresh_font_metrics();
    hitbox.width = button->get_width();
    hitbox.x = cx - hitbox.width * 0.5f;
    button->set_pos(hitbox.x, hitbox.y);
}

bool ToggleSpawn::needs_update()
{
    return popup->needs_update();
}

string ToggleSpawn::get_selected()
{
    return popup->get_selected();
}

void ToggleSpawn::set_selected(const string& option)
{
    popup->set_selected(option);
    current_label = popup->get_selected();
    button->set_text(current_label);
    hitbox.width = button->get_width();
    hitbox.x = cx - hitbox.width * 0.5f;
    button->set_pos(hitbox.x, hitbox.y);
}