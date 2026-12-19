#include <filesystem>
#include <iomanip>
#include "Utils.h"
#include "globals.h"

static bool is_valid_font(const Font& f)
{
    return f.texture.id != 0 && f.baseSize > 0 && f.glyphCount > 0 && f.glyphs != nullptr && f.recs != nullptr;
}

static void resolve_render_font(Font in_font, float fontSize, Font& out_font, float& out_size, bool& out_use_sdf, bool& out_pixel_exact_bitmap)
{
    out_font = in_font;
    out_size = fontSize;
    out_use_sdf = (in_font.texture.id == ::font.texture.id);
    out_pixel_exact_bitmap = false;
    if (out_use_sdf && fontSize >= 9.5f && fontSize <= 32.f)
    {
        int target_px = clamp((int)roundf(fontSize), 10, 32);
        const Font* bm = get_crisp_bitmap_font(target_px);
        if (bm != nullptr && is_valid_font(*bm))
        {
            out_font = *bm;
            out_size = (float)target_px; // Exact 1:1 texel-to-pixel ratio (zero resampling blur)
            out_use_sdf = false;
            out_pixel_exact_bitmap = true;
        }
    }
}

int safe_codepoint_next(const string& text, size_t pos, int& byte_count)
{
    if (pos >= text.size())
    {
        byte_count = 0;
        return 0;
    }
    unsigned char lead = (unsigned char)text[pos];
    size_t expected = 1;
    if ((lead & 0x80) == 0x00) expected = 1;
    else if ((lead & 0xE0) == 0xC0) expected = 2;
    else if ((lead & 0xF0) == 0xE0) expected = 3;
    else if ((lead & 0xF8) == 0xF0) expected = 4;
    else { byte_count = 1; return 0x3F; } // '?' for invalid lead byte

    if (pos + expected > text.size())
    {
        byte_count = (int)(text.size() - pos);
        return 0x3F;
    }
    for (size_t k = 1; k < expected; k++)
    {
        if (((unsigned char)text[pos + k] & 0xC0) != 0x80)
        {
            byte_count = 1;
            return 0x3F;
        }
    }
    int cp = GetCodepointNext(&text[pos], &byte_count);
    if (byte_count <= 0) byte_count = 1;
    return cp;
}

// Draw text using Font
// NOTE: chars spacing is NOT proportional to fontSize
void DrawTextEx(Font draw_font, string text, Vector2 position, float fontSize, float spacing, Color tint, float line_spacing)
{
    bool use_sdf = false;
    bool pixel_exact_bitmap = false;
    float draw_size = fontSize;
    resolve_render_font(draw_font, fontSize, draw_font, draw_size, use_sdf, pixel_exact_bitmap);
    if (!is_valid_font(draw_font))
    {
        draw_font = GetFontDefault();  // Security check in case of not valid font
        use_sdf = false;
        pixel_exact_bitmap = false;
    }

    size_t size = text.length();
    if (size == 0) return;

    int textOffsetY = 0;            // Offset between lines (on linebreak '\n')
    float textOffsetX = 0.0f;       // Offset X to next character to draw

    float scaleFactor = draw_size / (float)draw_font.baseSize;         // Character quad scaling factor

    if (use_sdf && ::shader.id != 0)
        BeginShaderMode(::shader);

    for (size_t i = 0; i < size;)
    {
        // Get next codepoint from byte string and glyph index in font
        int codepointByteCount = 0;
        int codepoint = safe_codepoint_next(text, i, codepointByteCount);
        int index = GetGlyphIndex(draw_font, codepoint);
        if (index < 0 || index >= draw_font.glyphCount) index = 0;

        if (codepoint == '\n')
        {
            // NOTE: Fixed line spacing of 1.5 line-height
            textOffsetY += (int)(draw_font.baseSize * line_spacing * scaleFactor);
            textOffsetX = 0.0f;
        }
        else
        {
            if ((codepoint != ' ') && (codepoint != '\t'))
            {
                // For 1:1 bitmap text, snap both X and Y to exact physical pixels; for SDF, snap Y only so tape scroll stays smooth
                float gx = pixel_exact_bitmap ? roundf(position.x + textOffsetX) : (position.x + textOffsetX);
                float gy = roundf(position.y + textOffsetY);
                DrawTextCodepoint(draw_font, draw_font.glyphs[index].value, (Vector2){ gx, gy }, draw_size, tint);
            }

            if (draw_font.glyphs[index].advanceX == 0) textOffsetX += ((float)draw_font.recs[index].width * scaleFactor + spacing);
            else textOffsetX += ((float)draw_font.glyphs[index].advanceX * scaleFactor + spacing);
        }

        i += (size_t)codepointByteCount;   // Move text bytes counter to next codepoint
    }

    if (use_sdf && ::shader.id != 0)
        EndShaderMode();
}

