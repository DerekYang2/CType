#include "Settings.h"
#include "HorizontalGroup.h"

const float MENU_HEIGHT = 50;
const float SETTING_PADDING = 100;
string setting_path = "data/settings.json";
RSJresource setting_json;
Scrollbar* scrollbar;
Rectangle boundary;
HorizontalGroup* menu_group;
FontToggle* font_toggle;
SoundToggle* sound_toggle;

static const list<string> headings_list{ "Behavior", "Input", "Appearance", "Theme", "Font", "Sound" };
unordered_map<string, string> section_name;
unordered_map<string, Button*> menu_button;
unordered_map<string, Textbox*> heading_text;
unordered_map<string, vector<UIObject*>> heading_objects;
static unordered_map<string, TogglePanel*> section_panels;
static unordered_map<string, float> heading_target_offset;

// Toggle descriptions
unordered_map<string, vector<pair<string, string>>> toggle_descriptions({
    { "Behavior",
        {
            {"Quick Restart", "Allows restarting the test by pressing 'tab'."},
            {"Debug Mode", "Allows debugging functions."}
        }
    },
    { "Input",
        {
            {"Strict Space", "When enabled, pressing space at the beginning of a word will insert a space character."},
            {"Replace Typos", "Typos will override the correct character instead of just displaying the correct character with an error color."}
        }
    },
    { "Appearance",
        {
            {"Show WPM",  "Displays the live WPM on the test screen."},
            {"Tape Mode", "Only shows one line which scrolls horizontally."},
            {"Show PB Line", "Displays your personal best reference line on the results graph."}
        }
    }
});

void release_settings_assets()
{
    if (font_toggle) font_toggle->unload_previews();
    if (sound_toggle) sound_toggle->unload_preview();
}

void relayout_settings()
{
    if (scrollbar == nullptr) return;

    float pad_x = clamp(gameScreenWidth * 0.06f, 24.f, SETTING_PADDING);
    float pad_bottom = clamp(gameScreenHeight * 0.09f, 85.f, SETTING_PADDING);
    float content_w = min(1720.f, max(280.f, gameScreenWidth - 2.f * pad_x));
    float content_x = (gameScreenWidth - content_w) * 0.5f;

    menu_group->set_max_width(max(280.f, gameScreenWidth - 40.f));
    float menu_h = menu_group->get_height();
    // Keep menu_group below window controls (y=0..50) and below top-left logo (x=25..127, y=25..75) when narrow
    float menu_left = gameScreenWidth * 0.5f - menu_group->get_width() * 0.5f;
    float min_menu_top = (menu_left < 135.f) ? 80.f : 54.f;
    float pad_top = max(clamp(gameScreenHeight * 0.09f, 62.f, SETTING_PADDING), min_menu_top + menu_h * 0.5f);
    float boundary_top = max(pad_top + MENU_HEIGHT, pad_top + menu_h * 0.5f + 14.f);

    boundary = Rectangle(content_x, boundary_top, content_w, max(100.f, gameScreenHeight - boundary_top - pad_bottom));
    menu_group->set_center(gameScreenWidth * 0.5f, pad_top);

    font_toggle->set_width(content_w);
    font_toggle->set_bounds(boundary);
    theme_toggle->set_width(content_w);
    theme_toggle->set_bounds(boundary);
    sound_toggle->set_width(content_w);
    sound_toggle->set_bounds(boundary);

    for (auto& [sec, panel] : section_panels)
    {
        panel->set_width(content_w);
        panel->set_bounds(boundary);
    }
    for (const string& heading : headings_list)
    {
        heading_text[heading]->set_width(content_w);
    }

    float y_pos = boundary.y;
    for (const string& heading : headings_list)
    {
        UIObject* title_obj = heading_text[heading];
        title_obj->set_pos(boundary.x, y_pos);
        heading_target_offset[heading] = -(y_pos - boundary.y);
        y_pos += title_obj->get_height();
        for (auto obj : heading_objects[heading])
        {
            obj->set_pos(boundary.x, y_pos);
            y_pos += obj->get_height();
        }
    }

    float content_h = max(boundary.height, (y_pos - boundary.y) + 40.f);
    constexpr float bar_w = 10;
    scrollbar->reconfigure(gameScreenWidth - bar_w / 3, boundary.y, bar_w, boundary.height, boundary.height, content_h);
}

