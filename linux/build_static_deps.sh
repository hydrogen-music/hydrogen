#!/usr/bin/env bash
# Build all third-party dependencies of the static-Qt Linux plugin build
# (CLAP, LV2, VST3) as static libraries.
#
# The distribution's packages can not be used for this purpose: they are
# shared libraries built against the shared system Qt. Instead, every
# dependency is built from pinned sources with the native GCC toolchain.
# Since all of them end up as static libraries - including Qt - the
# resulting plugin bundles are self-contained and do not clash with the Qt
# of a plugin host.
#
# This is the Linux counterpart of macos/build_universal_deps.sh and
# windows/build_static_deps.sh. There is no architecture loop and no
# cross-compilation: a single native target is built.
#
# One deliberate exception: the X11 client stack of the build machine
# (libxcb, xkbcommon, fontconfig, freetype) stays a dynamic dependency of
# the bundles. Those libraries exist to integrate with the running desktop
# (fontconfig reads its fonts, xcb speaks to its X server), so bundling
# them would defeat their purpose - and they ship with every desktop
# distribution. Qt is configured so that nothing *beyond* that stack leaks
# in from the distribution: every optional library Qt could pick up (glib,
# journald, libudev, libinput, OpenGL, Vulkan, ICU, ...) is disabled or
# replaced by a bundled copy, keeping the bundles loadable on headless
# systems and identical across build machines.
#
# - Qt is static and uses the namespace H2_<MAJOR>_<MINOR>_<PATCH> so the
#   plugins can not clash with the Qt of a plugin host.
# - zlib is built first because libarchive needs it for gzip-compressed
#   drumkit tarballs. All other libraries follow in dependency order.
# - Every library is built as position-independent code: the archives are
#   linked into the shared plugin bundles (hydrogen.so of the LV2 bundle),
#   which the linker rejects otherwise. The macOS and Windows counterparts
#   do not need this.
#
# Usage:
#   build_static_deps.sh <source-dir> <deps-dir> [jobs]
#
#   source-dir    Downloaded tarballs, extracted sources and build folders.
#   deps-dir      Installation prefix. Qt goes to <deps-dir>/qt, all other
#                 libraries to <deps-dir>/lib and <deps-dir>/include.
#
# Already built dependencies are skipped (stamp files in <deps-dir>/.stamps).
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
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://www.gnu.org/licenses

set -euo pipefail

usage='usage: build_static_deps.sh <source-dir> <deps-dir> [jobs]'
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    echo "$usage" >&2
    exit 2
fi
if [ "$(uname -s)" != "Linux" ]; then
    echo "error: the static Linux plugin dependencies require Linux" >&2
    exit 1
fi

mkdir -p "$1" "$2"
SOURCE_DIR=$(cd "$1" && pwd)
DEPS_DIR=$(cd "$2" && pwd)
JOBS="${3:-$(nproc 2>/dev/null || echo 4)}"

# Same namespace as the macOS and Windows pipelines: H2_<MAJOR>_<MINOR>_<PATCH>
# of the Hydrogen version in CMakeLists.txt.
QT_NAMESPACE=$("$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/tools/qt_namespace")

# Prefixes of manually installed libraries. Nothing must be picked up from
# there. /usr stays visible: it holds the X11 client stack the bundles link
# dynamically (see the header comment).
IGNORED_PREFIXES="/usr/local;/opt"

TARBALL_DIR="$SOURCE_DIR/tarballs"
SRC_DIR="$SOURCE_DIR/src"
# Single native target, so no architecture suffix in the build folder name.
BUILD_ROOT="$SOURCE_DIR/build-linux"
STAMP_DIR="$DEPS_DIR/.stamps"
QT_DIR="$DEPS_DIR/qt"
PATCH_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/patches"

################################################################################
# Pinned sources: name version url sha256
# Keep in sync with macos/build_universal_deps.sh and
# windows/build_static_deps.sh.

QT_VERSION=6.8.5
QT_URL="https://download.qt.io/archive/qt/6.8/$QT_VERSION/submodules"

