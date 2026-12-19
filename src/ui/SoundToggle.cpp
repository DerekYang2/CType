#include "SoundToggle.h"

const int SOUND_PER_ROW = 4;

SoundToggle::SoundToggle(float x, float y, float w, float h, string init_folder) : ToggleGroup(x, y, h, 0, { "anything" }, true), item_h(h)
{
    tot_width = w;
    text.clear();

    sample_paths.push_back("");
    text.push_back("off");
    // Record sample sound path from each folder (loaded lazily on click)
    vector<pair<string, string>> subdirs = directory_subdirs(SOUNDS_FOLDER);
    sort(subdirs.begin(), subdirs.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    for (auto& [dir_str, name_str] : subdirs)
    {
        vector<string> wav_paths = directory_files(dir_str, ".wav");
        if (wav_paths.empty()) continue;
        sort(wav_paths.begin(), wav_paths.end());
        sample_paths.push_back(wav_paths[0]);
        text.push_back(std::move(name_str));
    }

    for (int i = 0; i < text.size(); i++)
    {
        if (text[i] == init_folder)
            selected = i;
    }

    font_size = MeasureFontSize("A", INT_MAX, h / 1.5f);

    hitbox.clear();
    for (int i = 0; i < text.size(); i++)
        hitbox.push_back({ 0, 0, 0, h });
    hover.assign(hitbox.size(), false);

    padding = h / 5;
    layout_items();
}

SoundToggle::~SoundToggle()
{
    unload_preview();
}

void SoundToggle::layout_items()
{
    layout_grid(tot_width, item_h, SOUND_PER_ROW, cols);
}

void SoundToggle::set_width(float w)
{
    tot_width = max(120.f, w);
    layout_items();
}

void SoundToggle::unload_preview()
{
    unload_sound_safe(preview_sound);
    preview_index = -1;
}

void SoundToggle::draw()
{
    const float stroke_w = 3.f;
    Rectangle active_bounds = has_custom_bounds ? bounds : Rectangle{ 0, 0, (float)gameScreenWidth, (float)gameScreenHeight };
    Rectangle vis_bounds = { active_bounds.x - 30.f, active_bounds.y - 30.f, active_bounds.width + 60.f, active_bounds.height + 60.f };

    int hover_idx = -1;
    vector<int> index_order = build_grid_draw_order(vis_bounds, hover_idx);

    for (int i : index_order)
    {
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
        float border = (i == selected || hover[i]) ? stroke_w : 0;
        DrawRectangleRoundedAlign(hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, hitbox[i].width + 2 * border + 2 * pressed, hitbox[i].height + 2 * border + 2 * pressed, 0.35f, roundedSegments(hitbox[i].height), rect_col, CENTER, CENTER);

        string formatted_text = text[i];
        replace(formatted_text.begin(), formatted_text.end(), '_', ' ');
        float draw_fs = font_size;
        if (MeasureTextEx(formatted_text, draw_fs).x > hitbox[i].width * 0.9f)
            draw_fs = MeasureFontSize(formatted_text, max(10.f, hitbox[i].width * 0.9f), hitbox[i].height * 0.8f);
        DrawTextAlign(formatted_text, hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, draw_fs, text_col, CENTER, CENTER);
    }
}

void SoundToggle::update()
{
    ToggleGroup::update();
    if (was_pressed())
    {
        if (get_selected() == "off") // off has no sound
        {
            unload_preview();
            return;
        }
        if (preview_index != selected || !IsSoundReady(preview_sound))
        {
            unload_preview();
            if (selected >= 0 && selected < (int)sample_paths.size() && !sample_paths[selected].empty())
            {
                preview_sound = load_wav_sound(sample_paths[selected]);
                if (IsSoundReady(preview_sound))
                {
                    SetSoundVolume(preview_sound, 1.0f);
                    preview_index = selected;
                }
            }
        }
        if (IsSoundReady(preview_sound))
            PlaySound(preview_sound);
    }
}

Rectangle SoundToggle::bounding_box()
{
    return Rectangle(corner.x, corner.y, tot_width, get_height());
}

string SoundToggle::get_selected()
{
    if (text.empty() || selected < 0 || selected >= (int)text.size())
        return "off";
    return text[selected];
}

float SoundToggle::get_width()
{
    return tot_width;
}

float SoundToggle::get_height()
{
    if (hitbox.empty()) return 0.f;
    float h = hitbox[0].height;
    float pad = h / 5;
    int tot_rows = ceil_div((int)hitbox.size(), cols);
    return tot_rows * h + (tot_rows + 1) * pad;
}
