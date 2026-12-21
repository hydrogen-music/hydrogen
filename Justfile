# Fail on the first error, on unset variables and on failing pipes in every
# recipe. Recipes with a shebang line (like `headless` below) run as a single
# script and bring their own `set` line instead.
set shell := ["bash", "-euo", "pipefail", "-c"]

# ── Settings of the universal macOS builds (see DEVELOPERS.md) ─────────────
#
# Every setting can be overridden via an environment variable of the same name.

# Downloaded tarballs, extracted sources and build folders of the third-party
# dependencies (Qt, libsndfile, ...). Can be deleted once `macos-deps` is done.
MACOS_SOURCE_DIR := env_var_or_default("MACOS_SOURCE_DIR", home_dir() + "/software/src")

# Oldest macOS release the universal bundles run on. Qt 6.8 supports >= 12.0.
MACOS_TARGET := env_var_or_default("MACOS_TARGET", "12.0")

# Static, universal Qt and libraries built by `macos-deps`.
MACOS_DEPS_DIR := env_var_or_default("MACOS_DEPS_DIR", home_dir() + "/software/h2-macos-universal-" + MACOS_TARGET)

# Build directory, separate from those of build.sh and the other static-Qt
# targets.
MACOS_BUILD_DIR := env_var_or_default("MACOS_BUILD_DIR", "build-universal")

# Staging prefix holding the finished bundles: <prefix>/bin/hydrogen.app and
# <prefix>/lib/{clap,lv2,vst3}.
MACOS_PREFIX := env_var_or_default("MACOS_PREFIX", "dist-universal")

# Folder `macos-install` copies Hydrogen.app into.
MACOS_APP_DIR := env_var_or_default("MACOS_APP_DIR", "/Applications")

# Start a headless engine serving a demo song and connect the GUI to it via
# IPC. Both processes are killed on Ctrl+C.
headless:
    #!/usr/bin/env bash
    set -euo pipefail

    mkdir -p /tmp/hydrogen

    # h2player stdout is captured to a temp file so we can poll for the
    # "Endpoint:" line. The -L flag also writes a structured log.
    TMP_OUT=$(mktemp)

    ./build/src/player/h2player \
        -VIpc "$PWD/data/demo_songs/GM_kit_demo1.h2song" \
        -T -L /tmp/hydrogen/headless.log > "$TMP_OUT" 2>&1 &
    HEADLESS_PID=$!

    GUI_PID=""

    cleanup() {
        [ -n "$GUI_PID" ] && kill "$GUI_PID" 2>/dev/null || true
        kill "$HEADLESS_PID" 2>/dev/null || true
        wait 2>/dev/null || true
        rm -f "$TMP_OUT"
    }
    trap cleanup INT TERM EXIT

    # Poll the captured stdout for the endpoint line (up to ~10 s).
    ENDPOINT=""
    for _ in $(seq 1 100); do
        if ! kill -0 "$HEADLESS_PID" 2>/dev/null; then
            echo "ERROR: h2player exited before providing an endpoint" >&2
            cat "$TMP_OUT" >&2
            exit 1
        fi
        ENDPOINT=$(grep -m1 '^Endpoint: ' "$TMP_OUT" 2>/dev/null \
                   | sed 's/^Endpoint: //') || true
        if [ -n "$ENDPOINT" ]; then
            break
        fi
        sleep 0.1
    done

    if [ -z "$ENDPOINT" ]; then
        echo "ERROR: Could not find IPC endpoint in h2player output" >&2
        cat "$TMP_OUT" >&2
        exit 1
    fi

    echo ">>> IPC endpoint: $ENDPOINT"
    echo ">>> Starting GUI..."

    ./build/src/gui/hydrogen \
        -VIpc --connect-via-ipc "$ENDPOINT" \
        -T -L /tmp/hydrogen/editor.log --child &
    GUI_PID=$!

    # Block until either process exits; the trap cleans up the survivor.
    wait

# ── Static-Qt Linux plugins (CLAP, LV2, VST3) ──────────────────────────────
#
# Linux counterpart of the macOS and Windows sections below. build.sh remains
# the entry point for the regular application builds against the shared
# system Qt. The targets below build the plugin artifacts against a *static*
# Qt using QT_NAMESPACE instead, so the resulting bundles won't result in
# symbol clashes when loaded into a plugin host or alongside other plugins
# using another Qt version.
#
#     linux-deps -> linux-build -> linux-test -> linux-install
#
# Finished dependencies are skipped (stamp files in the deps dir), so only
# the first `linux-deps` run takes long (~1-2h, mostly Qt).
#
# The X11 client stack (libxcb, xkbcommon, fontconfig, freetype) stays a
# dynamic dependency: those libraries integrate with the running desktop
# (fontconfig reads its fonts, xcb speaks to its X server) and ship with
# every desktop distribution. Everything else - Qt included - is built as
# static libraries from pinned sources by linux/build_static_deps.sh, so the
# bundles carry no hidden dependency on optional desktop libraries (glib,
# systemd, OpenGL, ...) and also load on headless plugin hosts.
#
# The VST3 SDK is fetched automatically at configure time (CPM). The
# conformance tools (clap-validator, lv2lint) are picked up when they have
# been built (see build.sh's `deps` command); their tests are skipped
# otherwise.

# Downloaded tarballs, extracted sources and build folders of the Linux
# dependency build. Can be deleted once `linux-deps` is done.
LINUX_SOURCE_DIR := env_var_or_default("LINUX_SOURCE_DIR", home_dir() + "/software/src-linux-static")