SOURCES="
qtbase $QT_VERSION $QT_URL/qtbase-everywhere-opensource-src-$QT_VERSION.tar.xz fc95010e94d8b1ec342eda9281fd278d5f096cf9ad8f1a0adfba9575438b0abc
qtsvg $QT_VERSION $QT_URL/qtsvg-everywhere-opensource-src-$QT_VERSION.tar.xz 8ef4841a8b81d7192d908ea344137cf66a29cc110382588d91c62508e0e15e3a
qttools $QT_VERSION $QT_URL/qttools-everywhere-opensource-src-$QT_VERSION.tar.xz e8a1d632f9e9091852244b83c7b77f7dad0e1213e4e5b8b612071ae169659aa9
libogg 1.3.6 https://downloads.xiph.org/releases/ogg/libogg-1.3.6.tar.xz 5c8253428e181840cd20d41f3ca16557a9cc04bad4a3d04cce84808677fa1061
libvorbis 1.3.7 https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.xz b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b
flac 1.5.0 https://downloads.xiph.org/releases/flac/flac-1.5.0.tar.xz f2c1c76592a82ffff8413ba3c4a1299b6c7ab06c734dee03fd88630485c2b920
opus 1.6.1 https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz 6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1
mpg123 1.33.7 https://www.mpg123.de/download/mpg123-1.33.7.tar.bz2 31d0e35a4ca567ec9b5ebda6c3062bb4435d6d3eacd6ef0d95cadd7854dc03ee
lame 3.101 https://downloads.sourceforge.net/project/lame/lame/3.101/lame-3.101.tar.gz 7578af6eebd578b2bd64e468fac4ae1f03670a7e028166e67f855674b9b6aeac
libsndfile 1.2.2 https://github.com/libsndfile/libsndfile/releases/download/1.2.2/libsndfile-1.2.2.tar.xz 3799ca9924d3125038880367bf1468e53a1b7e3686a934f098b7e1d286cdb80e
libarchive 3.8.10 https://www.libarchive.org/downloads/libarchive-3.8.10.tar.xz 56cad765459d5ee25a3b761f90c47d99379d28297fbfb72d908880d6b875fb96
rubberband 4.0.0 https://breakfastquay.com/files/releases/rubberband-4.0.0.tar.bz2 af050313ee63bc18b35b2e064e5dce05b276aaf6d1aa2b8a82ced1fe2f8028e9
cppunit 1.15.1 https://dev-www.libreoffice.org/src/cppunit-1.15.1.tar.gz 89c5c6665337f56fd2db36bc3805a5619709d51fb136e51937072f63fcc717a7
zlib 1.3.1 https://zlib.net/fossils/zlib-1.3.1.tar.gz 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
"

# Note on zlib: zlib.net serves only the latest release at the top level,
# 1.3.1 lives in the fossils archive. The script's own sha256 check is the
# verifier - if the download fails or does not match, delete the tarball to
# fetch it again.

source_field() {
    local sName="$1" nField="$2"
    echo "$SOURCES" | awk -v name="$sName" -v field="$nField" \
        '$1 == name { print $field; exit }'
}

################################################################################
# Helpers

log() {
    echo ""
    echo "=== $* ==="
}

# Name of the stamp file of dependency $1. The Qt modules additionally depend
# on the namespace, so a new Hydrogen version rebuilds Qt.
stamp_file() {
    local sName="$1"
    local sStamp
    sStamp="$STAMP_DIR/$sName-$(source_field "$sName" 2)-linux"
    case "$sName" in
        qtbase|qtsvg|qttools) sStamp="$sStamp-$QT_NAMESPACE" ;;
    esac
    echo "$sStamp"
}

is_done() {
    [ -e "$(stamp_file "$1")" ]
}

mark_done() {
    mkdir -p "$STAMP_DIR"
    touch "$(stamp_file "$1")"
}

