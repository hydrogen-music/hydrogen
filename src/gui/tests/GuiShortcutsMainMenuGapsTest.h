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

#ifndef H2C_GUI_SHORTCUTS_MAIN_MENU_GAPS_TEST_H
#define H2C_GUI_SHORTCUTS_MAIN_MENU_GAPS_TEST_H

#include "GuiTestFixture.h"

/** Main menu entries which had no shortcut action (proposal 0007,
 * Phase 1). */
class GuiShortcutsMainMenuGapsTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsMainMenuGapsTest );
	CPPUNIT_TEST( testMenuEntriesShowKeys );
	CPPUNIT_TEST( testNewPattern );
	CPPUNIT_TEST( testNewPatternCanBeCanceled );
	CPPUNIT_TEST( testEditPatternProperties );
	CPPUNIT_TEST( testSavePattern );
	CPPUNIT_TEST( testSavePatternWithoutPathCanBeCanceled );
	CPPUNIT_TEST( testDuplicatePattern );
	CPPUNIT_TEST( testDialogsCanBeCanceled );
	CPPUNIT_TEST( testShowMidiControlDialog );
	CPPUNIT_TEST_SUITE_END();

   public:
	/** Every main menu entry with an action shows its key. */
	void testMenuEntriesShowKeys();
	void testNewPattern();
	void testNewPatternCanBeCanceled();
	void testEditPatternProperties();
	void testSavePattern();
	void testSavePatternWithoutPathCanBeCanceled();
	void testDuplicatePattern();
	/** Actions only opening a dialog or writing files, canceled. */
	void testDialogsCanBeCanceled();
	void testShowMidiControlDialog();
};

#endif	// H2C_GUI_SHORTCUTS_MAIN_MENU_GAPS_TEST_H