void init_settings()
{
    RSJresource default_json(
    R"(
    { 
        "Behavior" : {
            "quick restart": { "options": ["off", "on"], "default": 1 },
            "debug mode" : { "options": ["off", "on"], "default": 0 }
        }, 
        "Input": {
            "strict space" : { "options": ["off", "on"], "default": 0 }, 
            "replace typos": { "options": ["off", "on"], "default": 0 }
        },
        "Appearance" : {
            "show wpm" : { "options": ["off", "on"], "default": 1 },
            "tape mode" : { "options": ["off", "on"], "default": 0 },
            "show pb line" : { "options": ["off", "on"], "default": 1 }
        },
        "Theme" : {
            "name" : "serika dark"
        },
        "Font" : {
            "path" : "fonts/RobotoMono.ttf"
        },
        "Sound" : {
            "path" : "nk_creams"
        }
    }  
    )");
    // check if settings file exists
    if (!FileExists(setting_path.c_str()))
    {
        writeText(setting_path, default_json.as_str());
    }

    setting_json = RSJresource(readFile(setting_path));
    if (setting_json.type() != RSJ_OBJECT)
        setting_json = default_json;

    // Fill any missing parameters from default
    auto setting_map = setting_json.as_map<string>();
    for (auto& [key, value] : default_json.as_map<string>())  // Fill in sections
    {
        if (!setting_map.contains(key))
        {
            setting_json[key] = value;
        }
    }
    for (auto& [section, section_content] : default_json.as_object())  // Fill in each section
    {
        auto section_map = setting_json[section].as_map<string>();
        for (auto& [key, value] : section_content.as_map<string>())
        {
            if (!section_map.contains(key))
            {
                setting_json[section][key] = value;
            }
        }
    }

    // Initialise UI ---------------------------------------------------------------------------
    float init_pad_x = clamp(gameScreenWidth * 0.06f, 24.f, SETTING_PADDING);
    float init_content_w = min(1720.f, max(280.f, gameScreenWidth - 2.f * init_pad_x));
    float init_content_x = (gameScreenWidth - init_content_w) * 0.5f;
    boundary = Rectangle(init_content_x, SETTING_PADDING + MENU_HEIGHT, init_content_w, max(100.f, gameScreenHeight - 2 * SETTING_PADDING - MENU_HEIGHT));

    // FONT/THEME OBJECTS: Initialize themes and fonts first as they are required to initialize other objects
    init_font(setting_json["Font"]["path"].as<string>());  // INITIALIZE GLOBAL FONT 
    font_toggle = new FontToggle(init_content_x, 0, init_content_w, 40, font_path);
    font_toggle->set_bounds(boundary);
    heading_objects["Font"].push_back(font_toggle);

    fetch_themes();
    theme_toggle = new ThemeToggle(init_content_x, 0, init_content_w, 40, setting_json["Theme"]["name"].as<string>());
    theme_toggle->set_bounds(boundary);
    init_theme(theme_toggle->get_selected());  // INITIALIZE GLOBAL THEME
    heading_objects["Theme"].push_back(theme_toggle);

    // Menu buttons
    float x_pos = init_content_x;
    vector<UIObject*> button_list;
    for (const string& heading : headings_list)
    {
        menu_button[heading] = new Button(x_pos, SETTING_PADDING, MENU_HEIGHT - 6, heading, NULL, "jump to " + heading);
        x_pos += menu_button[heading]->get_width();
        button_list.push_back(menu_button[heading]);
    }
    menu_group = new HorizontalGroup(gameScreenWidth * 0.5f, SETTING_PADDING, MENU_HEIGHT/2, button_list, true);
    ui_objects.alloc(menu_group, SETTINGS);

    // Titles (heading)
    for (const string& heading : headings_list)
    {
        heading_text[heading] = new Textbox(init_content_x, 0, init_content_w, 50, "\n" + heading, font_measure.title(), "main", true);
    }

    // Sounds
    sound_toggle = new SoundToggle(init_content_x, 0, init_content_w, 40, setting_json["Sound"]["path"].as<string>());
    load_sound_effects(SOUNDS_FOLDER + "/" + sound_toggle->get_selected());
    sound_toggle->set_bounds(boundary);
    heading_objects["Sound"].push_back(sound_toggle);

    // Generic toggle objects 
    for (string SETTING_SECTION : {"Behavior", "Input", "Appearance"})
    {
        vector<ToggleGroup*> toggle_pointers;
        for (auto& [key, value] : setting_json[SETTING_SECTION].as_object())
        {
            vector<string> options;
            for (auto& str : value["options"].as_array())
                options.push_back(str.as<string>());
            if (options.empty())
            {
                for (auto& str : default_json[SETTING_SECTION][key]["options"].as_array())
                    options.push_back(str.as<string>());
                if (options.empty())
                    options = { "off", "on" };
            }
            int def_idx = clamp(value["default"].as<int>(), 0, max(0, (int)options.size() - 1));
            setting_toggle[key] = new ToggleGroup(0, 0, font_measure.medium_height, def_idx, options, true);
            ui_objects.alloc(setting_toggle[key], SETTINGS);
            section_name[key] = SETTING_SECTION;
        }
        vector<string> toggles_ordered = default_json[SETTING_SECTION].get_keys();
        for (auto& str : toggles_ordered)
        {
            toggle_pointers.push_back(setting_toggle[str]);
        }
        TogglePanel* display_panel = new TogglePanel(init_content_x, 0, init_content_w, toggle_pointers, toggle_descriptions[SETTING_SECTION]);
        display_panel->set_bounds(boundary);
        section_panels[SETTING_SECTION] = display_panel;
        heading_objects[SETTING_SECTION].push_back(display_panel);
    }

    // Allocate all setting UIObjects
    for (const string& heading : headings_list)
    {
        ui_objects.alloc(heading_text[heading], SETTINGS);
        for (auto obj : heading_objects[heading])
            ui_objects.alloc(obj, SETTINGS);
    }

    // Set all menu button functions (reading live offsets updated by relayout_settings)
    for (const string& heading : headings_list)
    {
        menu_button[heading]->attach_trigger([heading] {
            float cur_offset = scrollbar->get_offset();
            scrollbar->shift(0, cur_offset - heading_target_offset[heading]);
        });
    }

    // Initialise scrollbar 
    constexpr float bar_w = 10;
    scrollbar = new Scrollbar(gameScreenWidth - bar_w / 3, boundary.y, bar_w, boundary.height, boundary.height, boundary.height);
    for (const string& heading : headings_list)
    {
        scrollbar->add_child(heading_text[heading]);
        for (auto obj : heading_objects[heading])
        {
            scrollbar->add_child(obj);
        }
    }
    ui_objects.alloc(scrollbar, SETTINGS);

    relayout_settings();
}

void write_settings()
{
    // Update settings json behavior toggles
    for (auto &[label, toggle] : setting_toggle)
    {
        setting_json[section_name[label]][label]["default"] = toggle->selected_index();
    }
    
    setting_json["Theme"]["name"] = RSJresource(json_quote(theme_toggle->get_selected()));
    setting_json["Font"]["path"] = RSJresource(json_quote(font_path));
    setting_json["Sound"]["path"] = RSJresource(json_quote(sound_toggle->get_selected()));
    // Update settings file
    writeText(setting_path, setting_json.as_str());
}

void update_settings()
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        preserve_words_from_settings = true;
        switch_start();
    }
}

void draw_settings()
{
    ClearBackground(theme.background);
}

// Draw padding and taskbar on top
void draw_borders()
{
    // Draw rectangle above boundary
    DrawRectangle(0, 0, gameScreenWidth, boundary.y, theme.background);
    // Draw rectangle below boundary
    DrawRectangleAlign(0, gameScreenHeight, gameScreenWidth, gameScreenHeight - (boundary.y + boundary.height), theme.background, LEFT, BOTTOM);
    menu_group->draw();
    draw_taskbar();
    scrollbar->draw();
    menu_group->draw_hint();
}
