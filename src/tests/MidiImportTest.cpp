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

#include <MidiImportTest.h>

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/Helpers/Filesystem.h>
#include <core/Midi/Midi.h>
#include <core/Midi/MidiImport.h>
#include <core/Midi/SMF.h>
#include <core/Midi/SMFReader.h>
#include <core/Timeline.h>

#include "TestHelper.h"

using namespace H2Core;

namespace {

void appendByte( QByteArray& buf, int nValue )
{
	buf.append( static_cast<char>( nValue & 0xFF ) );
}

void appendWord( QByteArray& buf, int nValue )
{
	appendByte( buf, ( nValue >> 8 ) & 0xFF );
	appendByte( buf, nValue & 0xFF );
}

void appendDWord( QByteArray& buf, qint64 nValue )
{
	appendByte( buf, ( nValue >> 24 ) & 0xFF );
	appendByte( buf, ( nValue >> 16 ) & 0xFF );
	appendByte( buf, ( nValue >> 8 ) & 0xFF );
	appendByte( buf, nValue & 0xFF );
}

void appendVarLen( QByteArray& buf, qint64 nValue )
{
	qint64 nBuffer = nValue & 0x7F;
	while ( ( nValue >>= 7 ) > 0 ) {
		nBuffer <<= 8;
		nBuffer |= ( ( nValue & 0x7F ) | 0x80 );
	}
	while ( true ) {
		appendByte( buf, nBuffer & 0xFF );
		if ( nBuffer & 0x80 ) {
			nBuffer >>= 8;
		}
		else {
			break;
		}
	}
}

QByteArray makeHeader( int nFormat, int nTracks, int nPPQ )
{
	QByteArray buf;
	buf.append( "MThd", 4 );
	appendDWord( buf, 6 );
	appendWord( buf, nFormat );
	appendWord( buf, nTracks );
	appendWord( buf, nPPQ );
	return buf;
}

QByteArray makeTrack( const QByteArray& events )
{
	QByteArray buf;
	buf.append( "MTrk", 4 );
	appendDWord( buf, events.size() + 4 );
	buf.append( events );
	appendByte( buf, 0x00 );
	appendByte( buf, 0xFF );
	appendByte( buf, 0x2F );
	appendByte( buf, 0x00 );
	return buf;
}

void addMeta( QByteArray& track, int nDelta, int nType, const QByteArray& data )
{
	appendVarLen( track, nDelta );
	appendByte( track, 0xFF );
	appendByte( track, nType );
	appendVarLen( track, data.size() );
	track.append( data );
}

void addTempo( QByteArray& track, int nDelta, int nMicrosPerQuarter )
{
	QByteArray data;
	appendByte( data, ( nMicrosPerQuarter >> 16 ) & 0xFF );
	appendByte( data, ( nMicrosPerQuarter >> 8 ) & 0xFF );
	appendByte( data, nMicrosPerQuarter & 0xFF );
	addMeta( track, nDelta, 0x51, data );
}

void addTimeSignature(
	QByteArray& track, int nDelta, int nNumerator, int nDenominatorLog2 )
{
	QByteArray data;
	appendByte( data, nNumerator );
	appendByte( data, nDenominatorLog2 );
	appendByte( data, 24 );
	appendByte( data, 8 );
	addMeta( track, nDelta, 0x58, data );
}

void addNoteOn(
	QByteArray& track, int nDelta, int nChannel0, int nNote, int nVelocity )
{
	appendVarLen( track, nDelta );
	appendByte( track, 0x90 | ( nChannel0 & 0x0F ) );
	appendByte( track, nNote );
	appendByte( track, nVelocity );
}

void addNoteOff(
	QByteArray& track, int nDelta, int nChannel0, int nNote, int nVelocity = 0 )
{
	appendVarLen( track, nDelta );
	appendByte( track, 0x80 | ( nChannel0 & 0x0F ) );
	appendByte( track, nNote );
	appendByte( track, nVelocity );
}

/** Adds a 4/4 bar of drum notes at absolute tick nBar * nBarTicks.
 * @param nLast Running absolute tick of @a track (delta cursor). */
void addBar(
	QByteArray& track, int& nLast, int nBar, int nPPQ, int nKickVel,
	int nSnareVel, int nHatVel = 0 )
{
	const int nStart = nBar * nPPQ * 4;

	auto addHit = [&]( int nTick, int nNote, int nVel ) {
		if ( nVel <= 0 ) {
			return;
		}
		appendVarLen( track, nTick - nLast );
		appendByte( track, 0x99 );  // channel 10 (zero-based 9)
		appendByte( track, nNote );
		appendByte( track, nVel );
		nLast = nTick;
		addNoteOff( track, 120, 9, nNote );
		nLast += 120;
	};

	addHit( nStart, 36, nKickVel );
	addHit( nStart + nPPQ / 2, 42, nHatVel );
	addHit( nStart + nPPQ, 38, nSnareVel );
}

QByteArray makeSimpleSong( int nPPQ = 480 )
{
	QByteArray track;
	int nLast = 0;
	addTempo( track, 0, 500000 );
	addTimeSignature( track, 0, 4, 2 );
	addBar( track, nLast, 0, nPPQ, 100, 90, 60 );
	addBar( track, nLast, 1, nPPQ, 100, 90, 60 );
	addBar( track, nLast, 2, nPPQ, 105, 90, 60 );
	addBar( track, nLast, 3, nPPQ, 0, 90, 0 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, nPPQ ) );
	midi.append( makeTrack( track ) );
	return midi;
}

