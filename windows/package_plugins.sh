#!/usr/bin/env bash
# Package the Windows plugin artifacts of a static-Qt build as three separate
# zip files - one per format - so users only download the one their host needs.
#
# Usage:
#   package_plugins.sh <install-prefix> <out-dir> <version>
#
#   install-prefix  Prefix `just windows-plugin-install` installed into. On
#                   Windows this is flat (CMakeLists.txt:274-278): the bundles
#                   live in <prefix>/{clap,lv2,vst3}, next to hydrogen.exe.
#   out-dir         Folder the zips are written to (created if missing).
#   version         Version string used in the archive names and READMEs.
#
# Requires powershell.exe for the actual zip compression (available on every
# supported Windows release); there is deliberately no fallback to another
# archiver.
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

usage='usage: package_plugins.sh <install-prefix> <out-dir> <version>'
if [ "$#" -ne 3 ]; then
    echo "$usage" >&2
    exit 2
fi

PREFIX="${1%/}"
OUT_DIR="${2%/}"
VERSION="$3"

# Qt version embedded in the bundles. Keep in sync with QT_VERSION in
# windows/build_static_deps.sh.
QT_VERSION="6.8.5"

if ! command -v powershell.exe > /dev/null; then
    echo "error: powershell.exe is required to create the zip archives" >&2
    exit 1
fi

# The three bundles of the flat Windows install prefix. Note that the VST3
# artifact is a folder on Windows as well (clap-wrapper WINDOWS_FOLDER_VST3).
aMissing=()
[ -f "$PREFIX/clap/Hydrogen.clap" ] || aMissing+=("$PREFIX/clap/Hydrogen.clap")
[ -d "$PREFIX/lv2/hydrogen.lv2" ] || aMissing+=("$PREFIX/lv2/hydrogen.lv2")
[ -d "$PREFIX/vst3/Hydrogen.vst3" ] || aMissing+=("$PREFIX/vst3/Hydrogen.vst3")
if [ "${#aMissing[@]}" -gt 0 ]; then
    echo "error: missing plugin artifacts:" >&2
    for sItem in "${aMissing[@]}"; do
        echo "       $sItem" >&2
    done
    echo "       run 'just windows-plugin-install' first" >&2
    exit 1
fi

# Short, user-facing notes. Keep them in sync with
# docs/proposals/0003-hydrogen-as-an-audio-plugin.md (Windows install plan).
write_readme() {
    local sFormat="$1" sStage="$2" sTitle sInstall sPlace sHead sUnderline
    sTitle=$(echo "$sFormat" | tr '[:lower:]' '[:upper:]')
    sHead="Hydrogen $VERSION - $sTitle plugin (Windows 64-bit)"
    sUnderline=$(printf '%*s' "${#sHead}" '' | tr ' ' '=')
    case "$sFormat" in
        clap)
            sInstall='copy Hydrogen.clap into %CommonProgramFiles%\CLAP'
            sPlace='(default: C:\Program Files\Common Files\CLAP)' ;;
        lv2)
            sInstall='copy the folder hydrogen.lv2 into %APPDATA%\LV2'
            sPlace='(default: C:\Users\<you>\AppData\Roaming\LV2)' ;;
        vst3)
            sInstall='copy the folder Hydrogen.vst3 into %CommonProgramFiles%\VST3'
            sPlace='(default: C:\Program Files\Common Files\VST3)' ;;
    esac
    cat > "$sStage/README.txt" <<EOF
Hydrogen $VERSION - $sTitle plugin (Windows 64-bit)
$sUnderline

This archive contains the Hydrogen $sTitle plugin. It is statically
linked: neither Qt nor the audio libraries have to be installed separately.

Install: $sInstall
$sPlace

The plugin editor is provided by the Hydrogen application: the plugin
starts hydrogen.exe from PATH or from a sibling installation directory.
The audio engine itself runs headless inside the host, so the application
does not have to be running.

License: this bundle embeds a statically linked Qt $QT_VERSION (LGPLv3).
The corresponding sources and the build scripts are available in the
Hydrogen source repository.
EOF
}

mkdir -p "$OUT_DIR"

for sFormat in clap lv2 vst3; do
    sZip="$OUT_DIR/Hydrogen-$VERSION-win64-$sFormat.zip"
    sStage="$OUT_DIR/.staging-$sFormat"

    rm -rf "$sStage"
    rm -f "$sZip"
    mkdir -p "$sStage"

    case "$sFormat" in
        clap) cp "$PREFIX/clap/Hydrogen.clap" "$sStage/" ;;
        lv2) cp -R "$PREFIX/lv2/hydrogen.lv2" "$sStage/" ;;
        vst3) cp -R "$PREFIX/vst3/Hydrogen.vst3" "$sStage/" ;;
    esac
    write_readme "$sFormat" "$sStage"

    # powershell.exe only understands Win32 paths; cygpath converts them
    # defensively (paths contain no spaces today, but Compress-Archive is
    # quoted for them anyway).
    if command -v cygpath > /dev/null; then
        sStageWin=$(cygpath -w "$sStage")
        sZipWin=$(cygpath -w "$sZip")
    else
        sStageWin="$sStage"
        sZipWin="$sZip"
    fi

    echo "Creating ${sZip##*/}"
    if ! powershell.exe -NoProfile -NonInteractive -Command \
        "Compress-Archive -Path '${sStageWin}\\*' -DestinationPath '${sZipWin}' -Force -ErrorAction Stop"; then
        echo "error: failed to create $sZip" >&2
        exit 1
    fi
    if [ ! -s "$sZip" ]; then
        echo "error: $sZip was not created" >&2
        exit 1
    fi
    rm -rf "$sStage"
done

echo "Packaged plugins into $OUT_DIR:"
echo "    Hydrogen-$VERSION-win64-clap.zip"
echo "    Hydrogen-$VERSION-win64-lv2.zip"
echo "    Hydrogen-$VERSION-win64-vst3.zip"
