#include <filesystem>
#include <cstdlib>
#include <set>
#include <unordered_set>
#include "FontToggle.h"

const int FONT_PER_ROW = 4;

static string normalize_font_key(string p)
{
    replace(p.begin(), p.end(), '\\', '/');
#ifdef _WIN32
    transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)tolower(c); });
#endif
    return p;
}

static string normalize_display_key(const string& name)
{
    string out;
    out.reserve(name.size());
    for (unsigned char c : name)
    {
        if (isalnum(c))
            out.push_back((char)tolower(c));
    }
    return out;
}

static string display_name_from_path(string str)
{
    replace(str.begin(), str.end(), '\\', '/');
    size_t lastSlashPos = str.find_last_of('/');
    if (lastSlashPos != std::string::npos)
        str.erase(0, lastSlashPos + 1);
    size_t lastDotPos = str.find_last_of('.');
    if (lastDotPos != std::string::npos)
        str.erase(lastDotPos);

    string raw_stem = str;
    std::string result = "";
    if (!str.empty())
    {
        result += (char)toupper((unsigned char)str[0]);
        // Replace camel case with space
        for (size_t i = 1; i + 1 < str.length(); i++)
        {
            if (isupper((unsigned char)str[i]) && (islower((unsigned char)str[i - 1]) || islower((unsigned char)str[i + 1])))
                result += ' ';
            result += str[i];
        }
        result.erase(std::remove(result.begin(), result.end(), '-'), result.end());
        if (str.length() > 1)
            result += str.back();
    }
    if (result.empty())
        result = raw_stem.empty() ? "?" : raw_stem;
    return result;
}

struct FontCandidate {
    string path;
    string display_name;
};

