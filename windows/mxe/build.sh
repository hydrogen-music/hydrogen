#!/usr/bin/env bash
# Steps of the statically linked Windows cross build of Hydrogen. Runs inside
# the MXE image (see Dockerfile and run.sh) and is driven by the `mxe-*`
# targets of the Justfile.
#
# Usage:
#   build.sh <step> <qt-major> <build-dir> <prefix>
#
#   step       build    configure, compile and install into <prefix>
#              test     run the unit tests and the CTest suite using Wine
#              check    verify the binaries in <prefix> are self-contained
#              package  create the NSIS installer in <build-dir>
#   qt-major   5 or 6
#   build-dir  CMake build folder (relative to the repository root)
#   prefix     Staging folder the build is installed into
#
# Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
#
# http://www.hydrogen-music.org
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY, without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://www.gnu.org/licenses

set -euo pipefail

usage='usage: build.sh build|test|check|package <qt-major> <build-dir> <prefix>'
if [ "$#" -ne 4 ]; then
    echo "$usage" >&2
    exit 2
fi
STEP="$1"
QT_MAJOR="$2"
BUILD_DIR="$3"
PREFIX="$4"

case "$QT_MAJOR" in
    5) WANT_QT6=0 ;;
    6) WANT_QT6=1 ;;
    *) echo "error: Qt major version must be 5 or 6, not '$QT_MAJOR'" >&2
       exit 2 ;;
esac

if [ -z "${MXE_DIR:-}" ] || [ ! -d "$MXE_DIR" ]; then
    echo "error: MXE not found - this script must run inside the MXE image (see run.sh)" >&2
    exit 1
fi

# The Qt of the image is namespaced after the Hydrogen version it was built
# for. Building another version against it would ship plugins whose Qt
# namespace does not match their version.
EXPECTED_QT_NAMESPACE=$(tools/qt_namespace)
if [ "${H2_QT_NAMESPACE:-}" != "$EXPECTED_QT_NAMESPACE" ]; then
    echo "error: the Qt of the image uses namespace '${H2_QT_NAMESPACE:-}', but this Hydrogen version requires '$EXPECTED_QT_NAMESPACE'" >&2
    echo "       Rebuild the image using 'just mxe-image' (only the Qt layers are rebuilt)." >&2
    exit 1
fi

TARGET=x86_64-w64-mingw32.static
TARGET_PREFIX="$MXE_DIR/usr/$TARGET"
JOBS="${JOBS:-$(nproc)}"

# Options of the portable builds, mirroring MACOS_CMAKE_OPTIONS of the
# Justfile. JACK is disabled: on Windows it can only be linked dynamically
# against the DLL installed by the JACK server, so Hydrogen would refuse to
# start on systems without it.
CMAKE_OPTIONS=(
    -DCMAKE_BUILD_TYPE=Release
    -DWANT_SHARED=0
    -DWANT_DEBUG=0
    -DWANT_QT6="$WANT_QT6"
    -DWIN64=1
    -DWANT_JACK=0
    -DWANT_OSC=1
    -DWANT_PORTAUDIO=1
    -DWANT_PORTMIDI=1
    -DWANT_LIBARCHIVE=1
    -DWANT_RUBBERBAND=1
    -DWANT_CLAP=1
    -DWANT_LV2=1
    -DWANT_VST3=1
    -DWANT_CPPUNIT=1
    -DWANT_INTEGRATION_TESTS=0
)

# Hardening flags, mirroring build.sh. _FORTIFY_SOURCE requires libssp with
# MinGW and is therefore left out.
CXXFLAGS="-fstrict-enums -fstack-protector-strong -Werror=format-security -Wformat -Wunused-result"

# Wine keeps its state in a prefix. One per build folder, so it is reused
# between runs and removed by `just mxe-clean`.
export WINEPREFIX="$PWD/$BUILD_DIR/wine"
export WINEDEBUG=-all
export WINEARCH=win64

