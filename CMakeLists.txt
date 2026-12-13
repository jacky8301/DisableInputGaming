cmake_minimum_required(VERSION 3.20)
project(DisableInputGaming LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 将运行库静态链接到程序，发布时只需复制一个 EXE。
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_definitions(-DUNICODE -D_UNICODE)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")

add_library(TrayPanel STATIC TrayPanel.cpp PanelPaint.cpp)
target_link_libraries(TrayPanel PUBLIC gdiplus comctl32 dwmapi)

add_executable(DisableInputGaming WIN32
    Main.cpp
    ImeSwitcher.cpp
    Layout.cpp
    Settings.cpp
    TrayIcon.cpp
    DisableInputGaming.rc
)

target_link_libraries(DisableInputGaming TrayPanel shell32)

include(CTest)
if(BUILD_TESTING)
    add_executable(ImeTests tests/ImeTests.cpp ImeSwitcher.cpp Settings.cpp)
    target_include_directories(ImeTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ImeSwitching COMMAND ImeTests)
    add_executable(TrayTests tests/TrayTests.cpp ImeSwitcher.cpp Settings.cpp DisableInputGaming.rc)
    target_link_libraries(TrayTests PRIVATE TrayPanel)
    target_include_directories(TrayTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME TrayBehavior COMMAND TrayTests)
    add_test(NAME TrayWindow COMMAND TrayTests --window)
    set_tests_properties(TrayWindow PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 15)
    add_executable(PanelTests tests/PanelTests.cpp DisableInputGaming.rc)
    target_link_libraries(PanelTests PRIVATE TrayPanel)
    target_include_directories(PanelTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME PanelBehavior COMMAND PanelTests)
    add_executable(LayoutTests tests/LayoutTests.cpp Layout.cpp)
    target_include_directories(LayoutTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME Win32Layouts COMMAND LayoutTests)
    add_test(NAME PortableBuild COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/CheckBuild.ps1" -Exe "$<TARGET_FILE:DisableInputGaming>")
endif()