static vector<FontCandidate> collect_system_whitelist_fonts(const std::unordered_set<string>& seen_display_keys)
{
    namespace fs = std::filesystem;
    vector<FontCandidate> out;
    std::unordered_set<string> added_keys = seen_display_keys;

    auto try_add = [&](const fs::path& p, const string& display_name) {
        string dkey = normalize_display_key(display_name);
        if (dkey.empty() || added_keys.contains(dkey))
            return;
        std::error_code ec;
        if (!fs::is_regular_file(p, ec) || ec)
            return;
        string utf8_path;
        try
        {
            std::u8string u8 = p.generic_u8string();
            utf8_path.reserve(u8.size());
            for (char8_t ch : u8)
                utf8_path.push_back((char)ch);
        }
        catch (const fs::filesystem_error&)
        {
            return;
        }
        if (utf8_path.empty()) return;
        added_keys.insert(dkey);
        out.push_back({ utf8_path, display_name });
    };

#ifdef _WIN32
    vector<fs::path> font_dirs;
    const wchar_t* windir = _wgetenv(L"WINDIR");
    font_dirs.push_back(fs::path((windir && windir[0]) ? windir : L"C:/Windows") / L"Fonts");
    const wchar_t* local_app = _wgetenv(L"LOCALAPPDATA");
    if (local_app && local_app[0])
        font_dirs.push_back(fs::path(local_app) / L"Microsoft" / L"Windows" / L"Fonts");

    static const pair<const char*, const char*> win_whitelist[] = {
        { "arial.ttf",        "Arial" },
        { "calibri.ttf",      "Calibri" },
        { "CascadiaCode.ttf", "Cascadia Code" },
        { "CascadiaMono.ttf", "Cascadia Mono" },
        { "consola.ttf",      "Consolas" },
        { "cour.ttf",         "Courier New" },
        { "georgia.ttf",      "Georgia" },
        { "lucon.ttf",        "Lucida Console" },
        { "segoeui.ttf",      "Segoe UI" },
        { "SegUIVar.ttf",     "Segoe UI Variable" },
        { "tahoma.ttf",       "Tahoma" },
        { "times.ttf",        "Times New Roman" },
        { "trebuc.ttf",       "Trebuchet MS" },
        { "verdana.ttf",      "Verdana" }
    };
    for (const auto& [fname, dname] : win_whitelist)
    {
        for (const fs::path& dir : font_dirs)
            try_add(dir / fname, dname);
    }
#elif defined(__linux__)
    static const unordered_map<string, string> linux_whitelist = {
        { "adwaitamono-regular.ttf",     "Adwaita Mono" },
        { "cantarell-regular.ttf",       "Cantarell" },
        { "dejavusans.ttf",              "DejaVu Sans" },
        { "dejavusansmono.ttf",          "DejaVu Sans Mono" },
        { "dejavuserif.ttf",             "DejaVu Serif" },
        { "droidsansmono.ttf",           "Droid Sans Mono" },
        { "hack-regular.ttf",            "Hack" },
        { "liberationmono-regular.ttf",  "Liberation Mono" },
        { "liberationsans-regular.ttf",  "Liberation Sans" },
        { "liberationserif-regular.ttf", "Liberation Serif" },
        { "notosans-regular.ttf",        "Noto Sans" },
        { "notosansmono-regular.ttf",    "Noto Sans Mono" },
        { "notoserif-regular.ttf",       "Noto Serif" },
        { "ubuntu-r.ttf",                "Ubuntu" },
        { "ubuntumono-r.ttf",            "Ubuntu Mono" }
    };
    vector<fs::path> roots = { "/usr/share/fonts", "/usr/local/share/fonts" };
    const char* home = std::getenv("HOME");
    if (home && home[0])
        roots.push_back(fs::path(home) / ".local" / "share" / "fonts");

    for (const fs::path& root : roots)
    {
        std::error_code ec;
        if (!fs::exists(root, ec) || ec || !fs::is_directory(root, ec) || ec)
            continue;
        auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
        auto end = fs::recursive_directory_iterator();
        for (; !ec && it != end; it.increment(ec))
        {
            if (it.depth() > 4)
            {
                it.disable_recursion_pending();
                continue;
            }
            std::error_code file_ec;
            if (!it->is_regular_file(file_ec) || file_ec)
                continue;
            string fname = it->path().filename().string();
            transform(fname.begin(), fname.end(), fname.begin(), [](unsigned char c) { return (char)tolower(c); });
            auto found = linux_whitelist.find(fname);
            if (found != linux_whitelist.end())
                try_add(it->path(), found->second);
        }
    }
#elif defined(__APPLE__) || defined(__MACH__)
    vector<fs::path> font_dirs = { "/System/Library/Fonts/Supplemental", "/Library/Fonts" };
    const char* home = std::getenv("HOME");
    if (home && home[0])
        font_dirs.push_back(fs::path(home) / "Library" / "Fonts");

    static const pair<const char*, const char*> mac_whitelist[] = {
        { "Andale Mono.ttf",     "Andale Mono" },
        { "Arial.ttf",           "Arial" },
        { "Courier New.ttf",     "Courier New" },
        { "Georgia.ttf",         "Georgia" },
        { "Times New Roman.ttf", "Times New Roman" },
        { "Trebuchet MS.ttf",    "Trebuchet MS" },
        { "Verdana.ttf",         "Verdana" }
    };
    for (const auto& [fname, dname] : mac_whitelist)
    {
        for (const fs::path& dir : font_dirs)
            try_add(dir / fname, dname);
    }
#endif

    return out;
}

void init_font(string path)
{
    if (font_path == path && font.texture.id != 0) return;
    cout << "Loading font: " << path << endl;
    bool used_fallback = false;
    // Only fall back to embedded RobotoMono if no valid font is active yet (e.g., startup)
    Font new_font = load_font(path, &used_fallback, font.texture.id == 0);
    if (new_font.texture.id == 0)
        return;

    if (font.texture.id != 0 || font.glyphs != nullptr)
        UnloadFont(font);
    font = new_font;
    font_path = used_fallback ? (FONTS_FOLDER + "/RobotoMono.ttf") : path;
    set_active_bitmap_font_source(font_path);
    font_spacing = 12;  // Default Font
    font_measure.set_font(font);
}

