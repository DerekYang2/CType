#include "AssetLoader.h"
#include "PlatformWindow.h"
#include "RobotoMono.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <atomic>
#include <sstream>
#include <unordered_map>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using std::cout;
using std::endl;
using std::pair;
using std::string;
using std::vector;

static bool try_utf8_to_fs_path(const string& utf8_path, std::filesystem::path& out)
{
    try
    {
        std::u8string u8;
        u8.reserve(utf8_path.size());
        for (unsigned char c : utf8_path)
            u8.push_back(static_cast<char8_t>(c));
        out = std::filesystem::path(u8);
        return true;
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return false;
    }
}

static string fs_path_to_utf8(const std::filesystem::path& p)
{
    try
    {
        std::u8string u8 = p.generic_u8string();
        string out;
        out.reserve(u8.size());
        for (char8_t c : u8)
            out.push_back(static_cast<char>(c));
        return out;
    }
    catch (const std::filesystem::filesystem_error&)
    {
        return "";
    }
}

string readFile(string file_path)
{
    if (file_path.empty()) return "";
    std::filesystem::path p;
    if (!try_utf8_to_fs_path(file_path, p))
        return "";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec) || ec)
        return "";
    auto fsz = std::filesystem::file_size(p, ec);
    if (ec || fsz > (uintmax_t)INT_MAX)
        return "";
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return "";
    std::stringstream buffer;
    buffer << ifs.rdbuf();
    return buffer.str();
}

void writeText(string file_path, string str)
{
    try
    {
        std::filesystem::path p;
        std::ofstream ofs;
        if (try_utf8_to_fs_path(file_path, p))
        {
            std::error_code ec;
            if (p.has_parent_path())
                std::filesystem::create_directories(p.parent_path(), ec);
            ofs.open(p, std::ofstream::out | std::ofstream::trunc);
        }
        else
            ofs.open(file_path, std::ofstream::out | std::ofstream::trunc);

        if (!ofs.is_open())
        {
            cout << "Failed to open file: " << file_path << endl;
            return;
        }
        ofs << str << endl;
        ofs.close();
        cout << "Wrote to: " << file_path << endl;
    }
    catch (std::ofstream::failure& writeErr)
    {
        cout << writeErr.what() << endl;
    }
}

bool write_text_atomic(const string& file_path, const string& content)
{
    namespace fs = std::filesystem;
    fs::path target;
    if (!try_utf8_to_fs_path(file_path, target))
        return false;

    std::error_code ec;
    if (target.has_parent_path())
        fs::create_directories(target.parent_path(), ec);

    static std::atomic<uint64_t> tmp_seq{ 0 };
#ifdef _WIN32
    int pid = _getpid();
#else
    int pid = (int)getpid();
#endif
    fs::path tmp = target;
    tmp += ".tmp." + std::to_string(pid) + "." + std::to_string(++tmp_seq);

    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::out | std::ios::trunc);
        if (!ofs.is_open())
            return false;
        ofs.write(content.data(), (std::streamsize)content.size());
        if (!content.empty() && content.back() != '\n')
            ofs.put('\n');
        ofs.flush();
        if (!ofs.good())
        {
            ofs.close();
            fs::remove(tmp, ec);
            return false;
        }
    }

    bool replaced = false;
#ifdef _WIN32
    replaced = platform_atomic_replace_file(tmp.c_str(), target.c_str());
#else
    ec.clear();
    fs::rename(tmp, target, ec);
    replaced = !ec;
#endif
    if (!replaced)
    {
        // Preserve the existing destination file on failure and clean up only the temporary file
        std::error_code rm_ec;
        fs::remove(tmp, rm_ec);
        return false;
    }
    cout << "Wrote to: " << file_path << endl;
    return true;
}

bool append_line_utf8(const string& file_path, const string& line)
{
    namespace fs = std::filesystem;
    fs::path target;
    if (!try_utf8_to_fs_path(file_path, target))
        return false;

    std::error_code ec;
    if (target.has_parent_path())
        fs::create_directories(target.parent_path(), ec);

    // If an existing non-empty file lacks a trailing newline (e.g. interrupted prior write), prepend one
    bool need_leading_newline = false;
    auto fsz = fs::file_size(target, ec);
    if (!ec && fsz > 0)
    {
        std::ifstream check_in(target, std::ios::binary);
        if (check_in.is_open())
        {
            check_in.seekg(-1, std::ios::end);
            char last_ch = '\n';
            if (check_in.get(last_ch) && last_ch != '\n')
                need_leading_newline = true;
        }
    }

    std::ofstream ofs(target, std::ios::binary | std::ios::out | std::ios::app);
    if (!ofs.is_open())
        return false;
    if (need_leading_newline)
        ofs.put('\n');
    ofs.write(line.data(), (std::streamsize)line.size());
    ofs.put('\n');
    ofs.flush();
    return ofs.good();
}

