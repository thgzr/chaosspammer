#include <Windows.h>

#include <iostream>

#include "input.h"
#include "utils.h"


bool bring_to_foreground(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;

    ShowWindow(hwnd, SW_RESTORE);
    if (SetForegroundWindow(hwnd)) return true;

    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD thisThread = GetCurrentThreadId();
    DWORD targetThread = GetWindowThreadProcessId(hwnd, nullptr);

    AttachThreadInput(thisThread, fgThread, TRUE);
    AttachThreadInput(thisThread, targetThread, TRUE);

    bool ok = SetForegroundWindow(hwnd);

    AttachThreadInput(thisThread, fgThread, FALSE);
    AttachThreadInput(thisThread, targetThread, FALSE);

    return ok;
}

void move_mouse_screen(int x, int y) {
    // Use the full virtual desktop (all monitors)
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    // Clamp into virtual bounds
    if (x < vx) x = vx;
    if (y < vy) y = vy;
    if (x > vx + vw - 1) x = vx + vw - 1;
    if (y > vy + vh - 1) y = vy + vh - 1;

    std::cout << "move_mouse_screen request: (" << x << "," << y << ")\n";

    // Convert to absolute 0..65535 in virtual screen space
    LONG ax = (LONG)((x - vx) * 65535.0 / (vw - 1));
    LONG ay = (LONG)((y - vy) * 65535.0 / (vh - 1));

    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = ax;
    in.mi.dy = ay;
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;

    SendInput(1, &in, sizeof(INPUT));
}

void mouse_button(bool left, bool down) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags =
        left
        ? (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
        : (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);

    SendInput(1, &in, sizeof(INPUT));
}

void key_event(WORD vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(INPUT));
}

void click_resource(BackendContext& ctx) {
    const int delay = ctx.dist(ctx.rng);

    move_mouse_screen(ctx.resourcePt.x, ctx.resourcePt.y);
    SleepInterruptible(delay);
    mouse_button(false, true);   // right down
    SleepInterruptible(delay);
    mouse_button(false, false);  // right up
    SleepInterruptible(delay);

    key_event(VK_SHIFT, true);
    SleepInterruptible(20);

    move_mouse_screen(ctx.itemPt.x, ctx.itemPt.y);
    SleepInterruptible(40);
}

void click_item(BackendContext& ctx) {
    const int delay = ctx.dist(ctx.rng);

    mouse_button(true, true);
    SleepInterruptible(delay);
    mouse_button(true, false);
    SleepInterruptible(delay);
}