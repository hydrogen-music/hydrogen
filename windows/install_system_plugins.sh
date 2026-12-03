#!/usr/bin/env bash
# Deploy the Windows plugin artifacts of a static-Qt build into the per-user
# plugin directories of the current user, so hosts scanning the standard
# locations pick up a fresh local build without any admin rights.
#
# Usage:
#   install_system_plugins.sh <install-prefix>
#
#   install-prefix  Prefix `just windows-plugin-install` installed into
#                   (WIN_PREFIX). The bundles are copied out of it; the
#                   prefix itself stays untouched for packaging.
#
# Targets (per-user only by design - the machine-wide C:\Program Files\
# Common Files dirs are what the release zips' READMEs point end users
# at, see windows/package_plugins.sh):
#   CLAP  %LOCALAPPDATA%\Programs\Common\CLAP\Hydrogen.clap
#   VST3  %LOCALAPPDATA%\Programs\Common\VST3\Hydrogen.vst3\
#   LV2   %APPDATA%\LV2\hydrogen.lv2\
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
# along with this program; if not, see https://www.gnu.org/licenses/

set -euo pipefail

usage='usage: install_system_plugins.sh <install-prefix>'
if [ "$#" -ne 1 ]; then
    echo "$usage" >&2
    exit 2
fi

PREFIX="${1%/}"

# The three bundles of the flat Windows install prefix - the same artifact
# set windows/package_plugins.sh packs into the release zips.
aMissing=()
[ -f "$PREFIX/clap/Hydrogen.clap" ] || aMissing+=("$PREFIX/clap/Hydrogen.clap")
[ -d "$PREFIX/lv2/hydrogen.lv2" ] || aMissing+=("$PREFIX/lv2/hydrogen.lv2")
[ -d "$PREFIX/vst3/Hydrogen.vst3" ] || aMissing+=("$PREFIX/vst3/Hydrogen.vst3")
if [ "${#aMissing[@]}" -gt 0 ]; then
    echo "error: missing plugin artifacts:" >&2
    for sItem in "${aMissing[@]}"; do
        echo "       $sItem" >&2
    done
    echo "       run 'just windows-plugin-build' first" >&2
    exit 1
fi

# Per-user target directories, from the regular Windows environment
# variables. cygpath normalizes them to MSYS paths when available; plain
# MSYS tools also cope with the mixed Windows form (the same defensive
# conversion as in windows/package_plugins.sh).
if [ -z "${LOCALAPPDATA:-}" ] || [ -z "${APPDATA:-}" ]; then
    echo "error: LOCALAPPDATA/APPDATA are not set - this needs a regular Windows user shell" >&2
    exit 1
fi
if command -v cygpath > /dev/null; then
    sLocalDir=$(cygpath -u "$LOCALAPPDATA")
    sRoamingDir=$(cygpath -u "$APPDATA")
else
    sLocalDir="$LOCALAPPDATA"
    sRoamingDir="$APPDATA"
fi
sClapDir="$sLocalDir/Programs/Common/CLAP"
sVst3Dir="$sLocalDir/Programs/Common/VST3"
sLv2Dir="$sRoamingDir/LV2"

# Remove-then-copy for the bundle folders so a redeploy never leaves stale
# files of a previous build behind; the single .clap file is overwritten
# in place.
mkdir -p "$sClapDir" "$sVst3Dir" "$sLv2Dir"
cp -f "$PREFIX/clap/Hydrogen.clap" "$sClapDir/Hydrogen.clap"
rm -rf "$sVst3Dir/Hydrogen.vst3"
cp -R "$PREFIX/vst3/Hydrogen.vst3" "$sVst3Dir/Hydrogen.vst3"
rm -rf "$sLv2Dir/hydrogen.lv2"
cp -R "$PREFIX/lv2/hydrogen.lv2" "$sLv2Dir/hydrogen.lv2"

echo "Deployed plugins into the per-user directories:"
echo "    CLAP: $sClapDir"
echo "    VST3: $sVst3Dir"
echo "    LV2:  $sLv2Dir"