# Static Qt and libraries built by `linux-deps`, linked by the plugin build.
# See MACOS_DEPS_DIR for the macOS equivalent.
LINUX_DEPS_DIR := env_var_or_default("LINUX_DEPS_DIR", home_dir() + "/software/h2-linux-static")

# Build directory. Deliberately separate from build.sh's `build` and
# `build-appimage` directories: those cache a configuration against the
# shared system Qt, and mixing in the static-Qt configuration would
# invalidate their caches (and vice versa).
LINUX_BUILD_DIR := env_var_or_default("LINUX_BUILD_DIR", "build-linux")

# Prefix the `linux-install` target installs into. The plugin bundles land in
# <LINUX_PREFIX>/lib/{clap,lv2,vst3} and the editor binary in
# <LINUX_PREFIX>/bin (the CLAP artifact locates it via a relative path, so the
# prefix layout must be kept intact). The prefix is baked into the build
# directory at configure time (it also determines the system data path the
# docs are installed to), so changing it requires re-running `linux-build`.
LINUX_PREFIX := env_var_or_default("LINUX_PREFIX", "dist-linux")

# Prefixes of manually installed libraries. Nothing must be picked up from
# there by CMake's find_* commands. /usr is not on the list: it holds the
# X11 client stack the bundles link dynamically on purpose (see the section
# comment above).
LINUX_IGNORED_PREFIXES := "/usr/local;/opt"

# Number of parallel compile jobs.
JOBS := env_var_or_default("JOBS", num_cpus())

# CMake options, mirroring the plugin-relevant defaults of build.sh - except
# for WANT_SHARED: with a static Qt the core library must be linked statically
# too. A shared core would embed its own copy of the static Qt while every
# final binary (tests, plugin bundles) embeds another one, putting two
# separate Qt libraries into one process. Their event dispatchers and
# signal/slot systems do not know about each other, which silently breaks
# everything that crosses the library boundary (event loops spin forever,
# signals never arrive). A static core makes each final binary link core and
# Qt together into a single Qt instance - and self-contained plugin bundles.
#
# The audio/MIDI drivers and OSC stay off: the plugin runs on the host's
# audio/MIDI callbacks, and linking the system's libjack, libasound, libpulse,
# liblo, ... would put them into the bundles' DT_NEEDED - a host without
# those installed could not even load the bundle (same reasoning as the
# macOS section).
LINUX_CMAKE_OPTIONS := "-DCMAKE_COLOR_MAKEFILE=1 -DCMAKE_BUILD_TYPE=Release -DWANT_SHARED=0 -DWANT_DEBUG=0 -DWANT_QT6=1 -DWANT_JACK=0 -DWANT_ALSA=0 -DWANT_PULSEAUDIO=0 -DWANT_OSC=0 -DWANT_PORTAUDIO=0 -DWANT_PORTMIDI=0 -DWANT_LIBARCHIVE=1 -DWANT_RUBBERBAND=1 -DWANT_CLAP=1 -DWANT_LV2=1 -DWANT_VST3=1 -DWANT_CPPUNIT=1 -DWANT_INTEGRATION_TESTS=0"

# Hardening flags, mirroring build.sh.
CXXFLAGS := "-fstrict-enums -fstack-protector-strong -Werror=format-security -Wformat -Wunused-result -D_FORTIFY_SOURCE=2"

# List the available targets.
default:
    @just --list

# Remove the build directory and staging prefix (keeps LINUX_DEPS_DIR).
linux-clean:
    rm -rf "{{LINUX_BUILD_DIR}}" "{{LINUX_PREFIX}}"

# Build the static Qt and libraries into LINUX_DEPS_DIR (pinned sources).
linux-deps:
    linux/build_static_deps.sh "{{LINUX_SOURCE_DIR}}" "{{LINUX_DEPS_DIR}}" "{{JOBS}}"

# Configure and compile the plugins against the static Qt.
linux-build: linux-preflight
    #!/usr/bin/env bash
    set -euo pipefail
    # Unlike the macOS and Windows recipes this must not replace pkg-config's
    # search path (PKG_CONFIG_LIBDIR): the static Qt's Gui dependencies
    # re-find the X11 client stack at configure time, and its
    # FindXKB_COMMON_X11 module resolves xkbcommon-x11 through pkg-config
    # only. Prepending our own .pc files via PKG_CONFIG_PATH gives them
    # priority over same-named system modules while the system database
    # stays visible for the X11 stack.
    export PKG_CONFIG_PATH="{{LINUX_DEPS_DIR}}/lib/pkgconfig"
    unset PKG_CONFIG_LIBDIR CPATH LIBRARY_PATH
    cmake -S . -B "{{LINUX_BUILD_DIR}}" \
        -DCMAKE_PREFIX_PATH="{{LINUX_DEPS_DIR}}/qt;{{LINUX_DEPS_DIR}}" \
        -DCMAKE_IGNORE_PREFIX_PATH="{{LINUX_IGNORED_PREFIXES}}" \
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="{{LINUX_IGNORED_PREFIXES}}" \
        -DCMAKE_INSTALL_PREFIX="{{LINUX_PREFIX}}" \
        -DCMAKE_CXX_FLAGS="{{CXXFLAGS}}" \
        {{LINUX_CMAKE_OPTIONS}}
    cmake --build "{{LINUX_BUILD_DIR}}" --parallel "{{JOBS}}"