// Measure string size for Font
Vector2 MeasureTextEx(Font measure_font, string text, float fontSize, float spacing, float line_spacing)
{
    Vector2 textSize = { 0 };

    if (!is_valid_font(measure_font) || text.empty()) return textSize;

    bool use_sdf = false;
    bool pixel_exact_bitmap = false;
    float effective_size = fontSize;
    resolve_render_font(measure_font, fontSize, measure_font, effective_size, use_sdf, pixel_exact_bitmap);
    if (!is_valid_font(measure_font)) return textSize;

    size_t size = text.length();       // Get size in bytes of text
    int lineChars = 0;                 // Codepoint count on current line

    float lineGlyphWidth = 0.0f;       // Unscaled glyph advance sum on current line
    float maxLinePixelWidth = 0.0f;    // Maximum complete rendered line width (glyphs + spacing)

    float textHeight = (float)measure_font.baseSize;
    float scaleFactor = effective_size / (float)measure_font.baseSize;

    int letter = 0;                 // Current character
    int index = 0;                  // Index position in sprite font

    for (size_t i = 0; i < size;)
    {
        int next = 0;
        letter = safe_codepoint_next(text, i, next);
        index = GetGlyphIndex(measure_font, letter);
        if (index < 0 || index >= measure_font.glyphCount) index = 0;

        i += (size_t)next;

        if (letter != '\n')
        {
            lineChars++;
            if (measure_font.glyphs[index].advanceX != 0) lineGlyphWidth += (float)measure_font.glyphs[index].advanceX;
            else lineGlyphWidth += (float)measure_font.recs[index].width;
        }
        else
        {
            float linePx = lineGlyphWidth * scaleFactor + (float)max(0, lineChars - 1) * spacing;
            if (maxLinePixelWidth < linePx) maxLinePixelWidth = linePx;
            lineChars = 0;
            lineGlyphWidth = 0.0f;
            textHeight += ((float)measure_font.baseSize * line_spacing); 
        }
    }

    float lastLinePx = lineGlyphWidth * scaleFactor + (float)max(0, lineChars - 1) * spacing;
    if (maxLinePixelWidth < lastLinePx) maxLinePixelWidth = lastLinePx;

    textSize.x = maxLinePixelWidth;
    textSize.y = textHeight * scaleFactor;

    return textSize;
}

string current_dir()
{
    try
    {
        std::u8string u8 = std::filesystem::current_path().generic_u8string();
        string out;
        out.reserve(u8.size() + 1);
        for (char8_t c : u8)
            out.push_back((char)c);
        if (!out.empty() && out.back() != '/')
            out.push_back('/');
        return out;
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return GetApplicationDirectory();
    }
}

string absolute_path(string relative_path)
{
    return current_dir() + relative_path;
}

Vector2 center_objects(float cx, float cy, float padding, vector<UIObject*> objects)
{
    float tot_width = 0, max_height = 0;
    for (int i = 0; i < objects.size(); i++)
    {
        tot_width += objects[i]->get_width();
        max_height = max(max_height, objects[i]->get_height());
    }
    tot_width += (objects.size() - 1) * padding;

    float x_pos = cx - tot_width * 0.5f;
    for (UIObject* obj : objects)
    {
        obj->set_pos(x_pos, cy - obj->get_height() * 0.5f);
        x_pos += obj->get_width() + padding;
    }
    return {tot_width, max_height};
}

void DrawTextAlign(char c, float x, float y, float font_size, Color col, int x_align, int y_align)
{
    return DrawTextAlign(string(1, c), x, y, font_size, col, x_align, y_align);
}

