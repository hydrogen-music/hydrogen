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


#ifndef H2C_GUI_SHORTCUTS_INSTRUMENT_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_INSTRUMENT_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Stepping and toggling the properties of the selected instrument in the
 * #InstrumentEditor. */
class GuiShortcutsInstrumentEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsInstrumentEditorTest );
	CPPUNIT_TEST( testRotaries );
	CPPUNIT_TEST( testPitch );
	CPPUNIT_TEST( testSpinBoxes );
	CPPUNIT_TEST( testHihatRange );
	CPPUNIT_TEST( testToggles );
	CPPUNIT_TEST( testFilterBypassed );
	CPPUNIT_TEST( testStripFilterCutoff );
	CPPUNIT_TEST( testWithoutInstrument );
	CPPUNIT_TEST_SUITE_END();

   public:
	/** Each rotary steps by its arrow key step and is clamped to its range.
	 * Consecutive presses are one undo step. */
	void testRotaries();
	/** Coarse steps by semitones, fine by cents. Both are one undo step. */
	void testPitch();
	/** Each spin box steps by one, into and out of its "off" value, and is
	 * clamped to its range. Consecutive presses are one undo step. */
	void testSpinBoxes();
	/** The minimum of the hi-hat range does not exceed its maximum and the
	 * other way round. */
	void testHihatRange();
	/** Filter, stop notes and apply velocity. One undo step per press. */
	void testToggles();
	/** As the rotaries, cutoff and resonance are inactive while the filter is
	 * bypassed. */
	void testFilterBypassed();
	/** Selects the instrument asked for and sets the cutoff through its
	 * rotary, in the range of the rotary. Consecutive presses are one undo
	 * step. Like the rotary, it does nothing while the filter is
	 * bypassed. */
	void testStripFilterCutoff();
	void testWithoutInstrument();
};

#endif