# Run the unit tests and the CTest suite (GUI smoke + conformance).
linux-test:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ ! -x "{{LINUX_BUILD_DIR}}/src/tests/tests" ]; then
        echo "ERROR: no test binary in {{LINUX_BUILD_DIR}} - run 'just linux-build' first" >&2
        exit 1
    fi
    # The `-o` file captures the (verbose) logger output for post-mortem
    # inspection; the CppUnit summary itself is printed to stdout.
    "{{LINUX_BUILD_DIR}}/src/tests/tests" -VIpc -o "{{LINUX_BUILD_DIR}}/test.log"
    # The LV2 UI smoke test maps real windows when a desktop display is
    # present (its show/embed contract needs one). With Xvfb available the
    # suite runs against an invisible X server instead; without it those
    # windows end up on the user's desktop.
    if command -v xvfb-run > /dev/null 2>&1; then
        cd "{{LINUX_BUILD_DIR}}" && xvfb-run -a ctest --output-on-failure
    else
        echo "xvfb-run not found - the LV2 UI smoke test will open windows on the current display"
        cd "{{LINUX_BUILD_DIR}}" && ctest --output-on-failure
    fi

# Install into LINUX_PREFIX and deploy bundles to ~/.clap, ~/.lv2, ~/.vst3.
linux-install:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ ! -e "{{LINUX_BUILD_DIR}}/CMakeCache.txt" ]; then
        echo "ERROR: {{LINUX_BUILD_DIR}} is not configured - run 'just linux-build' first" >&2
        exit 1
    fi
    cmake --install "{{LINUX_BUILD_DIR}}"
    # Per-user plugin folders scanned by Linux hosts.
    LV2_DIR="${HOME}/.lv2"
    CLAP_DIR="${HOME}/.clap"
    VST3_DIR="${HOME}/.vst3"
    # The folders must exist: `cp -r` into a missing destination would
    # rename the bundle to the folder name instead of copying it inside.
    # Old copies are removed first so no stale files survive in a bundle.
    mkdir -p "${LV2_DIR}" "${CLAP_DIR}" "${VST3_DIR}"
    rm -rf "${LV2_DIR}/hydrogen.lv2" "${CLAP_DIR}/Hydrogen.clap" \
        "${VST3_DIR}/Hydrogen.vst3"
    cp -R "{{LINUX_PREFIX}}/lib/lv2/hydrogen.lv2" "${LV2_DIR}/"
    cp -R "{{LINUX_PREFIX}}/lib/clap/Hydrogen.clap" "${CLAP_DIR}/"
    cp -R "{{LINUX_PREFIX}}/lib/vst3/Hydrogen.vst3" "${VST3_DIR}/"
    echo "Installed plugins into ${LV2_DIR}, ${CLAP_DIR} and ${VST3_DIR}"

# Clean, deps, build, test and install in one go.
linux: linux-clean linux-deps linux-build linux-test linux-install

# Fail early on missing prerequisites: the toolchain, the static Qt and
# libraries built by `linux-deps`, and the plugin submodules. Every check
# names the knob to turn before giving up.
[private]
linux-preflight:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ "$(uname)" != "Linux" ]; then
        echo "ERROR: static-Qt Linux plugins require Linux" >&2
        exit 1
    fi
    for tool in cmake g++; do
        command -v "$tool" > /dev/null || { echo "ERROR: $tool not found" >&2; exit 1; }
    done
    if ! command -v pkg-config > /dev/null && ! command -v pkgconf > /dev/null; then
        echo "ERROR: pkg-config not found" >&2
        exit 1
    fi
    if [ ! -f "{{LINUX_DEPS_DIR}}/qt/lib/cmake/Qt6/Qt6Config.cmake" ]; then
        echo "ERROR: no Qt installation found at {{LINUX_DEPS_DIR}}/qt" >&2
        echo "       Run 'just linux-deps' (or set LINUX_DEPS_DIR)." >&2
        exit 1
    fi
    if [ ! -f "{{LINUX_DEPS_DIR}}/qt/lib/libQt6Core.a" ]; then
        echo "ERROR: the Qt at {{LINUX_DEPS_DIR}}/qt is not a static build (no lib/libQt6Core.a)" >&2
        echo "       Run 'just linux-deps' (or set LINUX_DEPS_DIR)." >&2
        exit 1
    fi
    for lib in lib/libsndfile.a lib/libarchive.a lib/librubberband.a lib/libcppunit.a; do
        if [ ! -f "{{LINUX_DEPS_DIR}}/$lib" ]; then
            echo "ERROR: {{LINUX_DEPS_DIR}}/$lib missing - run 'just linux-deps' first" >&2
            exit 1
        fi
    done
    for canary in extern/clap/include extern/lv2/include extern/clap-wrapper/CMakeLists.txt; do
        if [ ! -e "$canary" ]; then
            echo "ERROR: submodule $canary is missing - run 'git submodule update --init'" >&2
            exit 1
        fi
    done

# ── Portable universal macOS bundles (arm64 + x86_64) ─────────────────────
#
# Developer entry point for release-grade macOS artifacts. Regular local builds
# (a single architecture, linked against Homebrew) stay with build.sh.
#
# All dependencies - including Qt - are built from pinned sources as static,
# universal libraries for MACOS_TARGET (see macos/build_universal_deps.sh).
# The resulting app and plugin bundles therefore only link against libraries
# shipped with macOS and run on every Mac with MACOS_TARGET or newer.
#
#     macos-deps -> macos-universal -> macos-test -> macos-install / macos-dmg
#
# JACK is disabled: on macOS it can only be linked dynamically and the app
# would refuse to start on systems without it.

