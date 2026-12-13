cmake_minimum_required(VERSION 3.20)
project(skeet_menu LANGUAGES C CXX)

option(SKEET_BUILD_INTERNAL "Build the experimental Windows x64 D3D11 DLL" OFF)
set(IMGUI_DIR "" CACHE PATH "Dear ImGui source directory")
set(MINHOOK_DIR "" CACHE PATH "MinHook source directory (internal DLL only)")

if(SKEET_BUILD_INTERNAL)
    if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The internal DLL requires Windows x64 and MSVC.")
    endif()
    # Use the same static CRT for the DLL and every locally built dependency.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    include(FetchContent)
    if(NOT EXISTS "${IMGUI_DIR}/imgui.h")
        FetchContent_Declare(skeet_imgui_source
            GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG v1.91.9b
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(skeet_imgui_source)
        set(IMGUI_DIR "${skeet_imgui_source_SOURCE_DIR}")
    endif()
    if(NOT EXISTS "${MINHOOK_DIR}/include/MinHook.h")
        FetchContent_Declare(skeet_minhook_source
            GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
            GIT_TAG c3fcafdc10146beb5919319d0683e44e3c30d537
            SOURCE_SUBDIR skeet-populate-only
        )
        # Only populate: MinHook is compiled below as an explicit static target.
        FetchContent_MakeAvailable(skeet_minhook_source)
        set(MINHOOK_DIR "${skeet_minhook_source_SOURCE_DIR}")
    endif()
endif()

# Reuse the host's Dear ImGui target when available. Otherwise supply a source
# checkout with -DIMGUI_DIR=/path/to/imgui; no platform backends are compiled.
if(NOT TARGET imgui)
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

if(SKEET_BUILD_INTERNAL)
    if(NOT EXISTS "${IMGUI_DIR}/backends/imgui_impl_dx11.cpp" OR
       NOT EXISTS "${IMGUI_DIR}/backends/imgui_impl_win32.cpp")
        message(FATAL_ERROR "IMGUI_DIR must include the Win32 and D3D11 backends.")
    endif()
    add_library(skeet_minhook STATIC
        "${MINHOOK_DIR}/src/buffer.c"
        "${MINHOOK_DIR}/src/hook.c"
        "${MINHOOK_DIR}/src/trampoline.c"
        "${MINHOOK_DIR}/src/hde/hde64.c"
    )
    target_include_directories(skeet_minhook PUBLIC "${MINHOOK_DIR}/include")
    add_library(SkeetCS2 SHARED
        internal/entry.cpp
        internal/dx11_host.cpp
        internal/cs2_overlay.cpp
        internal/cs2_features.cpp
        "${IMGUI_DIR}/backends/imgui_impl_win32.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_dx11.cpp"
    )
    target_include_directories(SkeetCS2 PRIVATE internal "${IMGUI_DIR}")
    target_compile_features(SkeetCS2 PRIVATE cxx_std_17)
    target_compile_definitions(SkeetCS2 PRIVATE UNICODE _UNICODE)
    target_compile_options(SkeetCS2 PRIVATE /W4 /utf-8 /EHsc /permissive-)
    target_link_libraries(SkeetCS2 PRIVATE skeet::menu skeet_minhook
        d3d11 dxgi d3dcompiler user32 gdi32 imm32 dwmapi)
    set_target_properties(SkeetCS2 PROPERTIES
        OUTPUT_NAME "skeet.vip"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
    )
    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(SkeetCS2 PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_CURRENT_SOURCE_DIR}/bin")
    endforeach()
    # Also cover an imgui target supplied by a parent project. It must be built
    # with the same runtime; imported prebuilt targets remain the host's concern.
    get_target_property(skeet_imgui_imported imgui IMPORTED)
    if(NOT skeet_imgui_imported)
        set_property(TARGET imgui PROPERTY MSVC_RUNTIME_LIBRARY
            "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    add_custom_command(TARGET SkeetCS2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/docs/internal.md" "$<TARGET_FILE_DIR:SkeetCS2>/README.md"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:SkeetCS2>/LICENSE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/ATTRIBUTION.md" "$<TARGET_FILE_DIR:SkeetCS2>/ATTRIBUTION.md"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${IMGUI_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:SkeetCS2>/LICENSE-imgui.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MINHOOK_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:SkeetCS2>/LICENSE-minhook.txt"
        VERBATIM
    )
endif()
