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

#ifndef H2C_GUI_SHORTCUTS_PATTERN_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_PATTERN_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Note grid actions of the pattern editor (proposal 0007, Phase 2).
 *
 * They act on the selection or, if there is none, on the note at the
 * keyboard cursor. */
class GuiShortcutsPatternEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsPatternEditorTest );
	CPPUNIT_TEST( testPopupEntriesShowKeys );
	CPPUNIT_TEST( testAlignSelectionToGrid );
	CPPUNIT_TEST( testAlignNoteAtCursorToGrid );
	CPPUNIT_TEST( testRandomizeSelectionVelocity );
	CPPUNIT_TEST( testRandomizeVelocityOfNoteAtCursor );
	CPPUNIT_TEST( testNothingToActOn );
	CPPUNIT_TEST( testPopupKeyActsOnClickedNote );
	CPPUNIT_TEST( testEditModeToggle );
	CPPUNIT_TEST( testShowEditors );
	CPPUNIT_TEST( testHearNewNotesToggle );
	CPPUNIT_TEST( testQuantizeEventsToggle );
	CPPUNIT_TEST( testGridResolution );
	CPPUNIT_TEST( testGridResolutionUndo );
	CPPUNIT_TEST( testNotePropertySelect );
	CPPUNIT_TEST( testZoom );
	CPPUNIT_TEST( testPatternSizeNumerator );
	CPPUNIT_TEST( testPatternSizeDenominator );
	CPPUNIT_TEST( testPatternSizeInactive );
	CPPUNIT_TEST( testSelectInstrument );
	CPPUNIT_TEST( testPatternTabClick );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testPopupEntriesShowKeys();
	void testAlignSelectionToGrid();
	void testAlignNoteAtCursorToGrid();
	void testRandomizeSelectionVelocity();
	void testRandomizeVelocityOfNoteAtCursor();
	/** Neither a selection nor a note at the cursor. */
	void testNothingToActOn();
	/** With the popup open, its entry acts on the note the popup was
	 * opened on, as a click on it would, and only once. */
	void testPopupKeyActsOnClickedNote();
	/** The actions of the tool bar act like its widgets. None of them adds
	 * an undo step. */
	void testEditModeToggle();
	void testShowEditors();
	void testHearNewNotesToggle();
	void testQuantizeEventsToggle();
	/** Steps through the entries of the combo box, skipping separators and
	 * stopping at both ends. */
	void testGridResolution();
	/** Successive changes, by the actions and in the combo box alike, are
	 * merged into one undo step. */
	void testGridResolutionUndo();
	void testNotePropertySelect();
	void testZoom();
	/** Steps act like the arrow keys in the spin boxes. Successive changes,
	 * by the actions and by hand alike, are merged into one undo step. */
	void testPatternSizeNumerator();
	void testPatternSizeDenominator();
	/** Without a pattern, the spin boxes and the actions do nothing. */
	void testPatternSizeInactive();
	/** Selects the row of the instrument right away, like a click on it. */
	void testSelectInstrument();
	/** A click on a tab selects its pattern. */
	void testPatternTabClick();
};

#endif	// H2C_GUI_SHORTCUTS_PATTERN_EDITOR_TEST_H