# Download (if missing) and verify the tarball of $1. Prints its path.
fetch() {
    local sName="$1"
    local sUrl sSha sFile
    sUrl=$(source_field "$sName" 3)
    sSha=$(source_field "$sName" 4)
    sFile="$TARBALL_DIR/${sUrl##*/}"
    mkdir -p "$TARBALL_DIR"
    if [ ! -s "$sFile" ]; then
        echo "Downloading $sUrl" >&2
        # --retry covers flaky mirrors. Check the exit status explicitly:
        # `set -e` does not fire while this function runs inside the $( )
        # of unpack(), and an unchecked failure would cascade through mv
        # and the checksum below with a misleading error.
        if ! curl -fL --retry 3 -o "$sFile.part" "$sUrl" >&2; then
            rm -f "$sFile.part"
            echo "error: download failed: $sUrl" >&2
            exit 1
        fi
        mv "$sFile.part" "$sFile"
    fi
    if ! echo "$sSha  $sFile" | sha256sum -c - > /dev/null; then
        echo "error: checksum mismatch for $sFile" >&2
        echo "       (delete the file to download it again)" >&2
        exit 1
    fi
    echo "$sFile"
}

# Extract the sources of $1 into $SRC_DIR and apply the patches in
# linux/patches/<name>-<version>-*.patch. Prints the resulting folder.
unpack() {
    local sName="$1"
    local sTarball sTop
    # Propagate a fetch failure explicitly (see fetch): a failed command
    # substitution does not abort here, and an empty path would reach tar
    # below with a confusing "could not list" error.
    sTarball=$(fetch "$sName") || exit 1
    # `head` closes the pipe early, which makes tar exit with SIGPIPE under
    # `pipefail`; the first line has already been captured by then.
    sTop=$(tar -tf "$sTarball" | head -n1 | cut -d/ -f1) || true
    if [ -z "$sTop" ]; then
        echo "error: could not list ${sTarball##*/}" >&2
        exit 1
    fi
    mkdir -p "$SRC_DIR"
    if [ ! -e "$SRC_DIR/$sTop/.h2-unpacked" ]; then
        echo "Extracting ${sTarball##*/}" >&2
        rm -rf "${SRC_DIR:?}/$sTop"
        tar -xf "$sTarball" -C "$SRC_DIR"
        # Fixes for the pinned versions, see the description in each file. The
        # directory does not exist (yet) for most versions - the glob then
        # matches nothing and the loop body is skipped.
        local sPatch
        for sPatch in "$PATCH_DIR/$sName-$(source_field "$sName" 2)"-*.patch; do
            [ -e "$sPatch" ] || continue
            echo "Applying ${sPatch##*/}" >&2
            patch -d "$SRC_DIR/$sTop" -p1 --forward --quiet < "$sPatch" >&2
        done
        touch "$SRC_DIR/$sTop/.h2-unpacked"
    fi
    echo "$SRC_DIR/$sTop"
}

# Fresh, empty build folder for $1. Prints its path.
build_dir() {
    local sDir="$BUILD_ROOT/$1"
    rm -rf "$sDir"
    mkdir -p "$sDir"
    echo "$sDir"
}

cmake_deps() {
    local sSrc="$1" sBuild="$2"
    shift 2
    # Nothing may be picked up from /usr/local or /opt either: every
    # find_library/find_path that misses in $DEPS_DIR silently falls
    # through to manually installed libraries there. /usr stays visible -
    # the X11 client stack (see the header comment) is linked from the
    # distribution. Mirrors the CMAKE_IGNORE_PREFIX_PATH pair of the
    # linux-build recipe in the Justfile.
    #
    # CMAKE_POSITION_INDEPENDENT_CODE: every archive ends up inside the
    # shared plugin bundles (see the header comment). The macOS and
    # Windows counterparts do not need this.
    cmake -S "$sSrc" -B "$sBuild" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$DEPS_DIR" \
        -DCMAKE_IGNORE_PREFIX_PATH="$IGNORED_PREFIXES" \
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="$IGNORED_PREFIXES" \
        -DBUILD_SHARED_LIBS=OFF \
        -DBUILD_TESTING=OFF \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DPKG_CONFIG_EXECUTABLE="$PKG_CONFIG" \
        "$@"
    cmake --build "$sBuild" --parallel "$JOBS"
    cmake --install "$sBuild"
}

