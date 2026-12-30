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
 * along with this program; if not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_MIDI_IMPORT_TEST_H
#define H2C_MIDI_IMPORT_TEST_H

#include <cppunit/TestCase.h>
#include <cppunit/extensions/HelperMacros.h>

class MidiImportTest : public CppUnit::TestCase {
	CPPUNIT_TEST_SUITE( MidiImportTest );
	CPPUNIT_TEST( testParseSMF0Basic );
	CPPUNIT_TEST( testParseSMF1MultiTrack );
	CPPUNIT_TEST( testParseSMF2Sequential );
	CPPUNIT_TEST( testParseMalformedInputs );
	CPPUNIT_TEST( testParseExportRoundTrip );
	CPPUNIT_TEST( testImportSimpleBarsAndDeduplication );
	CPPUNIT_TEST( testImportExactOnly );
	CPPUNIT_TEST( testImportQuantization );
	CPPUNIT_TEST( testImportTimeSignatureChanges );
	CPPUNIT_TEST( testImportTempoMarkers );
	CPPUNIT_TEST( testImportExplicitMappingAndChannelFilter );
	CPPUNIT_TEST( testImportEmptyAndInvalid );
	CPPUNIT_TEST( testImportXmlRoundTrip );
	CPPUNIT_TEST_SUITE_END();

   public:
	void tearDown() override;

	void testParseSMF0Basic();
	void testParseSMF1MultiTrack();
	void testParseSMF2Sequential();
	void testParseMalformedInputs();
	void testParseExportRoundTrip();
	void testImportSimpleBarsAndDeduplication();
	void testImportExactOnly();
	void testImportQuantization();
	void testImportTimeSignatureChanges();
	void testImportTempoMarkers();
	void testImportExplicitMappingAndChannelFilter();
	void testImportEmptyAndInvalid();
	void testImportXmlRoundTrip();
};

#endif
