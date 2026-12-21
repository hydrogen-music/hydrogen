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

#ifndef H2C_PLUGIN_MIDI_TEST_H
#define H2C_PLUGIN_MIDI_TEST_H

#include <cppunit/extensions/HelperMacros.h>

class PluginMidiTest : public CppUnit::TestFixture {
	CPPUNIT_TEST_SUITE( PluginMidiTest );
	CPPUNIT_TEST( testNoteOnMapsToInstrument );
	CPPUNIT_TEST( testNoteVelocity );
	CPPUNIT_TEST( testControlChangeAction );
	CPPUNIT_TEST( testEventsDispatchInOffsetOrder );
	CPPUNIT_TEST( testQueueDrainedAfterProcess );
	CPPUNIT_TEST( testOutputReachesHostInOffsetOrder );
	CPPUNIT_TEST( testOutputBeyondBlockCarriesOver );
	CPPUNIT_TEST( testOutputDropsUnsupportedMessages );
	CPPUNIT_TEST( testOutputQueueIsBounded );
	CPPUNIT_TEST( testOutputFromOtherThreads );
	CPPUNIT_TEST( testPlayedNoteIsSentToHost );
	CPPUNIT_TEST( testPluginExposesMidiOutputPerBlock );
	CPPUNIT_TEST_SUITE_END();

public:
	void testNoteOnMapsToInstrument();
	void testNoteVelocity();
	void testControlChangeAction();
	void testEventsDispatchInOffsetOrder();
	void testQueueDrainedAfterProcess();
	/** Outgoing messages are handed to the host at the end of the block they
	 * were sent in, encoded and ordered by sample offset. */
	void testOutputReachesHostInOffsetOrder();
	/** Messages scheduled beyond the current block are handed over in the
	 * block they belong to. */
	void testOutputBeyondBlockCarriesOver();
	/** MIDI clock and transport (ADR 0026) and messages without a valid
	 * channel never reach the host. */
	void testOutputDropsUnsupportedMessages();
	void testOutputQueueIsBounded();
	/** Messages sent from other threads (GUI actions) while the host processes
	 * are all delivered. */
	void testOutputFromOtherThreads();
	/** A note played by the engine reaches the host as Note-On on the
	 * instrument's MIDI output channel and note. */
	void testPlayedNoteIsSentToHost();
	/** HydrogenPlugin hands the format shims each block's output, and only
	 * that block's. */
	void testPluginExposesMidiOutputPerBlock();
};

#endif
