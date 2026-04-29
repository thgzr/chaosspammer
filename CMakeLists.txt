cmake_minimum_required(VERSION 3.20)

project(ChaosSpammer CXX)

set(CMAKE_CXX_STANDARD 17)

find_package(OpenCV CONFIG REQUIRED)
find_package(Tesseract CONFIG REQUIRED)

add_executable(ChaosSpammer WIN32
    frontend.cpp
    backend.cpp
    shared_state.cpp
  "shared_state.h"  "shared_state.cpp"  "file_helper.h" "input.h" "input.cpp" "ocr.h" "ocr.cpp" "utils.h" "utils.cpp" "backend_context.h" "event_handler.h" "event_handler.cpp")

target_link_libraries(ChaosSpammer PRIVATE
    ${OpenCV_LIBS}
    Tesseract::libtesseract
)

set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/external/imgui")

target_sources(ChaosSpammer PRIVATE
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)

target_include_directories(ChaosSpammer PRIVATE
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)


target_compile_definitions(ChaosSpammer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