# Options of the portable builds. Unlike CMAKE_OPTIONS no driver requiring
# third-party libraries beyond the ones built by `macos-deps` is enabled.
MACOS_CMAKE_OPTIONS := "-DCMAKE_COLOR_MAKEFILE=1 -DCMAKE_BUILD_TYPE=Release -DWANT_SHARED=0 -DWANT_DEBUG=0 -DWANT_QT6=1 -DWANT_JACK=0 -DWANT_ALSA=0 -DWANT_PULSEAUDIO=0 -DWANT_OSC=0 -DWANT_PORTAUDIO=0 -DWANT_PORTMIDI=0 -DWANT_COREAUDIO=1 -DWANT_COREMIDI=1 -DWANT_LIBARCHIVE=1 -DWANT_RUBBERBAND=1 -DWANT_CLAP=1 -DWANT_LV2=1 -DWANT_VST3=1 -DWANT_CPPUNIT=1 -DWANT_INTEGRATION_TESTS=0"

# Prefixes of Homebrew, MacPorts and manually installed libraries. Nothing
# must be picked up from there.
MACOS_IGNORED_PREFIXES := "/opt/homebrew;/usr/local;/opt/local"

# Finished dependencies are skipped, so only the first run takes long (~1h).
# Build static, universal Qt and libraries into MACOS_DEPS_DIR.
macos-deps:
    macos/build_universal_deps.sh "{{MACOS_SOURCE_DIR}}" "{{MACOS_DEPS_DIR}}" "{{MACOS_TARGET}}" "{{JOBS}}"

# Remove the universal build directory and staging prefix (keeps MACOS_DEPS_DIR).
macos-clean:
    rm -rf "{{MACOS_BUILD_DIR}}" "{{MACOS_PREFIX}}"