void DrawTextAlign(string str, float x, float y, float font_size, Color col, int x_align, int y_align)
{
    Vector2 text_size = MeasureTextEx(str, font_size);
    float txtw = text_size.x;
    float txth = text_size.y;

    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -txtw / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -txtw;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -txth / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -txth;
    }

    // Draw the text
    DrawTextEx(font, str, { x + x_offset, y + y_offset }, font_size, font_size / font_spacing, col, 1.0f);
}

void DrawTextAlign(Font font, string str, float x, float y, float font_size, Color col, int x_align, int y_align)
{
    Vector2 text_size = MeasureTextEx(font, str, font_size);
    float txtw = text_size.x;
    float txth = text_size.y;

    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -txtw / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -txtw;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -txth / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -txth;
    }

    // Draw the text
    DrawTextEx(font, str, { x + x_offset, y + y_offset }, font_size, font_size / font_spacing, col, 1.0f);  
}

void DrawText(string text, float x, float y, float font_size, Color col)
{
    DrawTextEx(font, text, {x, y}, font_size, font_size/font_spacing, col, 1.0f);
}

void DrawTextCenter(string text, float x, float y, float font_size, Color col)
{
    Vector2 textSize = MeasureTextEx(font, text.c_str(), font_size, font_size / font_spacing);
    DrawText(text, x - textSize.x / 2, y - textSize.y / 2, font_size, col);
}

void DrawLabel(string text, int x, int y, int fontSize, Color label_col, Color text_col)
{
    Vector2 textSize = MeasureTextEx(GetFontDefault(), text.c_str(), fontSize, fontSize / 10);
    textSize.y /= 1.5;
    float padding = fontSize / 5;
    DrawRectangle(x, y, textSize.x + 2*padding, textSize.y + 2*padding, label_col);
    DrawText(text, x + padding, y + padding, fontSize, text_col);
}

void DrawLabel(string text, int x, int y, int fontSize, Color label_col, Color text_col, bool rounded)
{
    Vector2 textSize = MeasureTextEx(font, text.c_str(), fontSize, fontSize / font_spacing);
    float padding = fontSize / 5;
    if (rounded)
        DrawRectangleRounded(Rectangle(x, y, textSize.x + 2 * padding, textSize.y + 2 * padding), 0.15, 5, label_col);
    else
        DrawRectangle(x, y, textSize.x + 2 * padding, textSize.y + 2 * padding, label_col);
    DrawTextEx(font, text, {x + padding, y + padding}, fontSize, fontSize/font_spacing, text_col, 1.0f);
}

// returns the shifted equivalent of keys
char shiftChar(char original)
{
    if (original >= 'a' && original <= 'z')
    {
        // Map lowercase letters
        return original - 'a' + 'A';
    }
    else if (original >= '0' && original <= '9')
    {
        // Map digits
        switch (original)
        {
            case '0':
                return ')';
            case '1':
                return '!';
            case '2':
                return '@';
            case '3':
                return '#';
            case '4':
                return '$';
            case '5':
                return '%';
            case '6':
                return '^';
            case '7':
                return '&';
            case '8':
                return '*';
            case '9':
                return '(';
        }
    }
    else
    {
        // Map other characters
        switch (original)
        {
            case '[':
                return '{';
            case ']':
                return '}';
            case '\\':
                return '|';
            case ';':
                return ':';
            case '\'':
                return '"';
            case ',':
                return '<';
            case '.':
                return '>';
            case '/':
                return '?';
            case '`':
                return '~';
            case '-':
                return '_';
            case '=':
                return '+';
        }
    }
    // Return the original character if no mapping was found
    return original;
}

float MeasureFontSize(string text, float width, float height)
{
    return MeasureFontSize(font, text, width, height);
}

float MeasureFontSize(Font f, string text, float width, float height)
{
    if (text.empty() || !is_valid_font(f) || width <= 0 || height <= 0)
        return 0;

    auto fits = [&](int sz) -> bool {
        Vector2 textSize = MeasureTextEx(f, text, (float)sz, (float)sz / font_spacing);
        return textSize.x <= width && textSize.y <= height;
    };

    auto bsearch_max = [&](int lo, int hi) -> int {
        int best = 0;
        while (lo <= hi)
        {
            int mid = lo + (hi - lo) / 2;
            if (fits(mid))
            {
                best = mid;
                lo = mid + 1;
            } else
            {
                hi = mid - 1;
            }
        }
        return best;
    };

    // Split search at the 32px bitmap / 33px SDF tier boundary so every sub-range is strictly monotonic
    if (fits(33))
        return (float)bsearch_max(33, 2000);
    if (fits(32))
        return 32.f;
    int bm = bsearch_max(10, 31);
    if (bm > 0)
        return (float)bm;
    return (float)bsearch_max(2, 9);
}

