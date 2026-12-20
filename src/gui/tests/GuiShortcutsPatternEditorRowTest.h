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

#ifndef H2C_GUI_SHORTCUTS_PATTERN_EDITOR_ROW_TEST_H
#define H2C_GUI_SHORTCUTS_PATTERN_EDITOR_ROW_TEST_H

#include "GuiTestFixture.h"

/** Actions of the popup menus of #PatternEditorSidebar and #PitchSidebar.
 * Their shortcuts act on the selected row and, in the #PianoRollEditor, on
 * the line of the cursor. */
class GuiShortcutsPatternEditorRowTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsPatternEditorRowTest );
	CPPUNIT_TEST( testPopupEntriesShowKeys );
	CPPUNIT_TEST( testClearNotesInRow );
	CPPUNIT_TEST( testFillNotesInRow );
	CPPUNIT_TEST( testSelectNotesInRow );
	CPPUNIT_TEST( testCopyCutPasteClearAllPatterns );
	CPPUNIT_TEST( testPasteWithoutClipboardData );
	CPPUNIT_TEST( testDuplicateAndDeleteInstrument );
	CPPUNIT_TEST( testRenameInstrument );
	CPPUNIT_TEST( testRenameInstrumentWithElidedName );
	CPPUNIT_TEST( testInstrumentActionsOnRowWithoutInstrument );
	CPPUNIT_TEST( testPianoRollActsOnCursorLine );
	CPPUNIT_TEST( testSelectRowBelowAndAbove );
	CPPUNIT_TEST( testSelectPitchAboveAndBelow );
	CPPUNIT_TEST_SUITE_END();

   public:
	void setUp() override;
	void tearDown() override;

	void testPopupEntriesShowKeys();
	void testClearNotesInRow();
	void testFillNotesInRow();
	void testSelectNotesInRow();
	void testCopyCutPasteClearAllPatterns();
	void testPasteWithoutClipboardData();
	void testDuplicateAndDeleteInstrument();
	void testRenameInstrument();
	/** Names too long for the sidebar are shown elided but edited and
	 * stored in full. */
	void testRenameInstrumentWithElidedName();
	/** Rows of notes whose type is not part of the drumkit. */
	void testInstrumentActionsOnRowWithoutInstrument();
	void testPianoRollActsOnCursorLine();
	/** Moves the selected row, stops at the first and last row and works
	 * in the piano roll as well. */
	void testSelectRowBelowAndAbove();
	/** Moves the cursor pitch of the piano roll, stops at the lowest and
	 * highest pitch and keeps the selected row. */
	void testSelectPitchAboveAndBelow();
};

#endif	// H2C_GUI_SHORTCUTS_PATTERN_EDITOR_ROW_TEST_H
