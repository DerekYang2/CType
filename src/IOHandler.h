#pragma once
#include "globals.h"

constexpr double IO_INACTIVE_SEC = 0.5;
constexpr double IO_BLINK_SEC = 0.5;
constexpr double IO_BACK_HOLD_DELAY = 0.5;
constexpr double IO_BACK_REPEAT_INTERVAL = 1.0 / 60.0;

struct IOHandler {
    double last_input_time = -10.0;
    double back_next_repeat_time = 0.0;
    bool back_held = false;
    bool handled_press[CHAR_MAX + 1];
    function<void(char)> add_function;
    function<void()> back_function;
    IOHandler();
    IOHandler(function<void(char)> add_function, function<void()> back_function);
    void update();
    bool active_cursor();
};

extern IOHandler io_handler[SCENE_COUNT];
extern void reset_IOHandler(int sceneId);