Color hexToColor(string hex_str)
{
    if (hex_str.size() == 3)  // Shorthand hex format 
    {
        hex_str = hex_str.substr(0, 1) + hex_str.substr(0, 1) + hex_str.substr(1, 1) + hex_str.substr(1, 1) + hex_str.substr(2, 1) + hex_str.substr(2, 1);
    }
    Color rgbColor;
    if (hex_str.size() == 8)  // RGBA, has an alpha byte
    {
        long long hex_int = std::stoll(hex_str, nullptr, 16);
        rgbColor.r = ((hex_int >> 24) & 0xFF);  // Extract the RR byte
        rgbColor.g = ((hex_int >> 16) & 0xFF);  // Extract the GG byte
        rgbColor.b = ((hex_int >> 8) & 0xFF);   // Extract the BB byte
        rgbColor.a = ((hex_int) & 0xFF);        // Extract the AA byte
    } else
    {
        long long hex_int = std::stoll(hex_str, nullptr, 16);
        rgbColor.r = ((hex_int >> 16) & 0xFF);  // Extract the RR byte
        rgbColor.g = ((hex_int >> 8) & 0xFF);   // Extract the GG byte
        rgbColor.b = ((hex_int) & 0xFF);        // Extract the BB byte
        rgbColor.a = 255;
    }
    return rgbColor;
}

float luma(Color color)
{
    return 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b; // per ITU-R BT.709
}

string trim(string str, bool front, bool back)
{
    int strBegin = str.find_first_not_of(" ");
    if (strBegin == std::string::npos)
        return ""; // no content
    if (!front) strBegin = 0;
    int strEnd = str.find_last_not_of(" ");
    if (!back) strEnd = str.size() - 1;
    int strRange = strEnd - strBegin + 1;
    return str.substr(strBegin, strRange);
}

bool replace(std::string& str, const std::string& from, const std::string& to)
{
    size_t start_pos = str.find(from);
    if(start_pos == std::string::npos)
        return false;
    str.replace(start_pos, from.length(), to);
    return true;
}

Rectangle RectangleIntersection(Rectangle rect1, Rectangle rect2) {
    Rectangle intersection;

    float left = std::max(rect1.x, rect2.x);
    float right = std::min(rect1.x + rect1.width, rect2.x + rect2.width);
    float top = std::max(rect1.y, rect2.y);
    float bottom = std::min(rect1.y + rect1.height, rect2.y + rect2.height);

    intersection.x = left;
    intersection.y = top;
    intersection.width = std::max(0.0f, right - left);
    intersection.height = std::max(0.0f, bottom - top);

    return intersection;
}

int roundedSegments(float height)
{
    if (height < 20)
        return 2;
    else if (height < 30)
        return 3;
    else if (height < 50)
        return 3;
    else
        return floor(height / 10);
}

