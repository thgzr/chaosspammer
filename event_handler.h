#include <Windows.h>

#include "backend_context.h"

enum class BackendEvent
{
    None,
    BindWindow,        // F5
    SetRoiTL,          // F6
    SetRoiBR,          // F7
    SetPoints,         // F9
    ToggleRun,         // F10
    Exit               // ESC
};

BackendEvent PollBackendEvent();
void HandleBindWindow(BackendContext& ctx);
void HandleSetRoiTL(BackendContext& ctx);
void HandleSetRoiBr(BackendContext& ctx);
void HandleSetPoints(BackendContext& ctx);
void HandleToggleRun(BackendContext& ctx);
void HandleToggleExit(BackendContext& ctx);
void HandleTickAutomation(BackendContext& ctx, tesseract::TessBaseAPI& tess);
