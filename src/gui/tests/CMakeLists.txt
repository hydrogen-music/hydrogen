# In-process GUI tests (ADR 0041). The binary links the same GUI objects as
# the shipped `hydrogen` binary and is never installed.

file(GLOB gui_tests_SRCS *.cpp *.h)
set(gui_tests_SRCS ${gui_tests_SRCS}
	${CMAKE_SOURCE_DIR}/src/tests/utils/AppveyorRestClient.cpp
	${CMAKE_SOURCE_DIR}/src/tests/utils/AppveyorTestListener.cpp
	${CMAKE_SOURCE_DIR}/src/tests/assertions/RoundTripAssertions.cpp
)

add_executable(gui_tests ${gui_tests_SRCS})
set_property(TARGET gui_tests PROPERTY CXX_STANDARD 17)
# Headers generated from the GUI's .ui files, included by GUI headers the
# tests use.
get_target_property(_gui_binary_dir hydrogen-gui-objects BINARY_DIR)
target_include_directories(gui_tests PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/src/tests
	${CPPUNIT_INCLUDE_DIRS}
	${_gui_binary_dir}/hydrogen-gui-objects_autogen/include
)
target_link_libraries(gui_tests PRIVATE
	hydrogen-gui-objects
	${CPPUNIT_LIBRARIES}
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Network
)

# Plugin import is per executable; see the same block for `hydrogen`.
if(QT_VERSION_MAJOR VERSION_GREATER_EQUAL 6)
	get_target_property(_qt_core_type Qt6::Core TYPE)
	if(_qt_core_type STREQUAL "STATIC_LIBRARY")
		qt_import_plugins(gui_tests INCLUDE Qt6::QOffscreenIntegrationPlugin)
	endif()
endif()

# One CTest entry per suite: the suites share one GUI per process, so a crash
# or failed assert only takes down its own suite.
#
# Each suite gets its own temp dir. Every GUI process removes Hydrogen's tmp
# dir when quitting (HydrogenApp::cleanupTemporaryFiles), which would pull it
# from under GUI processes of other CTest entries running in parallel. This
# is done via TMPDIR, so only for Unix targets. On Windows the temp dir comes
# from TEMP/TMP, which would need a Windows path, and under Wine both TMPDIR
# and TEMP/TMP configure Wine itself.
set(GUI_TEST_SUITES
	GuiDialogCallSitesTest
	GuiDialogProviderTest
	GuiPatternEditorRulerTest
	GuiShortcutHandlerTest
	GuiShortcutsCommandsTest
	GuiShortcutsComponentEditorTest
	GuiShortcutsCoverageTest
	GuiShortcutsInstrumentEditorTest
	GuiShortcutsMainToolBarTest
	GuiShortcutsMainMenuGapsTest
	GuiShortcutsMainMenuTest
	GuiShortcutsMixerTest
	GuiShortcutsSampleEditorTest
	GuiShortcutsSoundLibraryTest
	GuiShortcutsPatternEditorRowTest
	GuiShortcutsPatternEditorTest
	GuiShortcutsPlaylistEditorTest
	GuiShortcutsSongEditorTest
	GuiShortcutsVirtualKeyboardTest
	GuiSmokeTest
	GuiWidgetArtTest
)
foreach(_suite ${GUI_TEST_SUITES})
	set(_home ${CMAKE_BINARY_DIR}/gui-tests-home/${_suite})
	set(_environment "QT_QPA_PLATFORM=offscreen;HOME=${_home}")
	if(NOT WIN32)
		file(MAKE_DIRECTORY ${_home}/tmp)
		set(_environment "${_environment};TMPDIR=${_home}/tmp")
	else()
		file(MAKE_DIRECTORY ${_home})
	endif()
	add_test(
		NAME ${_suite}
		COMMAND gui_tests ${_suite}
			-o ${CMAKE_BINARY_DIR}/gui-tests-home/${_suite}.log
	)
	set_tests_properties(${_suite} PROPERTIES
		ENVIRONMENT "${_environment}"
		TIMEOUT 300
	)
endforeach()
