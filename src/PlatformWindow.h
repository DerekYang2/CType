#pragma once

extern bool get_desktop_cursor_pos(int& x, int& y);
extern bool set_window_bounds_atomic(void* native_handle, int x, int y, int w, int h);
extern bool platform_atomic_replace_file(const wchar_t* tmp_path, const wchar_t* target_path);
extern bool platform_chdir_to_executable_dir();
