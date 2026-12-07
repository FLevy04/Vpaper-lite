cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

project(V-PaperLite VERSION 1.0.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
    message(FATAL_ERROR "V-PaperLite requires Windows (Direct3D 11, WASAPI, Spout2).")
endif()

include(FetchContent)

# 1. Dear ImGui (UI)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.5
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui_dx11 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_dx11 PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)

# 2. miniaudio (Lightweight WASAPI microphone capture)
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.21
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(miniaudio)
if(NOT miniaudio_POPULATED)
    FetchContent_Populate(miniaudio)
endif()

# 3. stb_image (Lightweight PNG loader)
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
    FetchContent_Populate(stb)
endif()

# 4. Spout2 (SpoutDX11 static only, skipping SpoutDX12/DX9)
FetchContent_Declare(
    spout2
    GIT_REPOSITORY https://github.com/leadedge/Spout2.git
    GIT_TAG        2.007.015
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(spout2)
if(NOT spout2_POPULATED)
    FetchContent_Populate(spout2)
endif()

add_library(SpoutDX_static_dx11 STATIC
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutDirectX/SpoutDX/SpoutDX.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutCopy.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutDirectX.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutFrameCount.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutSenderNames.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutSharedMemory.cpp
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL/SpoutUtils.cpp
)
target_include_directories(SpoutDX_static_dx11 PUBLIC
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutDirectX/SpoutDX
    ${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL
)
target_compile_definitions(SpoutDX_static_dx11 PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

# Main Executable (Win32 GUI, no console window)
add_executable(V-PaperLite WIN32
    src/main.cpp
    src/renderer.cpp
)

target_include_directories(V-PaperLite PRIVATE
    src
    ${miniaudio_SOURCE_DIR}
    ${stb_SOURCE_DIR}
)

target_link_libraries(V-PaperLite PRIVATE
    imgui_dx11
    SpoutDX_static_dx11
    d3d11
    dxgi
    d3dcompiler
    comdlg32
    shell32
    ole32
    psapi
    gdi32
    dwmapi
    imm32
    winmm
)

target_compile_definitions(V-PaperLite PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(V-PaperLite PRIVATE /O2 /W3)
elseif(MINGW)
    target_compile_options(V-PaperLite PRIVATE -O2 -Wall)
    target_link_options(V-PaperLite PRIVATE
        -municode
        -mwindows
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()
