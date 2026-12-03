# Cross-compilation environment for statically linked 64-bit Windows builds
# of Hydrogen based on MXE (https://mxe.cc).
#
# Contains the MinGW-w64 toolchain, all libraries Hydrogen links against, a
# static Qt 5 and a static Qt 6 (both using QT_NAMESPACE), NSIS for the
# installer and Wine to run the unit tests. See
# docs/decisions/0040-static-mxe-windows-cross-build.md.
#
# Build it via `just mxe-image`. The first build takes several hours. Every
# group of packages is built in a separate layer, so changing e.g. the Qt 6
# overrides does not rebuild the toolchain.
#
# The image must be built for linux/amd64: Wine can only execute x86_64
# Windows binaries on an x86_64 host (on Apple Silicon via Rosetta).

FROM debian:trixie-slim

# MXE's requirements for Debian (https://mxe.cc/#requirements-debian), minus
# the multilib packages (no 32-bit target) and clang/LLVM (only required for
# qdoc, which is disabled in plugins/qt6/overrides.mk).
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        autoconf automake autopoint bash bison bzip2 ca-certificates flex \
        g++ gettext git gperf intltool libgdk-pixbuf-2.0-dev libgl-dev \
        libltdl-dev libpcre2-dev libssl-dev libtool-bin libxml-parser-perl \
        lzip make openssl p7zip-full patch perl python3 python3-mako \
        python3-packaging python3-pkg-resources python3-setuptools \
        python3-yaml python-is-python3 ruby sed sqlite3 unzip wget xz-utils \
    && rm -rf /var/lib/apt/lists/*

# MXE is a rolling release. Pin the commit so the image is reproducible and the
# adjustments in plugins/*/overrides.mk keep matching the recipes they modify.
ARG MXE_COMMIT=d4057dd36e172871cd421a2032683427a692203b
ENV MXE_DIR=/opt/mxe
RUN git init -q "$MXE_DIR" \
    && git -C "$MXE_DIR" fetch -q --depth 1 https://github.com/mxe/mxe.git "$MXE_COMMIT" \
    && git -C "$MXE_DIR" checkout -q FETCH_HEAD

COPY settings.mk $MXE_DIR/settings.mk

WORKDIR $MXE_DIR

# Number of parallel compile jobs of each package. Part of the cache key of
# every layer below: `just mxe-image` passes a fixed value (MXE_IMAGE_JOBS)
# instead of the number of CPUs, so the cache stays valid across machines.
# Deliberately without a default, so the Justfile is the only place to
# define it.
ARG JOBS

# The adjustments of each group of packages (see settings.mk) are copied right
# before the group is built. Changing them only rebuilds the layers from that
# point on. Every step removes its downloads, logs and build folders afterwards
# to keep the layers small. On failure, MXE prints the tail of the log.
RUN make JOBS="$JOBS" cc \
    && rm -rf pkg log tmp-*

COPY plugins/libs/ $MXE_DIR/hydrogen/libs/
RUN make JOBS="$JOBS" h2-libs \
    && rm -rf pkg log tmp-*

# Namespace of the static Qt: H2_<MAJOR>_<MINOR>_<PATCH> of the Hydrogen
# version the image is built for (tools/qt_namespace, passed by `just
# mxe-image`). Declared here so a version bump only rebuilds Qt. It is also
# recorded in the environment, so windows/mxe/build.sh can refuse to build a
# different Hydrogen version against this image.
ARG H2_QT_NAMESPACE
ENV H2_QT_NAMESPACE=$H2_QT_NAMESPACE
RUN case "$H2_QT_NAMESPACE" in \
        H2_[0-9]*_[0-9]*_[0-9]*) ;; \
        *) echo "H2_QT_NAMESPACE must be H2_<MAJOR>_<MINOR>_<PATCH>, not '$H2_QT_NAMESPACE'" >&2; \
           exit 1 ;; \
    esac

COPY plugins/qt5/ $MXE_DIR/hydrogen/qt5/
RUN make JOBS="$JOBS" H2_QT_NAMESPACE="$H2_QT_NAMESPACE" h2-qt5 \
    && rm -rf pkg log tmp-*

COPY plugins/qt6/ $MXE_DIR/hydrogen/qt6/
RUN make JOBS="$JOBS" H2_QT_NAMESPACE="$H2_QT_NAMESPACE" h2-qt6 \
    && rm -rf pkg log tmp-*

# Tools used when building and testing Hydrogen itself. Installed after MXE
# so changing them does not invalidate the expensive layers above.
#
# - nsis: makensis for `cpack -G NSIS`
# - wine: runs the cross-compiled unit tests
RUN apt-get update \
    && apt-get install -y --no-install-recommends nsis wine wine64 \
    && rm -rf /var/lib/apt/lists/*

# The build runs as the calling user (see windows/mxe/run.sh), who needs to
# read the MXE tree.
RUN chmod -R a+rX "$MXE_DIR"

# usr/bin holds the cross tools (x86_64-w64-mingw32.static-*), the host
# folder the native tools MXE built for itself (cmake, ctest, cpack, ninja -
# the image contains no other CMake). The host folder goes last: it also
# contains a `wine` stub that always fails (keeping configure scripts from
# running test programs) and would shadow the real Wine.
ENV PATH=$MXE_DIR/usr/bin:$PATH:$MXE_DIR/usr/x86_64-pc-linux-gnu/bin
# Wine maps Unix file names to Windows ones using the locale. Without a UTF-8
# locale, files with non-ASCII names (e.g. in src/tests/data) can't be opened.
ENV LANG=C.UTF-8
WORKDIR /
