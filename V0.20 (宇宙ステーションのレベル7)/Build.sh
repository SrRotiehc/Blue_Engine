#!/usr/bin/env bash
set -Eeuo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ENGINE_DIR="$ROOT_DIR"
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

cmake_version="$(cmake --version | awk 'NR==1 {print $3}')"
if [ "$(printf '%s\n' "3.26" "$cmake_version" | sort -V | head -n1)" != "3.26" ]; then
    die "CMake 3.26 or newer is required (found $cmake_version)."
fi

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
        -DTRE_STATIC_JPEG="${TRE_STATIC_JPEG:-OFF}" \
        -DCMAKE_CXX_COMPILER="${CXX:-c++}" \
        -DPython_EXECUTABLE="$python_path" \
        -Dnanobind_DIR="$NB_CMAKE_DIR" \
        -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$OUTPUT_DIR" \
        -DTRE_PYTHON_TARGET="$target"

    echo "[compile] CPython $target"
    cmake --build "$build_dir" --config Release --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
}

build_target "$PY311" "3.11"
build_target "$PY312" "3.12"

# Remove old interpreter-specific binaries for Python 3.12+.
# Otherwise the import system may choose them before tre.abi3.so.
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'tre.cpython-312-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'tre.cpython-313-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'tre.cpython-314-*.so' -delete
find "$OUTPUT_DIR" -maxdepth 1 -type f -name 'tre.cpython-315-*.so' -delete

echo
echo "[done] Built extension files:"
find "$OUTPUT_DIR" -maxdepth 1 -type f \
    \( -name 'tre.cpython-311-*.so' -o -name 'tre.abi3.so' \) \
    -printf '  %f\n' | sort

echo
echo "[test] Checking the selected interpreters and other installed CPython versions."
check_extension() {
    local interpreter="$1"
    local expected="$2"
    "$interpreter" -I -S - "$OUTPUT_DIR" "$expected" <<'PYTEST'
from pathlib import Path
import sys

directory = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(directory))
import tre
import tre as be

if tre is not be or tre.__name__ != "tre" or tre.__version__ != "0.20":
    raise SystemExit("Expected TheRottenEngine V0.20 with a shared module state")

actual = Path(tre.__file__).resolve()
expected = directory / sys.argv[2]
if actual != expected:
    raise SystemExit(f"Expected {expected}, loaded {actual}")
print("  OK:", sys.version.split()[0], actual)
PYTEST
}

suffix="$("$PY311" -c 'import sysconfig; print(sysconfig.get_config_var("EXT_SUFFIX"))')"
check_extension "$PY311" "tre$suffix"
check_extension "$PY312" "tre.abi3.so"
for minor in 13 14 15; do
    interpreter="python3.$minor"
    if ! command -v "$interpreter" >/dev/null 2>&1; then
        echo "  [skip] $interpreter is not installed."
    elif ! "$interpreter" -c '
import sys, sysconfig
sys.exit(sys.implementation.name != "cpython" or bool(sysconfig.get_config_var("Py_GIL_DISABLED")))
'; then
        echo "  [skip] $interpreter is not a GIL-enabled CPython."
    else
        check_extension "$interpreter" "tre.abi3.so"
    fi
done

# Keep the manifest in sync when a developer rebuilds the bundled modules.
(cd "$OUTPUT_DIR" && sha256sum tre.abi3.so "tre$suffix" > SHA256SUMS)