std::shared_ptr<Song> makeBaseSong()
{
	auto pSong = std::make_shared<Song>();
	auto pDrumkit = Drumkit::load(
		Filesystem::drumkitPathFromDir(
			Filesystem::systemDrumkitsDir() + "/GMRockKit" ),
		true, nullptr, true, nullptr
	);
	if ( pDrumkit == nullptr ) {
		pDrumkit = Drumkit::getEmptyDrumkit();
	}
	pSong->setDrumkit( pDrumkit );
	return pSong;
}

int countNotes( std::shared_ptr<Pattern> pPattern )
{
	if ( pPattern == nullptr || pPattern->getNotes() == nullptr ) {
		return 0;
	}
	return static_cast<int>( pPattern->getNotes()->size() );
}

std::shared_ptr<Note> findNote(
	std::shared_ptr<Pattern> pPattern, int nPosition, Instrument::Id id )
{
	for ( const auto& [ nPos, pNote ] : *pPattern->getNotes() ) {
		if ( nPos == nPosition && pNote != nullptr &&
			 pNote->getInstrumentId() == id ) {
			return pNote;
		}
	}
	return nullptr;
}

}  // namespace

void MidiImportTest::tearDown()
{
}

void MidiImportTest::testParseSMF0Basic()
{
	___INFOLOG( "" );
	QByteArray track;
	addTempo( track, 0, 500000 );
	addTimeSignature( track, 0, 4, 2 );
	QByteArray sName = "Drums";
	addMeta( track, 0, 0x03, sName );

	// Running status: the second Note On omits the status byte.
	appendVarLen( track, 0 );
	appendByte( track, 0x99 );
	appendByte( track, 36 );
	appendByte( track, 100 );
	appendVarLen( track, 480 );
	appendByte( track, 38 );
	appendByte( track, 80 );
	addNoteOff( track, 240, 9, 36 );
	addNoteOff( track, 480, 9, 38 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, 480 ) );
	midi.append( makeTrack( track ) );

	SMFReader reader;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::None ),
		static_cast<int>( reader.read( midi ) ) );
	CPPUNIT_ASSERT_EQUAL( 480, reader.getPPQ() );
	CPPUNIT_ASSERT_EQUAL( 1, reader.getTrackCount() );
	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( reader.getNotes().size() ) );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( reader.getTempos().size() ) );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		120.0f, reader.getTempos()[ 0 ].fBpm, 1e-4 );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( reader.getTimeSignatures().size() ) );
	CPPUNIT_ASSERT_EQUAL( 4, reader.getTimeSignatures()[ 0 ].nNumerator );
	CPPUNIT_ASSERT_EQUAL( 4, reader.getTimeSignatures()[ 0 ].nDenominator );
	CPPUNIT_ASSERT_EQUAL( std::string( "Drums" ), reader.getSongName().toStdString() );

	const auto& first = reader.getNotes()[ 0 ];
	CPPUNIT_ASSERT_EQUAL( 0, first.nTick );
	CPPUNIT_ASSERT_EQUAL( 36, static_cast<int>( first.note ) );
	CPPUNIT_ASSERT_EQUAL( 100, static_cast<int>( first.velocity ) );
	CPPUNIT_ASSERT_EQUAL( 720, first.nDuration );
	CPPUNIT_ASSERT_EQUAL( 10, static_cast<int>( first.channel ) );

	const auto& second = reader.getNotes()[ 1 ];
	CPPUNIT_ASSERT_EQUAL( 480, second.nTick );
	CPPUNIT_ASSERT_EQUAL( 38, static_cast<int>( second.note ) );
	CPPUNIT_ASSERT_EQUAL( 80, static_cast<int>( second.velocity ) );
	CPPUNIT_ASSERT_EQUAL( 720, second.nDuration );
	___INFOLOG( "passed" );
}

