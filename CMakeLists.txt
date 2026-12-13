cmake_minimum_required(VERSION 3.20)
project(skeet_menu LANGUAGES CXX)

# Reuse the host's Dear ImGui target when available. Otherwise supply a source
# checkout with -DIMGUI_DIR=/path/to/imgui; no platform backends are compiled.
if(NOT TARGET imgui)
    set(IMGUI_DIR "" CACHE PATH "Dear ImGui source directory")
    if(NOT EXISTS "${IMGUI_DIR}/imgui.h")
        message(FATAL_ERROR
            "Create an imgui target before add_subdirectory(skeet-menu), or set "
            "IMGUI_DIR to a Dear ImGui source checkout (tested with v1.91.9b).")
    endif()
    add_library(imgui STATIC
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
    )
    target_include_directories(imgui PUBLIC "${IMGUI_DIR}")
endif()

add_library(skeet_menu STATIC src/skeet_menu.cpp)
add_library(skeet::menu ALIAS skeet_menu)
target_include_directories(skeet_menu PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(skeet_menu PUBLIC cxx_std_17)
target_link_libraries(skeet_menu PUBLIC imgui)
if(MSVC)
    target_compile_options(skeet_menu PRIVATE /W4 /utf-8 /EHsc)
endif()
