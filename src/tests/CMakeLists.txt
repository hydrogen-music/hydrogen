cmake_minimum_required(VERSION 3.16)

add_definitions()
include_directories(
    ${CMAKE_SOURCE_DIR}/src/core/include            # core headers
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}/src                         # generated config.h
    ${CMAKE_SOURCE_DIR}/src/gui/src                # ShortcutHandler.h key sequence conversion
    ${QT_INCLUDES}
    ${JACK_INCLUDE_DIRS}
    ${CPPUNIT_INCLUDE_DIRS}
    ${LIBSNDFILE_INCLUDE_DIRS}
    ${RUBBERBAND_INCLUDE_DIRS}
)

file(GLOB_RECURSE TESTS_SRCS *.cpp)

# NetworkTest asserts runtime SSL support - a diagnostic for the
# AppImage, whose Qt is built with the ssl feature. The Linux static
# plugin Qt (linux/build_static_deps.sh) is configured with
# `-no-openssl`, and Linux has no OS-native TLS backend to fall back on
# (unlike macOS and Windows, where SecureTransport/SChannel keep the
# ssl feature on despite `-no-openssl`). Qt 6 then does not declare
# QSslSocket at all: the class is compiled out behind QT_NO_SSL, and
# the test can neither compile nor assert anything meaningful. Ask the
# compiler the same question the test file would. (Qt 5 always
# declares the class; the test then reports missing runtime OpenSSL
# support, which is its job.)
include(CheckCXXSourceCompiles)
get_target_property(QT_NETWORK_INCLUDE_DIRS
    Qt${QT_VERSION_MAJOR}::Network INTERFACE_INCLUDE_DIRECTORIES)
set(CMAKE_REQUIRED_INCLUDES ${QT_NETWORK_INCLUDE_DIRS})
# Compile-only: a declaration needs no linking, and a static Qt would
# drag its whole dependency chain into the probe.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_CXX_STANDARD 17)
check_cxx_source_compiles("
#include <QSslSocket>
int main() { QSslSocket::supportsSsl(); return 0; }
" QT_HAVE_QSSL_SOCKET)
unset(CMAKE_REQUIRED_INCLUDES)
unset(CMAKE_TRY_COMPILE_TARGET_TYPE)
unset(CMAKE_CXX_STANDARD)
if(NOT QT_HAVE_QSSL_SOCKET)
    list(REMOVE_ITEM TESTS_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/NetworkTest.cpp")
endif()

link_directories()

# The Windows version resource: the tests binary itself serves as the
# version-matching editor fixture in PluginLifecycleTest (its
# ProductVersion is the plugin's version; ADR 0039).
if(WIN32)
    configure_file( ${CMAKE_SOURCE_DIR}/windows/version.rc.in
        ${CMAKE_BINARY_DIR}/windows/version.rc @ONLY )
    add_executable(tests ${TESTS_SRCS} ${CMAKE_BINARY_DIR}/windows/version.rc)
else()
    add_executable(tests ${TESTS_SRCS})
endif()

set_property(TARGET tests PROPERTY CXX_STANDARD 17)

# The CLAP SDK is a header-only submodule. The conversion of outgoing MIDI into
# CLAP events (plugin/clap/ClapMidiOutput.h) is tested whenever it is present.
if(EXISTS "${CMAKE_SOURCE_DIR}/extern/clap/include/clap/clap.h")
    target_include_directories(tests PRIVATE
        "${CMAKE_SOURCE_DIR}/extern/clap/include")
    target_compile_definitions(tests PRIVATE H2_TEST_HAVE_CLAP)
endif()

if(QT_HAVE_QSSL_SOCKET)
    # registeredTests.h registers NetworkTest only for Qt builds that
    # declare QSslSocket.
    target_compile_definitions(tests PRIVATE H2CORE_HAVE_QT_SSL)
endif()

target_link_libraries(tests
	hydrogen-plugin
	hydrogen-plugin-ui-models
	hydrogen-core-${VERSION}
	${CPPUNIT_LIBRARIES}
	Qt${QT_VERSION_MAJOR}::Core
	Qt${QT_VERSION_MAJOR}::Gui
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Network
	Qt${QT_VERSION_MAJOR}::Xml
)

# KeySequenceTest pins the key-name table against the qnamespace.h of
# the Qt version this test binary is built against, so it needs the
# header holding the actual declarations. QtGuiGateTest needs the
# include root with one folder per module (<root>/QtGui/QWidget).
get_target_property(QT_CORE_INCLUDE_DIRS Qt${QT_VERSION_MAJOR}::Core
	INTERFACE_INCLUDE_DIRECTORIES)
if(APPLE)
	# In a framework build of Qt (e.g. Homebrew) <prefix>/include/QtCore
	# only holds forwarding stubs that `#include_next` the real header
	# inside QtCore.framework/Headers. That Headers folder, however, lacks
	# the per-module layout, so the two lookups differ. A non-framework
	# build (e.g. the static plugin Qt) resolves both to the plain layout.
	set(QT_CORE_HEADER_DIRS "")
	set(QT_CORE_PLAIN_INCLUDE_DIRS "")
	foreach(DIR IN LISTS QT_CORE_INCLUDE_DIRS)
		if(DIR MATCHES "\\.framework$")
			list(APPEND QT_CORE_HEADER_DIRS "${DIR}/Headers")
		else()
			list(APPEND QT_CORE_PLAIN_INCLUDE_DIRS "${DIR}")
		endif()
	endforeach()
	list(APPEND QT_CORE_HEADER_DIRS ${QT_CORE_PLAIN_INCLUDE_DIRS})
	# NO_DEFAULT_PATH: /opt/homebrew/include or /usr/local/include must not
	# shadow the Qt we link against.
	find_path(QT_QNAMESPACE_H_DIR qnamespace.h
		PATHS ${QT_CORE_HEADER_DIRS} NO_DEFAULT_PATH)
	# Forwarding stubs are fine here since only their existence matters.
	find_path(QT_CORE_MODULE_INCLUDE_DIR qnamespace.h
		PATHS ${QT_CORE_PLAIN_INCLUDE_DIRS} ${QT_CORE_HEADER_DIRS}
		NO_DEFAULT_PATH)
else()
	find_path(QT_QNAMESPACE_H_DIR qnamespace.h HINTS ${QT_CORE_INCLUDE_DIRS})
	set(QT_CORE_MODULE_INCLUDE_DIR "${QT_QNAMESPACE_H_DIR}")
endif()
if(NOT QT_QNAMESPACE_H_DIR OR NOT QT_CORE_MODULE_INCLUDE_DIR)
	message(FATAL_ERROR "qnamespace.h not found for KeySequenceTest")
endif()
get_filename_component(QT_MODULE_INCLUDE_ROOT
	"${QT_CORE_MODULE_INCLUDE_DIR}" DIRECTORY)

target_compile_definitions(tests PRIVATE
	QT_QNAMESPACE_H="${QT_QNAMESPACE_H_DIR}/qnamespace.h"
	QT_MODULE_INCLUDE_ROOT="${QT_MODULE_INCLUDE_ROOT}")

if(Backtrace_FOUND)
	target_link_libraries(tests
		${Backtrace_LIBRARIES}
	)
endif()

add_dependencies(tests hydrogen-core-${VERSION} hydrogen-plugin)