void MidiImportTest::testParseSMF1MultiTrack()
{
	___INFOLOG( "" );
	QByteArray tempoTrack;
	addTempo( tempoTrack, 0, 400000 );
	addTimeSignature( tempoTrack, 0, 4, 2 );

	QByteArray track1;
	appendVarLen( track1, 0 );
	appendByte( track1, 0x90 );
	appendByte( track1, 36 );
	appendByte( track1, 100 );
	addNoteOff( track1, 120, 0, 36 );
	// Overlapping notes on the same channel and pitch (stacked).
	addNoteOn( track1, 60, 0, 36, 90 );
	addNoteOff( track1, 120, 0, 36 );

	QByteArray track2;
	addNoteOn( track2, 240, 9, 42, 70 );
	addNoteOff( track2, 60, 9, 42 );

	QByteArray midi;
	midi.append( makeHeader( 1, 3, 960 ) );
	midi.append( makeTrack( tempoTrack ) );
	midi.append( makeTrack( track1 ) );
	midi.append( makeTrack( track2 ) );

	SMFReader reader;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::None ),
		static_cast<int>( reader.read( midi ) ) );
	CPPUNIT_ASSERT_EQUAL( 3, reader.getTrackCount() );
	CPPUNIT_ASSERT_EQUAL( 3, static_cast<int>( reader.getNotes().size() ) );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( reader.getNotes()[ 0 ].channel ) );
	CPPUNIT_ASSERT_EQUAL( 120, reader.getNotes()[ 0 ].nDuration );
	CPPUNIT_ASSERT_EQUAL( 180, reader.getNotes()[ 1 ].nTick );
	CPPUNIT_ASSERT_EQUAL( 120, reader.getNotes()[ 1 ].nDuration );
	CPPUNIT_ASSERT_EQUAL( 240, reader.getNotes()[ 2 ].nTick );
	CPPUNIT_ASSERT_EQUAL( 10, static_cast<int>( reader.getNotes()[ 2 ].channel ) );
	___INFOLOG( "passed" );
}

void MidiImportTest::testParseSMF2Sequential()
{
	___INFOLOG( "" );
	QByteArray track1;
	addNoteOn( track1, 0, 9, 36, 100 );
	addNoteOff( track1, 100, 9, 36 );

	QByteArray track2;
	addNoteOn( track2, 0, 9, 38, 80 );
	addNoteOff( track2, 100, 9, 38 );

	QByteArray midi;
	midi.append( makeHeader( 2, 2, 480 ) );
	midi.append( makeTrack( track1 ) );
	midi.append( makeTrack( track2 ) );

	SMFReader reader;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::None ),
		static_cast<int>( reader.read( midi ) ) );
	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( reader.getNotes().size() ) );
	CPPUNIT_ASSERT_EQUAL( 0, reader.getNotes()[ 0 ].nTick );
	CPPUNIT_ASSERT_EQUAL( 100, reader.getNotes()[ 1 ].nTick );
	___INFOLOG( "passed" );
}

