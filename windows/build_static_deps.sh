#!/usr/bin/env bash
# Build all third-party dependencies of the static-Qt Windows plugin build
# (CLAP, LV2, VST3) as static libraries.
#
# MSYS2's packages can not be used for this purpose: they are shared libraries
# built against the shared Qt of the /ucrt64 prefix. Instead, every dependency
# is built from pinned sources for x86_64 / ucrt64 with MinGW GCC. Since all of
# them end up as static libraries - including Qt - the resulting plugin DLLs
# are self-contained and do not clash with the Qt of a plugin host.
#
# This is the Windows counterpart of macos/build_universal_deps.sh. There is no
# architecture loop and no `lipo` merge: a single native target is built.
#
# - Qt is static and uses the namespace H2_<MAJOR>_<MINOR>_<PATCH> so the
#   plugins can not clash with the Qt of a plugin host.
# - zlib is built first because libarchive needs it for gzip-compressed
#   drumkit tarballs. All other libraries follow in dependency order.
#
# Usage (from an "MSYS2 UCRT64" shell):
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
# but WITHOUT ANY WARRANTY, without even the implied warranty of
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

mkdir -p "$1" "$2"
SOURCE_DIR=$(cd "$1" && pwd)
DEPS_DIR=$(cd "$2" && pwd)
JOBS="${3:-$(nproc 2>/dev/null || echo 4)}"

# Same namespace as the macOS pipeline: H2_<MAJOR>_<MINOR>_<PATCH> of the
# Hydrogen version in CMakeLists.txt.
QT_NAMESPACE=$("$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/tools/qt_namespace")

TARBALL_DIR="$SOURCE_DIR/tarballs"
SRC_DIR="$SOURCE_DIR/src"
# Single native target, so no architecture suffix in the build folder name.
BUILD_ROOT="$SOURCE_DIR/build-ucrt64"
STAMP_DIR="$DEPS_DIR/.stamps"
QT_DIR="$DEPS_DIR/qt"
PATCH_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/patches"

