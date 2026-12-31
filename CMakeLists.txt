cmake_minimum_required(VERSION 3.24)
project(LocalPhotos VERSION 1.2.2 LANGUAGES C CXX RC)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_SYSTEM_PROCESSOR MATCHES "[Aa][Rr][Mm]")
  message(FATAL_ERROR "Windows x64 only")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BUILD_SHARED_LIBS OFF)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)

include(FetchContent)

# --- libwebp (decode + encode) ---
foreach(opt ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS)
  set(WEBP_BUILD_${opt} OFF CACHE BOOL "" FORCE)
endforeach()
set(WEBP_USE_THREAD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(webp
  URL https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz
  URL_HASH SHA256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(webp)

# --- plutovg + lunasvg (offline SVG rendering) ---
set(PLUTOVG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(plutovg
  URL https://github.com/sammycage/plutovg/archive/refs/tags/v1.3.3.tar.gz
  URL_HASH SHA256=2b0d17a6e016f47b86f9c00e2cb82600041b1ea1f7d2a00c2d46ae542cbfed3c
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(plutovg)

set(_redir "${CMAKE_BINARY_DIR}/redirects")
file(MAKE_DIRECTORY "${_redir}")
file(WRITE "${_redir}/plutovgConfig.cmake"
  "set(plutovg_FOUND TRUE)\nset(PLUTOVG_FOUND TRUE)\nset(plutovg_VERSION 1.3.3)\n")
file(WRITE "${_redir}/plutovgConfigVersion.cmake"
  "set(PACKAGE_VERSION 1.3.3)\nset(PACKAGE_VERSION_COMPATIBLE TRUE)\nset(PACKAGE_VERSION_EXACT TRUE)\n")
set(plutovg_DIR "${_redir}" CACHE PATH "" FORCE)
set(USE_SYSTEM_PLUTOVG ON CACHE BOOL "" FORCE)
set(LUNASVG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(lunasvg
  URL https://github.com/sammycage/lunasvg/archive/refs/tags/v3.5.0.tar.gz
  URL_HASH SHA256=1abf1472ee6c4d19797916e8cc3c2e4b628e0d81178ffac60bdb0d457e32c690
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(lunasvg)

# --- libde265 (static HEVC decoder for HEIC/HEIF) ---
set(ENABLE_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_DECODER OFF CACHE BOOL "" FORCE)
set(ENABLE_ENCODER OFF CACHE BOOL "" FORCE)
set(ENABLE_SHERLOCK265 OFF CACHE BOOL "" FORCE)
set(ENABLE_INTERNAL_DEVELOPMENT_TOOLS OFF CACHE BOOL "" FORCE)
set(WITH_FUZZERS OFF CACHE BOOL "" FORCE)
set(ENABLE_SIMD ON CACHE BOOL "" FORCE)
set(ENABLE_AVX2 ON CACHE BOOL "" FORCE)
set(ENABLE_AVX512 OFF CACHE BOOL "" FORCE)
FetchContent_Declare(libde265
  URL https://github.com/strukturag/libde265/releases/download/v1.1.3/libde265-1.1.3.tar.gz
  URL_HASH SHA256=554228bd17788c99a7e63b37ab5634722190e6e2bf60c1dcb01cef328e133905
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(libde265)
if(TARGET de265)
  target_compile_definitions(de265 PUBLIC LIBDE265_STATIC_BUILD)
endif()

# --- libaom (static AV1 decoder only for AVIF; pure C, no NASM required) ---
set(CONFIG_AV1_ENCODER 0 CACHE STRING "" FORCE)
set(CONFIG_AV1_DECODER 1 CACHE STRING "" FORCE)
set(CONFIG_PIC 1 CACHE STRING "" FORCE)
set(ENABLE_DOCS 0 CACHE STRING "" FORCE)
set(ENABLE_EXAMPLES 0 CACHE STRING "" FORCE)
set(ENABLE_TESTS 0 CACHE STRING "" FORCE)
set(ENABLE_TOOLS 0 CACHE STRING "" FORCE)
set(ENABLE_TESTDATA 0 CACHE STRING "" FORCE)
set(ENABLE_APPS 0 CACHE STRING "" FORCE)
set(AOM_TARGET_CPU generic CACHE STRING "" FORCE)
FetchContent_Declare(aom
  URL https://storage.googleapis.com/aom-releases/libaom-3.15.3.tar.gz
  URL_HASH SHA256=12c01dc731ed7b5a999e28120b45bf58a002ba3435a4ba2cfbc1e084a27c9c04
  PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_aom_dist.cmake"
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(aom)
if(TARGET aom AND NOT TARGET AOM::aom)
  add_library(AOM::aom ALIAS aom)
endif()

# Redirect libheif's find_package(LIBDE265) and find_package(AOM) to our static targets.
file(WRITE "${_redir}/LIBDE265Config.cmake"
  "set(LIBDE265_FOUND TRUE)\n"
  "set(LIBDE265_VERSION 1.1.3)\n"
  "set(LIBDE265_INCLUDE_DIR \"${libde265_SOURCE_DIR}\")\n"
  "set(LIBDE265_INCLUDE_DIRS \"${libde265_SOURCE_DIR}\" \"${libde265_BINARY_DIR}\")\n"
  "set(LIBDE265_LIBRARY de265)\n"
  "set(LIBDE265_LIBRARIES de265)\n")
file(WRITE "${_redir}/AOMConfig.cmake"
  "set(AOM_FOUND TRUE)\n"
  "set(AOM_DECODER_FOUND YES)\n"
  "set(AOM_ENCODER_FOUND NO)\n"
  "set(AOM_INCLUDE_DIR \"${aom_SOURCE_DIR}\")\n"
  "set(AOM_INCLUDE_DIRS \"${aom_SOURCE_DIR}\" \"${aom_BINARY_DIR}\")\n"
  "set(AOM_LIBRARY aom)\n"
  "set(AOM_LIBRARIES aom)\n")
set(LIBDE265_DIR "${_redir}" CACHE PATH "" FORCE)
set(AOM_DIR "${_redir}" CACHE PATH "" FORCE)
list(PREPEND CMAKE_PREFIX_PATH "${_redir}")

# --- libheif (static built-in HEIC/HEIF + AVIF decoder, no plugin loading) ---
set(ENABLE_PLUGIN_LOADING OFF CACHE BOOL "" FORCE)
set(WITH_LIBDE265 ON CACHE BOOL "" FORCE)
set(WITH_LIBDE265_PLUGIN OFF CACHE BOOL "" FORCE)
set(WITH_AOM_DECODER ON CACHE BOOL "" FORCE)
set(WITH_AOM_DECODER_PLUGIN OFF CACHE BOOL "" FORCE)
set(WITH_AOM_ENCODER OFF CACHE BOOL "" FORCE)
set(WITH_AOM_ENCODER_PLUGIN OFF CACHE BOOL "" FORCE)
set(WITH_X265 OFF CACHE BOOL "" FORCE)
set(WITH_X264 OFF CACHE BOOL "" FORCE)
set(WITH_OpenH264_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_DAV1D OFF CACHE BOOL "" FORCE)
set(WITH_SvtEnc OFF CACHE BOOL "" FORCE)
set(WITH_RAV1E OFF CACHE BOOL "" FORCE)
set(WITH_JPEG_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_JPEG_ENCODER OFF CACHE BOOL "" FORCE)
set(WITH_OpenJPEG_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_OpenJPEG_ENCODER OFF CACHE BOOL "" FORCE)
set(WITH_OPENJPH_ENCODER OFF CACHE BOOL "" FORCE)
set(WITH_FFMPEG_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_UNCOMPRESSED_CODEC OFF CACHE BOOL "" FORCE)
set(WITH_LIBSHARPYUV OFF CACHE BOOL "" FORCE)
set(WITH_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WITH_GDK_PIXBUF OFF CACHE BOOL "" FORCE)
set(WITH_WEBCODECS OFF CACHE BOOL "" FORCE)
set(WITH_HEADER_COMPRESSION OFF CACHE BOOL "" FORCE)
set(ENABLE_MULTITHREADING_SUPPORT ON CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(libheif
  URL https://github.com/strukturag/libheif/releases/download/v1.23.7/libheif-1.23.7.tar.gz
  URL_HASH SHA256=f7483e818503ea6224c8863e4a56ac02c7089021a98472c811c12aa19faf2475
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(libheif)
if(TARGET heif)
  target_compile_definitions(heif PUBLIC LIBHEIF_STATIC_BUILD)
  target_link_libraries(heif PRIVATE de265 aom)
endif()

add_library(core STATIC src/local.cpp src/image.cpp src/codecs.cpp src/updater.cpp)
target_compile_definitions(core PRIVATE LP_VERSION=L"${PROJECT_VERSION}")
target_include_directories(core PUBLIC src PRIVATE
  "${webp_SOURCE_DIR}/src"
  "${lunasvg_SOURCE_DIR}/include"
  "${libheif_SOURCE_DIR}/libheif/api"
  "${libheif_BINARY_DIR}")
target_compile_definitions(core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_link_libraries(core PUBLIC webp lunasvg heif windowscodecs ole32 oleaut32 uuid propsys bcrypt winhttp)

add_executable(shaderbuild src/shaderbuild.cpp)
target_link_libraries(shaderbuild PRIVATE d3dcompiler)
if(MINGW)
  target_link_options(shaderbuild PRIVATE -static)
endif()
add_custom_command(OUTPUT shaders.h COMMAND shaderbuild "${CMAKE_CURRENT_SOURCE_DIR}/src/filter.hlsl" shaders.h DEPENDS shaderbuild src/filter.hlsl VERBATIM)

add_executable(LocalPhotos WIN32 src/main.cpp src/jobs.cpp src/library.cpp src/actions.cpp src/paint.cpp src/tools.cpp src/smoke.cpp src/app.rc src/render.cpp "${CMAKE_CURRENT_BINARY_DIR}/shaders.h")
target_include_directories(LocalPhotos PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set_property(SOURCE src/app.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/LocalPhotos.ico")
target_sources(LocalPhotos PRIVATE src/icons.cpp src/editor.cpp src/crop.cpp)
target_link_libraries(LocalPhotos PRIVATE core d2d1 d3d11 dxgi dwrite dwmapi shell32 comdlg32 shlwapi advapi32 winspool)

install(TARGETS LocalPhotos RUNTIME DESTINATION . COMPONENT Viewer)
install(FILES "${webp_SOURCE_DIR}/COPYING" "${webp_SOURCE_DIR}/PATENTS" DESTINATION licenses/webp COMPONENT Viewer)
install(FILES "${plutovg_SOURCE_DIR}/LICENSE" DESTINATION licenses/plutovg COMPONENT Viewer)
install(FILES "${lunasvg_SOURCE_DIR}/LICENSE" DESTINATION licenses/lunasvg COMPONENT Viewer)
install(FILES "${libde265_SOURCE_DIR}/COPYING" DESTINATION licenses/libde265 COMPONENT Viewer)
install(FILES "${aom_SOURCE_DIR}/LICENSE" "${aom_SOURCE_DIR}/PATENTS" DESTINATION licenses/aom COMPONENT Viewer)
install(FILES "${libheif_SOURCE_DIR}/COPYING" DESTINATION licenses/libheif COMPONENT Viewer)
install(FILES scripts/register.ps1 DESTINATION . COMPONENT Viewer)

enable_testing()
add_test(NAME render-warp COMMAND LocalPhotos --test-warp)
add_test(NAME viewer-dpi COMMAND LocalPhotos --test-view)
add_test(NAME viewer-warp COMMAND LocalPhotos --test-view-warp)
add_executable(unit tests/unit.cpp src/tools.cpp)
target_link_libraries(unit PRIVATE core shell32 comdlg32 winspool advapi32)
add_test(NAME local-files COMMAND unit)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME containers COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/formats.py" "$<TARGET_FILE:unit>")
add_test(NAME privacy-fixtures COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/privacy.py" --test "$<TARGET_FILE:LocalPhotos>")

foreach(t core LocalPhotos unit)
  if(MSVC)
    target_compile_options(${t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive-;/EHsc>" "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:/O2;/GL;/arch:AVX2>")
    target_link_options(${t} PRIVATE "$<$<CONFIG:Release>:/LTCG;/OPT:REF;/OPT:ICF>")
  else()
    target_compile_options(${t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-mavx2;-Wall>")
    target_link_options(${t} PRIVATE -municode -static -s)
  endif()
endforeach()
if(MSVC)
  target_link_options(LocalPhotos PRIVATE /MANIFEST:NO)
endif()