step_build() {
    # The VST3 SDK is fetched at configure time (CPM). Keeping the cache in
    # the build folder avoids fetching it again on every configure run.
    export CPM_SOURCE_CACHE="$PWD/$BUILD_DIR/cpm-cache"

    # Library flags found via pkg-config are cached by CMake and not looked up
    # again. After the libraries of the image changed (e.g. a new dependency
    # of libsndfile), the stale flags would make linking fail. The CMake cache
    # is therefore dropped whenever the pkg-config files differ from the ones
    # of the last configure run.
    local sStamp="$BUILD_DIR/mxe-pkgconfig.sha256"
    local sFingerprint
    sFingerprint=$(find "$TARGET_PREFIX/lib/pkgconfig" -name '*.pc' -type f \
                       -exec sha256sum {} + | sort | sha256sum | cut -d' ' -f1)
    if [ -e "$BUILD_DIR/CMakeCache.txt" ] &&
           [ "$(cat "$sStamp" 2>/dev/null)" != "$sFingerprint" ]; then
        echo "Libraries of the MXE image changed - dropping the CMake cache"
        rm -f "$BUILD_DIR/CMakeCache.txt"
    fi

    "$TARGET-cmake" -S . -B "$BUILD_DIR" \
        -DCMAKE_PREFIX_PATH="$TARGET_PREFIX/qt$QT_MAJOR" \
        -DCMAKE_INSTALL_PREFIX="$PWD/$PREFIX" \
        -DCMAKE_CROSSCOMPILING_EMULATOR="$(command -v wine)" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS" \
        "${CMAKE_OPTIONS[@]}"
    echo "$sFingerprint" > "$sStamp"
    cmake --build "$BUILD_DIR" --parallel "$JOBS"

    rm -rf "$PREFIX"
    # Static linking puts all of Qt into every binary. Its symbols alone add
    # 40-50 MB per executable and plugin.
    cmake --install "$BUILD_DIR" --strip
}

init_wine() {
    if [ ! -e "$WINEPREFIX/system.reg" ]; then
        echo "Initializing Wine prefix $WINEPREFIX"
        wineboot --init > /dev/null 2>&1
    fi
    # The GUI tests request the offscreen platform via QT_QPA_PLATFORM (see
    # src/gui/CMakeLists.txt), but Wine does not pass QT_* variables of the
    # Unix environment on. Without it, Qt uses its Windows platform, which
    # can not create windows in a container lacking a display - Qt 6 then
    # waits forever for its main window. The environment of the prefix
    # (HKCU\Environment) is passed on to every Windows process.
    wine reg add 'HKCU\Environment' /v QT_QPA_PLATFORM /t REG_SZ \
         /d offscreen /f > /dev/null 2>&1
}

step_test() {
    local sTests="$BUILD_DIR/src/tests/tests.exe"
    if [ ! -f "$sTests" ]; then
        echo "error: no test binary in $BUILD_DIR - run 'just mxe-build' first" >&2
        exit 1
    fi
    init_wine
    echo "=== Unit tests ==="
    # The `-o` file captures the (verbose) logger output for post-mortem
    # inspection; the CppUnit summary itself is printed to stdout.
    wine "$sTests" -VIpc -o "$BUILD_DIR/test.log"
    # CTest runs every test binary through the emulator set at configure
    # time (CMAKE_CROSSCOMPILING_EMULATOR).
    echo "=== CTest suite ==="
    (cd "$BUILD_DIR" && ctest --output-on-failure)
}

step_check() {
    if [ ! -d "$PREFIX" ]; then
        echo "error: nothing installed in $PREFIX - run 'just mxe-build' first" >&2
        exit 1
    fi
    OBJDUMP="$TARGET-objdump" tools/check_windows_portable "$PREFIX"
}

step_package() {
    if [ ! -e "$BUILD_DIR/CMakeCache.txt" ]; then
        echo "error: $BUILD_DIR is not configured - run 'just mxe-build' first" >&2
        exit 1
    fi
    # MXE's toolchain points CPack to the makensis of its own nsis package.
    # The image uses the one of Debian instead (see Dockerfile).
    (cd "$BUILD_DIR" && cpack -G NSIS -D CPACK_NSIS_EXECUTABLE=makensis)
}

case "$STEP" in
    build) step_build ;;
    test) step_test ;;
    check) step_check ;;
    package) step_package ;;
    *) echo "$usage" >&2
       exit 2 ;;
esac
