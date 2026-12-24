cmake_minimum_required(VERSION 3.16)
project(ClickShiftNative LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static CRT (/MT) so the exe requires zero Visual C++ Redistributable or .NET runtime.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W3 /O2 /permissive- /utf-8)
endif()

add_executable(ClickShift WIN32
    src/main.cpp
    src/types.cpp
    src/config.cpp
    src/input_sender.cpp
    src/hook_engine.cpp
    src/system_ctrl.cpp
    src/edge_glow.cpp
    src/app.rc
)

target_compile_definitions(ClickShift PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(ClickShift PRIVATE
    user32
    gdi32
    gdiplus
    shell32
    comctl32
    advapi32
    dwmapi
    uxtheme
    ole32
)
