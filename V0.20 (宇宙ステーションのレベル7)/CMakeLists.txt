cmake_minimum_required(VERSION 3.26)
project(BlueEngine LANGUAGES CXX)

set(BLUEENGINE_PYTHON_TARGET "3.11" CACHE STRING
    "Python target: 3.11 for a version-specific module, or 3.12 for abi3")
set_property(CACHE BLUEENGINE_PYTHON_TARGET PROPERTY STRINGS "3.11" "3.12")

if(BLUEENGINE_PYTHON_TARGET STREQUAL "3.11")
    find_package(Python 3.11 EXACT REQUIRED
        COMPONENTS Interpreter Development.Module)
    set(BLUEENGINE_STABLE_ABI OFF)
elseif(BLUEENGINE_PYTHON_TARGET STREQUAL "3.12")
    find_package(Python 3.12 EXACT REQUIRED
        COMPONENTS Interpreter Development.Module
        OPTIONAL_COMPONENTS Development.SABIModule)
    if(NOT Python_Development.SABIModule_FOUND)
        message(FATAL_ERROR
            "Python 3.12 Stable ABI development files were not found. "
            "Install the Python 3.12 development package.")
    endif()
    set(BLUEENGINE_STABLE_ABI ON)
else()
    message(FATAL_ERROR
        "Unsupported BLUEENGINE_PYTHON_TARGET=${BLUEENGINE_PYTHON_TARGET}. "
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
option(BLUEENGINE_STATIC_JPEG "Link libturbojpeg.a into each extension" OFF)
if(BLUEENGINE_STATIC_JPEG)
    find_library(TURBOJPEG_ARCHIVE NAMES libturbojpeg.a REQUIRED)
    set(JPEG_CODEC "${TURBOJPEG_ARCHIVE}")
else()
    find_library(TURBOJPEG_LIBRARY NAMES turbojpeg REQUIRED)
    set(JPEG_CODEC "${TURBOJPEG_LIBRARY}")
endif()

include(cmake/AudioCodecs.cmake)
set(ENGINE_SOURCES BlueEngine.cpp src/Audio.cpp src/AudioDecode.cpp src/Gpu.cpp src/Obj.cpp src/Primitives.cpp src/Physics.cpp src/Animation.cpp src/Scene.cpp src/Image.cpp src/Container.cpp src/Png.cpp src/Jpeg.cpp)
if(BLUEENGINE_STABLE_ABI)
    nanobind_add_module(BlueEngine NB_STATIC STABLE_ABI ${ENGINE_SOURCES})
else()
    nanobind_add_module(BlueEngine NB_STATIC ${ENGINE_SOURCES})
endif()

target_compile_features(BlueEngine PRIVATE cxx_std_17)
target_include_directories(BlueEngine PRIVATE "${BLUEENGINE_AUDIO_DIR}" "${TURBOJPEG_INCLUDE_DIR}" "${ASSIMP_HEADERS}" "${WEBP_HEADERS}")
target_link_options(BlueEngine PRIVATE "LINKER:--exclude-libs,libturbojpeg.a:libassimp.a:libwebpdecoder.a")
target_link_libraries(BlueEngine PRIVATE
    "${ASSIMP_LIB}"
    "${WEBP_LIB}"
    "${JPEG_CODEC}"
    ZLIB::ZLIB
    PkgConfig::SDL2
    OpenGL::GL
    Threads::Threads
)

set_target_properties(BlueEngine PROPERTIES
    OUTPUT_NAME "BlueEngine"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

message(STATUS "BlueEngine Python target: ${BLUEENGINE_PYTHON_TARGET}")
message(STATUS "BlueEngine stable ABI: ${BLUEENGINE_STABLE_ABI}")
message(STATUS "Python interpreter: ${Python_EXECUTABLE}")
