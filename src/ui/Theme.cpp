#include "Theme.h"
#include <filesystem>
#include "jsonparser.h"

const string THEMES_FOLDER = "themes";
const string THEMES_JSON = THEMES_FOLDER + "/_themes.json";
unordered_map<string, Theme> theme_map;

Theme::Theme() : background(BLACK), main(BLACK), caret(BLACK), sub(BLACK), text(BLACK), error(BLACK), error_extra(BLACK) {}

Theme::Theme(Color background, Color main, Color caret, Color sub, Color sub_alt, Color text, Color error, Color error_extra): background(background), main(main), caret(caret), sub(sub), sub_alt(sub_alt), text(text), error(error), error_extra(error_extra)
{
}


/**
 * For now, only meant for fetching specific css variables used by monkeytype
 * TODO: check if themes folder includes new themes
*/
static bool is_valid_hex_color(const string& hex)
{
    return (hex.size() == 3 || hex.size() == 6 || hex.size() == 8) &&
           std::all_of(hex.begin(), hex.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

static void load_themes_from_cache()
{
    RSJresource themes_json(readFile(THEMES_JSON));
    for (auto& [theme_name, json_obj] : themes_json.as_object())
    {
        if (theme_name.empty()) continue;
        string bg = json_obj["bg-color"].as<string>();
        string mn = json_obj["main-color"].as<string>();
        string ca = json_obj["caret-color"].as<string>();
        string sb = json_obj["sub-color"].as<string>();
        string sa = json_obj["sub-alt-color"].as<string>();
        string tx = json_obj["text-color"].as<string>();
        string er = json_obj["error-color"].as<string>();
        string ee = json_obj["error-extra-color"].as<string>();
        if (!is_valid_hex_color(bg) || !is_valid_hex_color(mn) || !is_valid_hex_color(ca) || !is_valid_hex_color(sb) ||
            !is_valid_hex_color(sa) || !is_valid_hex_color(tx) || !is_valid_hex_color(er) || !is_valid_hex_color(ee))
            continue;
        theme_map[theme_name] = Theme(hexToColor(bg), hexToColor(mn), hexToColor(ca), hexToColor(sb), hexToColor(sa), hexToColor(tx), hexToColor(er), hexToColor(ee));
    }
}

void fetch_themes()
{
    bool regenerated = false;
    if (!FileExists(THEMES_JSON.c_str()))
    {
        refresh_themes();
        regenerated = true;
    }
    load_themes_from_cache();
    if (theme_map.empty() && !regenerated)
    {
        refresh_themes();
        load_themes_from_cache();
    }
}

void refresh_themes()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(THEMES_FOLDER, ec) || ec || !fs::is_directory(THEMES_FOLDER, ec) || ec)
        return;

    RSJresource themes_json("{}");
    vector<string> css_files = directory_files(THEMES_FOLDER, ".css");
    for (const string& filepath : css_files)
    {
        size_t slash_pos = filepath.find_last_of('/');
        string filename = (slash_pos != string::npos) ? filepath.substr(slash_pos + 1) : filepath;
        size_t dot_pos = filename.find_last_of('.');
        string name = (dot_pos != string::npos) ? filename.substr(0, dot_pos) : filename;
        // Replace all '_' with ' ' 
        replace(name.begin(), name.end(), '_', ' ');

        std::stringstream buffer(readFile(filepath));
        string line;
        unordered_map<string, string> object_map;
        // Process file
        while (getline(buffer, line))
        {
            // erase tabs, CR, and spaces
            line.erase(std::remove(line.begin(), line.end(), '\t'), line.end());
            line.erase(std::remove(line.begin(), line.end(), '\r'), line.end());
            line.erase(std::remove(line.begin(), line.end(), ' '), line.end());
            // Skip empty lines and lines that don't contain ':'
            if (line.empty() || line.find(':') == std::string::npos)
            {
                continue;
            }
            // Split line by ':'
            vector<string> halves = split_string(line, ':');
            if (halves.size() != 2) continue;
            // first half (name) 
            if (halves[0].empty() || halves[0].find("--") == std::string::npos) continue;
            int dash_idx = halves[0].find("--");
            std::string prop_name = halves[0].substr(dash_idx + 2);
            // Second half (value)
            if (halves[1].empty() || halves[1].find('#') == std::string::npos || halves[1].find(';') == std::string::npos) continue;
            // Substring from # to ;
            int hashtag_idx = halves[1].find('#'), semicolon_idx = halves[1].find(';', hashtag_idx);
            std::string value = substrE(halves[1], hashtag_idx + 1, semicolon_idx);
            
            // If valid hex string
            if (is_valid_hex_color(value))
            {
                object_map[prop_name] = value;
            }
        }
        if (object_map.contains("bg-color") && object_map.contains("main-color") && object_map.contains("caret-color") && object_map.contains("sub-color") && object_map.contains("sub-alt-color") && object_map.contains("text-color") && object_map.contains("error-color") && object_map.contains("error-extra-color"))
        {
            themes_json[name] = RSJresource("{}");
            themes_json[name]["bg-color"] = RSJresource(json_quote(object_map["bg-color"]));
            themes_json[name]["main-color"] = RSJresource(json_quote(object_map["main-color"]));
            themes_json[name]["caret-color"] = RSJresource(json_quote(object_map["caret-color"]));
            themes_json[name]["sub-color"] = RSJresource(json_quote(object_map["sub-color"]));
            themes_json[name]["sub-alt-color"] = RSJresource(json_quote(object_map["sub-alt-color"]));
            themes_json[name]["text-color"] = RSJresource(json_quote(object_map["text-color"]));
            themes_json[name]["error-color"] = RSJresource(json_quote(object_map["error-color"]));
            themes_json[name]["error-extra-color"] = RSJresource(json_quote(object_map["error-extra-color"]));
        } else
        {
            cout << "ERROR loading theme: " << name << endl;
        }
    }
    writeText(THEMES_JSON, themes_json.as_str());
}

void init_theme(string theme_name)
{
    replace(theme_name.begin(), theme_name.end(), '_', ' ');
    if (theme_map.contains(theme_name))
        theme = theme_map[theme_name];
    else  // TODO: should this be changed to a different default theme?
    {
        theme = Theme(
            rgb(36, 41, 51), // background
            rgb(217, 222, 233), // main
            rgb(217, 222, 233), // caret
            rgb(118, 139, 165), // sub 
            rgb(27, 31, 39), // sub-alt
            rgb(217, 222, 233), // text 
            rgb(179, 93, 105), // error
            rgb(117, 61, 69) // error_extra
        );
    }
}