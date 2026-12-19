#pragma once

extern void window_helper_init(int initial_w, int initial_h);
extern void window_helper_record_normal_bounds(int cur_w, int cur_h);
extern bool window_helper_update_drag_resize(bool allow_top_bar_drag, bool narrow_right_edge, bool& out_on_resize_edge);
extern void window_helper_set_fullscreen(bool enable);
extern void window_helper_tick_pending_fullscreen();
extern bool window_helper_is_pending_fullscreen();
extern int window_helper_get_active_monitor();
