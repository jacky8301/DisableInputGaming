cmake_minimum_required(VERSION 3.20)
project(DisableInputGaming)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable Unicode (wide-character) Win32 API and UTF-8 source encoding
add_definitions(-DUNICODE -D_UNICODE)
add_compile_options(/utf-8)

add_executable(DisableInputGaming WIN32
    Main.cpp
    ImeSwitcher.cpp
    TrayIcon.cpp
    DisableInputGaming.rc
)

target_link_libraries(DisableInputGaming gdiplus shell32)