################################################################################
# Pinned sources: name version url sha256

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
    local sStamp="$STAMP_DIR/$sName-$(source_field "$sName" 2)-ucrt64"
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
        # curl ships with MSYS2; --retry covers flaky mirrors. Check the
        # exit status explicitly: `set -e` does not fire while this function
        # runs inside the $( ) of unpack(), and an unchecked failure would
        # cascade through mv and the checksum below with a misleading error.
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
# windows/patches/<name>-<version>-*.patch. Prints the resulting folder.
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
    # "MinGW Makefiles" (rather than Ninja/MSYS Makefiles) keeps the build in
    # native Win32 paths, like the regular Windows build does.
    #
    # Nothing may be picked up from the MSYS2 prefix either: every
    # find_library/find_path that misses in $DEPS_DIR silently falls
    # through to the toolchain's own directory (libarchive's first
    # build linked MSYS2's libregex.dll.a that way, and Qt's configure
    # found double-conversion/libb2/brotli there - see the build_qt
    # comment). Mirrors the CMAKE_IGNORE_PREFIX_PATH pair of the
    # windows-plugin-build recipe in the Justfile; the OS import libraries
    # (-lbcrypt, -lkernel32) are unaffected, the linker resolves
    # those through its own default search, not find_*().
    cmake -S "$sSrc" -B "$sBuild" -G "MinGW Makefiles" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$DEPS_DIR" \
        -DCMAKE_IGNORE_PREFIX_PATH="$(cygpath -m /ucrt64)" \
        -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="$(cygpath -m /ucrt64)" \
        -DBUILD_SHARED_LIBS=OFF \
        -DBUILD_TESTING=OFF \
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
    # Built first: libarchive's gzip support finds this static copy through
    # CMAKE_PREFIX_PATH. Examples are not needed (and would add a target that
    # links the shared build on some zlib releases).
    cmake_deps "$sSrc" "$sBuild" -DZLIB_BUILD_EXAMPLES=OFF
    # zlib's CMake build always installs both variants - the shared target
    # "zlib" (lib/libzlib.dll.a + bin/libzlib.dll) and the static
    # "zlibstatic" (lib/libzlibstatic.a); BUILD_SHARED_LIBS=OFF does not
    # change the target set. Remove the shared artifacts: CMake's
    # find_library() matches the ".dll.a" suffix as well, so while the
    # import library is present every later search (libarchive's build,
    # hydrogen's FindZLIB) resolves zlib to the DLL import instead of the
    # static archive. The first libarchive build linked exactly that way
    # (ZLIB_LIBRARY_RELEASE=...libzlib.dll.a in its CMakeCache, __imp_crc32
    # in libarchive.a), and its .pc then advertised -lzlib - the name
    # CreatePkgConfigFile.cmake derives from the file it linked, which the
    # -static hydrogen link cannot resolve. With the import library gone the
    # name list of FindZLIB reaches "zlibstatic" and stops at the archive.
    rm -f "$DEPS_DIR/lib/libzlib.dll.a" "$DEPS_DIR/bin/libzlib.dll"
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
    #
    # -DFLAC__NO_DLL: FLAC's export.h declares every FLAC_API symbol
    # __declspec(dllimport) on Windows unless FLAC__NO_DLL is defined - the
    # header's own doc block demands the define from static consumers, and
    # flac's own static build defines it, so libFLAC.a exports plain FLAC__*
    # symbols. libsndfile's cmake/FindFLAC.cmake wires a bare FLAC::FLAC
    # target from FLAC_LIBRARY/FLAC_INCLUDE_DIR without any compile
    # definition, and building a static .a never links, so the mismatch
    # stayed invisible until hydrogen's first plugin link (undefined
    # __imp_FLAC__* out of flac.c.obj against libFLAC.a). The define
    # restores plain references; flac.c is the only FLAC-header consumer
    # of the closure. No other xiph header decorates imports: ogg, vorbis,
    # opus and mpg123 compile to plain references as-is, and the only
    # other __imp_ entries in the built archive are kernel32/CRT symbols
    # the static MinGW runtime resolves by design.
    cmake_deps "$sSrc" "$sBuild" \
        -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_REGTEST=OFF \
        -DENABLE_CPACK=OFF -DENABLE_EXTERNAL_LIBS=ON -DENABLE_MPEG=ON \
        -DINSTALL_MANPAGES=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Speex=ON \
        -DCMAKE_DISABLE_FIND_PACKAGE_SQLite3=ON \
        -DCMAKE_C_FLAGS="$CFLAGS -DFLAC__NO_DLL"
}

