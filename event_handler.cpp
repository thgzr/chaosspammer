#include <Windows.h>

#include <random>
#include <chrono>

#include <tesseract/baseapi.h>

#include "event_handler.h"
#include "shared_state.h"
#include "utils.h"
#include "input.h"
#include "ocr.h"

// 0 = next F9 sets resource, 1 = next F9 sets item
static int g_f9Stage = 0;

BackendEvent PollBackendEvent()
{
    if (GetAsyncKeyState(VK_ESCAPE) & 1) return BackendEvent::Exit;
    if (GetAsyncKeyState(VK_F5) & 1)     return BackendEvent::BindWindow;
    if (GetAsyncKeyState(VK_F6) & 1)     return BackendEvent::SetRoiTL;
    if (GetAsyncKeyState(VK_F7) & 1)     return BackendEvent::SetRoiBR;
    if (GetAsyncKeyState(VK_F9) & 1)     return BackendEvent::SetPoints;
    if (GetAsyncKeyState(VK_F10) & 1)    return BackendEvent::ToggleRun;

    return BackendEvent::None;
}


void HandleBindWindow(BackendContext& ctx) 
{
    PublishState(ctx);
    ctx.gameHwnd = GetForegroundWindow();
    char title[256]{};
    GetWindowTextA(ctx.gameHwnd, title, 255);
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_state.isBoundToWindow = (ctx.gameHwnd && IsWindow(ctx.gameHwnd));
        g_state.boundWindowTitle = g_state.isBoundToWindow ? title : "Not bound";
    }

    if (ctx.gameHwnd && IsWindow(ctx.gameHwnd))
        SetStatus(std::string("Bound to window: ") + title);
    else
        SetStatus("Bind failed (invalid window). Focus the game and press F5 again.");
}


void HandleSetRoiTL(BackendContext& ctx)
{
    PublishState(ctx);
    POINT p;
    GetCursorPos(&p);
    ctx.roi.left = p.x;
    ctx.roi.top = p.y;
    ctx.haveTL = true;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_state.hasRoi = (ctx.haveTL && ctx.haveBR);
    }

    SetStatus("ROI top-left set (F6). Now set bottom-right with F7.");
}


void HandleSetRoiBr(BackendContext& ctx)
{
    PublishState(ctx);
    POINT p;
    GetCursorPos(&p);
    ctx.roi.right = p.x;
    ctx.roi.bottom = p.y;
    ctx.haveBR = true;

    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_state.hasRoi = (ctx.haveTL && ctx.haveBR);
    }

    if (ctx.haveTL && ctx.haveBR)
        SetStatus("ROI bottom-right set (F7). ROI is ready.");
    else
        SetStatus("ROI bottom-right set (F7).");
}


void HandleSetPoints(BackendContext& ctx)
{
    PublishState(ctx);
    POINT p;
    GetCursorPos(&p);

    if (g_f9Stage == 0) {
        ctx.resourcePt = p;
        ctx.haveResourcePt = true;
        g_f9Stage = 1;

        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            g_state.hasResourcePoint = true;
        }
        SetStatus("Resource point set (F9 #1). Press F9 again to set ITEM point.");
    }

    else {
        ctx.itemPt = p;
        ctx.haveItemPt = true;
        g_f9Stage = 0;

        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            g_state.hasItemPoint = true;
        }

        SetStatus("Item point set (F9 #2). Setup ready. Press F10 to start.");
    }
}


void HandleToggleRun(BackendContext& ctx) 
{   
    if (ctx.isRunning) {
        ctx.isRunning = false;
        SetStatus("Stopped.");
        PublishState(ctx);
        return;
    }
   
    if (!(ctx.haveTL && ctx.haveBR)) {
        SetStatus("ROI not set. Press F6 then F7.");
        SleepInterruptible(30);
        return;
    }

    if (!ctx.gameHwnd || !IsWindow(ctx.gameHwnd)) {        
        SetStatus("Game window not set / invalid.Focus the game and press F5 once.");
        SleepInterruptible(30);
        return;
    }

    if (!ctx.haveResourcePt) {
        SetStatus("Resource point not set. Press F9 (first).");
        SleepInterruptible(30);
        return;
    }

    if (!ctx.haveItemPt) {
        SetStatus("Item point not set. Press F9 (second).");
        SleepInterruptible(30);
        return;
    }

    std::string lookForCopy;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        lookForCopy = g_lookFor;
    }

    if (lookForCopy.empty()) {
        SetStatus("Property to look for is empty. Type target affix in UI.");
        SleepInterruptible(30);
        return;
    }

    ctx.lookFor = std::move(lookForCopy);

    ctx.isRunning = true;
    SetStatus("Running.");
    PublishState(ctx);
    return;
}


void HandleToggleExit(BackendContext& ctx) 
{
    ctx.isRunning = false;
    PublishState(ctx);
    g_quit.store(true, std::memory_order_relaxed);
}


void HandleTickAutomation(BackendContext& ctx, tesseract::TessBaseAPI& tess)
{
    const int delay = ctx.dist(ctx.rng);

    click_resource(ctx);

    for (int i = 0; i <= 500; ++i)
    {
        if (GetAsyncKeyState(VK_F10) & 1) { // user toggled stop   
            key_event(VK_SHIFT, false);
            SetStatus("Stopped");
            ctx.isRunning = false;
            PublishState(ctx);            
            return;
        }        

        click_item(ctx);

        std::vector<std::string>my_vect = scan_and_process(ctx, tess);
        PublishToUi(my_vect);

        SetStatus("OCR captured. Checking target...");

        bool found = false;
        for (const auto& line : my_vect)
        {
            if (contains_case_insensitive(line, ctx.lookFor))
            {
                found = true;
                std::cout << "[FOUND] " << line << "\n";

                {
                    std::lock_guard<std::mutex> lock(g_stateMutex);
                    g_state.lastMatchLine = line;   // make sure UI shows the match
                }

                SetStatus("FOUND. Stopping.");
                key_event(VK_SHIFT, false);

                ctx.isRunning = false;
                PublishState(ctx);
                return;
            }
        }
    }

    SetStatus("Not found. Stopped.");
    key_event(VK_SHIFT, false);
    ctx.isRunning = false;
    PublishState(ctx);
    SleepInterruptible(delay);
}