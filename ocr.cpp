#include "ocr.h"
#include "utils.h"
#include "backend_context.h"
#include "file_helper.h"

// This is heart of the project. Scan, preprocessing, recongnition - happens here.

cv::Mat capture_roi_bgra(const RECT& roi) {
    int w = roi.right - roi.left;
    int h = roi.bottom - roi.top;
    if (w <= 0 || h <= 0) return {};

    HDC hScreen = GetDC(nullptr);
    HDC hMem = CreateCompatibleDC(hScreen);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* pBits = nullptr;
    HBITMAP hBmp = CreateDIBSection(hScreen, &bi, DIB_RGB_COLORS, &pBits, nullptr, 0);
    if (!hBmp || !pBits) {
        DeleteDC(hMem);
        ReleaseDC(nullptr, hScreen);
        return {};
    }

    HGDIOBJ old = SelectObject(hMem, hBmp);

    BOOL ok = BitBlt(
        hMem,
        0, 0, w, h,
        hScreen,
        roi.left, roi.top,
        SRCCOPY
    );

    cv::Mat out;
    if (ok) out = cv::Mat(h, w, CV_8UC4, pBits).clone();

    SelectObject(hMem, old);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);

    return out;
}


cv::Mat preprocess_for_ocr_adjusted_C2_2x(const cv::Mat& bgra) {
    if (bgra.empty()) return {};

    cv::Mat bgr, gray;
    cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);

    // Mild blur
    cv::GaussianBlur(gray, gray, cv::Size(3, 3), 0);

    // Key change: C = 2
    cv::Mat bw;
    cv::adaptiveThreshold(
        gray, bw, 255,
        cv::ADAPTIVE_THRESH_GAUSSIAN_C,
        cv::THRESH_BINARY,
        31, 2
    );

    // Ensure "black text on white background"
    if (cv::mean(bw)[0] < 127.0) {
        cv::bitwise_not(bw, bw);
    }

    // Keep morphology minimal (or remove if it hurts thin strokes)
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2, 2));
    cv::morphologyEx(bw, bw, cv::MORPH_OPEN, kernel);

    // Key change: scale = 2.0
    cv::resize(bw, bw, cv::Size(), 2.0, 2.0, cv::INTER_CUBIC);

    return bw; // CV_8UC1
}

std::vector<std::string> ocr_lines(tesseract::TessBaseAPI& tess, const cv::Mat& bw) {
    if (bw.empty()) return {};

    tess.SetImage(bw.data, bw.cols, bw.rows, 1, static_cast<int>(bw.step));
    tess.SetPageSegMode(tesseract::PSM_SINGLE_BLOCK);

    char* utf8 = tess.GetUTF8Text();
    if (!utf8) return {};

    std::string text(utf8);
    delete[] utf8;

    return split_lines(text);
}

std::string collapse_spaces(std::string s) {
    std::string out;
    bool prevSpace = false;
    for (unsigned char c : s) {
        if (std::isspace(c)) {
            if (!prevSpace) out.push_back(' ');
            prevSpace = true;
        }
        else {
            out.push_back((char)c);
            prevSpace = false;
        }
    }
    // trim
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    out.erase(out.begin(), std::find_if(out.begin(), out.end(), notSpace));
    out.erase(std::find_if(out.rbegin(), out.rend(), notSpace).base(), out.end());
    return out;
}

