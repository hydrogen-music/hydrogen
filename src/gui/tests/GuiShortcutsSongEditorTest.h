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

#ifndef H2C_GUI_SHORTCUTS_SONG_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_SONG_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Actions of the popup menu of #SongEditorPatternList and navigation
 * through its rows. They act on the selected pattern. */
class GuiShortcutsSongEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsSongEditorTest );
	CPPUNIT_TEST( testPopupEntriesShowKeys );
	CPPUNIT_TEST( testFillAndClearCells );
	CPPUNIT_TEST( testSelectCells );
	CPPUNIT_TEST( testReplacePattern );
	CPPUNIT_TEST( testDeletePattern );
	CPPUNIT_TEST( testRenamePattern );
	CPPUNIT_TEST( testToggleVirtualPattern );
	CPPUNIT_TEST( testCanceledDialogsChangeNothing );
	CPPUNIT_TEST( testSelectPatternBelowAndAbove );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testPopupEntriesShowKeys();
	void testFillAndClearCells();
	void testSelectCells();
	void testReplacePattern();
	void testDeletePattern();
	void testRenamePattern();
	void testToggleVirtualPattern();
	void testCanceledDialogsChangeNothing();
	/** Moves the selected pattern and the cursor of the song editor and
	 * stops at the first and last pattern. */
	void testSelectPatternBelowAndAbove();
};

#endif	// H2C_GUI_SHORTCUTS_SONG_EDITOR_TEST_H