################################################################################
# Dependencies

build_zlib() {
    local sSrc sBuild
    sSrc=$(unpack zlib)
    sBuild=$(build_dir zlib)
    (
        cd "$sBuild"
        # Built first: libarchive's gzip support links this archive. zlib's
        # own configure (not autotools) builds only the static libz.a with
        # --static - the canonical name CMake's FindZLIB searches first.
        # The Windows script takes the CMake route instead and has to
        # remove the shared artifacts that installs alongside; --static
        # avoids that detour here. -fPIC: see the note in cmake_deps.
        CFLAGS="$CFLAGS -fPIC" "$sSrc/configure" --prefix="$DEPS_DIR" --static
        "$MAKE" -j "$JOBS"
        "$MAKE" install
    )
}

build_libogg() {
    local sSrc sBuild
    sSrc=$(unpack libogg)
    sBuild=$(build_dir libogg)
    cmake_deps "$sSrc" "$sBuild" -DINSTALL_DOCS=OFF
}

build_libvorbis() {
    local sSrc sBuild
    sSrc=$(unpack libvorbis)
    sBuild=$(build_dir libvorbis)
    cmake_deps "$sSrc" "$sBuild"
}

build_flac() {
    local sSrc sBuild
    sSrc=$(unpack flac)
    sBuild=$(build_dir flac)
    cmake_deps "$sSrc" "$sBuild" \
        -DWITH_OGG=ON -DBUILD_CXXLIBS=OFF -DBUILD_PROGRAMS=OFF \
        -DBUILD_EXAMPLES=OFF -DBUILD_DOCS=OFF -DINSTALL_MANPAGES=OFF
}

build_opus() {
    local sSrc sBuild
    sSrc=$(unpack opus)
    sBuild=$(build_dir opus)
    cmake_deps "$sSrc" "$sBuild" \
        -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_TESTING=OFF \
        -DOPUS_INSTALL_PKG_CONFIG_MODULE=ON -DOPUS_INSTALL_CMAKE_CONFIG_MODULE=ON
}

build_mpg123() {
    local sSrc sBuild
    sSrc=$(unpack mpg123)
    sBuild=$(build_dir mpg123)
    (
        cd "$sBuild"
        # Native build: no --host, so autotools does not enter cross-compiling
        # mode. Our CPPFLAGS/LDFLAGS point configure at the deps prefix.
        "$sSrc/configure" --prefix="$DEPS_DIR" \
            --enable-static --disable-shared \
            --disable-components --enable-libmpg123 \
            --with-pic
        "$MAKE" -j "$JOBS"
        "$MAKE" install
    )
}

build_lame() {
    local sSrc sBuild
    sSrc=$(unpack lame)
    sBuild=$(build_dir lame)
    (
        cd "$sBuild"
        # The released LAME 3.101 sources pass UCS-2 strings (unsigned short
        # const*) into helpers declared as char const* - see id3tag.c. GCC 14
        # promotes -Wincompatible-pointer-types from a warning to an error in
        # C, so the pinned tarball stopped compiling out of the box. The
        # mismatches sit in ID3v2 tag paths Hydrogen never calls and predate
        # the toolchain by years; downgrade them back to the warnings every
        # earlier LAME build had instead of patching third-party sources.
        # (The macOS script builds the same tarball with clang, which still
        # accepts these casts.)
        "$sSrc/configure" --prefix="$DEPS_DIR" \
            --enable-static --disable-shared \
            --disable-frontend --disable-gtktest --disable-decoder \
            --with-pic \
            CFLAGS="$CFLAGS -Wno-error=incompatible-pointer-types"
        "$MAKE" -j "$JOBS"
        "$MAKE" install
    )
}

