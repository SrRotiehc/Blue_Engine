#!/usr/bin/env bash
set -Eeuo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ENGINE_DIR="$ROOT_DIR/V0.15 (Erl King)"
OUTPUT_DIR="$ENGINE_DIR/Compilations"
BUILD_ROOT="$ENGINE_DIR/.build"

PY311="${1:-${PYTHON311:-python3.11}}"
PY312="${2:-${PYTHON312:-python3.12}}"
NB_PYTHON="${NANOBIND_PYTHON:-$PY312}"

die() {
    echo "[error] $*" >&2
    exit 1
}

for command in cmake pkg-config; do
    command -v "$command" >/dev/null 2>&1 || die "$command is required."
done

[ -d "$ENGINE_DIR" ] || die "Engine directory not found: $ENGINE_DIR"
[ -f "$ENGINE_DIR/BlueEngine.cpp" ] || die "BlueEngine.cpp not found."
[ -f "$ENGINE_DIR/main.py" ] || die "main.py not found."

check_python() {
    local interpreter="$1"
    local expected="$2"
    command -v "$interpreter" >/dev/null 2>&1 || die "$interpreter not found."

    local actual
    actual="$("$interpreter" -c 'import sys; print(f"{sys.implementation.name} {sys.version_info.major}.{sys.version_info.minor}")')" ||
        die "Could not query $interpreter."

    [ "$actual" = "cpython $expected" ] ||
        die "$interpreter is $actual; CPython $expected is required."
}

check_python "$PY311" "3.11"
check_python "$PY312" "3.12"
command -v "$NB_PYTHON" >/dev/null 2>&1 || die "NANOBIND_PYTHON=$NB_PYTHON not found."
NB_IMPL="$("$NB_PYTHON" -c 'import sys; print(sys.implementation.name)' 2>/dev/null)" ||
    die "Could not query NANOBIND_PYTHON=$NB_PYTHON."
[ "$NB_IMPL" = "cpython" ] || die "NANOBIND_PYTHON must be CPython."

pkg-config --exists sdl2 || die "SDL2 development files were not found by pkg-config."
NB_VERSION="$("$NB_PYTHON" -c 'import nanobind; print(nanobind.__version__)' 2>/dev/null)" ||
    die "nanobind is not installed for $NB_PYTHON. Install it with: $NB_PYTHON -m pip install 'nanobind>=3.0'"

NB_MAJOR="${NB_VERSION%%.*}"
[[ "$NB_MAJOR" =~ ^[0-9]+$ ]] || die "Could not parse nanobind version: $NB_VERSION"
[ "$NB_MAJOR" -ge 3 ] || die "nanobind >= 3.0.0 is required (found $NB_VERSION)."

NB_CMAKE_DIR="$("$NB_PYTHON" -m nanobind --cmake_dir)" ||
    die "Could not locate nanobind's CMake package."

mkdir -p "$OUTPUT_DIR" "$BUILD_ROOT"

build_target() {
    local python="$1"
    local target="$2"
    local build_dir="$BUILD_ROOT/python-$target"
    local python_path

    python_path="$(command -v "$python")"

    echo
    echo "[configure] CPython $target using $python"
    cmake -S "$ENGINE_DIR" -B "$build_dir" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_COMPILER="${CXX:-c++}" \
        -DPython_EXECUTABLE="$python_path" \
        -Dnanobind_DIR="$NB_CMAKE_DIR" \
        -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$OUTPUT_DIR" \
        -DBLUEENGINE_PYTHON_TARGET="$target"

    echo "[compile] CPython $target"
    cmake --build "$build_dir" --config Release --parallel
}

build_target "$PY311" "3.11"
build_target "$PY312" "3.12"

# Remove obsolete interpreter-specific builds for Python 3.12+ so that
# import resolution cannot prefer an old binary over the new abi3 module.
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'BlueEngine.cpython-312-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'BlueEngine.cpython-313-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'BlueEngine.cpython-314-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'BlueEngine.cpython-315-*.so' -delete
echo
echo "[done] Build outputs:"
find "$OUTPUT_DIR" -maxdepth 1 -type f \
    \( -name 'BlueEngine.cpython-311-*.so' -o -name 'BlueEngine.abi3.so' \) \
    -printf '  %f\n' | sort
