cmake_minimum_required(VERSION 3.22)
project(whisper_destilado LANGUAGES C CXX)

# ---- First-party GUI framework: src_VulkanCanvas, bundled as the submodule first_party/src_VulkanCanvas
# (git submodule update --init --recursive: it bundles src_VulkanFontEngine itself, so there is one copy).
# Without the submodule the SIBLING checkouts next to this repository are used. Override any of them with
# -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=...   (the optional compute library: -DVKC_DIR=...)
get_filename_component(MINERVARR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if (EXISTS "${CMAKE_CURRENT_LIST_DIR}/first_party/src_VulkanCanvas/CMakeLists.txt")
    set(_wui_vkc "${CMAKE_CURRENT_LIST_DIR}/first_party/src_VulkanCanvas")
else()
    set(_wui_vkc "${MINERVARR_ROOT}/src_VulkanCanvas")
endif()
if (EXISTS "${_wui_vkc}/src_VulkanFontEngine/CMakeLists.txt")
    set(_wui_font "${_wui_vkc}/src_VulkanFontEngine")
else()
    set(_wui_font "${MINERVARR_ROOT}/src_VulkanFontEngine")
endif()
set(VK_CANVAS_DIR   "${_wui_vkc}"  CACHE PATH "src_VulkanCanvas checkout (submodule first_party/src_VulkanCanvas)")
set(FONT_ENGINE_DIR "${_wui_font}" CACHE PATH "src_VulkanFontEngine checkout (bundled by the canvas submodule)")
set(VKC_DIR         "${MINERVARR_ROOT}/src_VulkanCompute"        CACHE PATH "src_VulkanCompute checkout (shared, optional)")
# Host tool that bakes the minimum readable text size: test_VulkanFontEngine/tools/min_text_size (developer repo of the
# font engine; its freetype submodule must be initialised).
set(FONT_ENGINE_TEST_DIR "${MINERVARR_ROOT}/test_VulkanFontEngine" CACHE PATH "test_VulkanFontEngine checkout (min_text_size tool)")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# -----------------------------------------------------------------------------
# third_party/whisper.cpp — force options BEFORE add_subdirectory
# (whisper.cpp defaults BUILD_SHARED_LIBS=ON on MSVC, which would produce DLLs)
# -----------------------------------------------------------------------------
set(BUILD_SHARED_LIBS       OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES  OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER    OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN             ON  CACHE BOOL "" FORCE)

if (WIN32)
    # MAX_PATH workaround: vulkan-shaders-gen sub-build creates long paths;
    # keep whisper.cpp's binary dir short, under the user profile.
    if (DEFINED ENV{USERPROFILE})
        set(_wd_short_base "$ENV{USERPROFILE}/wd_d")
    else()
        set(_wd_short_base "${CMAKE_BINARY_DIR}/d")
    endif()
    add_subdirectory(third_party/whisper.cpp "${_wd_short_base}/w-build")
else()
    add_subdirectory(third_party/whisper.cpp)
endif()

# -----------------------------------------------------------------------------
# third_party/soxr
# -----------------------------------------------------------------------------
# soxr 0.1.3 declares cmake_minimum_required(2.8.x); CMake >= 4 refuses it
# unless given a policy floor. third_party is read-only, so set it here.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
# soxr resolves its cmake modules via CMAKE_SOURCE_DIR (assumes top-level);
# as a subproject that points here, so hand it the module path ourselves.
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/third_party/soxr/cmake/Modules)
set(BUILD_TESTS    OFF CACHE BOOL "Build soxr tests" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "Build soxr examples" FORCE)
set(WITH_OPENMP    OFF CACHE BOOL "Build soxr with OpenMP" FORCE)
add_subdirectory(third_party/soxr)

# -----------------------------------------------------------------------------
# first_party/src_AudioEngine — capture backends
# -----------------------------------------------------------------------------
# The engine's desktop build is its root CMakeLists.txt (scripts/<os> are now
# thin launchers). We only want the capture backends, not the FLAC/MP3/DSD
# decoders (the smoke-test tools now live in test_AudioEngine).
set(AUDIO_ENGINE_BUILD_DECODERS OFF CACHE BOOL "" FORCE)
add_subdirectory(first_party/src_AudioEngine ae_engine)

# -----------------------------------------------------------------------------
# whisper_core — portable app core (zero UI deps)
# -----------------------------------------------------------------------------
add_library(whisper_core STATIC
    core/settings.cpp
    core/model_loader.cpp
    core/gpu_devices.cpp
    core/transcribe.cpp
    core/confidence.cpp
    core/output_format.cpp
    core/output_paths.cpp
    core/languages.cpp
    core/audio/capture_convert.cpp
    core/audio/file_reader.cpp
    core/audio/capture.cpp
)

# Direct USB capture (libusb) is portable across desktops. The operating system's own capture backends, and the
# two functions of the seam in core/audio/capture_backends.h, are added to whisper_core by each platform repository.
if (NOT ANDROID)
    target_sources(whisper_core PRIVATE core/audio/capture_usb.cpp)
endif()

target_include_directories(whisper_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/soxr/src
)

target_link_libraries(whisper_core PUBLIC
    whisper
    soxr
)

if (NOT ANDROID)
    target_link_libraries(whisper_core PUBLIC ae_usb)
endif()

# -----------------------------------------------------------------------------
# Shared GUI: the pure views, controller and fonts. No window and no frame loop: the entry point, the window
# system, the shaders' output folder and the packaging belong to each platform repository (ESSENCE.tex).
# -----------------------------------------------------------------------------
option(WHISPER_BUILD_GUI "Build whisper_gui_lib (needs src_VulkanCanvas)" ON)
if (WHISPER_BUILD_GUI)
    add_subdirectory(${VK_CANVAS_DIR} vk_canvas_build)

    set(APP_SHELL_APP_NAME      "whisper_destilado"   CACHE STRING "" FORCE)
    set(APP_SHELL_WIN_CLASS     "WhisperDestiladoMain" CACHE STRING "" FORCE)
    set(APP_SHELL_WINDOW_TITLE  "whisper_destilado"   CACHE STRING "" FORCE)
    set(APP_SHELL_APP_ID        "whisper_destilado"   CACHE STRING "" FORCE)
    add_subdirectory(${VK_CANVAS_DIR}/app_shell app_shell_build)

    add_library(whisper_gui_lib STATIC
        gui/views.cpp
        gui/recorder_controller.cpp
        gui/fonts.cpp
    )
    target_link_libraries(whisper_gui_lib PUBLIC whisper_core
        vk_canvas_engine vk_canvas_text vk_canvas_ui app_shell)
endif()