void MidiImportTest::testParseMalformedInputs()
{
	___INFOLOG( "" );
	SMFReader reader;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::InvalidHeader ),
		static_cast<int>( reader.read( QByteArray() ) ) );

	QByteArray badMagic = makeHeader( 0, 1, 480 );
	badMagic[ 0 ] = 'X';
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::InvalidHeader ),
		static_cast<int>( reader.read( badMagic ) ) );

	QByteArray smpte = makeHeader( 0, 1, 0 );
	appendWord( smpte, 0xE728 );
	smpte.append( makeTrack( QByteArray() ) );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::InvalidDivision ),
		static_cast<int>( reader.read( smpte ) ) );

	QByteArray badFormat = makeHeader( 3, 1, 480 );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::UnsupportedFormat ),
		static_cast<int>( reader.read( badFormat ) ) );

	QByteArray truncated = makeHeader( 0, 1, 480 );
	truncated.append( "MTrk", 4 );
	appendDWord( truncated, 100 );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::TruncatedTrack ),
		static_cast<int>( reader.read( truncated ) ) );

	QByteArray noEnd = makeHeader( 0, 1, 480 );
	QByteArray events;
	addNoteOn( events, 0, 9, 36, 100 );
	noEnd.append( makeTrack( events ) );
	noEnd.chop( 4 );  // remove EndOfTrack
	// Fix the chunk length after chopping.
	appendDWord( noEnd, 0 );  // placeholder replaced below
	{
		QByteArray rebuilt = makeHeader( 0, 1, 480 );
		QByteArray trk = makeTrack( events );
		trk.chop( 4 );
		const int nTrackData = trk.size() - 8;
		appendDWord( rebuilt, 0 );
		// Rebuild with correct length directly.
		rebuilt = makeHeader( 0, 1, 480 );
		rebuilt.append( "MTrk", 4 );
		appendDWord( rebuilt, nTrackData );
		rebuilt.append( events );
		CPPUNIT_ASSERT_EQUAL(
			static_cast<int>( SMFReader::Error::MissingEndOfTrack ),
			static_cast<int>( reader.read( rebuilt ) ) );
	}

	QByteArray vlqOverflow = makeHeader( 0, 1, 480 );
	QByteArray badEvents;
	for ( int i = 0; i < 5; ++i ) {
		appendByte( badEvents, 0x80 );
	}
	appendByte( badEvents, 0x00 );
	vlqOverflow.append( makeTrack( badEvents ) );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::MalformedEvent ),
		static_cast<int>( reader.read( vlqOverflow ) ) );
	___INFOLOG( "passed" );
}

