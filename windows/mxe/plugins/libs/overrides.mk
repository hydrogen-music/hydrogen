# Hydrogen specific adjustments of the MXE library packages.
#
# MXE includes this file after its own package definitions (the folder is
# activated as plugin directory in settings.mk; the name `overrides` is
# reserved by MXE and not treated as a package). The adjustments refer to the
# MXE commit pinned in the Dockerfile and have to be revisited whenever that
# commit is bumped.

$(info == Hydrogen MXE overrides: $(lastword $(MAKEFILE_LIST)))

################################################################################
# CppUnit
#
# MXE ships 1.13.2, whose headers still use std::auto_ptr. It was removed in
# C++17, which Hydrogen is compiled with. Same version as in the macOS build.

cppunit_VERSION  := 1.15.1
cppunit_CHECKSUM := 89c5c6665337f56fd2db36bc3805a5619709d51fb136e51937072f63fcc717a7
cppunit_SUBDIR   := cppunit-$(cppunit_VERSION)
cppunit_FILE     := cppunit-$(cppunit_VERSION).tar.gz
cppunit_URL      := https://dev-www.libreoffice.org/src/$(cppunit_FILE)

################################################################################
# PortMidi
#
# MXE ships release 217 (2009). Hydrogen requires PortMidi 2, which is built
# with CMake and installs a pkg-config file. That one lacks the system
# libraries required when linking statically (Windows Multimedia API), so they
# are appended.

portmidi_VERSION  := 2.0.8
portmidi_CHECKSUM := f21201d4cc233638d7bb6ee29ee6dece54f6c9c1aeb7989bc978001caaf2f666
portmidi_SUBDIR   := portmidi-$(portmidi_VERSION)
portmidi_FILE     := portmidi-$(portmidi_VERSION).tar.gz
portmidi_URL      := https://github.com/PortMidi/portmidi/archive/refs/tags/v$(portmidi_VERSION).tar.gz
# MXE's patch only applies to release 217.
portmidi_PATCHES  :=

define portmidi_BUILD
    '$(TARGET)-cmake' -S '$(SOURCE_DIR)' -B '$(BUILD_DIR)' \
        -DBUILD_SHARED_LIBS=$(CMAKE_SHARED_BOOL) \
        -DBUILD_JAVA_NATIVE_INTERFACE=OFF \
        -DBUILD_PORTMIDI_TESTS=OFF
    '$(TARGET)-cmake' --build '$(BUILD_DIR)' -j '$(JOBS)'
    '$(TARGET)-cmake' --install '$(BUILD_DIR)'
    $(if $(BUILD_STATIC),$(SED) -i '/^Libs:/a Libs.private: -lwinmm' \
        '$(PREFIX)/$(TARGET)/lib/pkgconfig/portmidi.pc')
endef

################################################################################
# Rubber Band
#
# MXE ships 1.8.1 (2012) depending on FFTW, libsamplerate and the Vamp SDK.
# Version 4 provides a single-file build using its built-in FFT and resampler
# instead. Same version and approach as in the macOS build.

rubberband_VERSION  := 4.0.0
rubberband_CHECKSUM := af050313ee63bc18b35b2e064e5dce05b276aaf6d1aa2b8a82ced1fe2f8028e9
rubberband_SUBDIR   := rubberband-$(rubberband_VERSION)
rubberband_FILE     := rubberband-$(rubberband_VERSION).tar.bz2
rubberband_URL      := https://breakfastquay.com/files/releases/$(rubberband_FILE)
rubberband_DEPS     := cc
# MXE's patch only applies to release 1.8.1.
rubberband_PATCHES  :=

define rubberband_BUILD
    '$(TARGET)-g++' -O2 -std=c++14 -DNDEBUG -I'$(SOURCE_DIR)' \
        -c '$(SOURCE_DIR)/single/RubberBandSingle.cpp' \
        -o '$(BUILD_DIR)/RubberBandSingle.o'
    rm -f '$(PREFIX)/$(TARGET)/lib/librubberband.a'
    '$(TARGET)-ar' rcs '$(PREFIX)/$(TARGET)/lib/librubberband.a' \
        '$(BUILD_DIR)/RubberBandSingle.o'
    $(INSTALL) -d '$(PREFIX)/$(TARGET)/include/rubberband' \
                  '$(PREFIX)/$(TARGET)/lib/pkgconfig'
    $(INSTALL) -m644 '$(SOURCE_DIR)/rubberband/'*.h \
        '$(PREFIX)/$(TARGET)/include/rubberband/'
    (echo 'prefix=$(PREFIX)/$(TARGET)'; \
     echo 'libdir=$${prefix}/lib'; \
     echo 'includedir=$${prefix}/include'; \
     echo ''; \
     echo 'Name: rubberband'; \
     echo 'Version: $(rubberband_VERSION)'; \
     echo 'Description: Audio time-stretching and pitch-shifting library'; \
     echo 'Libs: -L$${libdir} -lrubberband'; \
     echo 'Libs.private: -lstdc++'; \
     echo 'Cflags: -I$${includedir}';) \
     > '$(PREFIX)/$(TARGET)/lib/pkgconfig/rubberband.pc'
endef

################################################################################
# libsndfile
#
# MP3 support is required for Hydrogen's MP3 sample import and export (like in
# the macOS and MSYS2 builds). MXE builds LAME with mpg123 based decoding, so
# the static libmp3lame.a requires libmpg123:
#   - configure's link check for LAME uses `-lmp3lame` alone, fails, and
#     silently disables MP3 support. --enable-mpeg turns that into an error
#     and LIBS makes the check pass.
#   - sndfile.pc lists libmpg123 in Requires.private, which pkg-config places
#     before -lmp3lame. Appending it to Libs.private moves it behind.
# Otherwise the recipe is the one of MXE.

libsndfile_DEPS += lame mpg123

define libsndfile_BUILD
    cd '$(SOURCE_DIR)' && autoreconf -fi
    cd '$(BUILD_DIR)' && '$(SOURCE_DIR)/configure' \
        $(MXE_CONFIGURE_OPTS) \
        --disable-sqlite \
        --enable-external-libs \
        --enable-mpeg \
        --disable-octave \
        --disable-alsa \
        --disable-shave \
        PKG_CONFIG='$(TARGET)-pkg-config' \
        LIBS="`'$(TARGET)-pkg-config' --libs libmpg123`"
    $(MAKE) -C '$(BUILD_DIR)' -j '$(JOBS)' $(MXE_DISABLE_CRUFT)
    $(MAKE) -C '$(BUILD_DIR)' -j 1 install $(MXE_DISABLE_CRUFT)
    $(SED) -i 's/^Libs.private:.*/& -lmpg123/' \
        '$(PREFIX)/$(TARGET)/lib/pkgconfig/sndfile.pc'
endef
