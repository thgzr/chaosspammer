#include <windows.h>

#include <opencv2/opencv.hpp>
#include <opencv2/core/utils/logger.hpp>
#include <tesseract/baseapi.h>

#include "shared_state.h"
#include "ocr.h"
#include "backend_context.h"
#include "utils.h"
#include "event_handler.h"
#include "input.h"


void BackendMain() {
    try {
        BackendContext ctx;
        cv::utils::logging::setLogLevel(cv::utils::logging::LOG_LEVEL_ERROR);
        SetProcessDPIAware();

        tesseract::TessBaseAPI tess;
        if (!tess_init(tess))
        {
            g_quit.store(true, std::memory_order_relaxed);
            OutputDebugStringA("Backend: exiting because Tesseract init failed\n");
            return;
        }
        
        while (!g_quit.load(std::memory_order_relaxed)) {
            BackendEvent ev = PollBackendEvent();

            switch (ev)
            {
            case BackendEvent::BindWindow:
                HandleBindWindow(ctx);
                break;

            case BackendEvent::SetRoiTL:
                HandleSetRoiTL(ctx);
                break;

            case BackendEvent::SetRoiBR:
                HandleSetRoiBr(ctx);
                break;

            case BackendEvent::SetPoints:
                HandleSetPoints(ctx);
                break;

            case BackendEvent::ToggleRun:
                HandleToggleRun(ctx);
                break;

            case BackendEvent::Exit:
                HandleToggleExit(ctx);
                break;

            case BackendEvent::None:
                break;
            }

            if (ctx.isRunning)
                HandleTickAutomation(ctx, tess);

            SleepInterruptible(ctx.isRunning ? 5 : 20);
        }
    }

    catch (const cv::Exception& e)
    {
        OutputDebugStringA("Backend: OpenCV exception:\n");
        OutputDebugStringA(e.what());
        OutputDebugStringA("\n");

        SetStatus(std::string("OpenCV error: ") + e.what());       
        g_quit.store(true, std::memory_order_relaxed);
    }
    catch (const std::exception& e)
    {
        OutputDebugStringA("Backend: std::exception:\n");
        OutputDebugStringA(e.what());
        OutputDebugStringA("\n");

        SetStatus(std::string("Backend error: ") + e.what());
        g_quit.store(true, std::memory_order_relaxed);
    }
    catch (...)
    {
        OutputDebugStringA("Backend: unknown exception\n");
        SetStatus("Backend error: unknown exception");
        g_quit.store(true, std::memory_order_relaxed);
    }

    key_event(VK_SHIFT, false);
    OutputDebugStringA("Backend: exited cleanly\n");
}

