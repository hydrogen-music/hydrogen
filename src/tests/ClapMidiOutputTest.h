/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
 *
 * http://www.hydrogen-music.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_CLAP_MIDI_OUTPUT_TEST_H
#define H2C_CLAP_MIDI_OUTPUT_TEST_H

#ifdef H2_TEST_HAVE_CLAP

#include <cppunit/extensions/HelperMacros.h>

/** Conversion of the engine's outgoing MIDI into CLAP events (ADR 0042). */
class ClapMidiOutputTest : public CppUnit::TestFixture {
	CPPUNIT_TEST_SUITE( ClapMidiOutputTest );
	CPPUNIT_TEST( testNoteOnBecomesNoteEvent );
	CPPUNIT_TEST( testNoteOffBecomesNoteEvent );
	CPPUNIT_TEST( testControlChangeBecomesMidiEvent );
	CPPUNIT_TEST( testRejectedByHost );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testNoteOnBecomesNoteEvent();
	/** Note-Off as well as Note-On with zero velocity. */
	void testNoteOffBecomesNoteEvent();
	void testControlChangeBecomesMidiEvent();
	void testRejectedByHost();
};

#endif	// H2_TEST_HAVE_CLAP

#endif	// H2C_CLAP_MIDI_OUTPUT_TEST_H
