#pragma once

#include <Windows.h>
#include <vector>

#include <tesseract/baseapi.h>
#include <opencv2/opencv.hpp>

#include "backend_context.h"

// This is heart of the project. Scan, preprocessing, recongnition - happens here.

cv::Mat capture_roi_bgra(const RECT& roi);
cv::Mat preprocess_for_ocr_adjusted_C2_2x(const cv::Mat& bgra);
std::vector<std::string> ocr_lines(tesseract::TessBaseAPI& tess, const cv::Mat& bw);

std::string collapse_spaces(std::string s);
std::string clean_ocr_line(std::string s);
bool is_garbage_line(const std::string& s);
std::string to_upper_ascii_safe(std::string s);
bool contains_case_insensitive(const std::string& haystack, const std::string& needle);

bool tess_init(tesseract::TessBaseAPI& tess);
std::vector<std::string> scan_and_process(BackendContext& ctx, tesseract::TessBaseAPI& tess);