# Build the universal app and plugins, stage them in MACOS_PREFIX and verify them.
macos-universal: macos-preflight
    #!/usr/bin/env bash
    set -euo pipefail
    # Only the libraries of MACOS_DEPS_DIR are visible to pkg-config, also
    # when CMake re-runs the configuration during the build.
    export PKG_CONFIG_LIBDIR="{{MACOS_DEPS_DIR}}/lib/pkgconfig"
    unset PKG_CONFIG_PATH CPATH LIBRARY_PATH
    export MACOSX_DEPLOYMENT_TARGET="{{MACOS_TARGET}}"
    cmake -S . -B "{{MACOS_BUILD_DIR}}" \
        -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="{{MACOS_TARGET}}" \
        -DCMAKE_PREFIX_PATH="{{MACOS_DEPS_DIR}}/qt;{{MACOS_DEPS_DIR}}" \
        -DCMAKE_IGNORE_PREFIX_PATH="{{MACOS_IGNORED_PREFIXES}}" \
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="{{MACOS_IGNORED_PREFIXES}}" \
        -DPKG_CONFIG_EXECUTABLE="$(command -v pkg-config || command -v pkgconf)" \
        -DH2_MACOS_EXTRA_PREFIX="" \
        -DCMAKE_INSTALL_PREFIX="{{MACOS_PREFIX}}" \
        -DCMAKE_CXX_FLAGS="{{CXXFLAGS}}" \
        {{MACOS_CMAKE_OPTIONS}}
    cmake --build "{{MACOS_BUILD_DIR}}" --parallel "{{JOBS}}"

    rm -rf "{{MACOS_PREFIX}}"
    cmake --install "{{MACOS_BUILD_DIR}}"
    APP="{{MACOS_PREFIX}}/bin/hydrogen.app"
    # The translations are generated into the source tree and not part of
    # the bundle in the build directory.
    mkdir -p "$APP/Contents/Resources/data/i18n"
    cp data/i18n/*.qm "$APP/Contents/Resources/data/i18n/"
    # Installing rewrites the binaries, which invalidates the signature the
    # linker created. Apple Silicon refuses to run unsigned code.
    for item in "$APP" \
                "{{MACOS_PREFIX}}/lib/clap/Hydrogen.clap" \
                "{{MACOS_PREFIX}}/lib/vst3/Hydrogen.vst3" \
                "{{MACOS_PREFIX}}/lib/lv2/hydrogen.lv2/hydrogen.so"; do
        codesign --force --sign - "$item"
    done
    just macos-check

# Verify the staged bundles are portable universal binaries.
macos-check:
    tools/check_macos_portable "{{MACOS_TARGET}}" \
        "{{MACOS_PREFIX}}/bin/hydrogen.app" \
        "{{MACOS_PREFIX}}/lib/clap/Hydrogen.clap" \
        "{{MACOS_PREFIX}}/lib/vst3/Hydrogen.vst3" \
        "{{MACOS_PREFIX}}/lib/lv2/hydrogen.lv2"

# Run the unit tests for arm64 and x86_64 (Rosetta), the CTest suite, and verify the bundles.
macos-test:
    #!/usr/bin/env bash
    set -euo pipefail
    TESTS="{{MACOS_BUILD_DIR}}/src/tests/tests"
    if [ ! -x "$TESTS" ]; then
        echo "ERROR: no test binary in {{MACOS_BUILD_DIR}} - run 'just macos-universal' first" >&2
        exit 1
    fi
    if ! arch -x86_64 /usr/bin/true 2> /dev/null; then
        echo "ERROR: Rosetta is required for the x86_64 tests - run 'softwareupdate --install-rosetta'" >&2
        exit 1
    fi
    for ARCH in arm64 x86_64; do
        echo "=== Unit tests ($ARCH) ==="
        arch "-$ARCH" "$TESTS" -VIpc -o "{{MACOS_BUILD_DIR}}/test-$ARCH.log"
    done
    # GUI startup and plugin conformance tests (native architecture only).
    echo "=== CTest suite ==="
    (cd "{{MACOS_BUILD_DIR}}" && ctest --output-on-failure)
    just macos-check

# Install the staged app into MACOS_APP_DIR and the plugins into ~/Library/Audio/Plug-Ins.
macos-install:
    #!/usr/bin/env bash
    set -euo pipefail
    APP="{{MACOS_PREFIX}}/bin/hydrogen.app"
    if [ ! -d "$APP" ]; then
        echo "ERROR: no staged bundles in {{MACOS_PREFIX}} - run 'just macos-universal' first" >&2
        exit 1
    fi
    rm -rf "{{MACOS_APP_DIR}}/Hydrogen.app"
    ditto "$APP" "{{MACOS_APP_DIR}}/Hydrogen.app"
    # The plugins find the editor and the shipped data via LaunchServices.
    /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister \
        -f "{{MACOS_APP_DIR}}/Hydrogen.app"
    PLUGIN_ROOT="${HOME}/Library/Audio/Plug-Ins"
    mkdir -p "${PLUGIN_ROOT}/LV2" "${PLUGIN_ROOT}/CLAP" "${PLUGIN_ROOT}/VST3"
    rm -rf "${PLUGIN_ROOT}/LV2/hydrogen.lv2" "${PLUGIN_ROOT}/CLAP/Hydrogen.clap" \
        "${PLUGIN_ROOT}/VST3/Hydrogen.vst3"
    ditto "{{MACOS_PREFIX}}/lib/lv2/hydrogen.lv2" "${PLUGIN_ROOT}/LV2/hydrogen.lv2"
    ditto "{{MACOS_PREFIX}}/lib/clap/Hydrogen.clap" "${PLUGIN_ROOT}/CLAP/Hydrogen.clap"
    ditto "{{MACOS_PREFIX}}/lib/vst3/Hydrogen.vst3" "${PLUGIN_ROOT}/VST3/Hydrogen.vst3"
    echo "Installed {{MACOS_APP_DIR}}/Hydrogen.app and the plugins into ${PLUGIN_ROOT}"

# Pack the staged app and plugins into a disk image in MACOS_BUILD_DIR.
macos-dmg:
    #!/usr/bin/env bash
    set -euo pipefail
    APP="{{MACOS_PREFIX}}/bin/hydrogen.app"
    if [ ! -d "$APP" ]; then
        echo "ERROR: no staged bundles in {{MACOS_PREFIX}} - run 'just macos-universal' first" >&2
        exit 1
    fi
    VERSION=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$APP/Contents/Info.plist")
    DMG="{{MACOS_BUILD_DIR}}/Hydrogen-${VERSION}-universal.dmg"
    rm -f "$DMG"
    macos/build_dmg.sh -v -p "{{MACOS_PREFIX}}/lib" "$APP" "$DMG"
    echo "Created $DMG"

# macos-deps + macos-universal + macos-test in one go.
macos: macos-deps macos-universal macos-test

# Fail early on missing prerequisites: the dependencies of `macos-deps`, the
# tools and the plugin submodules.
[private]
macos-preflight:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ "$(uname)" != "Darwin" ]; then
        echo "ERROR: universal macOS builds require macOS" >&2
        exit 1
    fi
    for tool in cmake codesign; do
        command -v "$tool" > /dev/null || { echo "ERROR: $tool not found" >&2; exit 1; }
    done
    if ! command -v pkg-config > /dev/null && ! command -v pkgconf > /dev/null; then
        echo "ERROR: pkg-config not found (e.g. 'brew install pkgconf')" >&2
        exit 1
    fi
    for lib in qt/lib/libQt6Core.a lib/libsndfile.a lib/libarchive.a lib/librubberband.a lib/libcppunit.a; do
        if [ ! -f "{{MACOS_DEPS_DIR}}/$lib" ]; then
            echo "ERROR: {{MACOS_DEPS_DIR}}/$lib missing - run 'just macos-deps' first" >&2
            exit 1
        fi
    done
    for canary in extern/clap/include extern/lv2/include extern/clap-wrapper/CMakeLists.txt; do
        if [ ! -e "$canary" ]; then
            echo "ERROR: submodule $canary is missing - run 'git submodule update --init'" >&2
            exit 1
        fi
    done

# ── Static-Qt Windows plugins (CLAP, LV2, VST3) ───────────────────────────
#
# Windows counterpart of the macOS section above. Each recipe must be run from
# an "MSYS2 UCRT64" shell (C:\msys64\ucrt64.exe). All dependencies - including
# Qt - are built as static libraries from pinned sources by
# windows/build_static_deps.sh; the plugins are then packaged as one zip per
# format because users only need the one their host loads.
#
#     windows-plugin-deps -> windows-plugin-build -> windows-plugin-test
#         -> windows-plugin-install -> windows-plugin-package
#
# JACK, PortAudio and PortMidi stay disabled: the plugin runs on the host's
# audio/MIDI callbacks, and a static core linked against a shared driver DLL
# would pull that DLL into the plugin's import table. OSC is disabled for the
# same reason: MSYS2 ships liblo only as a DLL, and WANT_OSC defaults to ON
# outside APPLE (CMakeLists.txt:108-112), so it must be turned off explicitly.

# Downloaded tarballs, extracted sources and build folders of the Windows
# dependency build. Can be deleted once `windows-plugin-deps` is done.
WIN_SOURCE_DIR := env_var_or_default("WIN_SOURCE_DIR", home_dir() + "/software/src-win-static")

# Static Qt and libraries built by `windows-plugin-deps`, linked by the plugin
# build. See MACOS_DEPS_DIR for the macOS equivalent.
WIN_DEPS_DIR := env_var_or_default("WIN_DEPS_DIR", home_dir() + "/software/h2-win-static")

# Build directory. Deliberately separate from BUILD_DIR: that one caches a
# configuration against the shared system Qt, and mixing in the static-Qt
# configuration would invalidate its cache (and vice versa).
WIN_BUILD_DIR := env_var_or_default("WIN_BUILD_DIR", "build-plugins-win")

# Install prefix. On WIN32 H2_BIN_PATH/H2_LIB_PATH are "." (CMakeLists.txt:
# 274-278), so hydrogen.exe and the clap/lv2/vst3 folders all land at the
# prefix root, next to data/. The prefix is baked into the build directory at
# configure time, so changing it requires re-running `windows-plugin-build`.
WIN_PREFIX := env_var_or_default("WIN_PREFIX", "dist-plugins-win")

# Hardening flags plus -static, which makes the MinGW linker prefer the static
# libgcc/libstdc++/winpthread over their DLLs. ucrtbase.dll has no static form
# in MinGW and stays dynamic - it is an OS component on Windows 10+, the
# supported floor for the static-Qt plugins.
WIN_CXXFLAGS := CXXFLAGS + " -static"

WIN_CMAKE_OPTIONS := "-DWANT_SHARED=0 -DWANT_DEBUG=0 -DWANT_QT6=1 -DWIN64=1 -DWANT_CLAP=1 -DWANT_LV2=1 -DWANT_VST3=1 -DWANT_LIBARCHIVE=1 -DWANT_RUBBERBAND=1 -DWANT_JACK=0 -DWANT_PORTAUDIO=0 -DWANT_PORTMIDI=0 -DWANT_OSC=0"

# Remove the Windows plugin build directory.
windows-plugin-clean:
    rm -rf "{{WIN_BUILD_DIR}}"

# Build static Qt and the dependencies into WIN_DEPS_DIR. Finished
# dependencies are skipped, so only the first run takes long (~1-2h, mostly
# Qt). Needs mingw-w64-ucrt-x86_64-toolchain, -cmake, -make and -pkgconf.
windows-plugin-deps:
    bash windows/build_static_deps.sh "{{WIN_SOURCE_DIR}}" "{{WIN_DEPS_DIR}}" "{{JOBS}}"

# Configure and compile the plugins against WIN_DEPS_DIR.
#
# WANT_SHARED=0 - see the rationale above LINUX_CMAKE_OPTIONS: a shared
# core would embed its own copy of the static Qt next to the one in every
# final binary, and the two Qt instances would silently break signal/slot and
# event-loop interaction across the library boundary.
#
# The editor companion binary built into this prefix serves --plugin-editor
# mode only. Standalone audio and the regular installer build remain with
# build.sh/Build-WinNative.ps1.
#
# The VST3 SDK is fetched by clap-wrapper at configure time via CPM unless
# VST3_SDK_ROOT is set. AppVeyor pre-fetches it only because it has to rename
# sh.exe for its MinGW Makefiles run; a normal UCRT64 shell needs no such
# workaround.
windows-plugin-build: windows-plugin-preflight
    #!/usr/bin/env bash
    set -euo pipefail
    # Native Windows form for every prefix handed to native cmake: a value
    # arriving in MSYS2 form (/c/...) is read by native cmake as a
    # drive-relative C:\c\... path, and the configure then silently falls
    # back to the shared system Qt and libraries (the first plugin build was
    # configured with CMAKE_PREFIX_PATH=/c/Users/... and ended up linking
    # C:/msys64/ucrt64/lib/libQt6Core.dll.a).
    H2_DEPS="$(cygpath -m "{{WIN_DEPS_DIR}}")"
    # The UCRT64 prefix holds only shared libraries (Qt6, liblo, JACK,
    # zlib); CMake's find_* must not see them. Mirrors MACOS_IGNORED_PREFIXES
    # (the macOS recipe passes the same two variables). The OS import
    # libraries (-lbcrypt, -lregex, -lkernel32) are unaffected: the linker
    # resolves those through its own default search, not find_library().
    H2_IGNORE="$(cygpath -m /ucrt64)"
    # Only the libraries of WIN_DEPS_DIR may be visible to pkg-config. The
    # UCRT64 shell exports PKG_CONFIG_PATH for the shared /ucrt64 prefix, and
    # find_helper() feeds pkg-config's libdir into find_library() - without
    # this, the MSYS2 shared libraries would win over our static ones.
    export PKG_CONFIG_LIBDIR="$(cygpath -m "{{WIN_DEPS_DIR}}/lib/pkgconfig")"
    unset PKG_CONFIG_PATH CPATH LIBRARY_PATH
    cmake -S . -B "{{WIN_BUILD_DIR}}" \
        -G "MinGW Makefiles" \
        -DCMAKE_PREFIX_PATH="${H2_DEPS}/qt;${H2_DEPS}" \
        -DCMAKE_IGNORE_PREFIX_PATH="${H2_IGNORE}" \
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="${H2_IGNORE}" \
        -DCMAKE_INSTALL_PREFIX="{{WIN_PREFIX}}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS="{{WIN_CXXFLAGS}}" \
        {{WIN_CMAKE_OPTIONS}}
    cmake --build "{{WIN_BUILD_DIR}}" --parallel "{{JOBS}}"

# Run the unit tests and the Windows plugin conformance tests.
#
# The CTest filter is the one the AppVeyor job uses (.appveyor.yml:758-760).
# The symbol-hygiene and vst3-validate tests are UNIX-only: their bash/map-file
# tooling does not exist on Windows.
windows-plugin-test:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ ! -x "{{WIN_BUILD_DIR}}/src/tests/tests.exe" ]; then
        echo "ERROR: no test binary in {{WIN_BUILD_DIR}} - run 'just windows-plugin-build' first" >&2
        exit 1
    fi
    "{{WIN_BUILD_DIR}}/src/tests/tests.exe" -VIpc -o "{{WIN_BUILD_DIR}}/test.log"
    (cd "{{WIN_BUILD_DIR}}" && ctest --output-on-failure -R "clap-validate|lv2-smoke|lv2lint|vst3-smoke|PluginUiSmoke")

# Install the build results into WIN_PREFIX, then deploy the three plugin
# bundles into the per-user plugin directories of this machine
# (%LOCALAPPDATA%\Programs\Common\{CLAP,VST3} and %APPDATA%\LV2), so hosts
# scanning the standard locations pick up the fresh build without admin
# rights. The machine-wide C:\Program Files\Common Files dirs stay the
# release zips' business (windows/package_plugins.sh READMEs).
#
# The prefix itself is flat: hydrogen.exe, clap/, lv2/, vst3/ and data/ sit
# next to each other. Editor discovery walks up from clap|lv2|vst3 and finds
# hydrogen.exe - the same layout the NSIS installer uses. The system deploy
# copies only the three bundles: the common dirs hold no hydrogen.exe, so
# the editor there comes from a Hydrogen installation (or PATH), while the
# audio engine runs headless inside the host.
windows-plugin-install:
    cmake --install "{{WIN_BUILD_DIR}}"
    bash windows/install_system_plugins.sh "{{WIN_PREFIX}}"

# Pack the three bundles into per-format zips in WIN_PREFIX/packages. The
# version is derived from VERSION_MAJOR/MINOR/PATCH in CMakeLists.txt, the
# same numbers the namespace of the static Qt is derived from
# (tools/qt_namespace).
windows-plugin-package:
    #!/usr/bin/env bash
    set -euo pipefail
    VERSION="$(sed -n 's/^set(VERSION_MAJOR "\(.*\)").*/\1./p' CMakeLists.txt)$(sed -n 's/^set(VERSION_MINOR "\(.*\)").*/\1./p' CMakeLists.txt)$(sed -n 's/^set(VERSION_PATCH "\(.*\)").*/\1/p' CMakeLists.txt)"
    bash windows/package_plugins.sh "{{WIN_PREFIX}}" "{{WIN_PREFIX}}/packages" "$VERSION"

