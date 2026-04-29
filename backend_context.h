#pragma once
#include <windows.h>
#include <mutex>
#include <string>
#include <random>

// Backend updating those values.

struct BackendContext
{
    // Window binding
    HWND gameHwnd = nullptr;

    // Points
    bool haveResourcePt = false;
    bool haveItemPt = false;
    POINT resourcePt{};
    POINT itemPt{};

    // ROI
    bool haveTL = false;
    bool haveBR = false;
    RECT roi{};

    // Running flag (backend side)
    bool isRunning = false;

    // Rng seed generator
    std::mt19937 rng{ std::random_device{}() };
    std::uniform_int_distribution<int> dist{ 120, 300 };

    // Config coming from UI
    std::mutex cfgMutex;
    std::string lookFor;
};
