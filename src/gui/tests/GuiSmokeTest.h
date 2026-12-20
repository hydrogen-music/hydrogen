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

#ifndef H2C_GUI_SMOKE_TEST_H
#define H2C_GUI_SMOKE_TEST_H

#include "GuiTestFixture.h"

/** Checks the harness itself: the GUI is up, the fixture resets it, and a
 * bound shortcut reaches the GUI like a real key press. */
class GuiSmokeTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiSmokeTest );
	CPPUNIT_TEST( testMainWindowIsUp );
	CPPUNIT_TEST( testFixtureLoadsTestSong );
	CPPUNIT_TEST( testShortcutAddInstrumentUndoRedo );
	CPPUNIT_TEST( testResetStateRevertsChanges );
	CPPUNIT_TEST( testListenerReaddedAtSameAddress );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testMainWindowIsUp();
	void testFixtureLoadsTestSong();
	void testShortcutAddInstrumentUndoRedo();
	void testResetStateRevertsChanges();
	/** A listener destroyed during event dispatch whose address is reused by
	 * a new listener must be called once and be gone once the new one is
	 * removed. */
	void testListenerReaddedAtSameAddress();
};

#endif	// H2C_GUI_SMOKE_TEST_H