std::string clean_ocr_line(std::string s) {
    for (char& ch : s) {
        unsigned char c = (unsigned char)ch;
        if (!std::isalnum(c) && !std::isspace(c) && ch != '%' && ch != '+' && ch != '-' && ch != ':') {
            ch = ' ';
        }
    }

    // Normalize common OCR punctuation noise
    for (char& ch : s) {
        if (ch == ',') ch = ' ';
        if (ch == '|') ch = ' ';
    }

    // Fix common OCR spacing around %
    // "33 % " -> "33% "
    // (do simple pass)
    for (size_t i = 0; i + 2 < s.size(); ) {
        if (std::isdigit((unsigned char)s[i]) && s[i + 1] == ' ' && s[i + 2] == '%') {
            s.erase(i + 1, 1);
        }
        else {
            i++;
        }
    }

    s = collapse_spaces(s);

    // Strip junk prefixes like "R", "g", "ST" when they appear before real content
    // Examples: "R 50% REDUCED..."  "g INSTANT..."  "ST 33% CHANCE..."
    // Rule: if line starts with 1-3 letters then a space, and later contains a digit or '%', drop that prefix.
    {
        size_t sp = s.find(' ');
        if (sp != std::string::npos && sp <= 3) {
            bool prefixAllAlpha = true;
            for (size_t i = 0; i < sp; i++) {
                if (!std::isalpha((unsigned char)s[i])) { prefixAllAlpha = false; break; }
            }
            bool hasDigitOrPct = (s.find('%') != std::string::npos);
            if (!hasDigitOrPct) {
                for (char c : s) if (std::isdigit((unsigned char)c)) { hasDigitOrPct = true; break; }
            }
            if (prefixAllAlpha && hasDigitOrPct) {
                s = collapse_spaces(s.substr(sp + 1));
            }
        }
    }

    return s;
}

bool is_garbage_line(const std::string& s) {
    std::string t = collapse_spaces(s);
    if (t.empty()) return true;

    // Too short = junk
    if (t.size() <= 3) return true;

    int letters = 0, digits = 0, spaces = 0, other = 0;
    for (unsigned char c : t) {
        if (std::isalpha(c)) letters++;
        else if (std::isdigit(c)) digits++;
        else if (std::isspace(c)) spaces++;
        else other++;
    }

    int len = (int)t.size();

    // If it's mostly "other" symbols, it's junk
    if ((double)other / len > 0.20) return true;

    // If there are very few letters+digits overall, it's junk
    if (letters + digits < 6) return true;

    // If it doesn't contain any typical stat signal, and looks weird, drop it
    bool hasSignal = (t.find('%') != std::string::npos) || (t.find('+') != std::string::npos) || digits >= 2;
    if (!hasSignal && letters < 10) return true;

    return false;
}

std::string to_upper_ascii_safe(std::string s) {
    for (char& ch : s) ch = (char)std::toupper((unsigned char)ch);
    return s;
}

bool contains_case_insensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return to_upper_ascii_safe(haystack).find(to_upper_ascii_safe(needle)) != std::string::npos;
}


bool tess_init(tesseract::TessBaseAPI& tess) 
{
    SetTessdataPrefixToLocalFolder();

    const int rc = tess.Init(nullptr, "eng", tesseract::OEM_LSTM_ONLY);
    if (rc != 0)
    {
        OutputDebugStringA("Tesseract Init failed (rc != 0)\n");
        SetStatus("Tesseract init failed. Check tessdata/eng.traineddata near w exe.");
        return false;
    }

    tess.SetVariable("tessedit_char_whitelist",
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%:+- ");
    tess.SetVariable("tessedit_char_blacklist", "._`~|'");

    // Basic stable settings (no experiments)
    tess.SetVariable("tessedit_ocr_engine_mode", "1"); // LSTM only
    tess.SetVariable("preserve_interword_spaces", "1");

    return true;
}

std::vector<std::string> scan_and_process(BackendContext& ctx, tesseract::TessBaseAPI& tess) {
    RECT r = ctx.roi;
    if (r.left > r.right) std::swap(r.left, r.right);
    if (r.top > r.bottom) std::swap(r.top, r.bottom);

    auto frame = capture_roi_bgra(r);
    if (frame.empty()) {
        std::cout << "Capture failed.\n";
        return {};
    }

    auto bw = preprocess_for_ocr_adjusted_C2_2x(frame);
    if (bw.empty()) {
        std::cout << "Preprocess failed.\n";
        return {};
    }

    std::vector<std::string> my_vect = ocr_lines(tess, bw);

    // Clean + filter
    for (auto& line : my_vect) line = clean_ocr_line(line);
    my_vect.erase(
        std::remove_if(my_vect.begin(), my_vect.end(),
            [](const std::string& s) { return is_garbage_line(s); }),
        my_vect.end()
    );

    return my_vect;
}