void MidiImportTest::testParseExportRoundTrip()
{
	___INFOLOG( "" );
	const auto sSongFile = H2TEST_FILE( "functional/test.h2song" );
	const auto sOutFile = Filesystem::tmpFilePath( "smf-import-roundtrip.mid" );
	auto pWriter = std::make_shared<SMF1WriterSingle>( true );
	TestHelper::exportMIDI( sSongFile, sOutFile, pWriter, false );

	SMFReader reader;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( SMFReader::Error::None ),
		static_cast<int>( reader.readFile( sOutFile ) ) );
	CPPUNIT_ASSERT_EQUAL( SMF::nTicksPerQuarter, reader.getPPQ() );
	CPPUNIT_ASSERT( reader.getNotes().size() >= 1 );
	CPPUNIT_ASSERT( reader.getTempos().size() >= 1 );
	CPPUNIT_ASSERT( reader.getTimeSignatures().size() >= 1 );
	Filesystem::rm( sOutFile );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportSimpleBarsAndDeduplication()
{
	___INFOLOG( "" );
	MidiImportOptions options;
	CPPUNIT_ASSERT_EQUAL( 12, options.nQuantizeTicks );
	CPPUNIT_ASSERT_EQUAL( 8, options.nVelocityTolerance );
	CPPUNIT_ASSERT( options.bDetectSimilarBars );

	const auto result = MidiImport::importFromData(
		makeSimpleSong(), makeBaseSong(), options, nullptr );
	CPPUNIT_ASSERT( result.bSuccess );
	CPPUNIT_ASSERT( result.pSong != nullptr );
	CPPUNIT_ASSERT_EQUAL( 4, result.stats.nBars );
	CPPUNIT_ASSERT_EQUAL( 2, result.stats.nUniquePatterns );
	CPPUNIT_ASSERT_EQUAL( 1, result.stats.nExactReusedBars );
	CPPUNIT_ASSERT_EQUAL( 1, result.stats.nSimilarReusedBars );

	const auto pSong = result.pSong;
	const auto pColumns = pSong->getPatternGroupVector();
	CPPUNIT_ASSERT_EQUAL( 4, static_cast<int>( pColumns->size() ) );
	CPPUNIT_ASSERT_EQUAL( 2, pSong->getPatternList()->size() );

	const auto pFirst = pColumns->at( 0 )->get( 0 );
	const auto pSecond = pColumns->at( 1 )->get( 0 );
	const auto pThird = pColumns->at( 2 )->get( 0 );
	const auto pFourth = pColumns->at( 3 )->get( 0 );
	CPPUNIT_ASSERT( pFirst == pSecond );
	CPPUNIT_ASSERT( pFirst == pThird );
	CPPUNIT_ASSERT( pFirst != pFourth );
	CPPUNIT_ASSERT_EQUAL( 192, pFirst->getLength() );
	CPPUNIT_ASSERT_EQUAL( 4, pFirst->getDenominator() );

	const auto pDrumkit = pSong->getDrumkit();
	const auto pKick =
		pDrumkit->getInstruments()->find( Instrument::Id( 0 ) );
	const auto pSnare =
		pDrumkit->getInstruments()->find( Instrument::Id( 2 ) );
	CPPUNIT_ASSERT( pKick != nullptr && pSnare != nullptr );

	const auto pKickNote = findNote( pFirst, 0, pKick->getId() );
	CPPUNIT_ASSERT( pKickNote != nullptr );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		100.0f / 127.0f, pKickNote->getVelocity(), 1e-4 );
	const auto pSnareNote = findNote( pFirst, 48, pSnare->getId() );
	CPPUNIT_ASSERT( pSnareNote != nullptr );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		90.0f / 127.0f, pSnareNote->getVelocity(), 1e-4 );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportExactOnly()
{
	___INFOLOG( "" );
	MidiImportOptions options;
	options.nVelocityTolerance = 0;

	const auto result = MidiImport::importFromData(
		makeSimpleSong(), makeBaseSong(), options, nullptr );
	CPPUNIT_ASSERT( result.bSuccess );
	CPPUNIT_ASSERT_EQUAL( 3, result.stats.nUniquePatterns );
	CPPUNIT_ASSERT_EQUAL( 1, result.stats.nExactReusedBars );
	CPPUNIT_ASSERT_EQUAL( 0, result.stats.nSimilarReusedBars );
	const auto pColumns = result.pSong->getPatternGroupVector();
	CPPUNIT_ASSERT( pColumns->at( 0 )->get( 0 ) ==
					pColumns->at( 1 )->get( 0 ) );
	CPPUNIT_ASSERT( pColumns->at( 1 )->get( 0 ) !=
					pColumns->at( 2 )->get( 0 ) );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportQuantization()
{
	___INFOLOG( "" );
	// PPQ 480 -> 48 H2 ticks per quarter. Quantization to 1/16 (12 ticks).
	QByteArray track;
	addTempo( track, 0, 500000 );
	addTimeSignature( track, 0, 4, 2 );
	addNoteOn( track, 0, 9, 36, 100 );   // tick 0 -> 0
	addNoteOff( track, 10, 9, 36 );
	addNoteOn( track, 190, 9, 38, 90 );  // tick 190 -> H2 19 -> 24
	addNoteOff( track, 10, 9, 38 );
	addNoteOn( track, 4580, 9, 42, 80 ); // absolute 4780 -> H2 478 -> quantized 480
	addNoteOff( track, 10, 9, 42 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, 480 ) );
	midi.append( makeTrack( track ) );

	const auto result = MidiImport::importFromData(
		midi, makeBaseSong(), MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( result.bSuccess );
	CPPUNIT_ASSERT_EQUAL( 3, result.stats.nBars );
	const auto pDrumkit = result.pSong->getDrumkit();
	const auto pFirst = result.pSong->getPatternGroupVector()->at( 0 )->get( 0 );
	const auto pThird = result.pSong->getPatternGroupVector()->at( 2 )->get( 0 );
	CPPUNIT_ASSERT( findNote( pFirst, 0,
		pDrumkit->getInstruments()->find( Instrument::Id( 0 ) )->getId() ) != nullptr );
	CPPUNIT_ASSERT( findNote( pFirst, 24,
		pDrumkit->getInstruments()->find( Instrument::Id( 2 ) )->getId() ) != nullptr );
	CPPUNIT_ASSERT_EQUAL( 2, countNotes( pFirst ) );
	CPPUNIT_ASSERT( findNote( pThird, 96,
		pDrumkit->getInstruments()->find( Instrument::Id( 6 ) )->getId() ) != nullptr );
	CPPUNIT_ASSERT_EQUAL( 1, countNotes( pThird ) );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportTimeSignatureChanges()
{
	___INFOLOG( "" );
	QByteArray track;
	addTempo( track, 0, 500000 );
	addTimeSignature( track, 0, 4, 2 );  // 4/4 -> 192 ticks
	addNoteOn( track, 0, 9, 36, 100 );
	addNoteOff( track, 100, 9, 36 );
	addTimeSignature( track, 1820, 3, 2 );  // at 1920: 3/4 -> 144 ticks
	addNoteOn( track, 0, 9, 36, 100 );
	addNoteOff( track, 100, 9, 36 );
	addTimeSignature( track, 1340, 6, 3 );  // at 3360: 6/8 -> 144 ticks
	addNoteOn( track, 0, 9, 38, 90 );
	addNoteOff( track, 100, 9, 38 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, 480 ) );
	midi.append( makeTrack( track ) );

	const auto result = MidiImport::importFromData(
		midi, makeBaseSong(), MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( result.bSuccess );
	const auto pColumns = result.pSong->getPatternGroupVector();
	CPPUNIT_ASSERT_EQUAL( 3, static_cast<int>( pColumns->size() ) );
	CPPUNIT_ASSERT_EQUAL( 192, pColumns->at( 0 )->get( 0 )->getLength() );
	CPPUNIT_ASSERT_EQUAL( 4, pColumns->at( 0 )->get( 0 )->getDenominator() );
	CPPUNIT_ASSERT_EQUAL( 144, pColumns->at( 1 )->get( 0 )->getLength() );
	CPPUNIT_ASSERT_EQUAL( 4, pColumns->at( 1 )->get( 0 )->getDenominator() );
	CPPUNIT_ASSERT_EQUAL( 144, pColumns->at( 2 )->get( 0 )->getLength() );
	CPPUNIT_ASSERT_EQUAL( 8, pColumns->at( 2 )->get( 0 )->getDenominator() );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportTempoMarkers()
{
	___INFOLOG( "" );
	QByteArray track;
	addTempo( track, 0, 500000 );   // 120 BPM
	addTimeSignature( track, 0, 4, 2 );
	addNoteOn( track, 0, 9, 36, 100 );
	addNoteOff( track, 100, 9, 36 );
	addTempo( track, 1820, 428571 );  // 140 BPM at tick 1920 (bar 2)
	addNoteOn( track, 0, 9, 36, 100 );
	addNoteOff( track, 100, 9, 36 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, 480 ) );
	midi.append( makeTrack( track ) );

	const auto result = MidiImport::importFromData(
		midi, makeBaseSong(), MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( result.bSuccess );
	CPPUNIT_ASSERT( result.pSong->getIsTimelineActivated() );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 120.0f, result.pSong->getBpm(), 1e-3 );
	const auto pMarkers = result.pSong->getTimeline()->getAllTempoMarkers();
	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( pMarkers.size() ) );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 140.0f, pMarkers[ 1 ]->fBpm, 0.1f );
	CPPUNIT_ASSERT_EQUAL( 1, pMarkers[ 1 ]->nColumn );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportExplicitMappingAndChannelFilter()
{
	___INFOLOG( "" );
	QByteArray track;
	addTempo( track, 0, 500000 );
	addTimeSignature( track, 0, 4, 2 );
	addNoteOn( track, 0, 9, 36, 100 );  // channel 10, kick
	addNoteOff( track, 100, 9, 36 );
	addNoteOn( track, 48, 0, 38, 90 );  // channel 1, snare
	addNoteOff( track, 100, 0, 38 );

	QByteArray midi;
	midi.append( makeHeader( 0, 1, 480 ) );
	midi.append( makeTrack( track ) );

	const auto usages = MidiImport::collectNoteUsages( midi );
	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( usages.size() ) );

	{
		MidiImportOptions options;
		options.bRestrictToDrumChannel = true;
		options.drumChannel = Midi::ChannelDefault;
		const auto result = MidiImport::importFromData(
			midi, makeBaseSong(), options, nullptr );
		CPPUNIT_ASSERT( result.bSuccess );
		const auto pPattern =
			result.pSong->getPatternGroupVector()->at( 0 )->get( 0 );
		CPPUNIT_ASSERT_EQUAL( 1, countNotes( pPattern ) );
		CPPUNIT_ASSERT( findNote( pPattern, 0, Instrument::Id( 0 ) ) != nullptr );
	}

	{
		MidiImportOptions options;
		options.noteToInstrument[ Midi::noteFromInt( 38 ) ] = Instrument::Id( 0 );
		const auto result = MidiImport::importFromData(
			midi, makeBaseSong(), options, nullptr );
		CPPUNIT_ASSERT( result.bSuccess );
		const auto pPattern =
			result.pSong->getPatternGroupVector()->at( 0 )->get( 0 );
		CPPUNIT_ASSERT_EQUAL( 2, countNotes( pPattern ) );
		CPPUNIT_ASSERT(
			findNote( pPattern, 0, Instrument::Id( 0 ) ) != nullptr );
		CPPUNIT_ASSERT(
			findNote( pPattern, 12, Instrument::Id( 0 ) ) != nullptr );
	}
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportEmptyAndInvalid()
{
	___INFOLOG( "" );
	QByteArray empty;
	empty.append( makeHeader( 0, 0, 480 ) );
	const auto emptyResult = MidiImport::importFromData(
		empty, makeBaseSong(), MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( emptyResult.bSuccess );
	CPPUNIT_ASSERT_EQUAL( 0, emptyResult.stats.nBars );

	const auto badResult = MidiImport::importFromData(
		QByteArray( "not a midi file" ), makeBaseSong(),
		MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( !badResult.bSuccess );
	CPPUNIT_ASSERT( !badResult.sError.isEmpty() );

	CPPUNIT_ASSERT( !MidiImport::importFromFile(
		"/nonexistent/path/to/file.mid", makeBaseSong(),
		MidiImportOptions(), nullptr ).bSuccess );
	___INFOLOG( "passed" );
}

void MidiImportTest::testImportXmlRoundTrip()
{
	___INFOLOG( "" );
	const auto result = MidiImport::importFromData(
		makeSimpleSong(), makeBaseSong(), MidiImportOptions(), nullptr );
	CPPUNIT_ASSERT( result.bSuccess );

	const auto pXml = result.pSong->toXmlBuffer();
	const auto pLoaded = Song::fromXmlBuffer(
		pXml, Xml::Flag::Ipc, true, pTestHydrogen() );
	CPPUNIT_ASSERT( pLoaded != nullptr );
	CPPUNIT_ASSERT_EQUAL( 2, pLoaded->getPatternList()->size() );
	CPPUNIT_ASSERT_EQUAL(
		4, static_cast<int>( pLoaded->getPatternGroupVector()->size() ) );
	CPPUNIT_ASSERT( pLoaded->getPatternGroupVector()->at( 0 )->get( 0 ) ==
					pLoaded->getPatternGroupVector()->at( 1 )->get( 0 ) );
	___INFOLOG( "passed" );
}
