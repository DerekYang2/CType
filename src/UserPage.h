#pragma once
#include "globals.h"
#include "UserData.h"

extern Rectangle user_boundary;
extern bool user_scrollable;

extern void draw_crown_icon(float cx, float cy, float size, Color col);
extern void init_user_page();
extern void relayout_user_page();
extern void on_enter_user_page();
extern void update_user_page(bool allow_mouse);
extern void draw_user_page();
extern void cleanup_user_page();

// Implemented in main.cpp: opens a saved history entry inside the END screen in read-only review mode
extern void open_history_entry_in_end(const TestHistoryEntry& entry);
