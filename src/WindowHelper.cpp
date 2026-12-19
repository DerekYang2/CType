#include "WindowHelper.h"
#include "PlatformWindow.h"
#include "globals.h"

namespace {

enum ResizeEdge {
    RESIZE_NONE   = 0,
    RESIZE_LEFT   = 1 << 0,
    RESIZE_RIGHT  = 1 << 1,
    RESIZE_TOP    = 1 << 2,
    RESIZE_BOTTOM = 1 << 3
};

bool pre_fs_maximized = true;
int pre_fs_monitor_idx = 0;
Vector2 pre_fs_mon_pos = { 0, 0 };
int pre_fs_mon_w = 1280, pre_fs_mon_h = 720;
bool pending_fs_enter = false;
double pending_fs_earliest = 0.0;
double pending_fs_deadline = 0.0;

int last_normal_w = 1280, last_normal_h = 720;
Vector2 last_normal_pos = { 100, 100 };

int active_resize_mask = RESIZE_NONE;
bool dragging_window = false;
bool pending_max_drag = false;
Vector2 drag_start_screen_mouse = { 0, 0 };
Vector2 drag_start_win_pos = { 0, 0 };
Vector2 move_grab_offset = { 0, 0 };
int drag_start_win_w = 0, drag_start_win_h = 0;
double last_title_click_time = -10.0;
Vector2 last_title_click_pos = { -1000, -1000 };

Vector2 current_screen_cursor()
{
    int sx = 0, sy = 0;
    if (get_desktop_cursor_pos(sx, sy))
        return { (float)sx, (float)sy };
    Vector2 win_pos = GetWindowPosition();
    return { win_pos.x + mouse.x, win_pos.y + mouse.y };
}

int best_monitor_for_rect(float wx0, float wy0, float w, float h, float* out_best_area = nullptr)
{
    int count = GetMonitorCount();
    if (count <= 0)
    {
        if (out_best_area) *out_best_area = 0.f;
        return 0;
    }

    float wx1 = wx0 + max(1.f, w);
    float wy1 = wy0 + max(1.f, h);
    float cx = 0.5f * (wx0 + wx1);
    float cy = 0.5f * (wy0 + wy1);

    int best_idx = 0;
    float best_area = -1.f;
    for (int i = 0; i < count; i++)
    {
        Vector2 mp = GetMonitorPosition(i);
        float mx0 = mp.x;
        float my0 = mp.y;
        float mx1 = mx0 + (float)GetMonitorWidth(i);
        float my1 = my0 + (float)GetMonitorHeight(i);

        float ix = max(0.f, min(wx1, mx1) - max(wx0, mx0));
        float iy = max(0.f, min(wy1, my1) - max(wy0, my0));
        float area = ix * iy;
        if (area > best_area)
        {
            best_area = area;
            best_idx = i;
        }
    }
    if (out_best_area) *out_best_area = max(0.f, best_area);
    if (best_area > 0.f)
        return best_idx;

    for (int i = 0; i < count; i++)
    {
        Vector2 mp = GetMonitorPosition(i);
        if (cx >= mp.x && cx < mp.x + GetMonitorWidth(i) && cy >= mp.y && cy < mp.y + GetMonitorHeight(i))
            return i;
    }
    return clamp(GetCurrentMonitor(), 0, count - 1);
}

int get_active_monitor_index()
{
    Vector2 win_pos = GetWindowPosition();
    return best_monitor_for_rect(win_pos.x, win_pos.y, (float)GetScreenWidth(), (float)GetScreenHeight());
}

bool is_rect_visible_on_any_monitor(float wx0, float wy0, float w, float h)
{
    int count = GetMonitorCount();
    float wx1 = wx0 + max(1.f, w);
    float title_y1 = wy0 + min(36.f, max(16.f, h));
    float min_vis_w = min(100.f, w * 0.5f);
    for (int i = 0; i < count; i++)
    {
        Vector2 mp = GetMonitorPosition(i);
        float ix = max(0.f, min(wx1, mp.x + (float)GetMonitorWidth(i)) - max(wx0, mp.x));
        float iy = max(0.f, min(title_y1, mp.y + (float)GetMonitorHeight(i)) - max(wy0, mp.y));
        if (ix >= min_vis_w && iy >= 16.f)
            return true;
    }
    return false;
}

void apply_resize_cursor(int mask)
{
    if ((mask == (RESIZE_LEFT | RESIZE_TOP)) || (mask == (RESIZE_RIGHT | RESIZE_BOTTOM)))
        set_cursor(MOUSE_CURSOR_RESIZE_NWSE);
    else if ((mask == (RESIZE_RIGHT | RESIZE_TOP)) || (mask == (RESIZE_LEFT | RESIZE_BOTTOM)))
        set_cursor(MOUSE_CURSOR_RESIZE_NESW);
    else if (mask & (RESIZE_LEFT | RESIZE_RIGHT))
        set_cursor(MOUSE_CURSOR_RESIZE_EW);
    else if (mask & (RESIZE_TOP | RESIZE_BOTTOM))
        set_cursor(MOUSE_CURSOR_RESIZE_NS);
}

} // namespace