build_libarchive() {
    local sSrc sBuild
    sSrc=$(unpack libarchive)
    sBuild=$(build_dir libarchive)
    # Drumkits are gzip compressed tarballs (zip is handled natively). zlib is
    # our own static build. bzip2 was the macOS system library and is not
    # needed for gzip/zip drumkits, so it stays off. MinGW has no iconv either;
    # hydrogen's Archive.cpp handles entry-name encoding itself. Everything
    # else is not needed by Hydrogen.
    #
    # -DPOSIX_REGEX_LIB=NONE: libarchive's regex probing cannot be satisfied
    # here and is not needed either. AUTO probes regcomp in libc (absent in
    # mingw-w64) and then links MSYS2's libregex, whose static archive is
    # only TRE's compatibility wrapper - it references tre_regcomp and
    # friends, which the archive does not contain (undefined references,
    # only the DLL import library links). When no regex works, AUTO's PCRE
    # fallback dies with "libgcc not found" - misleading wording for
    # ENABLE_LIBGCC=OFF (CMakeLists.txt:1355-1360), not an actual libgcc
    # problem. NONE matches none of the
    # AUTO|LIBC|LIBREGEX|LIBPCREPOSIX|LIBPCRE2POSIX branch guards, so all
    # probing is skipped and the .pc gains no -lregex at all. Nothing is
    # lost: no file under libarchive/ calls regcomp/regexec/re_*, and
    # config.h keeps only the unrelated HAVE_REGEX_H header define.
    # zlib needs no pin: build_zlib removed the import library, so FindZLIB
    # deterministically finds libzlibstatic.a, and the .pc then advertises
    # -lzlibstatic (CreatePkgConfigFile.cmake derives the -l name from the
    # name of the file it linked).
    cmake_deps "$sSrc" "$sBuild" \
        -DENABLE_TAR=OFF -DENABLE_CPIO=OFF -DENABLE_CAT=OFF \
        -DENABLE_UNZIP=OFF -DENABLE_TEST=OFF \
        -DENABLE_ZLIB=ON -DENABLE_BZip2=OFF -DENABLE_ICONV=OFF \
        -DENABLE_OPENSSL=OFF -DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF \
        -DENABLE_LIBB2=OFF -DENABLE_LZ4=OFF -DENABLE_LZO=OFF \
        -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF -DENABLE_LIBXML2=OFF \
        -DENABLE_EXPAT=OFF -DENABLE_WIN32_XMLLITE=OFF -DENABLE_PCREPOSIX=OFF \
        -DENABLE_PCRE2POSIX=OFF -DENABLE_LIBGCC=OFF -DENABLE_CNG=OFF \
        -DPOSIX_REGEX_LIB=NONE
    # Linking against a static libarchive requires LIBARCHIVE_STATIC on
    # Windows only (it switches the __declspec(dllimport) declarations in
    # archive.h off). Every consumer must define it at compile time; the .pc
    # file only carries the link flags. On macOS no define is needed.
}

build_rubberband() {
    local sSrc sBuild
    sSrc=$(unpack rubberband)
    sBuild=$(build_dir rubberband)
    # The single-file build does not require meson. There is no vDSP on
    # Windows: without HAVE_VDSP/HAVE_IPP/HAVE_FFTW3 the single file falls back
    # to its built-in FFT.
    $CXX $CXXFLAGS -std=c++14 -DNDEBUG -I"$sSrc" \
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
Libs.private: -lwinpthread
Cflags: -I\${includedir}
EOF
}