# windows-plugin-clean + windows-plugin-build + windows-plugin-test +
# windows-plugin-install + windows-plugin-package in one go.
windows-plugin: windows-plugin-clean windows-plugin-build windows-plugin-test windows-plugin-install windows-plugin-package

# Fail early on missing prerequisites: the toolchain, the static Qt and
# libraries built by `windows-plugin-deps`, and the plugin submodules. Every
# check names the knob to turn before giving up.
[private]
windows-plugin-preflight:
    #!/usr/bin/env bash
    set -euo pipefail
    command -v cmake > /dev/null || { echo "ERROR: cmake not found" >&2; exit 1; }
    command -v g++ > /dev/null || { echo "ERROR: g++ not found - start an 'MSYS2 UCRT64' shell first" >&2; exit 1; }
    if [ ! -f "{{WIN_DEPS_DIR}}/qt/lib/cmake/Qt6/Qt6Config.cmake" ]; then
        echo "ERROR: no Qt installation found at {{WIN_DEPS_DIR}}/qt" >&2
        echo "       Run 'just windows-plugin-deps' (or set WIN_DEPS_DIR)." >&2
        exit 1
    fi
    # Static Qt on MinGW installs .a archives (no libQt6Core.lib/.dll.a).
    if [ ! -f "{{WIN_DEPS_DIR}}/qt/lib/libQt6Core.a" ]; then
        echo "ERROR: the Qt at {{WIN_DEPS_DIR}}/qt is not a static build (no lib/libQt6Core.a)" >&2
        echo "       Run 'just windows-plugin-deps' (or set WIN_DEPS_DIR)." >&2
        exit 1
    fi
    for lib in lib/libsndfile.a lib/libarchive.a lib/librubberband.a; do
        if [ ! -f "{{WIN_DEPS_DIR}}/$lib" ]; then
            echo "ERROR: {{WIN_DEPS_DIR}}/$lib missing - run 'just windows-plugin-deps' first" >&2
            exit 1
        fi
    done
    for canary in extern/clap/include extern/lv2/include extern/clap-wrapper/CMakeLists.txt; do
        if [ ! -e "$canary" ]; then
            echo "ERROR: submodule $canary is missing - run 'git submodule update --init'" >&2
            exit 1
        fi
    done