build_libsndfile() {
    local sSrc sBuild
    sSrc=$(unpack libsndfile)
    sBuild=$(build_dir libsndfile)
    # External libs (flac/ogg/vorbis/opus/mpg123) are our static builds, found
    # via PKG_CONFIG_LIBDIR. Speex and SQLite3 are neither built nor needed.
    # No FLAC__NO_DLL here: that define only switches the __declspec(dllimport)
    # decorations of FLAC's export.h off - a Windows-only mechanism the Windows
    # script has to work around. On Linux the static libFLAC.a exports plain
    # FLAC__* symbols as-is.
    cmake_deps "$sSrc" "$sBuild" \
        -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_REGTEST=OFF \
        -DENABLE_CPACK=OFF -DENABLE_EXTERNAL_LIBS=ON -DENABLE_MPEG=ON \
        -DINSTALL_MANPAGES=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Speex=ON \
        -DCMAKE_DISABLE_FIND_PACKAGE_SQLite3=ON
}

build_libarchive() {
    local sSrc sBuild
    sSrc=$(unpack libarchive)
    sBuild=$(build_dir libarchive)
    # Drumkits are gzip compressed tarballs (zip is handled natively). zlib is
    # our own static build. bzip2 and iconv are not needed for gzip/zip
    # drumkits - hydrogen's Archive.cpp handles entry-name encoding itself -
    # and staying off keeps the distribution's libbz2 out of the closure.
    # Unlike on Windows, no POSIX_REGEX_LIB override is needed: glibc's
    # regcomp satisfies libarchive's AUTO probing without an extra library.
    # Everything else is not needed by Hydrogen.
    cmake_deps "$sSrc" "$sBuild" \
        -DENABLE_TAR=OFF -DENABLE_CPIO=OFF -DENABLE_CAT=OFF \
        -DENABLE_UNZIP=OFF -DENABLE_TEST=OFF \
        -DENABLE_ZLIB=ON -DENABLE_BZip2=OFF -DENABLE_ICONV=OFF \
        -DENABLE_OPENSSL=OFF -DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF \
        -DENABLE_LIBB2=OFF -DENABLE_LZ4=OFF -DENABLE_LZO=OFF \
        -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF -DENABLE_LIBXML2=OFF \
        -DENABLE_EXPAT=OFF -DENABLE_PCREPOSIX=OFF \
        -DENABLE_PCRE2POSIX=OFF
    # No LIBARCHIVE_STATIC define needed: that switches the
    # __declspec(dllimport) declarations of archive.h off - a Windows-only
    # mechanism. On Linux the .pc file is all a static consumer needs.
}

