# Hydrogen specific adjustments of the MXE Qt 6 packages.
#
# See ../libs/overrides.mk for how MXE picks up this file and ../qt5 for the
# choice of Qt modules and features.
#
# Unlike Qt 5, Qt 6 additionally builds a native (host) Qt providing moc, rcc,
# uic and the Linguist tools. The host Qt does not need the namespace: moc
# emits the namespace macros of the target Qt it is compiling for. That is why
# the qtbase options are set for the cross target only.

$(info == Hydrogen MXE overrides: $(lastword $(MAKEFILE_LIST)))

# See ../qt5/overrides.mk for the namespace.
ifeq ($(H2_QT_NAMESPACE),)
    $(error H2_QT_NAMESPACE is not set - pass H2_QT_NAMESPACE=$$(tools/qt_namespace) to make)
endif

H2_TARGET := x86_64-w64-mingw32.static

# Qt 6.8 LTS instead of MXE's Qt (6.12 at MXE_COMMIT), so all static builds -
# the native Windows (windows/build_static_deps.sh) and macOS
# (macos/build_universal_deps.sh) ones and this one - share the same Qt
# version. The other Qt 6 modules copy version, file and URL from qtbase
# (QT6_METADATA in MXE's qt6-conf.mk), but already when their recipes are
# read - before this file. That is why every module is pinned explicitly.
# The tarballs of 6.8.5 carry "opensource" in their name, but not in their
# top-level folder.
H2_QT6_VERSION := 6.8.5

define H2_QT6_PIN
$(1)_VERSION  := $(H2_QT6_VERSION)
$(1)_CHECKSUM := $(2)
$(1)_SUBDIR   := $(subst qt6-,,$(1))-everywhere-src-$(H2_QT6_VERSION)
$(1)_FILE     := $(subst qt6-,,$(1))-everywhere-opensource-src-$(H2_QT6_VERSION).tar.xz
$(1)_URL      := https://download.qt.io/archive/qt/$(basename $(H2_QT6_VERSION))/$(H2_QT6_VERSION)/submodules/$$($(1)_FILE)
endef

$(eval $(call H2_QT6_PIN,qt6-qtbase,fc95010e94d8b1ec342eda9281fd278d5f096cf9ad8f1a0adfba9575438b0abc))
$(eval $(call H2_QT6_PIN,qt6-qtsvg,8ef4841a8b81d7192d908ea344137cf66a29cc110382588d91c62508e0e15e3a))
$(eval $(call H2_QT6_PIN,qt6-qttools,e8a1d632f9e9091852244b83c7b77f7dad0e1213e4e5b8b612071ae169659aa9))

qt6-qtbase_DEPS := cc freetype harfbuzz jpeg libpng pcre2 sqlite zlib zstd \
                   $(BUILD)~qt6-qtbase

# CMake uses the last definition of a variable, so these override the ones of
# MXE's recipe. OpenGL is disabled via INPUT_opengl (configure's -no-opengl):
# with FEATURE_opengl=OFF alone, configure still demands a working OpenGL
# backend and fails. OpenSSL is disabled because Qt 6.8's TLS plugin does not
# compile against MXE's OpenSSL 4. Like the native build, TLS is provided by
# Windows' Schannel instead.
qt6-qtbase_$(H2_TARGET)_CMAKE_OPTS := \
    -DQT_NAMESPACE=$(H2_QT_NAMESPACE) \
    -DFEATURE_dbus=OFF \
    -DFEATURE_openssl=OFF \
    -DFEATURE_openssl_linked=OFF \
    -DINPUT_opengl=no \
    -DFEATURE_opengl_dynamic=OFF \
    -DFEATURE_sql_mysql=OFF

# MXE builds the complete qttools - including qdoc (requires libclang),
# Designer and the QML tooling (requires qtdeclarative). Hydrogen only uses
# the Linguist tools (lrelease, lupdate) of the host build and the CMake
# package (Qt6LinguistTools) of the target build.
H2_QT6_QTTOOLS_FEATURES := \
    -DFEATURE_linguist=ON \
    -DFEATURE_assistant=OFF \
    -DFEATURE_clang=OFF \
    -DFEATURE_clangcpp=OFF \
    -DFEATURE_designer=OFF \
    -DFEATURE_distancefieldgenerator=OFF \
    -DFEATURE_kmap2qmap=OFF \
    -DFEATURE_pixeltool=OFF \
    -DFEATURE_qdbus=OFF \
    -DFEATURE_qdoc=OFF \
    -DFEATURE_qev=OFF \
    -DFEATURE_qtattributionsscanner=OFF \
    -DFEATURE_qtdiag=OFF \
    -DFEATURE_qtplugininfo=OFF

qt6-qttools_DEPS_$(BUILD) := qt6-conf qt6-qtbase
qt6-qttools_DEPS := cc qt6-conf qt6-qtbase $(BUILD)~qt6-qttools

define qt6-qttools_BUILD
    $(QT6_QT_CMAKE) -S '$(SOURCE_DIR)' -B '$(BUILD_DIR)' \
        $(H2_QT6_QTTOOLS_FEATURES)
    cmake --build '$(BUILD_DIR)' -j '$(JOBS)'
    cmake --install '$(BUILD_DIR)'
endef

define qt6-qttools_BUILD_$(BUILD)
    $(QT6_QT_CMAKE) -S '$(SOURCE_DIR)' -B '$(BUILD_DIR)' \
        $(H2_QT6_QTTOOLS_FEATURES)
    cmake --build '$(BUILD_DIR)' -j '$(JOBS)'
    cmake --install '$(BUILD_DIR)'
endef
