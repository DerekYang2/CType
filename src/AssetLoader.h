#pragma once
#include "raylibcustom.h"
#include <string>
#include <utility>
#include <vector>

extern std::string readFile(std::string file_path);
extern void writeText(std::string file_path, std::string str);
extern bool write_text_atomic(const std::string& file_path, const std::string& content);
extern bool append_line_utf8(const std::string& file_path, const std::string& line);
extern std::string json_quote(const std::string& str);

extern Font load_font(std::string path, bool* used_fallback = nullptr, bool fallback_to_embedded = true);
extern Font load_font(std::string path, int font_base_size, int* font_chars, int glyph_count);
extern void set_active_bitmap_font_source(const std::string& path);
extern const Font* get_crisp_bitmap_font(int pixel_size);
extern void unload_crisp_bitmap_fonts();

extern Sound load_wav_sound(const std::string& file_path);
extern void unload_sound_safe(Sound& s);

extern std::vector<std::string> directory_files(std::string directory_path, std::string extension);
extern std::vector<std::pair<std::string, std::string>> directory_subdirs(const std::string& directory_path);
