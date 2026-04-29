#pragma once
#include <windows.h>
#include <mutex>
#include <string>
#include <atomic>

struct BackendStateSnapshot
{
    bool isBoundToWindow = false;
    bool hasResourcePoint = false;
    bool hasItemPoint = false;
    bool hasRoi = false;
    bool isRunning = false;

    // info / text
    std::string boundWindowTitle;
    std::string statusLine;       // "Running", "ROI not set", "Found", etc.
    std::string ocrLastText;      // joined OCR lines
    std::string lastMatchLine;    // exact line that matched (or empty)
};

extern std::mutex g_stateMutex;
extern BackendStateSnapshot g_state;

extern std::atomic<bool> g_quit;

extern std::mutex g_cfgMutex;
extern std::string g_lookFor;
