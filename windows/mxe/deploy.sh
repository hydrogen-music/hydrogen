#!/usr/bin/env bash
# Copy a staged MXE build (`just mxe-build`) onto a Windows machine via SSH
# and put it in place, so a slow Windows machine can test builds compiled
# elsewhere. Driven by `just mxe-deploy`. Runs on the host, not inside the
# MXE image.
#
# Usage:
#   deploy.sh <host> <prefix>
#
#   host    SSH destination of the Windows machine ([user@]host or an alias
#           of ~/.ssh/config). It has to run the OpenSSH server shipped with
#           Windows, using its default shell (cmd.exe), and accept key based
#           login.
#   prefix  Staging folder of `just mxe-build`
#
# Destinations (per user, no admin rights required):
#
#   %LOCALAPPDATA%\Programs\Hydrogen\     hydrogen.exe, h2cli.exe,
#                                         h2player.exe, data\
#   %LOCALAPPDATA%\Programs\Common\CLAP\  Hydrogen.clap
#   %LOCALAPPDATA%\Programs\Common\VST3\  Hydrogen.vst3
#   %APPDATA%\LV2\                        hydrogen.lv2
#
# The plugins find the editor in the first folder - one of the installed
# locations they search - and the shipped data next to it (ADR 0039). The
# plugin folders are the ones `just windows-plugin-install` deploys to.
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

usage='usage: deploy.sh <host> <prefix>'
if [ "$#" -ne 2 ]; then
    echo "$usage" >&2
    exit 2
fi
HOST="$1"
PREFIX="${2%/}"

if [ -z "$HOST" ]; then
    echo "error: no Windows host given - set MXE_DEPLOY_HOST (e.g. MXE_DEPLOY_HOST=user@laptop)" >&2
    exit 2
fi

aMissing=()
for sItem in hydrogen.exe h2cli.exe h2player.exe data clap/Hydrogen.clap \
             vst3/Hydrogen.vst3 lv2/hydrogen.lv2; do
    [ -e "$PREFIX/$sItem" ] || aMissing+=("$PREFIX/$sItem")
done
if [ "${#aMissing[@]}" -gt 0 ]; then
    echo "error: missing build artifacts:" >&2
    printf '       %s\n' "${aMissing[@]}" >&2
    echo "       run 'just mxe-build' first" >&2
    exit 1
fi

EDITOR_DIR='%LOCALAPPDATA%\Programs\Hydrogen'
CLAP_DIR='%LOCALAPPDATA%\Programs\Common\CLAP'
VST3_DIR='%LOCALAPPDATA%\Programs\Common\VST3'
LV2_DIR='%APPDATA%\LV2'

# Never ask for a password or a host key: a hanging prompt inside a recipe is
# worse than a clear error.
remote() {
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$HOST" "$1"
}

# The remote commands are cmd.exe syntax (%VAR% expansion, `if exist`). With
# PowerShell configured as the default shell of the SSH server, %OS% would be
# printed verbatim instead.
echo "Connecting to $HOST"
if ! sOs=$(remote 'echo %OS%'); then
    echo "error: can not log into $HOST via SSH (key based login required)" >&2
    exit 1
fi
sOs=$(echo "$sOs" | tr -d '\r')
if [ "$sOs" != "Windows_NT" ]; then
    echo "error: $HOST does not run cmd.exe as its SSH shell (got '$sOs')" >&2
    echo "       The default shell of the Windows OpenSSH server is required." >&2
    exit 1
fi

# Windows locks loaded executables and DLLs, so replacing them fails halfway
# while they run. The editor can be detected reliably. A DAW holding one of
# the plugins can not be identified by name; replacing its bundle fails
# below instead.
sRunning=$(remote 'tasklist /NH /FO CSV' | tr -d '\r' |
               grep -i -o -E '^"(hydrogen|h2cli|h2player)\.exe"' | sort -u || true)
if [ -n "$sRunning" ]; then
    echo "error: Hydrogen is running on $HOST: $(echo $sRunning | tr -d '"')" >&2
    echo "       Close it (and any DAW using the plugins) and try again." >&2
    exit 1
fi

# Removes $1 (file or folder) on the remote side, failing if it is still
# there afterwards, e.g. because a DAW has the plugin loaded.
remove_remote() {
    local sPath="$1"
    if ! remote "(if exist \"$sPath\\*\" (rmdir /s /q \"$sPath\") else if exist \"$sPath\" (del /f /q \"$sPath\")) & if exist \"$sPath\" (exit 1)"; then
        echo "error: can not remove $sPath on $HOST - is it in use (e.g. loaded by a DAW)?" >&2
        exit 1
    fi
}

# Copies the items $3... of local folder $1 into the remote folder $2.
# COPYFILE_DISABLE keeps the tar of macOS from adding ._* resource files.
copy_to_remote() {
    local sLocalDir="$1" sRemoteDir="$2"
    shift 2
    remote "if not exist \"$sRemoteDir\" mkdir \"$sRemoteDir\""
    COPYFILE_DISABLE=1 tar -C "$sLocalDir" -cf - "$@" |
        remote "tar -xf - -C \"$sRemoteDir\""
}

# The editor folder is replaced as a whole, so files removed from data/ in
# the meantime do not survive. The single .clap file is overwritten.
echo "Deploying the editor into $EDITOR_DIR"
remove_remote "$EDITOR_DIR"
copy_to_remote "$PREFIX" "$EDITOR_DIR" hydrogen.exe h2cli.exe h2player.exe data

echo "Deploying the CLAP plugin into $CLAP_DIR"
remove_remote "$CLAP_DIR\\Hydrogen.clap"
copy_to_remote "$PREFIX/clap" "$CLAP_DIR" Hydrogen.clap

echo "Deploying the VST3 plugin into $VST3_DIR"
remove_remote "$VST3_DIR\\Hydrogen.vst3"
copy_to_remote "$PREFIX/vst3" "$VST3_DIR" Hydrogen.vst3

echo "Deploying the LV2 plugin into $LV2_DIR"
remove_remote "$LV2_DIR\\hydrogen.lv2"
copy_to_remote "$PREFIX/lv2" "$LV2_DIR" hydrogen.lv2

# A truncated transfer would leave a broken install behind unnoticed.
for sPath in "$EDITOR_DIR\\hydrogen.exe" "$EDITOR_DIR\\data" \
             "$CLAP_DIR\\Hydrogen.clap" "$VST3_DIR\\Hydrogen.vst3" \
             "$LV2_DIR\\hydrogen.lv2"; do
    if ! remote "if not exist \"$sPath\" (exit 1)"; then
        echo "error: $sPath is missing on $HOST after the copy" >&2
        exit 1
    fi
done

echo "Deployed $PREFIX to $HOST"
