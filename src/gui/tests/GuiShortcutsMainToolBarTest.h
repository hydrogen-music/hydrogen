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

   private:
	int m_nInitialRubberBandBatchMode;
	QString m_sInitialRubberBandCli;
	float m_fInitialBeatLength;
	int m_nInitialTotalBeats;
	Editor::Input m_initialInput;
};

#endif
