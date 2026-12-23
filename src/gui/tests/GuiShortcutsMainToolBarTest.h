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

#ifndef H2C_GUI_SHORTCUTS_MAIN_TOOL_BAR_TEST_H
#define H2C_GUI_SHORTCUTS_MAIN_TOOL_BAR_TEST_H

#include "GuiTestFixture.h"
#include "Widgets/EditorDefs.h"

#include <QString>

class GuiShortcutsMainToolBarTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsMainToolBarTest );
	CPPUNIT_TEST( testInputMode );
	CPPUNIT_TEST( testPatternAndSongMode );
	CPPUNIT_TEST( testSongModeButtons );
	CPPUNIT_TEST( testRubberBandBatchMode );
	CPPUNIT_TEST( testRubberBandWithoutCli );
	CPPUNIT_TEST( testIpcConnectionWithoutIpcMode );
	CPPUNIT_TEST( testBeatCounterBeatLength );
	CPPUNIT_TEST( testBeatCounterTotalBeats );
	CPPUNIT_TEST( testBeatCounterWithTimeline );
	CPPUNIT_TEST( testPanic );
	CPPUNIT_TEST( testPlayPauseStop );
	CPPUNIT_TEST( testPlayPauseToggle );
	CPPUNIT_TEST( testPlayStopToggle );
	CPPUNIT_TEST( testCountIn );
	CPPUNIT_TEST( testCountInToggles );
	CPPUNIT_TEST( testRecordReady );
	CPPUNIT_TEST( testRecordStrobeAndExit );
	CPPUNIT_TEST( testJumpToStart );
	CPPUNIT_TEST( testJumpBar );
	CPPUNIT_TEST( testJumpBarInPatternMode );
	CPPUNIT_TEST( testBpmSteps );
	CPPUNIT_TEST( testBpmStepWithPendingTempo );
	CPPUNIT_TEST( testBpm );
	CPPUNIT_TEST( testBpmWithTimeline );
	CPPUNIT_TEST( testTapTempo );
	CPPUNIT_TEST( testBeatCounter );
	CPPUNIT_TEST( testTapWithTimeline );
	CPPUNIT_TEST( testMetronomeToggle );
	CPPUNIT_TEST( testLoopModeToggle );
	CPPUNIT_TEST( testLoopButton );
	CPPUNIT_TEST( testJackTogglesWithoutJack );
	CPPUNIT_TEST( testSongModeToggle );
	CPPUNIT_TEST_SUITE_END();

   public:
	void setUp() override;
	void tearDown() override;

	/** Select and draw mode set the input of the editors and the checked
	 * toolbar button. An application setting: no undo step. */
	void testInputMode();
	/** Each sets its mode, whatever mode is active. One undo step per
	 * change, none when the mode is already active. */
	void testPatternAndSongMode();
	/** The toolbar buttons push the same undo steps as the shortcuts. */
	void testSongModeButtons();
	/** Toggles the preference and the toolbar button. No undo step. */
	void testRubberBandBatchMode();
	/** Does nothing while the Rubber Band CLI is not found, like the hidden
	 * button. */
	void testRubberBandWithoutCli();
	/** Does nothing unless Hydrogen runs in connect-via-IPC mode. */
	void testIpcConnectionWithoutIpcMode();
	/** Cycles through the note lengths in both directions, like the
	 * buttons. */
	void testBeatCounterBeatLength();
	/** Cycles through 2 to 16 taps in both directions, like the buttons. */
	void testBeatCounterTotalBeats();
	/** Ignored while the Timeline is active, like the tap button. */
	void testBeatCounterWithTimeline();
	/** Calls the core directly, as nothing in the GUI does the same. */
	void testPanic();
	/** Like the play and stop buttons, including their status messages.
	 * Play keeps playing and pause keeps the position. Transport: no undo
	 * step. */
	void testPlayPauseStop();
	void testPlayPauseToggle();
	void testPlayStopToggle();
	/** Like the play button in count-in mode, without switching it. Does
	 * nothing while playing. */
	void testCountIn();
	/** Pressing again aborts the count-in. While playing, the pause toggle
	 * keeps the position and the stop toggle returns to the start. */
	void testCountInToggles();
	/** Like the record button: only while transport is stopped. */
	void testRecordReady();
	/** Calls the core directly, as nothing in the GUI does the same. */
	void testRecordStrobeAndExit();
	void testJumpToStart();
	/** Like the fast forward and rewind buttons: wraps with loop mode and
	 * stops at the end of the song without. */
	void testJumpBar();
	/** Like the buttons, they only act in song mode. */
	void testJumpBarInPatternMode();
	/** Through the BPM spin box. Consecutive presses are one undo step. */
	void testBpmSteps();
	/** A step starts from the new tempo, even if the audio engine did not
	 * pick it up yet. */
	void testBpmStepWithPendingTempo();
	void testBpm();
	/** Ignored while the spin box is deactivated by the Timeline. The spin
	 * box keeps showing the tempo of the Timeline. */
	void testBpmWithTimeline();
	void testTapTempo();
	/** The tempo is set once all beats were counted. */
	void testBeatCounter();
	/** Both are ignored while the Timeline is active, like the tap
	 * button. */
	void testTapWithTimeline();
	/** Toggles the button as well. An application setting: no undo step. */
	void testMetronomeToggle();
	/** The loop mode is a property of the song: one undo step per press.
	 * The button follows. Unlike the button, it works in pattern mode. */
	void testLoopModeToggle();
	/** The button pushes the same undo step as the shortcut. */
	void testLoopButton();
	/** Warn like the buttons, without changing the mode. */
	void testJackTogglesWithoutJack();
	/** One undo step per press. */
	void testSongModeToggle();

   private:
	int m_nInitialRubberBandBatchMode;
	QString m_sInitialRubberBandCli;
	float m_fInitialBeatLength;
	int m_nInitialTotalBeats;
	Editor::Input m_initialInput;
};

#endif
