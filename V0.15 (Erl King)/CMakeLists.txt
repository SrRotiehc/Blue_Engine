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
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

# BlueEngine.cpp embeds main.py with the assembler's .incbin directive.
# Copy it to the build directory because CMake compiles from there.
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/main.py"
    "${CMAKE_CURRENT_BINARY_DIR}/main.py"
    COPYONLY
)

# The assembler does not list .incbin inputs in the compiler dependency file.
set_property(SOURCE BlueEngine.cpp APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/main.py")

if(BLUEENGINE_STABLE_ABI)
    nanobind_add_module(BlueEngine NB_STATIC STABLE_ABI BlueEngine.cpp)
else()
    nanobind_add_module(BlueEngine NB_STATIC BlueEngine.cpp)
endif()

target_compile_features(BlueEngine PRIVATE cxx_std_17)
target_link_libraries(BlueEngine PRIVATE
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