# ── Portable Windows builds (x86_64, cross-compiled using MXE) ────────────
#
# Builds Windows artifacts - the application, the plugins and the NSIS
# installer - on Linux or macOS, without a Windows machine. On Windows, the
# regular application build stays with windows/Build-WinNative.ps1 and the
# release plugins are built by the windows-plugin-* recipes above.
#
# Everything runs inside a Docker image containing the MinGW-w64 toolchain
# and all dependencies - including a static Qt 5 and Qt 6 using
# QT_NAMESPACE - built from source by MXE (see windows/mxe/Dockerfile and
# docs/decisions/0040-static-mxe-windows-cross-build.md). Hydrogen and its
# plugins are linked statically and only depend on DLLs shipped with Windows.
# The unit tests run using Wine.
#
#     mxe-image -> mxe-build -> mxe-test -> mxe-check -> mxe-package
#
# JACK is disabled: on Windows it can only be linked dynamically and the app
# would refuse to start on systems without it.

# Qt major version to build against (5 or 6). Both are part of the image.
MXE_QT := env_var_or_default("MXE_QT", "6")

# Docker image built by `mxe-image`.
MXE_IMAGE := env_var_or_default("MXE_IMAGE", "hydrogen-mxe:latest")

# Parallel compile jobs while building the image. Part of Docker's cache
# key, so it is deliberately not derived from the machine (JOBS): changing it
# rebuilds the whole image, toolchain included.
MXE_IMAGE_JOBS := env_var_or_default("MXE_IMAGE_JOBS", "12")