build_rubberband() {
    local sSrc sBuild
    sSrc=$(unpack rubberband)
    sBuild=$(build_dir rubberband)
    # The single-file build does not require meson. Without
    # HAVE_VDSP/HAVE_IPP/HAVE_FFTW3 the single file falls back to its
    # built-in FFT; the math functions it calls live in libm, which a
    # static consumer has to pull in explicitly (Libs.private). -fPIC: see
    # the note in cmake_deps.
    $CXX $CXXFLAGS -fPIC -std=c++14 -DNDEBUG -I"$sSrc" \
        -c "$sSrc/single/RubberBandSingle.cpp" -o "$sBuild/RubberBandSingle.o"
    mkdir -p "$DEPS_DIR/lib/pkgconfig" "$DEPS_DIR/include/rubberband"
    rm -f "$DEPS_DIR/lib/librubberband.a"
    ar rcs "$DEPS_DIR/lib/librubberband.a" "$sBuild/RubberBandSingle.o"
    cp "$sSrc"/rubberband/*.h "$DEPS_DIR/include/rubberband/"
    cat > "$DEPS_DIR/lib/pkgconfig/rubberband.pc" <<EOF
prefix=$DEPS_DIR
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: rubberband
Version: $(source_field rubberband 2)
Description: Audio time-stretching and pitch-shifting library
Libs: -L\${libdir} -lrubberband
Libs.private: -lm
Cflags: -I\${includedir}
EOF
}

build_cppunit() {
    local sSrc sBuild
    sSrc=$(unpack cppunit)
    sBuild=$(build_dir cppunit)
    (
        cd "$sBuild"
        # --with-pic: see the note in cmake_deps. CppUnit is only linked into
        # the test binary, but keeping every archive in <deps-dir>
        # position-independent removes the exception someone would have to
        # remember when a second consumer shows up.
        "$sSrc/configure" --prefix="$DEPS_DIR" \
            --enable-static --disable-shared --with-pic \
            --disable-doxygen --disable-html-docs --disable-werror
        "$MAKE" -j "$JOBS"
        "$MAKE" install
    )
}

# Order matters: later libraries are built against the earlier ones.
# zlib first - libarchive needs it.
LIBRARIES="zlib libogg libvorbis flac opus mpg123 lame libsndfile libarchive rubberband cppunit"

################################################################################
# Qt

# The subshell body keeps the environment lift below from leaking back
# into the dependency builds, which run with the isolation set in main.
build_qt() (
    # All Qt stages - qtbase's configure as well as the
    # qt-configure-module runs - must see the system pkg-config
    # database (see the -no-pkg-config note below), and their bundled
    # 3rd-party libraries must not compile against the headers of the
    # deps prefix. The module configures re-evaluate the Gui
    # dependencies, so they need the same lift as qtbase.
    unset PKG_CONFIG_LIBDIR PKG_CONFIG_PATH CPPFLAGS LDFLAGS

    local sCommon=(
        -DCMAKE_IGNORE_PREFIX_PATH="$IGNORED_PREFIXES"
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="$IGNORED_PREFIXES"
        # qttools' configure.cmake probes for libclang unconditionally:
        # qt_find_package(WrapLibClang) runs while the feature conditions
        # are evaluated, so `-no-feature-clang` can not prevent it. A
        # distribution llvm/clang development package may ship a broken
        # ClangConfig.cmake that makes find_package() fail hard (Ubuntu's
        # llvm-17-dev references libclangBasic.a, which it does not
        # install). CMAKE_DISABLE_FIND_PACKAGE_Clang short-circuits the
        # probe; the clang-based tools are off via -no-feature-qdoc and
        # -no-feature-clang anyway.
        -DCMAKE_DISABLE_FIND_PACKAGE_Clang=TRUE
    )
    local sSrc sBuild

    # A qtbase stamp alone is not trusted: every later stage configures
    # through the wrappers in $QT_DIR/bin, and only a successful install
    # puts them there. A premature stamp (e.g. an aborted or skipped
    # `cmake --install`) would otherwise fail much later with a confusing
    # "No such file or directory" in the qtsvg stage.
    if ! is_done qtbase || [ ! -f "$QT_DIR/bin/qt-configure-module" ]; then
        log "Building qtbase $QT_VERSION (static, $QT_NAMESPACE)"
        # Start from scratch: a previous Qt (e.g. using another namespace)
        # must not leave files behind. The modules built on top of it have to
        # be rebuilt as well.
        rm -rf "$QT_DIR"
        rm -f "$STAMP_DIR"/qtsvg-* "$STAMP_DIR"/qttools-*
        sSrc=$(unpack qtbase)
        sBuild=$(build_dir qtbase)
        # Differences from macos/build_universal_deps.sh and
        # windows/build_static_deps.sh:
        # - no `-no-pkg-config`: the xcb platform plugin links the X11
        #   client stack of the build machine, and xkbcommon-x11 is only
        #   discoverable through pkg-config. The pkg-config isolation set
        #   in main is therefore lifted for the Qt stages (unset at the
        #   top of build_qt); everything they may see is either that
        #   stack or pinned by the flags here.
        # - no `-qt-freetype`: fontconfig is CONDITIONed on
        #   QT_FEATURE_system_freetype (src/gui/configure.cmake), so the
        #   bundled freetype would silently disable it and the editor
        #   would lose its fonts. `-system-freetype` pins the deliberate
        #   exception instead - freetype joins the X11 client stack. (The
        #   value must ride along as a prefix: Qt's configure parser
        #   accepts no space-separated values for enum options - it
        #   substitutes `yes` and rejects that.)
        # - the hermeticity set (`-no-glib`, `-no-journald`,
        #   `-no-libudev`, `-no-libinput`, `-no-evdev`, `-no-tslib`,
        #   `-opengl no`, `-no-vulkan`, `-qt-doubleconversion`,
        #   `-qt-libb2`, `-qt-libmd4c`, `-no-feature-brotli`): the other
        #   two builds isolate their whole build prefix (macOS via
        #   CPPFLAGS/LDFLAGS, Windows via CMAKE_IGNORE_PREFIX_PATH on the
        #   MSYS2 prefix). On Linux /usr must stay visible for the X11
        #   stack, so every *other* library Qt could pick up from the
        #   distribution is turned off explicitly instead. glib and
        #   journald would otherwise end up in the bundles' DT_NEEDED on
        #   desktop build machines and make them unloadable on headless
        #   ones; the evdev/libinput stack and OpenGL/Vulkan link
        #   desktop-only libraries whenever their development packages
        #   happen to be installed; and doubleconversion/libb2/md4c/brotli
        #   are the optional 3rd-party libraries qtbase probes for -
        #   bundled where it ships a copy, off where it does not (libb2
        #   and brotli, whose features then degrade on their own:
        #   QCryptographicHash compiles the BLAKE2 variants out,
        #   QtNetwork does not advertise brotli decompression).
        # - `-no-warnings-are-errors` + patches/qtbase-6.8.5-init-target-
        #   werror.patch: the same GCC 16 -Wsfinae-incomplete fix as on
        #   Windows (see the patch description); current distributions
        #   ship GCC 14-16. macOS builds with Apple clang and needs
        #   neither.
        # - no `-static-runtime`: Windows-only (glibc has no static form
        #   worth targeting; the bundles stay dynamic against libc like
        #   every other Linux application).
        # - no `-- CMAKE_OSX_*` values: single native target.
        (
            cd "$sBuild"
            "$sSrc/configure" -static -release \
                -qtnamespace "$QT_NAMESPACE" -prefix "$QT_DIR" \
                -nomake examples -nomake tests \
                -qt-zlib -qt-libpng -qt-libjpeg -qt-pcre -qt-harfbuzz \
                -system-freetype \
                -qt-doubleconversion -qt-libb2 -qt-libmd4c \
                -no-feature-brotli \
                -no-zstd -no-dbus -no-openssl -no-icu \
                -no-glib -no-journald -no-libudev \
                -no-libinput -no-evdev -no-tslib \
                -opengl no -no-vulkan \
                -no-warnings-are-errors \
                -- "${sCommon[@]}"
            cmake --build . --parallel "$JOBS"
            cmake --install .
        )
        mark_done qtbase
    fi

    if ! is_done qtsvg; then
        log "Building qtsvg $QT_VERSION"
        sSrc=$(unpack qtsvg)
        sBuild=$(build_dir qtsvg)
        (
            cd "$sBuild"
            "$QT_DIR/bin/qt-configure-module" "$sSrc" -- "${sCommon[@]}"
            cmake --build . --parallel "$JOBS"
            cmake --install .
        )
        mark_done qtsvg
    fi

    if ! is_done qttools; then
        log "Building qttools $QT_VERSION"
        sSrc=$(unpack qttools)
        sBuild=$(build_dir qttools)
        # Hydrogen only needs the Linguist tools (lrelease, lupdate).
        (
            cd "$sBuild"
            "$QT_DIR/bin/qt-configure-module" "$sSrc" \
                -no-feature-assistant -no-feature-designer \
                -no-feature-distancefieldgenerator -no-feature-kmap2qmap \
                -no-feature-pixeltool -no-feature-qdbus -no-feature-qdoc \
                -no-feature-qev -no-feature-qtattributionsscanner \
                -no-feature-qtdiag -no-feature-qtplugininfo \
                -no-feature-clang \
                -- "${sCommon[@]}"
            cmake --build . --parallel "$JOBS"
            cmake --install .
        )
        mark_done qttools
    fi
)

################################################################################
# Main

echo "Prerequisites (install once, with your distribution's package manager):"
echo "    GCC toolchain (gcc, g++), make, cmake (>= 3.23), pkg-config, patch,"
echo "    and the X11 client development packages. On Debian/Ubuntu:"
echo "    libxcb*-dev libxkbcommon-dev libxkbcommon-x11-dev"
echo "    libfontconfig1-dev libfreetype-dev"

PKG_CONFIG=$(command -v pkg-config || command -v pkgconf || true)
if [ -z "$PKG_CONFIG" ]; then
    echo "error: pkg-config is required" >&2
    exit 1
fi
MAKE=$(command -v make || true)
if [ -z "$MAKE" ]; then
    echo "error: make is required" >&2
    exit 1
fi
for sTool in gcc g++ cmake tar curl sha256sum patch; do
    if ! command -v "$sTool" > /dev/null; then
        echo "error: $sTool is required" >&2
        exit 1
    fi
done

# The X11 client stack Qt links against is the one thing taken from the
# distribution (see the header comment). Prove the development packages are
# in place before anything is built: Qt's configure would fail much later,
# after the sources have been downloaded, with a less actionable message.
# The xcb entries are the full component set the xcb platform plugin links
# (src/plugins/platforms/xcb/CMakeLists.txt of Qt 6.8.5); xcb-xinput is
# deliberately absent because Qt falls back to its bundled copy.
for sModule in xcb xcb-cursor xcb-icccm xcb-util xcb-image xcb-keysyms \
        xcb-randr xcb-render xcb-renderutil xcb-shape xcb-shm xcb-sync \
        xcb-xfixes xcb-xkb xkbcommon xkbcommon-x11 fontconfig freetype2; do
    if ! "$PKG_CONFIG" --exists "$sModule"; then
        echo "error: pkg-config module '$sModule' not found" >&2
        echo "       Install the X11 client development packages, e.g. on" >&2
        echo "       Debian/Ubuntu: libxcb*-dev libxkbcommon-dev" >&2
        echo "       libxkbcommon-x11-dev libfontconfig1-dev libfreetype-dev" >&2
        exit 1
    fi
done

# Every source tarball is fetched over https, so prove curl can reach the
# Qt mirror before anything is built.
if ! curl -fsS -o /dev/null --max-time 20 "$QT_URL/"; then
    echo "error: curl can not reach $QT_URL/" >&2
    exit 1
fi

# Flags from the calling environment would leak into every build.
unset CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH LIBRARY_PATH
unset PKG_CONFIG_PATH PKG_CONFIG_LIBDIR

# Native toolchain (also used directly by rubberband's single-file build).
export CC="gcc"
export CXX="g++"

# Build environment for the native target. Only <deps-dir> is searched by
# pkg-config; the X11 client stack is not consumed through it (the Qt
# stages re-open the system database, see build_qt).
export CFLAGS="-O2"
export CXXFLAGS="$CFLAGS"
export CPPFLAGS="-I$DEPS_DIR/include"
export LDFLAGS="-L$DEPS_DIR/lib"
export PKG_CONFIG_LIBDIR="$DEPS_DIR/lib/pkgconfig"

echo "Sources:      $SOURCE_DIR"
echo "Dependencies: $DEPS_DIR"
echo "Toolchain:    $(gcc -dumpmachine)"
echo "Jobs:         $JOBS"

for sLib in $LIBRARIES; do
    if is_done "$sLib"; then
        continue
    fi
    log "Building $sLib $(source_field "$sLib" 2)"
    "build_$sLib"
    mark_done "$sLib"
done

build_qt

log "Done"
echo "Qt:        $QT_DIR"
echo "Libraries: $DEPS_DIR"