build_cppunit() {
    local sSrc sBuild
    sSrc=$(unpack cppunit)
    sBuild=$(build_dir cppunit)
    (
        cd "$sBuild"
        "$sSrc/configure" --prefix="$DEPS_DIR" \
            --enable-static --disable-shared \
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

build_qt() {
    local sSrc sBuild

    # A qtbase stamp alone is not trusted: every later stage configures
    # through the wrappers in $QT_DIR/bin (the POSIX variant checked
    # below is generated and installed together with the .bat ones the
    # stages call), and only a successful install puts them there. A
    # premature stamp (e.g. an aborted or skipped `cmake --install`)
    # would otherwise fail much later with a confusing "No such file or
    # directory" in the qtsvg stage.
    if ! is_done qtbase || [ ! -f "$QT_DIR/bin/qt-configure-module" ]; then
        log "Building qtbase $QT_VERSION (static, $QT_NAMESPACE)"
        # Start from scratch: a previous Qt (e.g. using another namespace)
        # must not leave files behind. The modules built on top of it have to
        # be rebuilt as well.
        rm -rf "$QT_DIR"
        rm -f "$STAMP_DIR"/qtsvg-* "$STAMP_DIR"/qttools-*
        sSrc=$(unpack qtbase)
        sBuild=$(build_dir qtbase)
        # Differences from macos/build_universal_deps.sh:
        # - `configure` (the unix shell wrapper), not configure.bat: this
        #   script runs inside an MSYS2 shell, which is what the wrapper
        #   expects.
        # - no `-no-framework`: an Apple-only switch.
        # - `-static-runtime` added: Windows-only (qtbase config_help.txt),
        #   statically links the MinGW runtime, so plugin DLLs do not need
        #   libgcc_s_seh-1.dll / libstdc++-6.dll / libwinpthread-1.dll.
        #   ucrtbase.dll has no static form and stays a system component.
        # - `-qt-libmd4c`: when an md4c package is installed in MSYS2, Qt's
        #   configure finds libmd4c in /ucrt64 and builds
        #   QTextMarkdownImporter against it. The system header is a newer
        #   md4c whose MD_DIALECT_GITHUB carries extra flags, which trips
        #   the static_assert in qtextmarkdownimporter.cpp (1068812 ==
        #   1593100) - and the shared libmd4c.dll would leak into the
        #   otherwise self-contained plugins. `-qt-libmd4c` is the enum
        #   option of src/gui/qt_cmdline.cmake (same family as -qt-zlib);
        #   it disables the system variant in configure.cmake and forces
        #   the bundled 3rdparty/md4c, which matches the dialect enum by
        #   construction. macOS has no system md4c, so its script needs no
        #   switch.
        # - `-no-warnings-are-errors` + patches/qtbase-6.8.5-init-target-
        #   werror.patch: Qt compiles the *_init object stubs generated for
        #   every static plugin with -Werror unconditionally - the flags
        #   ride on the Platform*Internal interfaces and are gated only by
        #   a per-target property that qt6_add_plugin never sets on the
        #   stubs. Release builds set the property to "skip" everywhere
        #   else, so only the stubs keep fatal warnings and the configure
        #   switch alone can not turn them off. Harmless on the compilers
        #   Qt 6.8.5 was gated against, but MSYS2's GCC 16 aborts on the
        #   stubs with its new -Wsfinae-incomplete= diagnostic
        #   (QODBCDriverPlugin_init, build target 1855/1886). The patch
        #   bakes WARNINGS_ARE_ERRORS into the gate - developer builds
        #   keep their default; our release build then turns the whole
        #   mechanism off and warnings merely print. The patched file is
        #   installed together with Qt (QtBaseGlobalTargets.cmake copies
        #   cmake/ into lib/cmake/Qt6), so qtsvg/qttools inherit the fix.
        #   macOS uses supported Apple clang and needs neither.
        # - no `-- CMAKE_OSX_*` values: single native arch, and the
        #   CPPFLAGS/LDFLAGS/PKG_CONFIG isolation set in main already keeps
        #   foreign headers and libraries out. The one `--` block below is
        #   Windows-only.
        # - `cygpath -m` prefix: MSYS2 auto-converts POSIX paths in command
        #   line arguments (that is why the deps landed correctly), but
        #   `-prefix` reaches cmake through config.opt - file contents are
        #   never converted. The native cmake then reads the leading slash
        #   of /c/Users/... as drive-relative and silently installs the
        #   whole tree into a phantom C:\c\Users\...\h2-win-static\qt. The
        #   mixed form (C:/...) is valid for both the sh wrapper and
        #   native cmake. macOS paths resolve identically everywhere.
        # - `-- -DQT_GENERATE_WRAPPER_SCRIPTS_FOR_ALL_HOSTS=ON`: the MSYS2
        #   cmake is a native Windows program, so CMAKE_HOST_UNIX is not
        #   set and Qt otherwise generates only the .bat wrapper scripts
        #   (QtWrapperScriptHelpers.cmake). This makes Qt generate and
        #   install the POSIX variants alongside them: the qtbase
        #   sentinel below is one, and they allow driving module builds
        #   from an MSYS2 shell by hand (the qtsvg/qttools stages call
        #   the .bat ones - see the comment at the qtsvg stage). The
        #   cache variable must travel behind `--`, where Qt's configure
        #   passes everything to cmake verbatim (the same route the
        #   macOS script uses for CMAKE_OSX_*): in the wrapper position
        #   Qt classifies an unknown `-D` as a preprocessor define - the
        #   first run recorded
        #   QT_EXTRA_DEFINES=QT_GENERATE_WRAPPER_SCRIPTS_FOR_ALL_HOSTS=ON
        #   in the cache and installed only the .bat wrappers. macOS is
        #   a unix host and needs no switch.
        # - `-- -DCMAKE_IGNORE_PREFIX_PATH/-DCMAKE_SYSTEM_IGNORE_PREFIX_PATH`:
        #   the deps prefix is the only thing Qt's configure may see. CMake
        #   searches the MSYS2 toolchain prefix implicitly, and every system
        #   package found there silently wins over the bundled copy: with
        #   INPUT_* left "undefined" the first build recorded
        #   FEATURE_system_doubleconversion=ON (via /ucrt64/lib/cmake/
        #   double-conversion), FEATURE_system_libb2=ON,
        #   FEATURE_brotli=ON and FEATURE_vulkan=ON (via find_library /
        #   find_path in /ucrt64), and libQt6Core.a/libQt6Network.a
        #   exported undefined double_conversion::/blake2*/BrotliDecoder*
        #   symbols - the isolated plugin configure then died on the
        #   exported WrapSystemDoubleConversion dependency. This is the
        #   same leak -qt-libmd4c fixes for one package; hiding /ucrt64
        #   fixes it for every current and future one. Every leaked
        #   feature then degrades on its own: doubleconversion compiles
        #   the bundled src/3rdparty/double-conversion sources into Core
        #   (corelib/CMakeLists.txt gates them on "doubleconversion AND
        #   NOT system_doubleconversion"); brotli and vulkan simply turn
        #   off (their features are CONDITION Wrap*_FOUND); and libb2
        #   turns off together with the only code using it - qtbase 6.8.5
        #   ships no bundled libb2, so QCryptographicHash compiles the
        #   BLAKE2 variants out (single gate: qcryptographichash.cpp
        #   "QT_CONFIG(system_libb2)") and nothing else in the closure
        #   calls blake2. The -l flags for OS import libraries are
        #   unaffected: the linker resolves those through its own
        #   default search, not find_*(). macOS isolates via
        #   CPPFLAGS/LDFLAGS/PKG_CONFIG in main instead.
        # - patches: only the -init-target-werror one above;
        #   macos/patches/qtbase-6.8.5-qyieldcpu.patch fixes an arm64-clang
        #   issue that x86_64 GCC does not have. Do not port it.
        (
            cd "$sBuild"
            "$sSrc/configure" -static -release -qtnamespace "$QT_NAMESPACE" \
                -prefix "$(cygpath -m "$QT_DIR")" \
                -nomake examples -nomake tests \
                -qt-zlib -qt-libpng -qt-libjpeg -qt-pcre -qt-harfbuzz \
                -qt-freetype -no-zstd -no-dbus -no-openssl -no-icu \
                -no-pkg-config -static-runtime \
                -qt-libmd4c \
                -no-warnings-are-errors \
                -- -DQT_GENERATE_WRAPPER_SCRIPTS_FOR_ALL_HOSTS=ON \
                   -DCMAKE_IGNORE_PREFIX_PATH="$(cygpath -m /ucrt64)" \
                   -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH="$(cygpath -m /ucrt64)"
            cmake --build . --parallel "$JOBS"
            cmake --install .
        )
        mark_done qtbase
    fi

    if ! is_done qtsvg; then
        log "Building qtsvg $QT_VERSION"
        sSrc=$(unpack qtsvg)
        sBuild=$(build_dir qtsvg)
        # The .bat wrapper, not the POSIX one: the module configure
        # re-execs itself via cmake's execute_process
        # (-DCMAKE_COMMAND=.../qt-cmake-private), and the native
        # Windows cmake can only spawn .bat wrappers there; a sh
        # script dies with "inappropriate file type or format". The
        # whole chain then stays native (cmd -> cmake ->
        # execute_process -> .bat -> cmake). The source dir goes in
        # mixed Windows form (cygpath -m): it ends up in config.opt
        # file contents and -DMODULE_ROOT, where MSYS2's argument
        # conversion does not reach; the .bat itself normalizes the
        # slashes. macOS drives the POSIX wrappers natively.
        (
            cd "$sBuild"
            "$QT_DIR/bin/qt-configure-module.bat" "$(cygpath -m "$sSrc")"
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
            "$QT_DIR/bin/qt-configure-module.bat" "$(cygpath -m "$sSrc")" \
                -no-feature-assistant -no-feature-designer \
                -no-feature-distancefieldgenerator -no-feature-kmap2qmap \
                -no-feature-pixeltool -no-feature-qdbus -no-feature-qdoc \
                -no-feature-qev -no-feature-qtattributionsscanner \
                -no-feature-qtdiag -no-feature-qtplugininfo \
                -no-feature-clang
            cmake --build . --parallel "$JOBS"
            cmake --install .
        )
        mark_done qttools
    fi
}

################################################################################
# Main

echo "Prerequisites (install once, in an MSYS2 UCRT64 shell):"
echo "    pacman -S mingw-w64-ucrt-x86_64-{toolchain,make,cmake,pkgconf}"
echo "    base-devel (msys) provides the POSIX tools the autotools configure"
echo "    scripts need and is part of a default MSYS2 install."
echo "    Qt's configure uses ninja and python3 when available"
echo "    (mingw-w64-ucrt-x86_64-ninja); it falls back to mingw32-make."

PKG_CONFIG=$(command -v pkg-config || command -v pkgconf || true)
if [ -z "$PKG_CONFIG" ]; then
    echo "error: pkg-config is required (pacman -S mingw-w64-ucrt-x86_64-pkgconf)" >&2
    exit 1
fi
# The -make package provides mingw32-make.exe (not make.exe). The msys `make`
# works just as well for both autotools and the MinGW Makefiles generator.
MAKE=$(command -v make || command -v mingw32-make || true)
if [ -z "$MAKE" ]; then
    echo "error: make is required (pacman -S mingw-w64-ucrt-x86_64-make)" >&2
    exit 1
fi
for sTool in gcc g++ cmake tar curl sha256sum; do
    if ! command -v "$sTool" > /dev/null; then
        echo "error: $sTool is required" >&2
        if [ "$sTool" = "gcc" ] || [ "$sTool" = "g++" ]; then
            echo "       Start an 'MSYS2 UCRT64' shell first (C:\\msys64\\ucrt64.exe)" >&2
            echo "       and install the toolchain: pacman -S mingw-w64-ucrt-x86_64-toolchain" >&2
        fi
        exit 1
    fi
done

# Every source tarball is fetched over https, so prove curl can reach the
# Qt mirror before anything is built: a broken MSYS2 CA trust store (an
# empty ucrt64 ca-bundle.crt, e.g. after an interrupted update) fails every
# download with curl error 77. The hint names the repair.
if ! curl -fsS -o /dev/null --max-time 20 "$QT_URL/"; then
    echo "error: curl can not reach $QT_URL/" >&2
    echo "       If curl reported an error mentioning ca-bundle.crt above," >&2
    echo "       the MSYS2 CA trust store is broken. Repair it with" >&2
    echo "       'pacman -S mingw-w64-ucrt-x86_64-ca-certificates' (answer y" >&2
    echo "       to the reinstall prompt) and re-run this recipe." >&2
    exit 1
fi

# Flags from the calling environment would leak into every build.
unset CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH LIBRARY_PATH
unset PKG_CONFIG_PATH PKG_CONFIG_LIBDIR

# Native toolchain (also used directly by rubberband's single-file build).
export CC="gcc"
export CXX="g++"

# Build environment for the native target. MSYS2's UCRT64 shell exports
# PKG_CONFIG_PATH pointing at the shared /ucrt64 system prefix - that must
# never leak in, or the static build would link against MSYS2's shared
# libraries. Only <deps-dir> is searched.
export CFLAGS="-O2"
export CXXFLAGS="$CFLAGS"
export CPPFLAGS="-I$DEPS_DIR/include"
export LDFLAGS="-L$DEPS_DIR/lib -static"
export PKG_CONFIG_LIBDIR="$DEPS_DIR/lib/pkgconfig"

echo "Sources:      $SOURCE_DIR"
echo "Dependencies: $DEPS_DIR"
echo "Toolchain:    ucrt64 ($(gcc -dumpmachine))"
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