bool IsKeyPressed()
{
    return IsKeyPressed(KEY_APOSTROPHE) ||
           IsKeyPressed(KEY_COMMA) ||
           IsKeyPressed(KEY_MINUS) ||
           IsKeyPressed(KEY_PERIOD) ||
           IsKeyPressed(KEY_SLASH) ||
           IsKeyPressed(KEY_ZERO) ||
           IsKeyPressed(KEY_ONE) ||
           IsKeyPressed(KEY_TWO) ||
           IsKeyPressed(KEY_THREE) ||
           IsKeyPressed(KEY_FOUR) ||
           IsKeyPressed(KEY_FIVE) ||
           IsKeyPressed(KEY_SIX) ||
           IsKeyPressed(KEY_SEVEN) ||
           IsKeyPressed(KEY_EIGHT) ||
           IsKeyPressed(KEY_NINE) ||
           IsKeyPressed(KEY_SEMICOLON) ||
           IsKeyPressed(KEY_EQUAL) ||
           IsKeyPressed(KEY_A) ||
           IsKeyPressed(KEY_B) ||
           IsKeyPressed(KEY_C) ||
           IsKeyPressed(KEY_D) ||
           IsKeyPressed(KEY_E) ||
           IsKeyPressed(KEY_F) ||
           IsKeyPressed(KEY_G) ||
           IsKeyPressed(KEY_H) ||
           IsKeyPressed(KEY_I) ||
           IsKeyPressed(KEY_J) ||
           IsKeyPressed(KEY_K) ||
           IsKeyPressed(KEY_L) ||
           IsKeyPressed(KEY_M) ||
           IsKeyPressed(KEY_N) ||
           IsKeyPressed(KEY_O) ||
           IsKeyPressed(KEY_P) ||
           IsKeyPressed(KEY_Q) ||
           IsKeyPressed(KEY_R) ||
           IsKeyPressed(KEY_S) ||
           IsKeyPressed(KEY_T) ||
           IsKeyPressed(KEY_U) ||
           IsKeyPressed(KEY_V) ||
           IsKeyPressed(KEY_W) ||
           IsKeyPressed(KEY_X) ||
           IsKeyPressed(KEY_Y) ||
           IsKeyPressed(KEY_Z) ||
           IsKeyPressed(KEY_LEFT_BRACKET) ||
           IsKeyPressed(KEY_BACKSLASH) ||
           IsKeyPressed(KEY_RIGHT_BRACKET) ||
           IsKeyPressed(KEY_GRAVE) ||
           IsKeyPressed(KEY_SPACE);
}

char convertKey(int key)
{
    if (key >= KEY_A && key <= KEY_Z)  // a-z
        return key + 32;
    if (key == KEY_SPACE || (key >= KEY_COMMA && key <= KEY_NINE) || key == KEY_APOSTROPHE || key == KEY_SEMICOLON || key == KEY_EQUAL || key == KEY_LEFT_BRACKET || key == KEY_BACKSLASH || key == KEY_RIGHT_BRACKET || key == KEY_GRAVE)
        return key;
    return 0;
}

int convertChar(char c)
{
    if (c >= 'a' && c <= 'z') c -= 32; // fix, create char to key function
    return c;
}

Vector2 MeasureTextEx(string str, float font_size)
{
    return MeasureTextEx(font, str, font_size, font_size / font_spacing);
}

Vector2 MeasureTextEx(Font font, string str, float font_size)
{
    return MeasureTextEx(font, str, font_size, font_size / font_spacing);
}

void DrawRectangleBoth(int x, int y, int width, int height, Color color, float strokeWidth, Color strokeColor)
{
    DrawRectangle(x, y, width, height, color);
    DrawRectangleLinesEx(Rectangle(x, y, width, height), strokeWidth, strokeColor);
}

void DrawRectangleAlign(Rectangle r, Color col, int x_align, int y_align)
{
    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -r.width / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -r.width;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -r.height / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -r.height;
    }
    DrawRectangle(r.x + x_offset, r.y + y_offset, r.width, r.height, col);
}

void DrawRectangleAlign(float x, float y, float width, float height, Color col, int x_align, int y_align)
{
    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -width / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -width;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -height / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -height;
    }
    DrawRectangle(x + x_offset, y + y_offset, width, height, col);
}

void DrawRectangleRoundedAlign(Rectangle r, float roundness, int segments, Color col, int x_align, int y_align)
{
    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -r.width / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -r.width;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -r.height / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -r.height;
    }
    DrawRectangleRounded({r.x + x_offset, r.y + y_offset, r.width, r.height}, roundness, segments, col);
}


void DrawRectangleRoundedAlign(float x, float y, float width, float height, float roundness, int segments, Color col, int x_align, int y_align)
{
    return DrawRectangleRoundedAlign({ x, y, width, height }, roundness, segments, col, x_align, y_align);
}

