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


#ifndef H2C_GUI_SHORTCUTS_SOUND_LIBRARY_TEST_H
#define H2C_GUI_SHORTCUTS_SOUND_LIBRARY_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the category `SoundLibrary` (proposal 0007, Phase 14). None
 * of them is undoable. */
class GuiShortcutsSoundLibraryTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsSoundLibraryTest );
	CPPUNIT_TEST( testTreeSelectAboveAndBelow );
	CPPUNIT_TEST( testTreeSelectionLikeClick );
	CPPUNIT_TEST( testTreeSelectSkipsFilteredItems );
	CPPUNIT_TEST( testExpandAndCollapse );
	CPPUNIT_TEST( testActionsFocusTree );
	CPPUNIT_TEST( testBoundKeysReachActionsInFocusedTree );
	CPPUNIT_TEST( testOpenDialogTreeKeepsItsKeys );
	CPPUNIT_TEST( testRescan );
	CPPUNIT_TEST( testFocusSearch );
	CPPUNIT_TEST( testMenuEntriesShowKeys );
	CPPUNIT_TEST( testDrumkitLoad );
	CPPUNIT_TEST( testInstrumentAdd );
	CPPUNIT_TEST( testPatternAdd );
	CPPUNIT_TEST( testPropertiesAndDuplicate );
	CPPUNIT_TEST( testDeleteReadOnlyIsNoOp );
	CPPUNIT_TEST( testDeleteUserPattern );
	CPPUNIT_TEST( testDrumkitExport );
	CPPUNIT_TEST( testSongLoadAndOnlineImport );
	CPPUNIT_TEST( testFolderAddAndRemove );
	CPPUNIT_TEST_SUITE_END();

   public:
	/** No test may outrun the background initial scan of the
	 * SoundLibraryDatabase filling the trees. */
	void setUp() override;

	/** Each tree is shown and its visible items are walked, whatever their
	 * level. The actions stop at both ends. */
	void testTreeSelectAboveAndBelow();
	/** The new item becomes the only selected one. */
	void testTreeSelectionLikeClick();
	/** Items hidden by the search are skipped. */
	void testTreeSelectSkipsFilteredItems();
	/** Act on the current item of the shown tree only. */
	void testExpandAndCollapse();
	/** The tree gets the focus, which marks its current item. */
	void testActionsFocusTree();
	/** After a click into a tree, keys bound to actions still trigger them
	 * instead of the keyboard search of the tree. Other keys are left to
	 * the tree. */
	void testBoundKeysReachActionsInFocusedTree();
	/** The tree of the Open from Library dialog has no shortcuts and keeps
	 * all its keys. */
	void testOpenDialogTreeKeepsItsKeys();
	void testRescan();
	void testFocusSearch();

	// Context menu entries. They act like their entry in the menu of the
	// current item and are no-ops where it is missing or disabled.
	/** The keys are shown in the context menus. */
	void testMenuEntriesShowKeys();
	/** Undoable like loading a drumkit by the menu. */
	void testDrumkitLoad();
	/** Acts on all selected instruments. */
	void testInstrumentAdd();
	/** Acts on all selected patterns. */
	void testPatternAdd();
	/** Their dialogs are shown for a single item only. */
	void testPropertiesAndDuplicate();
	/** Disabled for system items. */
	void testDeleteReadOnlyIsNoOp();
	void testDeleteUserPattern();
	void testDrumkitExport();
	void testSongLoadAndOnlineImport();
	/** Removing is possible for custom folders only. */
	void testFolderAddAndRemove();
};

#endif
