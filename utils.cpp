#include "utils.h"
#include "shared_state.h"
#include "backend_context.h"

// Various utilities, used to publish state, clean and split lines.

std::string JoinLines(const std::vector<std::string>& v)
{
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        out += v[i];
        if (i + 1 < v.size()) out += "\n";
    }
    return out;
}

void SetStatus(const std::string& s)
{
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_state.statusLine = s;
}


void PublishState(const BackendContext& ctx)
{
    const bool isBound = (ctx.gameHwnd && IsWindow(ctx.gameHwnd));

    // Read title outside the mutex (WinAPI calls can be slow-ish)
    std::string title;
    if (isBound)
    {
        char buf[256]{};
        GetWindowTextA(ctx.gameHwnd, buf, 255);
        title = buf;
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    // Update ONLY setup flags + window title
    g_state.isBoundToWindow = isBound;
    g_state.hasResourcePoint = ctx.haveResourcePt;
    g_state.hasItemPoint = ctx.haveItemPt;
    g_state.hasRoi = (ctx.haveTL && ctx.haveBR);
    g_state.isRunning = ctx.isRunning;

    if (isBound)
        g_state.boundWindowTitle = std::move(title);
    else
        g_state.boundWindowTitle.clear();
}

void SleepInterruptible(DWORD ms)
{
    const DWORD slice = 20; // ms, small enough to feel instant
    DWORD elapsed = 0;

    while (elapsed < ms)
    {
        if (g_quit.load(std::memory_order_relaxed))
            return;

        DWORD sleepNow = std::min(slice, ms - elapsed);
        Sleep(sleepNow);
        elapsed += sleepNow;
    }
}

std::string trim(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : text) {
        if (c == '\r') continue;
        if (c == '\n') {
            auto t = trim(cur);
            if (!t.empty()) out.push_back(t);
            cur.clear();
        }
        else {
            cur.push_back(c);
        }
    }
    auto t = trim(cur);
    if (!t.empty()) out.push_back(t);
    return out;
}

void PublishToUi(std::vector<std::string> result)
{
        const std::string block = JoinLines(result);

        std::lock_guard<std::mutex> lock(g_stateMutex);

        // Separator between OCR scans (but not before the first one)
        if (!g_state.ocrLastText.empty())
            g_state.ocrLastText += "---------------------\n";

        if (!block.empty())
        {
            g_state.ocrLastText += block;
            g_state.ocrLastText += "\n";
        }
        else
        {
            g_state.ocrLastText += "<EMPTY>\n";
        }

        g_state.ocrLastText += "\n"; // blank line after each scan

        constexpr size_t MAX_LOG_CHARS = 80'000;

        if (g_state.ocrLastText.size() > MAX_LOG_CHARS)
        {
            const size_t overflow = g_state.ocrLastText.size() - MAX_LOG_CHARS;

            // Find next separator after the overflow point and cut there (drops whole blocks)
            const std::string sep = "---------------------\n";
            size_t cut = g_state.ocrLastText.find(sep, overflow);

            if (cut != std::string::npos)
            {
                // cut including the separator itself
                g_state.ocrLastText.erase(0, cut + sep.size());
            }
            else
            {
                // fallback: cut to next newline to avoid mid-line chop
                cut = g_state.ocrLastText.find('\n', overflow);
                if (cut != std::string::npos) g_state.ocrLastText.erase(0, cut + 1);
                else g_state.ocrLastText.clear();
            }
        }
}