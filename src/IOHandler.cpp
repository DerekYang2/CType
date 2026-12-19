#include "StatusHandling.h"
#include "WpmLogger.h"
#include "InputBox.h"
#include "IOHandler.h"

/**
 * TODO: ctrl + hold key doesn't work, GetCharPressed() doesn't return valid char when ctrl + char is held
*/

IOHandler::IOHandler()
{
    last_input_time = -10.0;
    back_next_repeat_time = 0.0;
    back_held = false;
    add_function = NULL, back_function = NULL;
}

IOHandler::IOHandler(function<void(char)> add_function, function<void()> back_function) : add_function(add_function), back_function(back_function)
{
    last_input_time = -10.0;
    back_next_repeat_time = 0.0;
    back_held = false;
}

/**
 * NOTE: strange behavior with autohotkey correct, pressing space right too quickly after wrong word doesn't work
 * Example: "porblem" should become "problem ", but results in "proble m"
 * for some reason, space comes before 'm'
 * add function: update_status(char_pressed);
 * back function: update_backspace(); 
*/
void IOHandler::update()
{
    if (add_function == NULL) return;
    const double now = GetTime();
    int key_pressed = GetKeyPressed();
    
    fill(handled_press, handled_press + CHAR_MAX + 1, false);
    
    while (key_pressed)  // IF PRESSED
    {
        last_input_time = now;
        char char_pressed = convertKey(key_pressed);  // convention is convertKey always returns lowercase 
        if (IsKeyDown(KEY_CAPS_LOCK))
        {
            if (char_pressed >= 'a' && char_pressed <= 'z')  
            {
                if (!(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)))  // Caps lock and shift brings to lowercase
                    char_pressed += 'A' - 'a';
            } else
            {
                if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))  // Symbols have regular behavior
                    char_pressed = shiftChar(char_pressed);
            }
        } else
        {
            // shift the character pressed
            if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))
                char_pressed = shiftChar(char_pressed);
        }
        
        if (char_pressed >= 32 && char_pressed <= 126)  // valid printable ASCII character
        {
            add_function(char_pressed);
            handled_press[(unsigned char)char_pressed] = true;  // Do not handle it again
        } else if (key_pressed == KEY_BACKSPACE)
        {
            back_function();
        } 
        key_pressed = GetKeyPressed();
    }
    
    // HANDLE held char: keep codepoint as int so non-ASCII Unicode never indexes negative or prematurely stops the queue
    int cp = GetCharPressed();
    while (cp != 0)
    {
        if (cp >= 32 && cp <= 126)
        {
            last_input_time = now;
            if (!handled_press[cp])
            {
                add_function((char)cp);
            }
        }
        cp = GetCharPressed();
    } 

    // Handle held backspace using wall-clock deadlines (exact 0.5s hold delay + 60/sec repeat at any FPS)
    if (IsKeyPressed(KEY_BACKSPACE))
    {
        back_held = true;
        back_next_repeat_time = now + IO_BACK_HOLD_DELAY;
    } else if (IsKeyDown(KEY_BACKSPACE))
    {
        if (!back_held)
        {
            back_held = true;
            back_next_repeat_time = now + IO_BACK_HOLD_DELAY;
        } else if (now >= back_next_repeat_time)
        {
            int ticks = 0;
            while (now >= back_next_repeat_time && ticks < 4)
            {
                back_next_repeat_time += IO_BACK_REPEAT_INTERVAL;
                last_input_time = now;
                back_function();
                ticks++;
            }
            if (now >= back_next_repeat_time)
                back_next_repeat_time = now + IO_BACK_REPEAT_INTERVAL;
        }
    } else
    {
        back_held = false;
    }
}

bool IOHandler::active_cursor()
{
    double elapsed = GetTime() - last_input_time;
    if (elapsed < IO_INACTIVE_SEC)
        return true;
    return (((int)floor((elapsed - IO_INACTIVE_SEC) / IO_BLINK_SEC)) & 1) != 0;
}

void reset_IOHandler(int sceneId)
{
    if (sceneId == TEST)
    {
        io_handler[sceneId] = IOHandler(
        [](char char_pressed) {
            update_status(char_pressed);
        },
        [] {
            update_backspace();
        });
    } else if (sceneId == POPUP)
    {
        io_handler[sceneId] = IOHandler(
        [](char char_pressed) {
            for (InputBox* input_box : input_boxes[POPUP])
            {
                input_box->push_char(char_pressed);
            }
        },
        [] {
            for (InputBox* input_box : input_boxes[POPUP])
            {
                input_box->pop_char();
            }
        });
    }
}