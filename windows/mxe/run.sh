#!/usr/bin/env bash
# Run a command inside the MXE cross-compilation image (see Dockerfile) with
# the Hydrogen repository mounted at /hydrogen as working directory.
#
# Usage:
#   run.sh <image> <command> [<args> ...]
#
# Environment:
#   MXE_DOCKER  Container CLI to use (default: docker). podman works as well.
#   JOBS        Passed into the container.
#
# The command runs as the calling user, so files created in the repository
# (build folders, installer) are owned by them.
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

if [ "$#" -lt 2 ]; then
    echo "usage: run.sh <image> <command> [<args> ...]" >&2
    exit 2
fi
IMAGE="$1"
shift

DOCKER="${MXE_DOCKER:-docker}"
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)

if ! "$DOCKER" image inspect "$IMAGE" > /dev/null 2>&1; then
    echo "ERROR: image $IMAGE not found - run 'just mxe-image' first" >&2
    exit 1
fi

# Interactive only when attached to a terminal (`just mxe-shell`). The
# `-i` placeholder keeps the array non-empty: bash 3.2 (macOS) treats the
# expansion of an empty array as unbound under `set -u`.
aTty=(-i)
if [ -t 0 ] && [ -t 1 ]; then
    aTty=(-it)
fi

# - HOME: the calling user has no home directory inside the image.
# - safe.directory: git refuses to work in a repository owned by another
#   user, which the mount may appear to be (e.g. with rootless Docker).
#   CMake queries git for the version string.
# - ulimit core: a crashing test (e.g. Wine under Rosetta) would otherwise
#   write a core dump of several hundred MB into its working directory in
#   the repository, e.g. data/patterns, which is installed as a whole.
exec "$DOCKER" run --rm "${aTty[@]}" \
    --platform linux/amd64 \
    --ulimit core=0 \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp/home \
    -e JOBS \
    -e GIT_CONFIG_COUNT=1 \
    -e GIT_CONFIG_KEY_0=safe.directory \
    -e GIT_CONFIG_VALUE_0=/hydrogen \
    -v "$REPO:/hydrogen" \
    -w /hydrogen \
    "$IMAGE" "$@"