string json_quote(const string& str)
{
    string out;
    out.reserve(str.size() + 2);
    out.push_back('"');
    for (unsigned char c : str)
    {
        switch (c)
        {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c >= 0x20)
                    out.push_back((char)c);
                break;
        }
    }
    out.push_back('"');
    return out;
}

static bool read_binary_file(const string& utf8_path, vector<unsigned char>& out)
{
    out.clear();
    if (utf8_path.empty()) return false;
    std::filesystem::path p;
    if (!try_utf8_to_fs_path(utf8_path, p))
        return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec) || ec)
        return false;
    std::ifstream ifs(p, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return false;
    std::streamsize sz = ifs.tellg();
    if (sz <= 0 || sz > (std::streamsize)INT_MAX) return false;
    out.resize((size_t)sz);
    ifs.seekg(0, std::ios::beg);
    return (bool)ifs.read(reinterpret_cast<char*>(out.data()), sz);
}

static uint16_t read_be16(const unsigned char* p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t read_be32(const unsigned char* p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

// Validate SFNT/TTF header and table bounds before passing memory to Raylib's stb_truetype loader.
// Note: Raylib 4.5 LoadFontData calls stbtt_InitFont(..., offset=0), so TTC ('ttcf') collections are rejected here.
static bool is_valid_ttf_buffer(const unsigned char* data, size_t size)
{
    if (data == nullptr || size < 12) return false;
    uint32_t tag0 = read_be32(data);
    const bool valid_tag = (tag0 == 0x00010000u) || (tag0 == 0x74727565u) || (tag0 == 0x4F54544Fu) || (tag0 == 0x74797031u);
    if (!valid_tag) return false;

    uint16_t num_tables = read_be16(data + 4);
    if (num_tables == 0) return false;
    size_t dir_bytes = (size_t)num_tables * 16u;
    if (dir_bytes > size - 12u) return false;

    bool has_head = false, has_maxp = false, has_hhea = false, has_hmtx = false, has_cmap = false;
    for (uint16_t i = 0; i < num_tables; i++)
    {
        const unsigned char* rec = data + 12u + (size_t)i * 16u;
        uint32_t tbl_tag = read_be32(rec);
        uint32_t tbl_off = read_be32(rec + 8);
        uint32_t tbl_len = read_be32(rec + 12);
        if (tbl_off > size || tbl_len > size - tbl_off) return false;

        if (tbl_tag == 0x68656164u && tbl_len >= 54) has_head = true;      // 'head'
        else if (tbl_tag == 0x6D617870u && tbl_len >= 6) has_maxp = true;  // 'maxp'
        else if (tbl_tag == 0x68686561u && tbl_len >= 36) has_hhea = true; // 'hhea'
        else if (tbl_tag == 0x686D7478u && tbl_len >= 4) has_hmtx = true;  // 'hmtx'
        else if (tbl_tag == 0x636D6170u && tbl_len >= 4) has_cmap = true;  // 'cmap'
    }
    return has_head && has_maxp && has_hhea && has_hmtx && has_cmap;
}

static Font build_font_from_memory(const unsigned char* data, unsigned int size, int font_base, int* font_chars, int glyph_count, bool sdf_mode)
{
    if (!is_valid_ttf_buffer(data, (size_t)size) || glyph_count <= 0)
        return Font{ 0 };

    Font ret_font = { 0 };
    ret_font.baseSize = font_base;
    ret_font.glyphCount = glyph_count;
    ret_font.glyphs = LoadFontData(data, (int)size, font_base, font_chars, glyph_count, sdf_mode ? FONT_SDF : FONT_DEFAULT);
    if (ret_font.glyphs == nullptr)
        return Font{ 0 };

    // Verify at least one glyph has non-zero dimensions (prevents 0x0 atlas underflow in librayliblinux.a)
    bool has_visible_glyph = false;
    for (int i = 0; i < ret_font.glyphCount; i++)
    {
        if (ret_font.glyphs[i].image.width > 0 && ret_font.glyphs[i].image.height > 0)
        {
            has_visible_glyph = true;
            break;
        }
    }
    if (!has_visible_glyph)
    {
        UnloadFontData(ret_font.glyphs, ret_font.glyphCount);
        return Font{ 0 };
    }

    // Use 4px glyph padding so bilinear/trilinear filtering never bleeds across adjacent atlas glyphs
    Image atlas = GenImageFontAtlas(ret_font.glyphs, &ret_font.recs, glyph_count, font_base, 4, 1);

    // Free per-glyph CPU images now that glyphs are packed into the GPU atlas
    for (int i = 0; i < ret_font.glyphCount; i++)
    {
        UnloadImage(ret_font.glyphs[i].image);
        ret_font.glyphs[i].image = { 0 };
    }

    if (atlas.data != nullptr)
    {
        ret_font.texture = LoadTextureFromImage(atlas);
        UnloadImage(atlas);
    }

    if (ret_font.texture.id == 0)
    {
        UnloadFont(ret_font);
        return Font{ 0 };
    }

    SetTextureWrap(ret_font.texture, TEXTURE_WRAP_CLAMP);
    if (sdf_mode)
    {
        SetTextureFilter(ret_font.texture, TEXTURE_FILTER_BILINEAR);
    } else
    {
        // 1:1 bitmap cache sets POINT explicitly when drawn at native size; scaled preview tiles use BILINEAR
        SetTextureFilter(ret_font.texture, TEXTURE_FILTER_BILINEAR);
    }
    return ret_font;
}

static Font load_font_internal(const string& path, int font_base, int* font_chars, int glyph_count, bool sdf_mode, bool fallback_to_embedded, bool* used_fallback)
{
    if (used_fallback != nullptr)
        *used_fallback = false;

    std::filesystem::path fs_p;
    string fname;
    if (try_utf8_to_fs_path(path, fs_p))
    {
        fname = fs_path_to_utf8(fs_p.filename());
#ifdef _WIN32
        std::transform(fname.begin(), fname.end(), fname.begin(), [](unsigned char c) { return (char)tolower(c); });
#endif
    }

    Font result = { 0 };
#ifdef _WIN32
    const bool is_embedded_roboto = (fname == "robotomono.ttf");
#else
    const bool is_embedded_roboto = (fname == "RobotoMono.ttf");
#endif
    if (is_embedded_roboto)
    {
        result = build_font_from_memory(RobotoMono_DATA, RobotoMono_SIZE, font_base, font_chars, glyph_count, sdf_mode);
    } else if (!path.empty())
    {
        vector<unsigned char> bytes;
        if (read_binary_file(path, bytes))
        {
            result = build_font_from_memory(bytes.data(), (unsigned int)bytes.size(), font_base, font_chars, glyph_count, sdf_mode);
        }
    }

    if (result.texture.id == 0 && fallback_to_embedded)
    {
        if (used_fallback != nullptr)
            *used_fallback = true;
        cout << "Falling back to Embedded RobotoMono font for: " << path << endl;
        result = build_font_from_memory(RobotoMono_DATA, RobotoMono_SIZE, font_base, font_chars, glyph_count, sdf_mode);
    }

    return result;
}

Font load_font(string path, bool* used_fallback, bool fallback_to_embedded)
{
    return load_font_internal(path, 64, nullptr, 95, true, fallback_to_embedded, used_fallback);
}

Font load_font(string path, int font_size, int* font_chars, int glyph_count)
{
    // FontToggle previews use analytical bitmap glyphs so thin hairline serifs (e.g. Times New Roman) stay intact at small sizes
    return load_font_internal(path, font_size, font_chars, glyph_count, false, false, nullptr);
}

static vector<unsigned char> active_bitmap_ttf_bytes;
static bool active_bitmap_use_embedded = true;
static std::unordered_map<int, Font> crisp_bitmap_cache;

void unload_crisp_bitmap_fonts()
{
    for (auto& [sz, f] : crisp_bitmap_cache)
    {
        if (f.texture.id != 0 || f.glyphs != nullptr)
            UnloadFont(f);
    }
    crisp_bitmap_cache.clear();
}

void set_active_bitmap_font_source(const string& path)
{
    unload_crisp_bitmap_fonts();
    active_bitmap_ttf_bytes.clear();
    active_bitmap_use_embedded = true;

    std::filesystem::path fs_p;
    string fname;
    if (try_utf8_to_fs_path(path, fs_p))
    {
        fname = fs_path_to_utf8(fs_p.filename());
#ifdef _WIN32
        std::transform(fname.begin(), fname.end(), fname.begin(), [](unsigned char c) { return (char)tolower(c); });
#endif
    }
#ifdef _WIN32
    const bool is_embedded_roboto = (fname == "robotomono.ttf");
#else
    const bool is_embedded_roboto = (fname == "RobotoMono.ttf");
#endif
    if (!is_embedded_roboto && !path.empty())
    {
        if (read_binary_file(path, active_bitmap_ttf_bytes) && is_valid_ttf_buffer(active_bitmap_ttf_bytes.data(), active_bitmap_ttf_bytes.size()))
            active_bitmap_use_embedded = false;
        else
            active_bitmap_ttf_bytes.clear();
    }
}

const Font* get_crisp_bitmap_font(int pixel_size)
{
    if (pixel_size < 10 || pixel_size > 32)
        return nullptr;

    auto it = crisp_bitmap_cache.find(pixel_size);
    if (it != crisp_bitmap_cache.end())
        return (it->second.texture.id != 0) ? &it->second : nullptr;

    if (crisp_bitmap_cache.size() >= 32)
        unload_crisp_bitmap_fonts();

    const unsigned char* data = active_bitmap_use_embedded ? RobotoMono_DATA : active_bitmap_ttf_bytes.data();
    unsigned int sz = active_bitmap_use_embedded ? RobotoMono_SIZE : (unsigned int)active_bitmap_ttf_bytes.size();
    Font f = build_font_from_memory(data, sz, pixel_size, nullptr, 95, false);
    if (f.texture.id != 0)
        SetTextureFilter(f.texture, TEXTURE_FILTER_POINT);
    auto [inserted, _] = crisp_bitmap_cache.emplace(pixel_size, f);
    return (inserted->second.texture.id != 0) ? &inserted->second : nullptr;
}

Sound load_wav_sound(const string& file_path)
{
    vector<unsigned char> bytes;
    if (!read_binary_file(file_path, bytes))
        return Sound{ 0 };

    // Always pass lowercase ".wav" so uppercase ".WAV" files decode properly in Raylib 4.5
    Wave wave = LoadWaveFromMemory(".wav", bytes.data(), (int)bytes.size());
    if (wave.data == nullptr || wave.frameCount == 0)
    {
        UnloadWave(wave);
        return Sound{ 0 };
    }

    Sound sfx = LoadSoundFromWave(wave);
    UnloadWave(wave);
    if (!IsSoundReady(sfx))
    {
        if (sfx.stream.buffer != nullptr)
            UnloadSound(sfx);
        return Sound{ 0 };
    }
    return sfx;
}

void unload_sound_safe(Sound& s)
{
    if (IsSoundReady(s) || s.stream.buffer != nullptr)
    {
        StopSound(s);
        UnloadSound(s);
        s = { 0 };
    }
}

vector<string> directory_files(string directory_path, string extension)
{
    namespace fs = std::filesystem;
    vector<string> file_paths;
    fs::path dir;
    if (!try_utf8_to_fs_path(directory_path, dir))
        return file_paths;

    std::error_code ec;
    if (!fs::exists(dir, ec) || ec || !fs::is_directory(dir, ec) || ec)
        return file_paths;

    string lower_ext = extension;
    std::transform(lower_ext.begin(), lower_ext.end(), lower_ext.begin(), [](unsigned char c) { return (char)tolower(c); });

    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code entry_ec;
        if (!it->is_regular_file(entry_ec) || entry_ec) continue;
        string entry_ext = fs_path_to_utf8(it->path().extension());
        std::transform(entry_ext.begin(), entry_ext.end(), entry_ext.begin(), [](unsigned char c) { return (char)tolower(c); });
        if (lower_ext.empty() || entry_ext == lower_ext)
        {
            string p = fs_path_to_utf8(it->path());
            if (!p.empty())
                file_paths.push_back(std::move(p));
        }
    }
    return file_paths;
}

vector<pair<string, string>> directory_subdirs(const string& directory_path)
{
    namespace fs = std::filesystem;
    vector<pair<string, string>> subdirs;
    fs::path dir;
    if (!try_utf8_to_fs_path(directory_path, dir))
        return subdirs;

    std::error_code ec;
    if (!fs::exists(dir, ec) || ec || !fs::is_directory(dir, ec) || ec)
        return subdirs;

    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code entry_ec;
        if (!it->is_directory(entry_ec) || entry_ec) continue;
        string full_path = fs_path_to_utf8(it->path());
        string name = fs_path_to_utf8(it->path().filename());
        if (!full_path.empty() && !name.empty())
            subdirs.emplace_back(std::move(full_path), std::move(name));
    }
    return subdirs;
}
