# MXE settings for the Hydrogen Windows cross build.
#
# Copied into the MXE checkout by windows/mxe/Dockerfile. See
# docs/decisions/0040-static-mxe-windows-cross-build.md for the rationale.

# Statically linked 64-bit Windows binaries. MXE derives the GCC thread model
# from the target name: everything but `*.win32` uses posix threads
# (winpthreads), which std::thread & friends of Hydrogen rely on.
MXE_TARGETS := x86_64-w64-mingw32.static

# The image is built once and then reused. MXE's ccache only speeds up
# rebuilds of MXE packages, which never happen inside the image, and its
# wrappers would write into the MXE tree (read-only for the build user) when
# compiling Hydrogen.
MXE_USE_CCACHE :=

# H2_QT_NAMESPACE - the namespace of the static Qt 5 and Qt 6 - is not set
# here. It is H2_<MAJOR>_<MINOR>_<PATCH> of the Hydrogen version
# (tools/qt_namespace) and passed on the command line by the Dockerfile. See
# plugins/qt5/overrides.mk.

# Hydrogen specific adjustments of the MXE packages. One plugin directory per
# build step of the Dockerfile, so changing e.g. the Qt 6 adjustments does not
# invalidate the image layers of the libraries and Qt 5. Directories not
# copied into the image yet are skipped by `wildcard`.
override MXE_PLUGIN_DIRS += $(wildcard $(TOP_DIR)/hydrogen/libs \
                                       $(TOP_DIR)/hydrogen/qt5 \
                                       $(TOP_DIR)/hydrogen/qt6)

# Every package Hydrogen links against, grouped by build step.
H2_MXE_LIBS := cppunit libarchive liblo libsndfile portaudio portmidi rubberband
H2_MXE_QT5  := qtbase qtsvg qttools
H2_MXE_QT6  := qt6-qtbase qt6-qtsvg qt6-qttools

LOCAL_PKG_LIST := cc $(H2_MXE_LIBS) $(H2_MXE_QT5) $(H2_MXE_QT6)
.DEFAULT_GOAL  := local-pkg-list
local-pkg-list: $(LOCAL_PKG_LIST)
h2-libs: $(H2_MXE_LIBS)
h2-qt5: $(H2_MXE_QT5)
h2-qt6: $(H2_MXE_QT6)