# Build directory and staging prefix, one per Qt version.
MXE_BUILD_DIR := env_var_or_default("MXE_BUILD_DIR", "build-mxe-qt" + MXE_QT)
MXE_PREFIX := env_var_or_default("MXE_PREFIX", "dist-mxe-qt" + MXE_QT)

# SSH destination ([user@]host or ~/.ssh/config alias) of the Windows machine
# `mxe-deploy` copies the staged build to.
MXE_DEPLOY_HOST := env_var_or_default("MXE_DEPLOY_HOST", "")

# The image is cached layer by layer, so only the first build takes long
# (several hours). Wine requires an x86_64 image, which runs via Rosetta on
# Apple Silicon (e.g. `colima start --vm-type vz --vz-rosetta`).
# Build the Docker image containing MXE, the dependencies and Wine.
mxe-image:
    "${MXE_DOCKER:-docker}" build --platform linux/amd64 \
        --build-arg JOBS="{{MXE_IMAGE_JOBS}}" \
        --build-arg H2_QT_NAMESPACE="$(tools/qt_namespace)" \
        -t "{{MXE_IMAGE}}" -f windows/mxe/Dockerfile windows/mxe

# Open a shell inside the MXE image (repository mounted at /hydrogen).
mxe-shell:
    windows/mxe/run.sh "{{MXE_IMAGE}}" bash

# Remove the MXE build directory and staging prefix (keeps the image).
mxe-clean:
    rm -rf "{{MXE_BUILD_DIR}}" "{{MXE_PREFIX}}"

# Configure, compile and stage the Windows build in MXE_PREFIX.
mxe-build: mxe-preflight
    JOBS="{{JOBS}}" windows/mxe/run.sh "{{MXE_IMAGE}}" windows/mxe/build.sh build "{{MXE_QT}}" "{{MXE_BUILD_DIR}}" "{{MXE_PREFIX}}"

# Run the unit tests and the CTest suite using Wine.
mxe-test:
    windows/mxe/run.sh "{{MXE_IMAGE}}" windows/mxe/build.sh test "{{MXE_QT}}" "{{MXE_BUILD_DIR}}" "{{MXE_PREFIX}}"

# Verify the staged binaries only depend on DLLs shipped with Windows.
mxe-check:
    windows/mxe/run.sh "{{MXE_IMAGE}}" windows/mxe/build.sh check "{{MXE_QT}}" "{{MXE_BUILD_DIR}}" "{{MXE_PREFIX}}"

# Create the NSIS installer in MXE_BUILD_DIR.
mxe-package:
    windows/mxe/run.sh "{{MXE_IMAGE}}" windows/mxe/build.sh package "{{MXE_QT}}" "{{MXE_BUILD_DIR}}" "{{MXE_PREFIX}}"

# Copy the staged build to the Windows machine MXE_DEPLOY_HOST via SSH: the
# editor into %LOCALAPPDATA%\Programs\Hydrogen (where the plugins look for
# it), the plugins into the per-user CLAP, VST3 and LV2 folders. Needs the
# OpenSSH server of Windows with key based login. See windows/mxe/deploy.sh.
mxe-deploy:
    windows/mxe/deploy.sh "{{MXE_DEPLOY_HOST}}" "{{MXE_PREFIX}}"

# mxe-image + mxe-build + mxe-test + mxe-check + mxe-package in one go.
mxe: mxe-image mxe-build mxe-test mxe-check mxe-package

# Fail early on missing prerequisites: Docker, the image and the plugin
# submodules.
[private]
mxe-preflight:
    #!/usr/bin/env bash
    set -euo pipefail
    DOCKER="${MXE_DOCKER:-docker}"
    command -v "$DOCKER" > /dev/null || { echo "ERROR: $DOCKER not found (set MXE_DOCKER)" >&2; exit 1; }
    if ! "$DOCKER" image inspect "{{MXE_IMAGE}}" > /dev/null 2>&1; then
        echo "ERROR: image {{MXE_IMAGE}} not found - run 'just mxe-image' first" >&2
        exit 1
    fi
    case "{{MXE_QT}}" in
        5|6) ;;
        *) echo "ERROR: MXE_QT must be 5 or 6, not '{{MXE_QT}}'" >&2; exit 1 ;;
    esac
    for canary in extern/clap/include extern/lv2/include extern/clap-wrapper/CMakeLists.txt; do
        if [ ! -e "$canary" ]; then
            echo "ERROR: submodule $canary is missing - run 'git submodule update --init'" >&2
            exit 1
        fi
    done
