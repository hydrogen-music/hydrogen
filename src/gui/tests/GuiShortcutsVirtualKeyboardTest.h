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

#ifndef H2C_GUI_SHORTCUTS_VIRTUAL_KEYBOARD_TEST_H
#define H2C_GUI_SHORTCUTS_VIRTUAL_KEYBOARD_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the category `VirtualKeyboard` (proposal 0007, Phase T).
 *
 * A key of the virtual keyboard plays its note like an incoming MIDI note.
 * Playback is not observable, so the keys are checked while recording, which
 * adds the notes to the selected pattern as undoable edits. */
class GuiShortcutsVirtualKeyboardTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsVirtualKeyboardTest );
	CPPUNIT_TEST( testKeysRecordTheirNotes );
	CPPUNIT_TEST( testKeysDoNotRecordWhileStopped );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testKeysRecordTheirNotes();
	void testKeysDoNotRecordWhileStopped();
};

#endif	// H2C_GUI_SHORTCUTS_VIRTUAL_KEYBOARD_TEST_H
