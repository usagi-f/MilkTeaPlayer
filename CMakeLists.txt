cmake_minimum_required(VERSION 3.20)
project(MilkTeaPlayer VERSION 1.4.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(MilkTeaPlayer WIN32 src/main.cpp src/player.cpp src/control_bar.cpp src/playlist.cpp src/duration_probe.cpp src/mpv_api.cpp src/settings.cpp src/settings_window.cpp
  src/snapshot.cpp src/strings.cpp src/registration.cpp src/theme.cpp src/toast.cpp res/app.rc)
set_property(SOURCE res/app.rc APPEND PROPERTY OBJECT_DEPENDS
  ${CMAKE_SOURCE_DIR}/res/app.ico ${CMAKE_SOURCE_DIR}/res/app.manifest)
target_compile_definitions(MilkTeaPlayer PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_include_directories(MilkTeaPlayer SYSTEM PRIVATE third_party/include)
target_link_libraries(MilkTeaPlayer PRIVATE comdlg32 dwmapi gdiplus psapi shell32 shlwapi ole32 uuid advapi32)

if(MSVC)
  target_compile_options(MilkTeaPlayer PRIVATE /W4 /utf-8)
  target_link_options(MilkTeaPlayer PRIVATE /MANIFEST:NO)
  set_property(TARGET MilkTeaPlayer PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
  target_compile_options(MilkTeaPlayer PRIVATE -Wall -Wextra)
  target_link_options(MilkTeaPlayer PRIVATE -municode -static -s)
endif()

# Measures the player against VLC: cmake --build build --target benchmark
add_executable(benchmark EXCLUDE_FROM_ALL benchmark/benchmark.cpp)
target_compile_definitions(benchmark PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_link_libraries(benchmark PRIVATE gdi32 psapi version winmm)
if(NOT MSVC)
  target_compile_options(benchmark PRIVATE -Wall -Wextra)
  target_link_options(benchmark PRIVATE -municode -static -s)
endif()