void DrawRectangleRoundedLinesAlign(Rectangle r, float roundness, int segments, float lineThick, Color col, int x_align, int y_align)
{
    float x_offset = 0;
    float y_offset = 0;

    // Handle x-alignment
    if (x_align == CENTER)
    {
        x_offset = -r.width / 2;
    }
    else if (x_align == RIGHT)
    {
        x_offset = -r.width;
    }

    // Handle y-alignment
    if (y_align == CENTER)
    {
        y_offset = -r.height / 2;
    }
    else if (y_align == BOTTOM)
    {
        y_offset = -r.height;
    }
    DrawRectangleRoundedLines({r.x + x_offset, r.y + y_offset, r.width, r.height}, roundness, segments, lineThick, col);
}

void DrawRectangleRoundedLinesAlign(float x, float y, float width, float height, float roundness, int segments, float lineThick, Color col, int x_align, int y_align)
{
    return DrawRectangleRoundedLinesAlign({ x, y, width, height }, roundness, segments, lineThick, col, x_align, y_align);
}

void DrawCircleSector(float x, float y, float r, float start_angle, float end_angle, Color col)
{
    int segments = (abs(start_angle - end_angle) / 360) * (2 * PI * r / 3);  // 3 pixels per iteration
    DrawCircleSector({ x, y }, r, start_angle, end_angle, segments, col);
}

void DrawRing(float cx, float cy, float innerRadius, float outerRadius, Color color)
{
    int segments = (2 * PI * outerRadius / 2);  // 2 pixels per iteration
    DrawRing({ cx, cy }, innerRadius, outerRadius, 0, 360, segments, color);
}

void DrawRing(float cx, float cy, float innerRadius, float outerRadius, float startAngle, float endAngle, Color color)
{
    int segments = (abs(startAngle - endAngle) / 360) * (2 * PI * outerRadius / 2);  // 2 pixels per iteration
    DrawRing({ cx, cy }, innerRadius, outerRadius, startAngle, endAngle, segments, color);
}

string convertSeconds(float seconds, int max_time)
{
    bool h_include = (max_time >= 3600); // need to include hours 
    bool m_include = (max_time >= 60); // need to include minutes
    int s = round(seconds);
    int h = s / 3600;
    int m = (s / 60) % 60;
    s %= 60;
    
    if (!h_include && !m_include)  // have seconds pad by space, not zeroes 
        return TextFormat("%2d", s);
    else
        return string(h_include ? TextFormat("%02d:", h) : "") + (m_include ? TextFormat("%02d:", m) : "") + TextFormat("%02d", s);
}

string format_time(string str)
{
    float seconds = stoi(str);
    float max_time = seconds;
    bool h_include = (max_time >= 3600); // need to include hours 
    bool m_include = (max_time >= 60); // need to include minutes
    int s = round(seconds);
    int h = s / 3600;
    int m = (s / 60) % 60;
    s %= 60;
    
    if (!h_include && !m_include)  
        return to_string(s); 
    else
        return string(h_include ? TextFormat("%02d:", h) : "") + (m_include ? TextFormat("%02d:", m) : "") + TextFormat("%02d", s);
}

Rectangle formatRect(Rectangle r)  // make rectangle width and height positive
{
    Rectangle newR = r;
    if (r.width < 0) newR.x = r.x + r.width, newR.width = -r.width;
    if (r.height < 0) newR.y = r.y + r.height, newR.height = -r.height;
    return newR;
}

vector<string> split_string(string str, char delimiter) {
    vector<string> result;
    stringstream ss(str);
    string item;
    while (getline(ss, item, delimiter)) {
        result.push_back(item);
    }
    return result;
}

bool starts_with(std::string str, std::string prefix)
{
    if (str.size() < prefix.size()) {
        return false;
    }
    for (int i = 0; i < prefix.size(); ++i) {
        if (str[i] != prefix[i]) {
            return false;
        }
    }
    return true;
}

string add_prefix(string name, string prefix)
{
    if (starts_with(name, prefix))
        return name;
    return prefix + name;
}

string remove_prefix(string name, string prefix) {
    if (starts_with(name, prefix))
        return name.substr(prefix.size());
    return name;
}

std::string UnixTimeToDateString(std::time_t timestamp)
{
    std::tm* tm_info = std::localtime(&timestamp);
    if (tm_info == nullptr)
        return "";

    std::stringstream ss;
    ss << std::put_time(tm_info, "%Y-%m-%d %H:%M:%S");
    return ss.str();
}
