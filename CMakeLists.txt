cmake_minimum_required(VERSION 3.22)
project(whisper_destilado LANGUAGES C CXX)

# ---- First-party GUI framework: src_VkCanvasLbLaw, bundled as the submodule first_party/src_VkCanvasLbLaw
# (git submodule update --init --recursive: it bundles src_VulkanFontEngine itself, so there is one copy).
# Without the submodule the SIBLING checkouts next to this repository are used. Override any of them with
# -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=...   (the optional compute library: -DVKC_DIR=...)
get_filename_component(MINERVARR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if (EXISTS "${CMAKE_CURRENT_LIST_DIR}/first_party/src_VkCanvasLbLaw/CMakeLists.txt")
    set(_wui_vkc "${CMAKE_CURRENT_LIST_DIR}/first_party/src_VkCanvasLbLaw")
else()
    set(_wui_vkc "${MINERVARR_ROOT}/src_VkCanvasLbLaw")
endif()
if (EXISTS "${_wui_vkc}/src_VulkanFontEngine/CMakeLists.txt")
    set(_wui_font "${_wui_vkc}/src_VulkanFontEngine")
else()
    set(_wui_font "${MINERVARR_ROOT}/src_VulkanFontEngine")
endif()
set(VK_CANVAS_DIR   "${_wui_vkc}"  CACHE PATH "src_VkCanvasLbLaw checkout (submodule first_party/src_VkCanvasLbLaw)")
set(FONT_ENGINE_DIR "${_wui_font}" CACHE PATH "src_VulkanFontEngine checkout (bundled by the canvas submodule)")
set(VKC_DIR         "${MINERVARR_ROOT}/src_VkCompute"        CACHE PATH "src_VkCompute checkout (shared, optional)")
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

# -----------------------------------------------------------------------------
# WHISPER_ARCH_LEVEL -- x86-64 microarch level for ggml's CPU kernels (mel
# spectrogram, resampling, and any op without a Vulkan path; GPU inference
# itself is unaffected since that runs through GGML_VULKAN above).
#   ""          -- default: same as "v3" below (this is what the project has
#                  always shipped; kept as the unset default so a plain
#                  `cmake -S . -B build` behaves exactly as before).
#   "universal" -- true x86-64 baseline (SSE2 only), runs on any 64-bit x86 CPU.
#   "v3"        -- AVX2/BMI2/FMA/F16C (Haswell 2013+, Zen 2+).
#   "v4"        -- v3 plus AVX-512F (Skylake-X/Ice Lake+, Zen 4+).
#   anything else -- treated as a raw -march=<value> (e.g. "znver4", "native")
#                  passed straight to the compiler, with ggml's own feature
#                  detection left off so the two don't fight over flags.
# Not applied on Windows/macOS: MSVC doesn't take -march=x86-64-vN, and Apple
# builds are arm64.
# -----------------------------------------------------------------------------
set(WHISPER_ARCH_LEVEL "" CACHE STRING "x86-64 microarch level: universal, v3 (default), v4, or a raw -march value")

if (NOT WIN32 AND NOT APPLE)
    if (WHISPER_ARCH_LEVEL STREQUAL "" OR WHISPER_ARCH_LEVEL STREQUAL "v3")
        set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
        set(GGML_SSE42  ON  CACHE BOOL "" FORCE)
        set(GGML_AVX    ON  CACHE BOOL "" FORCE)
        set(GGML_AVX2   ON  CACHE BOOL "" FORCE)
        set(GGML_BMI2   ON  CACHE BOOL "" FORCE)
        set(GGML_FMA    ON  CACHE BOOL "" FORCE)
        set(GGML_F16C   ON  CACHE BOOL "" FORCE)
        set(GGML_AVX512 OFF CACHE BOOL "" FORCE)
    elseif (WHISPER_ARCH_LEVEL STREQUAL "universal")
        set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
        set(GGML_SSE42  OFF CACHE BOOL "" FORCE)
        set(GGML_AVX    OFF CACHE BOOL "" FORCE)
        set(GGML_AVX2   OFF CACHE BOOL "" FORCE)
        set(GGML_BMI2   OFF CACHE BOOL "" FORCE)
        set(GGML_FMA    OFF CACHE BOOL "" FORCE)
        set(GGML_F16C   OFF CACHE BOOL "" FORCE)
        set(GGML_AVX512 OFF CACHE BOOL "" FORCE)
    elseif (WHISPER_ARCH_LEVEL STREQUAL "v4")
        set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
        set(GGML_SSE42  ON  CACHE BOOL "" FORCE)
        set(GGML_AVX    ON  CACHE BOOL "" FORCE)
        set(GGML_AVX2   ON  CACHE BOOL "" FORCE)
        set(GGML_BMI2   ON  CACHE BOOL "" FORCE)
        set(GGML_FMA    ON  CACHE BOOL "" FORCE)
        set(GGML_F16C   ON  CACHE BOOL "" FORCE)
        set(GGML_AVX512 ON  CACHE BOOL "" FORCE)
    elseif (WHISPER_ARCH_LEVEL STREQUAL "native")
        set(GGML_NATIVE ON CACHE BOOL "" FORCE)
    else()
        set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
        add_compile_options(-march=${WHISPER_ARCH_LEVEL})
    endif()
endif()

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

if (WIN32)
    # WASAPI mic + direct USB (libusb) capture.
    target_sources(whisper_core PRIVATE
        core/audio/capture_wasapi.cpp
        core/audio/capture_usb.cpp
    )
elseif(ANDROID)
    # NDK AAudio mic capture. USB DAC capture is desktop-only for now.
    target_sources(whisper_core PRIVATE core/audio/capture_aaudio.cpp)
else()
    target_sources(whisper_core PRIVATE
        core/audio/capture_alsa.cpp
        core/audio/capture_jack.cpp
        core/audio/capture_usb.cpp
    )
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

if (WIN32)
    # WASAPI + COM device enumeration + MMCSS for the capture backend.
    target_link_libraries(whisper_core PUBLIC
        ae_usb
        ole32 propsys mmdevapi avrt uuid
    )
elseif(ANDROID)
    # NDK's own AAudio (API 26+). audio_engine's ae_aaudio is a sink only, so
    # the capture side links the platform lib directly.
    target_link_libraries(whisper_core PUBLIC aaudio)
else()
    # ae_* targets export their include dirs (usb_audio.h, alsa_source.h,
    # jack_source.h) PUBLIC-ly.
    target_link_libraries(whisper_core PUBLIC
        ae_usb
        ae_alsa
    )
    if (TARGET ae_jack)
        target_link_libraries(whisper_core PUBLIC ae_jack)
    else()
        message(FATAL_ERROR "JACK2 backend required: install jack2 dev headers (never pipewire-jack)")
    endif()
endif()

# -----------------------------------------------------------------------------
# WHISPER_EMBED_MODEL — bake a whisper model into the binaries
# -----------------------------------------------------------------------------
# ON: the model given by WHISPER_EMBED_MODEL_PATH (or the first models/*.bin
#     or *.gguf if the path is left empty) is linked into every executable via
#     `ld -r -b binary`. The app then works with NO models/ folder next to the
#     binary: ModelLoader uses the embedded model by default, and only
#     -m/--model switches to a real file. Cost: each binary grows by the model
#     size (ggml-large-v3.bin ≈ 3 GB), and link times go up.
#     GNU-compatible linkers only (Linux/Android); MSVC has no `ld -r -b
#     binary`, so on Windows the option is rejected at configure time.
# OFF (default): current behavior — the model is resolved at runtime from
#     WHISPER_MODEL_PATH, WHISPER_MODEL_DIR or <exe>/models.
# -----------------------------------------------------------------------------
set(WHISPER_EMBED_MODEL      OFF  CACHE BOOL     "Incrustar el modelo whisper en los binarios")
set(WHISPER_EMBED_MODEL_PATH ""   CACHE FILEPATH "Modelo a incrustar (vacío: el primero de models/)")

if (WHISPER_EMBED_MODEL)
    if (WIN32)
        message(FATAL_ERROR "WHISPER_EMBED_MODEL requiere un linker GNU (ld). En Windows usa "
                            "-m/--model o la carpeta models/ como hasta ahora.")
    endif()

    if (NOT WHISPER_EMBED_MODEL_PATH)
        file(GLOB _embed_candidates
            ${CMAKE_CURRENT_SOURCE_DIR}/models/*.bin
            ${CMAKE_CURRENT_SOURCE_DIR}/models/*.gguf)
        list(SORT _embed_candidates)
        if (_embed_candidates)
            list(GET _embed_candidates 0 WHISPER_EMBED_MODEL_PATH)
        else()
            message(FATAL_ERROR "WHISPER_EMBED_MODEL=ON y no hay ningún .bin/.gguf en "
                                "models/. Pasa -DWHISPER_EMBED_MODEL_PATH=<ruta al modelo>.")
        endif()
    endif()
    if (NOT EXISTS "${WHISPER_EMBED_MODEL_PATH}")
        message(FATAL_ERROR "WHISPER_EMBED_MODEL_PATH no existe: ${WHISPER_EMBED_MODEL_PATH}")
    endif()

    get_filename_component(_embed_name "${WHISPER_EMBED_MODEL_PATH}" NAME)

    # GNU objcopy corrupts the section contents of multi-GB objects (writes
    # zeros with the correct size); llvm-objcopy handles them correctly.
    find_program(_EMBED_OBJCOPY NAMES llvm-objcopy llvm-objcopy-19 llvm-objcopy-18
                                 llvm-objcopy-17 llvm-objcopy-16)
    if (NOT _EMBED_OBJCOPY)
        message(FATAL_ERROR "WHISPER_EMBED_MODEL necesita llvm-objcopy "
                            "(instala el paquete llvm).")
    endif()

    # GNU ld names the embedded symbols from the input path: `_binary_<path>_start`
    # / `_binary_<path>_end`, with every non-alphanumeric character replaced by
    # '_'. Compute the exact same name so the generated header matches the object.
    string(REGEX REPLACE "[^a-zA-Z0-9]" "_" _embed_sym "${WHISPER_EMBED_MODEL_PATH}")
    set(EMBED_SYM "${_embed_sym}")

    set(_embed_obj "${CMAKE_BINARY_DIR}/whisper_embedded_model.o")
    set(_embed_hdr "${CMAKE_BINARY_DIR}/core/embedded_whisper_model.h")
    set(_embed_ld  "${CMAKE_BINARY_DIR}/whisper_embed_layout.ld")

    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/embedded_whisper_model.h.in"
                   "${_embed_hdr}" @ONLY)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/whisper_embed_layout.ld.in"
                   "${_embed_ld}" @ONLY)

    add_custom_command(
        OUTPUT "${_embed_obj}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}"
        COMMAND "${CMAKE_LINKER}" -r -b binary -o "${_embed_obj}" "${WHISPER_EMBED_MODEL_PATH}"
        # The multi-GB blob must NOT sit inside .data (it would push every
        # small-model PC-relative reference out of the ±2 GB range). Rename its
        # section so the linker fragment in whisper_embed_layout.ld can place
        # it AFTER .bss, at the very end of the layout.
        COMMAND "${_EMBED_OBJCOPY}" --rename-section .data=.embedded_model,alloc,load,data
                "${_embed_obj}"
        DEPENDS "${WHISPER_EMBED_MODEL_PATH}"
        COMMENT "Incrustando modelo whisper (${_embed_name})…"
        VERBATIM)

    # The object goes into whisper_core as an external object file: CMake
    # archives it AFTER the .cpp members, so GNU ld resolves the embedded
    # symbols in the archive's single pass (model_loader.o references them and
    # embeds.o follows it). Every consumer (cli, gui, tests) links the archive.
    target_include_directories(whisper_core PUBLIC "${CMAKE_BINARY_DIR}/core")
    target_sources(whisper_core PRIVATE "${_embed_obj}")
    target_compile_definitions(whisper_core PRIVATE
        WHISPER_EMBED_MODEL
        WHISPER_EMBED_MODEL_FILENAME="${_embed_name}")

    message(STATUS "Modelo whisper incrustado: ${_embed_name}")
endif()

# -----------------------------------------------------------------------------
# tests: whisper_tests (ctest) and the debug-only whisper_ui_capture live in the
# sibling repository test_WhisperUi, which adds this directory as a subproject.
# -----------------------------------------------------------------------------

# -----------------------------------------------------------------------------
# The headless CLI (whisper_destilado_cli) is a developer tool: it lives in
# test_WhisperUi/cli and links whisper_core from here.
# -----------------------------------------------------------------------------

# WHISPER_BUILD_GUI=OFF builds only whisper_core (the portable core: capture,
# model loading, transcription). The desktop GUI part below needs the sibling
# engines src_VkCanvasLbLaw / src_VulkanFontEngine; a platform repo or a test
# that only needs the core can switch it off.
option(WHISPER_BUILD_GUI "Build the vk_canvas GUI (whisper_gui_lib, whisper_destilado)" ON)
if (WHISPER_BUILD_GUI)

# -----------------------------------------------------------------------------
# gui — vk_canvas app (Wayland on Linux, Win32 on Windows)
# -----------------------------------------------------------------------------
# slangc for the engine's Slang->SPIR-V shader step. On this Linux setup the
# compiler comes from the shader-slang package.
if (NOT WIN32 AND NOT DEFINED CACHE{VCE_SLANGC} AND EXISTS /opt/shader-slang/bin/slangc)
    set(VCE_SLANGC /opt/shader-slang/bin/slangc CACHE FILEPATH "slangc")
endif()

# The canvas engine (its root CMakeLists builds vk_canvas_engine/text/ui and the bundled font engine).
add_subdirectory(${VK_CANVAS_DIR} vk_canvas_build)

# -----------------------------------------------------------------------------
# app_shell — the Host/AppView seam. Must come before the gui executable:
# gui/app.{h,cpp} include app_shell's headers and link it. The OS hosts and the
# window-system back-end (Wayland / Win32) are platform glue, NOT part of the
# canvas repository any more: working copies live in test_VkCanvasLbLaw/glue
# (recipes in doc_VkCanvasLbLaw). A future src_linux_WhisperUi /
# src_windows_WhisperUi keeps its own copy and sets WHISPER_LINUX_GLUE_DIR /
# WHISPER_WIN_GLUE_DIR.
# -----------------------------------------------------------------------------
# The names this application tells its shell (preserve the existing window
# class, app_id and title; APP_SHELL_APP_NAME names the log file and Android
# logcat tag). Default APP_SHELL_STATE_HOME (empty) keeps everything the app
# WRITES beside the executable — the same self-contained build tree as before.
set(APP_SHELL_APP_NAME      "whisper_destilado"   CACHE STRING "" FORCE)
set(APP_SHELL_WIN_CLASS     "WhisperDestiladoMain" CACHE STRING "" FORCE)
set(APP_SHELL_WINDOW_TITLE  "whisper_destilado"   CACHE STRING "" FORCE)
set(APP_SHELL_APP_ID        "whisper_destilado"   CACHE STRING "" FORCE)
add_subdirectory(${VK_CANVAS_DIR}/app_shell app_shell_build)

set(WHISPER_LINUX_GLUE_DIR "${MINERVARR_ROOT}/test_VkCanvasLbLaw/glue/linux" CACHE PATH
    "Wayland glue of the canvas engine (glue/linux of test_VkCanvasLbLaw)")
set(WHISPER_WIN_GLUE_DIR "${MINERVARR_ROOT}/test_VkCanvasLbLaw/glue/windows" CACHE PATH
    "Win32 glue of the canvas engine (glue/windows of test_VkCanvasLbLaw)")

# The build-time text-size floor generator needs OUR font list (it bakes the
# worst case across the faces the app actually loads).
include(AppShellMinTextSize)
app_shell_generate_min_text_size(
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/newcomputermodern/NewCM10-Book.otf)

# app_shell no longer includes the generated header: ui_metrics takes the floor
# as an argument. An app that wants the measured constant can still include it;
# this consumer does not, so app_shell needs no dependency on the generator.

include(${VK_CANVAS_DIR}/cmake/VceShaders.cmake)
# composite/tiling/coverage now live in vk_canvas/shaders_src; only the text
# shaders (text_*) stay in the font engine.
vce_compile_slang(gui_shared_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${VK_CANVAS_DIR}/shaders_src
    composite_vert
    composite_frag
)
vce_compile_slang(gui_text_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${FONT_ENGINE_DIR}/shaders_src
    text_vert
    text_frag
    glyph_area
    glyph_resolve
)
# tiling and coverage are compute shaders; Slang cannot infer the stage from
# their signature, so they need the explicit-stage helper.
vce_compile_slang_stage(gui_shared_compute_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${VK_CANVAS_DIR}/shaders_src
    compute
    tiling
    coverage
)
vce_compile_slang(gui_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${VK_CANVAS_DIR}/shaders_src
    overlay_vert
    overlay_frag
    image_vert
    image_frag
    shape_vert
    shape_frag
)

if (WIN32)
    # Windows resource script + manifest are platform glue (not essential): they live in the
    # developer repo until a src_windows_WhisperUi exists. Override with -DWHISPER_WIN_RESOURCE_DIR=...
    set(WHISPER_WIN_RESOURCE_DIR "${MINERVARR_ROOT}/test_WhisperUi/windows/resources" CACHE PATH
        "Directory with app.rc and app.manifest (Windows only)")
    add_subdirectory(${WHISPER_WIN_GLUE_DIR}/host app_shell_win32_build)
    set(_gui_host_sources
        ${WHISPER_WIN_GLUE_DIR}/win32_platform.cc
        ${WHISPER_WIN_RESOURCE_DIR}/app.rc)
else()
    add_subdirectory(${WHISPER_LINUX_GLUE_DIR} vk_canvas_linux_build)
    set(_gui_host_sources)
endif()

# Shared GUI drawing code — the pure views/controller/fonts, no window, no
# frame loop. Both the live app and the debug UI-capture tool link this, so
# neither can drift from the other's rendering.
add_library(whisper_gui_lib STATIC
    gui/views.cpp
    gui/recorder_controller.cpp
    gui/fonts.cpp
)
target_link_libraries(whisper_gui_lib PUBLIC whisper_core
    vk_canvas_engine vk_canvas_text vk_canvas_ui)

add_executable(whisper_destilado
    gui/main.cc
    gui/app.cpp
    ${_gui_host_sources}
)
add_dependencies(whisper_destilado
    gui_shared_shaders gui_text_shaders gui_shared_compute_shaders gui_shaders generate_ui_min_text_size)

target_link_libraries(whisper_destilado PRIVATE whisper_gui_lib)

if (WIN32)
    target_include_directories(whisper_destilado PRIVATE
        ${WHISPER_WIN_GLUE_DIR})
    target_link_libraries(whisper_destilado PRIVATE
        app_shell app_shell_win32 user32)
    if (MSVC)
        target_compile_options(whisper_destilado PRIVATE /utf-8)
        # The manifest is embedded via resources/app.rc (resource id 1, type
        # 24); stop link.exe auto-embedding a second one (CVT1100).
        target_link_options(whisper_destilado PRIVATE /MANIFEST:NO)
    endif()
else()
    target_link_libraries(whisper_destilado PRIVATE
        app_shell app_shell_wayland vk_canvas_wayland)
endif()

# Fonts next to the exe (FileAssetReader reads <exe>/assets/), like shaders.
add_custom_command(TARGET whisper_destilado POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/assets/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/newcomputermodern/NewCM10-Book.otf
        ${CMAKE_BINARY_DIR}/assets/fonts/
)

endif() # WHISPER_BUILD_GUI

# -----------------------------------------------------------------------------
# Embed builds: every first-party target must use the large code model.
# With the default small code model, PC-relative references from our own
# objects to their .bss/.data can exceed the ±2 GB range once the multi-GB
# embedded model sits in .data between them and the code (link error
# "relocation truncated to fit: R_X86_64_PC32"). Two measures keep every
# reference in range:
#   1. -mcmodel=large for first-party code: its own data references become
#      absolute 64-bit, so the model's distance is irrelevant. whisper_core is
#      the only code that touches the embedded blob.
#   2. -Wl,-T whisper_embed_layout.ld moves the model section AFTER .bss, at
#      the very end of the layout, so third-party code (whisper, ggml, soxr,
#      app_shell, vk_canvas — still small-model) sees its own .data/.bss next
#      to its text, within the ±2 GB range.
# -----------------------------------------------------------------------------
if (WHISPER_EMBED_MODEL)
    foreach(_tgt whisper_core whisper_gui_lib whisper_destilado)
        if (TARGET ${_tgt})
            if (NOT APPLE AND (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64"
                               OR CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64"))
                target_compile_options(${_tgt} PRIVATE -mcmodel=large)
            endif()
        endif()
    endforeach()
    foreach(_exe whisper_destilado)
        if (TARGET ${_exe})
            target_link_options(${_exe} PRIVATE "-Wl,-T,${_embed_ld}")
        endif()
    endforeach()
endif()
