# Hydrogen specific adjustments of the MXE Qt 5 packages.
#
# See ../libs/overrides.mk for how MXE picks up this file.
#
# Hydrogen needs Core, Gui, Widgets, Network (online import, IPC), Xml, Test,
# Svg and the Linguist tools. Everything requiring additional dependencies
# besides those is dropped: SQL drivers for MySQL/PostgreSQL/Sybase, D-Bus,
# fontconfig (not used on Windows anyway) and OpenGL (Hydrogen does not use
# it). OpenSSL stays since Qt 5 has no other TLS backend on Windows and the
# online import requires HTTPS.

$(info == Hydrogen MXE overrides: $(lastword $(MAKEFILE_LIST)))

# Hydrogen's plugin artifacts (CLAP, LV2, VST3) embed Qt. A host using Qt
# itself, or other Qt-based plugins loaded into the same process, must not end
# up with clashing Qt classes (e.g. both copies registering the same window
# class names). Hence, Qt is built with the namespace H2_<MAJOR>_<MINOR>_<PATCH>
# of the Hydrogen version it is built for (tools/qt_namespace), which the
# Dockerfile passes on the command line. qtbase-9-namespace-pkgconfig.patch
# adds the namespace to the pkg-config files, which MXE's tests rely on.
ifeq ($(H2_QT_NAMESPACE),)
    $(error H2_QT_NAMESPACE is not set - pass H2_QT_NAMESPACE=$$(tools/qt_namespace) to make)
endif

qtbase_DEPS := cc freetype harfbuzz jpeg libpng openssl pcre2 sqlite zlib zstd \
               $(BUILD)~zstd

# Qt 5's configure processes its arguments in order, so the options below
# (appended by MXE's qtbase recipe) override the ones set by the recipe.
qtbase_CONFIGURE_OPTS := \
    -qtnamespace $(H2_QT_NAMESPACE) \
    -no-dbus \
    -no-fontconfig \
    -no-opengl \
    -no-sql-mysql \
    -no-sql-psql \
    -no-sql-tds

# qtactiveqt and qtdeclarative are only required for the ActiveQt and QML parts
# of qttools. qmake skips those when the modules are missing.
qttools_DEPS := cc qtbase