FontToggle::FontToggle(float x, float y, float w, float h, string init_font_path) : ToggleGroup(x, y, h, 0, {"anything"}, true), item_h(h)
{
    tot_width = w;
    text.clear();

    vector<FontCandidate> candidates;
    std::unordered_set<string> seen_display_keys;

    // 1. Local portable fonts/ directory always takes priority
    vector<string> font_paths = directory_files(FONTS_FOLDER, ".ttf");
    sort(font_paths.begin(), font_paths.end());
    for (const string& p : font_paths)
    {
        string dname = display_name_from_path(p);
        seen_display_keys.insert(normalize_display_key(dname));
        candidates.push_back({ p, dname });
    }

    // 2. Append whitelisted OS system fonts if installed locally and not already bundled in fonts/
    vector<FontCandidate> sys_fonts = collect_system_whitelist_fonts(seen_display_keys);
    candidates.insert(candidates.end(), sys_fonts.begin(), sys_fonts.end());

    // Sort cleanly by display name (case-insensitive)
    sort(candidates.begin(), candidates.end(), [](const FontCandidate& a, const FontCandidate& b) {
        string ka = normalize_display_key(a.display_name);
        string kb = normalize_display_key(b.display_name);
        if (ka != kb) return ka < kb;
        return a.path < b.path;
    });

    text.clear();
    display_text.clear();
    for (const auto& c : candidates)
    {
        text.push_back(c.path);
        display_text.push_back(c.display_name);
    }

    // Previews are loaded lazily when visible inside SETTINGS
    fonts.assign(text.size(), Font{ 0 });
    font_loaded.assign(text.size(), false);
    cached_font_sizes.assign(text.size(), 0.f);

    selected = -1;
    string target_key = normalize_font_key(init_font_path);
    for (int i = 0; i < (int)text.size(); i++)
    {
        if (normalize_font_key(text[i]) == target_key)
        {
            selected = i;
            break;
        }
    }

    hitbox.clear();
    for (int i = 0; i < (int)text.size(); i++)
        hitbox.push_back({ 0, 0, 0, h });
    hover.assign(hitbox.size(), false);

    padding = h / 5;
    layout_items();
}

FontToggle::~FontToggle()
{
    unload_previews();
}

void FontToggle::sync_selected_to_active_font()
{
    selected = -1;
    string target_key = normalize_font_key(font_path);
    for (int i = 0; i < (int)text.size(); i++)
    {
        if (normalize_font_key(text[i]) == target_key)
        {
            selected = i;
            break;
        }
    }
}

void FontToggle::layout_items()
{
    layout_grid(tot_width, item_h, FONT_PER_ROW, cols);
    cached_font_sizes.assign(text.size(), 0.f);
}

void FontToggle::set_width(float w)
{
    tot_width = max(120.f, w);
    layout_items();
}

void FontToggle::load_preview_font(int idx)
{
    if (idx < 0 || idx >= (int)text.size() || font_loaded[idx])
        return;

#ifdef __linux__
    // librayliblinux.a's skyline packer can overflow a 64x64 atlas on small subsets; load full 95 ASCII set on Linux
    fonts[idx] = load_font(text[idx], 28, nullptr, 95);
#else
    std::set<int> req_chars;
    req_chars.insert((int)'?');  // Always include fallback glyph
    const string& label = display_text[idx];
    for (size_t pos = 0; pos < label.size(); )
    {
        int cp_bytes = 0;
        int cp = safe_codepoint_next(label, pos, cp_bytes);
        if (cp_bytes <= 0) break;
        req_chars.insert(cp);
        pos += (size_t)cp_bytes;
    }

    vector<int> fontChars(req_chars.begin(), req_chars.end());
    fonts[idx] = load_font(text[idx], 28, fontChars.data(), (int)fontChars.size());
#endif
    font_loaded[idx] = true;
    cached_font_sizes[idx] = 0.f;
}

