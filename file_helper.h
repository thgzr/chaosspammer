#pragma once

#include <windows.h>
#include <string>
#include <filesystem>

static std::string GetExeDir()
{
    char path[MAX_PATH]{};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string s(path);
    size_t pos = s.find_last_of("\\/");
    return (pos == std::string::npos) ? "." : s.substr(0, pos);
}

static void SetTessdataPrefixToLocalFolder()
{
    std::string tess = GetExeDir() + "\\tessdata";
    _putenv_s("TESSDATA_PREFIX", tess.c_str());
}

static void EnsureOcrFolderExists()
{
    std::filesystem::create_directories(GetExeDir() + "\\OCR");
}