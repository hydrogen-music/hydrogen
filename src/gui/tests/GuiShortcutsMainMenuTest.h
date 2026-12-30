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

#ifndef H2C_GUI_SHORTCUTS_MAIN_MENU_TEST_H
#define H2C_GUI_SHORTCUTS_MAIN_MENU_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the category `MainMenu` (proposal 0007, Phase T).
 *
 * Actions opening a dialog are checked for the dialog they open. Where the
 * effect of accepting it is cheap to check, the test goes through with it.
 * Otherwise the dialog is canceled and the song must stay unchanged. */
class GuiShortcutsMainMenuTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsMainMenuTest );
	CPPUNIT_TEST( testNewSong );
	CPPUNIT_TEST( testNewSongCanBeCanceled );
	CPPUNIT_TEST( testOpenSong );
	CPPUNIT_TEST( testOpenDemoSong );
	CPPUNIT_TEST( testSaveSong );
	CPPUNIT_TEST( testDialogsCanBeCanceled );
	CPPUNIT_TEST( testImportMidi );
	CPPUNIT_TEST( testExportLilyPond );
	CPPUNIT_TEST( testOpenPattern );
	CPPUNIT_TEST( testQuitCanBeCanceled );
	CPPUNIT_TEST( testUndoRedo );
	CPPUNIT_TEST( testShowUndoHistory );
	CPPUNIT_TEST( testNewDrumkit );
	CPPUNIT_TEST( testSaveDrumkitToSoundLibraryCanBeCanceled );
	CPPUNIT_TEST( testAddInstrument );
	CPPUNIT_TEST( testAddComponentCanBeCanceled );
	CPPUNIT_TEST( testWindowToggles );
	CPPUNIT_TEST( testViewToggles );
	CPPUNIT_TEST( testFullscreenToggle );
	CPPUNIT_TEST( testInfoWindows );
	CPPUNIT_TEST( testLogLevels );
	CPPUNIT_TEST( testOpenLogFile );
	CPPUNIT_TEST( testDebugPrintObjects );
	CPPUNIT_TEST( testOpenManual );
	CPPUNIT_TEST( testShowReportBug );
	CPPUNIT_TEST( testShowDonate );
	CPPUNIT_TEST( testPreferencesListsExtraCategories );
	CPPUNIT_TEST( testPreferencesShortcutOrder );
	CPPUNIT_TEST( testPreferencesShowsArgumentCount );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testNewSong();
	void testNewSongCanBeCanceled();
	void testOpenSong();
	void testOpenDemoSong();
	void testSaveSong();
	/** All actions only opening a dialog, which is canceled. */
	void testDialogsCanBeCanceled();
	void testImportMidi();
	void testExportLilyPond();
	void testOpenPattern();
	void testQuitCanBeCanceled();
	void testUndoRedo();
	void testShowUndoHistory();
	void testNewDrumkit();
	void testSaveDrumkitToSoundLibraryCanBeCanceled();
	void testAddInstrument();
	void testAddComponentCanBeCanceled();
	void testWindowToggles();
	void testViewToggles();
	void testFullscreenToggle();
	void testInfoWindows();
	void testLogLevels();
	void testOpenLogFile();
	void testDebugPrintObjects();
	void testOpenManual();
	void testShowReportBug();
	void testShowDonate();
	/** *Preferences > Shortcuts* lists an action under each of its
	 * categories. */
	void testPreferencesListsExtraCategories();
	/** Only the list of all shortcuts is sorted by category. A single
	 * category lists its actions in the order of their IDs. */
	void testPreferencesShortcutOrder();
	/** A narrow column tells the actions asking for arguments apart. */
	void testPreferencesShowsArgumentCount();
};

#endif	// H2C_GUI_SHORTCUTS_MAIN_MENU_TEST_H
