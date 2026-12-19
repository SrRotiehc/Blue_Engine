cmake_minimum_required(VERSION 3.26)
project(TheRottenEngine LANGUAGES CXX)

set(TRE_PYTHON_TARGET "3.11" CACHE STRING
    "Python target: 3.11 for a version-specific module, or 3.12 for abi3")
set_property(CACHE TRE_PYTHON_TARGET PROPERTY STRINGS "3.11" "3.12")

if(TRE_PYTHON_TARGET STREQUAL "3.11")
    find_package(Python 3.11 EXACT REQUIRED
        COMPONENTS Interpreter Development.Module)
    set(TRE_STABLE_ABI OFF)
elseif(TRE_PYTHON_TARGET STREQUAL "3.12")
    find_package(Python 3.12 EXACT REQUIRED
        COMPONENTS Interpreter Development.Module
        OPTIONAL_COMPONENTS Development.SABIModule)
    if(NOT Python_Development.SABIModule_FOUND)
        message(FATAL_ERROR
            "Python 3.12 Stable ABI development files were not found. "
            "Install the Python 3.12 development package.")
    endif()
    set(TRE_STABLE_ABI ON)
else()
    message(FATAL_ERROR
        "Unsupported TRE_PYTHON_TARGET=${TRE_PYTHON_TARGET}. "
        "Use 3.11 or 3.12.")
endif()

find_package(nanobind CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2>=2.0.16)
find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

find_package(ZLIB REQUIRED)
find_path(ASSIMP_HEADERS assimp/Importer.hpp REQUIRED)
find_library(ASSIMP_LIB NAMES assimp REQUIRED)
find_path(WEBP_HEADERS webp/decode.h REQUIRED)
find_library(WEBP_LIB NAMES webpdecoder webp REQUIRED)
find_path(TURBOJPEG_INCLUDE_DIR turbojpeg.h REQUIRED)
# Distribution archives may lack PIC. Opt in only with a PIC build.
option(TRE_STATIC_JPEG "Link libturbojpeg.a into each extension" OFF)
if(TRE_STATIC_JPEG)
    find_library(TURBOJPEG_ARCHIVE NAMES libturbojpeg.a REQUIRED)
    set(JPEG_CODEC "${TURBOJPEG_ARCHIVE}")
else()
    find_library(TURBOJPEG_LIBRARY NAMES turbojpeg REQUIRED)
    set(JPEG_CODEC "${TURBOJPEG_LIBRARY}")
endif()

include(cmake/AudioCodecs.cmake)
# Bundle a 64 px copy of TRE_logo.png. A standalone module needs no asset path.
set(TRE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/tre-icon.png")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TRE_ICON}")
file(READ "${TRE_ICON}" TRE_ICON_BYTES HEX)
string(REGEX REPLACE "(..)" "0x\\1," TRE_ICON_BYTES "${TRE_ICON_BYTES}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/TreIcon.h"
    CONTENT "constexpr unsigned char treIcon[] = {@TRE_ICON_BYTES@};\n" @ONLY)

set(ENGINE_SOURCES tre.cpp src/Audio.cpp src/AudioDecode.cpp src/Gpu.cpp src/Obj.cpp src/Primitives.cpp src/Physics.cpp src/Animation.cpp src/Scene.cpp src/Image.cpp src/Container.cpp src/Png.cpp src/Jpeg.cpp)
if(TRE_STABLE_ABI)
    nanobind_add_module(tre NB_STATIC STABLE_ABI ${ENGINE_SOURCES})
else()
    nanobind_add_module(tre NB_STATIC ${ENGINE_SOURCES})
endif()

target_compile_features(tre PRIVATE cxx_std_17)
target_include_directories(tre PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${TRE_AUDIO_DIR}" "${TURBOJPEG_INCLUDE_DIR}" "${ASSIMP_HEADERS}" "${WEBP_HEADERS}")
target_link_options(tre PRIVATE "LINKER:--exclude-libs,libturbojpeg.a:libassimp.a:libwebpdecoder.a")
target_link_libraries(tre PRIVATE
    "${ASSIMP_LIB}"
    "${WEBP_LIB}"
    "${JPEG_CODEC}"
    ZLIB::ZLIB
    PkgConfig::SDL2
    OpenGL::GL
    Threads::Threads
)

set_target_properties(tre PROPERTIES
    OUTPUT_NAME "tre"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

message(STATUS "tre Python target: ${TRE_PYTHON_TARGET}")
message(STATUS "tre stable ABI: ${TRE_STABLE_ABI}")
message(STATUS "Python interpreter: ${Python_EXECUTABLE}")
