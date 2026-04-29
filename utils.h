#pragma once

#include <string>
#include <vector>

#include "backend_context.h"

// Various utilities, used to publish state, clean, trim and split lines.

std::string JoinLines(const std::vector<std::string>& v);
void SetStatus(const std::string& s);
void PublishState(const BackendContext& ctx);
void SleepInterruptible(DWORD ms);
std::string trim(std::string s);
std::vector<std::string> split_lines(const std::string& text);

void PublishToUi(std::vector<std::string> result);