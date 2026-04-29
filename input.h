#pragma once

#include <windows.h>

#include "backend_context.h"

bool bring_to_foreground(HWND hwnd);
void move_mouse_screen(int x, int y);
void mouse_button(bool left, bool down);
void key_event(WORD vk, bool down);

void click_resource(BackendContext& ctx);
void click_item(BackendContext& ctx);