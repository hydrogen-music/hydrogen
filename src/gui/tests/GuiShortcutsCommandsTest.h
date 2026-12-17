/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team
 * [hydrogen-devel@lists.sourceforge.net]
 *
 * http://www.hydrogen-music.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses/
 *
 */

#ifndef H2C_GUI_SHORTCUTS_COMMANDS_TEST_H
#define H2C_GUI_SHORTCUTS_COMMANDS_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the dropped categories `CommandNoArgs`, `Command1Args`,
 * `Command2Args` and `CommandManyArgs` (proposal 0007, Phase T, 10b and
 * 10c), until they move to the suites of their GUI elements.
 *
 * Arguments are typed into the input dialogs the GUI shows for them. None of
 * these actions is undoable so far, which the tests record by checking the
 * undo stack stays empty. */
class GuiShortcutsCommandsTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsCommandsTest );
	CPPUNIT_TEST( testPanic );
	CPPUNIT_TEST( testPlayPauseStop );
	CPPUNIT_TEST( testPlayPauseToggle );
	CPPUNIT_TEST( testPlayStopToggle );
	CPPUNIT_TEST( testPlayPauseToggleAtCursor );
	CPPUNIT_TEST( testRecordReady );
	CPPUNIT_TEST( testRecordStrobeAndExit );
	CPPUNIT_TEST( testMasterMute );
	CPPUNIT_TEST( testMasterVolumeSteps );
	CPPUNIT_TEST( testMasterVolumeStepsStayInRange );
	CPPUNIT_TEST( testJumpToStart );
	CPPUNIT_TEST( testJumpBar );
	CPPUNIT_TEST( testBpmSteps );
	CPPUNIT_TEST( testTapTempo );
	CPPUNIT_TEST( testBeatCounter );
	CPPUNIT_TEST( testPlaylistNextAndPreviousSong );
	CPPUNIT_TEST( testTimelineToggle );
	CPPUNIT_TEST( testMetronomeToggle );
	CPPUNIT_TEST( testJackTogglesWithoutJack );
	CPPUNIT_TEST( testSongModeToggle );
	CPPUNIT_TEST( testLoopModeToggle );
	CPPUNIT_TEST( testLoadNextAndPreviousDrumkit );
	CPPUNIT_TEST( testCountIn );
	CPPUNIT_TEST( testCountInToggles );
	CPPUNIT_TEST( testBpm );
	CPPUNIT_TEST( testMasterVolume );
	CPPUNIT_TEST( testJumpToBar );
	CPPUNIT_TEST( testSelectNextPattern );
	CPPUNIT_TEST( testSelectOnlyNextPattern );
	CPPUNIT_TEST( testSelectAndPlayPattern );
	CPPUNIT_TEST( testPlaylistSong );
	CPPUNIT_TEST( testTimelineDeleteMarkerAndTag );
	CPPUNIT_TEST( testSelectInstrument );
	CPPUNIT_TEST( testStripVolumeSteps );
	CPPUNIT_TEST( testStripVolumeStepsStayInRange );
	CPPUNIT_TEST( testStripMuteAndSoloToggle );
	CPPUNIT_TEST( testStripVolumePanAndFilterCutoff );
	CPPUNIT_TEST( testTimelineAddMarkerAndTag );
	CPPUNIT_TEST( testToggleGridCell );
	CPPUNIT_TEST( testLayerPitchAndGain );
	CPPUNIT_TEST( testArgumentsOutOfRangeAreIgnored );
	CPPUNIT_TEST( testCanceledInputDoesNothing );
	CPPUNIT_TEST_SUITE_END();

   public:
	// Without arguments
	void testPanic();
	void testPlayPauseStop();
	void testPlayPauseToggle();
	void testPlayStopToggle();
	void testPlayPauseToggleAtCursor();
	void testRecordReady();
	void testRecordStrobeAndExit();
	void testMasterMute();
	void testMasterVolumeSteps();
	void testMasterVolumeStepsStayInRange();
	void testJumpToStart();
	void testJumpBar();
	void testBpmSteps();
	void testTapTempo();
	void testBeatCounter();
	void testPlaylistNextAndPreviousSong();
	void testTimelineToggle();
	void testMetronomeToggle();
	void testJackTogglesWithoutJack();
	void testSongModeToggle();
	void testLoopModeToggle();
	void testLoadNextAndPreviousDrumkit();
	void testCountIn();
	void testCountInToggles();

	// One argument
	void testBpm();
	void testMasterVolume();
	void testJumpToBar();
	void testSelectNextPattern();
	void testSelectOnlyNextPattern();
	void testSelectAndPlayPattern();
	void testPlaylistSong();
	void testTimelineDeleteMarkerAndTag();
	void testSelectInstrument();
	void testStripVolumeSteps();
	void testStripVolumeStepsStayInRange();
	void testStripMuteAndSoloToggle();

	// Two and more arguments
	void testStripVolumePanAndFilterCutoff();
	void testTimelineAddMarkerAndTag();
	void testToggleGridCell();
	void testLayerPitchAndGain();

	void testArgumentsOutOfRangeAreIgnored();
	void testCanceledInputDoesNothing();
};

#endif	// H2C_GUI_SHORTCUTS_COMMANDS_TEST_H