void window_helper_init(int initial_w, int initial_h)
{
    last_normal_w = max(640, initial_w);
    last_normal_h = max(480, initial_h);
    last_normal_pos = GetWindowPosition();
}

void window_helper_record_normal_bounds(int cur_w, int cur_h)
{
    if (!IsWindowFullscreen() && !IsWindowMaximized() && !IsWindowMinimized() && !pending_fs_enter)
    {
        last_normal_w = cur_w;
        last_normal_h = cur_h;
        last_normal_pos = GetWindowPosition();
    }
}

bool window_helper_update_drag_resize(bool allow_top_bar_drag, bool narrow_right_edge, bool& out_on_resize_edge)
{
    out_on_resize_edge = false;
    if (IsWindowFullscreen() || pending_fs_enter)
    {
        active_resize_mask = RESIZE_NONE;
        dragging_window = false;
        pending_max_drag = false;
        return false;
    }

    const int min_w = 640, min_h = 480;
    const float edge = 6.f;
    const bool mouse_in_client = (mouse.x >= 0.f && mouse.x <= (float)gameScreenWidth && mouse.y >= 0.f && mouse.y <= (float)gameScreenHeight);
    const bool in_top_bar = (allow_top_bar_drag && mouse_in_client && mouse.y <= 30.f && mouse.x > 160.f && mouse.x < gameScreenWidth - 160.f);

    // Handle active resize drag using true desktop cursor coordinates + atomic Win32 SetWindowPos
    if (active_resize_mask != RESIZE_NONE)
    {
        out_on_resize_edge = true;
        if (!IsMouseButtonDown(MOUSE_LEFT_BUTTON))
        {
            active_resize_mask = RESIZE_NONE;
            return false;
        }
        apply_resize_cursor(active_resize_mask);
        Vector2 screen_mouse = current_screen_cursor();
        int dx = (int)round(screen_mouse.x - drag_start_screen_mouse.x);
        int dy = (int)round(screen_mouse.y - drag_start_screen_mouse.y);

        int new_x = (int)drag_start_win_pos.x;
        int new_y = (int)drag_start_win_pos.y;
        int new_w = drag_start_win_w;
        int new_h = drag_start_win_h;

        if (active_resize_mask & RESIZE_RIGHT)
            new_w = max(min_w, drag_start_win_w + dx);
        if (active_resize_mask & RESIZE_BOTTOM)
            new_h = max(min_h, drag_start_win_h + dy);
        if (active_resize_mask & RESIZE_LEFT)
        {
            new_w = max(min_w, drag_start_win_w - dx);
            new_x = (int)drag_start_win_pos.x + (drag_start_win_w - new_w);
        }
        if (active_resize_mask & RESIZE_TOP)
        {
            new_h = max(min_h, drag_start_win_h - dy);
            new_y = (int)drag_start_win_pos.y + (drag_start_win_h - new_h);
        }

        Vector2 win_pos = GetWindowPosition();
        if (new_x != (int)win_pos.x || new_y != (int)win_pos.y || new_w != GetScreenWidth() || new_h != GetScreenHeight())
        {
            if (!set_window_bounds_atomic(GetWindowHandle(), new_x, new_y, new_w, new_h))
            {
                if (new_x != (int)win_pos.x || new_y != (int)win_pos.y)
                    SetWindowPosition(new_x, new_y);
                if (new_w != GetScreenWidth() || new_h != GetScreenHeight())
                    SetWindowSize(new_w, new_h);
            }
        }
        return true;
    }

    // Handle active window move drag using true desktop cursor coordinates
    if (dragging_window || pending_max_drag)
    {
        if (!IsMouseButtonDown(MOUSE_LEFT_BUTTON))
        {
            dragging_window = false;
            pending_max_drag = false;
            return false;
        }
        Vector2 screen_mouse = current_screen_cursor();
        if (pending_max_drag)
        {
            float dist = hypot(screen_mouse.x - drag_start_screen_mouse.x, screen_mouse.y - drag_start_screen_mouse.y);
            if (dist >= 6.f)
            {
                last_title_click_time = -10.0;  // Drag cancels double-click sequence
                // Query monitor and compute grab ratios from the original press BEFORE RestoreWindow()
                int monitor = get_active_monitor_index();
                Vector2 mon_pos = GetMonitorPosition(monitor);
                float ratio_x = clamp((drag_start_screen_mouse.x - drag_start_win_pos.x) / max(1.f, (float)gameScreenWidth), 0.1f, 0.9f);
                float grab_y = clamp(drag_start_screen_mouse.y - drag_start_win_pos.y, 8.f, 30.f);
                int pre_restore_w = GetScreenWidth();
                RestoreWindow();
                int rw = GetScreenWidth();
                // On asynchronous X11, GetScreenWidth() may still reflect the maximized width immediately after RestoreWindow()
                if (rw == pre_restore_w && last_normal_w != pre_restore_w)
                    rw = last_normal_w;
                rw = max(min_w, rw);
                int new_x = (int)round(screen_mouse.x - rw * ratio_x);
                int new_y = max((int)mon_pos.y, (int)round(screen_mouse.y - grab_y));
                SetWindowPosition(new_x, new_y);
                move_grab_offset = { screen_mouse.x - new_x, screen_mouse.y - new_y };
                pending_max_drag = false;
                dragging_window = true;
            }
            return true;
        }
        float moved = hypot(screen_mouse.x - drag_start_screen_mouse.x, screen_mouse.y - drag_start_screen_mouse.y);
        if (moved >= 6.f)
            last_title_click_time = -10.0;  // Drag cancels double-click sequence

        int new_x = (int)round(screen_mouse.x - move_grab_offset.x);
        int new_y = (int)round(screen_mouse.y - move_grab_offset.y);
        Vector2 win_pos = GetWindowPosition();
        if (new_x != (int)win_pos.x || new_y != (int)win_pos.y)
            SetWindowPosition(new_x, new_y);
        return true;
    }

    // Never hijack an in-progress client mouse drag or its release frame (e.g. scrollbar thumb or InputBox text selection)
    if ((IsMouseButtonDown(MOUSE_LEFT_BUTTON) || IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) && !IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        return false;

    // Reserve outer 6px resize strip before window buttons when not maximized (keeps top-right corner reachable)
    int hover_mask = RESIZE_NONE;
    if (mouse_in_client && !IsWindowMaximized())
    {
        float right_edge = narrow_right_edge ? 3.f : edge;
        if (mouse.x <= edge) hover_mask |= RESIZE_LEFT;
        if (mouse.x >= gameScreenWidth - right_edge) hover_mask |= RESIZE_RIGHT;
        if (mouse.y <= edge) hover_mask |= RESIZE_TOP;
        if (mouse.y >= gameScreenHeight - edge) hover_mask |= RESIZE_BOTTOM;
    }

    if (hover_mask != RESIZE_NONE)
    {
        out_on_resize_edge = true;
        apply_resize_cursor(hover_mask);
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        {
            active_resize_mask = hover_mask;
            drag_start_win_pos = GetWindowPosition();
            drag_start_screen_mouse = current_screen_cursor();
            drag_start_win_w = GetScreenWidth();
            drag_start_win_h = GetScreenHeight();
            return true;
        }
    } else if (in_top_bar && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
    {
        double now = GetTime();
        Vector2 screen_mouse = current_screen_cursor();
        float click_dist = hypot(screen_mouse.x - last_title_click_pos.x, screen_mouse.y - last_title_click_pos.y);
        if ((now - last_title_click_time < 0.35) && (click_dist <= 8.f))
        {
            last_title_click_time = -10.0;
            if (IsWindowMaximized())
                RestoreWindow();
            else
                MaximizeWindow();
            return true;
        }
        last_title_click_time = now;
        last_title_click_pos = screen_mouse;
        drag_start_win_pos = GetWindowPosition();
        drag_start_screen_mouse = screen_mouse;
        drag_start_win_w = GetScreenWidth();
        drag_start_win_h = GetScreenHeight();
        if (IsWindowMaximized())
        {
            pending_max_drag = true;
        } else
        {
            move_grab_offset = { screen_mouse.x - drag_start_win_pos.x, screen_mouse.y - drag_start_win_pos.y };
            dragging_window = true;
        }
        return true;
    }

    return false;
}

void window_helper_set_fullscreen(bool enable)
{
    if (enable && !IsWindowFullscreen() && !pending_fs_enter)
    {
        pre_fs_maximized = IsWindowMaximized();
        pre_fs_monitor_idx = get_active_monitor_index();
        pre_fs_mon_pos = GetMonitorPosition(pre_fs_monitor_idx);
        pre_fs_mon_w = GetMonitorWidth(pre_fs_monitor_idx);
        pre_fs_mon_h = GetMonitorHeight(pre_fs_monitor_idx);
        // Clear WS_MAXIMIZE before entering fullscreen so MaximizeWindow() works cleanly on exit
        if (pre_fs_maximized)
            RestoreWindow();
        // Place top-left strictly inside monitor workarea (avoiding shared boundaries or top/left taskbars)
        SetWindowPosition((int)pre_fs_mon_pos.x + pre_fs_mon_w / 4, (int)pre_fs_mon_pos.y + pre_fs_mon_h / 4);
        SetWindowSize(pre_fs_mon_w, pre_fs_mon_h);
#ifdef _WIN32
        ToggleFullscreen();
#else
        // On asynchronous X11/GLFW, wait for the WM to apply target monitor/geometry (with a wall-clock timeout)
        pending_fs_enter = true;
        double now = GetTime();
        pending_fs_earliest = now + 0.035;
        pending_fs_deadline = now + 0.25;
#endif
    } else if (!enable)
    {
        bool was_pending = pending_fs_enter;
        pending_fs_enter = false;
        if (!IsWindowFullscreen() && !was_pending)
            return;
        if (IsWindowFullscreen())
            ToggleFullscreen();
        if (IsWindowMaximized())
            RestoreWindow();

        // Re-query currently connected monitor geometry so disconnected/rearranged monitors never place the window off-screen
        int mon_count = GetMonitorCount();
        int fallback_mon = (pre_fs_monitor_idx >= 0 && pre_fs_monitor_idx < mon_count)
            ? pre_fs_monitor_idx
            : clamp(get_active_monitor_index(), 0, max(0, mon_count - 1));
        Vector2 fb_pos = (mon_count > 0) ? GetMonitorPosition(fallback_mon) : Vector2{ 0, 0 };
        int fb_w = (mon_count > 0) ? max(640, GetMonitorWidth(fallback_mon)) : 1280;
        int fb_h = (mon_count > 0) ? max(480, GetMonitorHeight(fallback_mon)) : 720;

        bool visible_anywhere = is_rect_visible_on_any_monitor(last_normal_pos.x, last_normal_pos.y, (float)last_normal_w, (float)last_normal_h);
        if (pre_fs_maximized)
        {
            float best_area = 0.f;
            int normal_mon = best_monitor_for_rect(last_normal_pos.x, last_normal_pos.y, (float)last_normal_w, (float)last_normal_h, &best_area);
            if (visible_anywhere && best_area > 0.f && pre_fs_monitor_idx >= 0 && pre_fs_monitor_idx < mon_count && normal_mon == pre_fs_monitor_idx)
            {
                // Preserve valid spanning/wide restored bounds verbatim
                SetWindowSize(last_normal_w, last_normal_h);
                SetWindowPosition((int)last_normal_pos.x, (int)last_normal_pos.y);
            } else
            {
                int restore_w = min(last_normal_w, fb_w);
                int restore_h = min(last_normal_h, fb_h);
                int rx = (int)fb_pos.x + max(0, (fb_w - restore_w) / 2);
                int ry = (int)fb_pos.y + max(0, (fb_h - restore_h) / 2);
                SetWindowSize(restore_w, restore_h);
                SetWindowPosition(rx, ry);
            }
            MaximizeWindow();
        } else
        {
            if (visible_anywhere)
            {
                SetWindowSize(last_normal_w, last_normal_h);
                SetWindowPosition((int)last_normal_pos.x, (int)last_normal_pos.y);
            } else
            {
                int restore_w = min(last_normal_w, fb_w);
                int restore_h = min(last_normal_h, fb_h);
                SetWindowSize(restore_w, restore_h);
                SetWindowPosition((int)fb_pos.x + max(0, (fb_w - restore_w) / 2),
                                  (int)fb_pos.y + max(0, (fb_h - restore_h) / 2));
            }
        }
    }
}

void window_helper_tick_pending_fullscreen()
{
    if (!pending_fs_enter)
        return;

    double now = GetTime();
    Vector2 cur_pos = GetWindowPosition();
    bool on_target_mon = (GetCurrentMonitor() == pre_fs_monitor_idx) &&
                         (cur_pos.x >= pre_fs_mon_pos.x && cur_pos.x < pre_fs_mon_pos.x + pre_fs_mon_w) &&
                         (cur_pos.y >= pre_fs_mon_pos.y && cur_pos.y < pre_fs_mon_pos.y + pre_fs_mon_h) &&
                         !IsWindowMaximized();
    if ((on_target_mon && now >= pending_fs_earliest) || now >= pending_fs_deadline)
    {
        pending_fs_enter = false;
        if (!IsWindowFullscreen())
            ToggleFullscreen();
    }
}

bool window_helper_is_pending_fullscreen()
{
    return pending_fs_enter;
}

int window_helper_get_active_monitor()
{
    if (IsWindowFullscreen())
        return GetCurrentMonitor();
    return get_active_monitor_index();
}