void FontToggle::unload_preview_font(int idx)
{
    if (idx < 0 || idx >= (int)fonts.size())
        return;
    if (fonts[idx].texture.id != 0 || fonts[idx].glyphs != nullptr)
    {
        UnloadFont(fonts[idx]);
        fonts[idx] = Font{ 0 };
    }
    font_loaded[idx] = false;
    cached_font_sizes[idx] = 0.f;
}

void FontToggle::unload_previews()
{
    for (int i = 0; i < (int)fonts.size(); i++)
        unload_preview_font(i);
}

void FontToggle::draw()
{
    const float stroke_w = 3.f;
    Rectangle active_bounds = has_custom_bounds ? bounds : Rectangle{ 0, 0, (float)gameScreenWidth, (float)gameScreenHeight };
    Rectangle vis_bounds = { active_bounds.x - 30.f, active_bounds.y - 30.f, active_bounds.width + 60.f, active_bounds.height + 60.f };
    Rectangle keep_bounds = { active_bounds.x - 30.f, active_bounds.y - active_bounds.height * 1.5f, active_bounds.width + 60.f, active_bounds.height * 4.0f };

    // Evict preview fonts scrolled far out of view so large font libraries stay bounded
    for (int i = 0; i < (int)hitbox.size(); i++)
    {
        if (font_loaded[i] && !CheckCollisionRecs(hitbox[i], keep_bounds))
            unload_preview_font(i);
    }

    int hover_idx = -1;
    vector<int> index_order = build_grid_draw_order(vis_bounds, hover_idx);

    // Prioritize strictly visible rows (selected & hovered first) only when actively in SETTINGS
    if (scene == SETTINGS)
    {
        int loads_this_frame = 0;
        constexpr int MAX_LOADS_PER_FRAME = 2;
        auto try_load_visible = [&](int idx) {
            if (loads_this_frame >= MAX_LOADS_PER_FRAME) return;
            if (idx < 0 || idx >= (int)hitbox.size() || font_loaded[idx]) return;
            if (!CheckCollisionRecs(hitbox[idx], active_bounds)) return;
            load_preview_font(idx);
            loads_this_frame++;
        };
        try_load_visible(selected);
        try_load_visible(hover_idx);
        for (int i : index_order)
            try_load_visible(i);
    }

    for (int i : index_order)
    {
        const bool has_preview = font_loaded[i] && fonts[i].texture.id != 0;
        const Font& draw_font = has_preview ? fonts[i] : font;

        float fontSize = 0.f;
        float max_w = max(10.f, hitbox[i].width * 0.9f);
        float max_h = hitbox[i].height * 0.8f;
        if (has_preview)
        {
            if (cached_font_sizes[i] <= 0.f)
                cached_font_sizes[i] = MeasureFontSize(draw_font, display_text[i], max_w, max_h);
            fontSize = cached_font_sizes[i];
        } else
        {
            fontSize = MeasureFontSize(draw_font, display_text[i], max_w, max_h);
        }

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
        DrawTextAlign(draw_font, display_text[i], hitbox[i].x + hitbox[i].width * 0.5f, hitbox[i].y + hitbox[i].height * 0.5f, fontSize, text_col, CENTER, CENTER);
    }
}

void FontToggle::update()
{
    ToggleGroup::update();
    if (was_pressed())
    {
        string prev_font_path = font_path;
        init_font(get_selected());
        sync_selected_to_active_font();
        if (font_path != prev_font_path)
            on_font_changed();
    }
}

Rectangle FontToggle::bounding_box()
{
    return Rectangle(corner.x, corner.y, tot_width, get_height());
}

string FontToggle::get_selected()
{
    if (text.empty() || selected < 0 || selected >= (int)text.size())
        return font_path;
    return text[selected];
}

float FontToggle::get_width()
{
    return tot_width;
}

float FontToggle::get_height()
{
    if (hitbox.empty()) return 0.f;
    float h = hitbox[0].height;
    float pad = h / 5;
    int tot_rows = ceil_div((int)hitbox.size(), cols);
    return tot_rows * h + (tot_rows + 1) * pad;
}
