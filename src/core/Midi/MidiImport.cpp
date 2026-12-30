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

#include <core/Midi/MidiImport.h>

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/Globals.h>
#include <core/Hydrogen.h>
#include <core/Object.h>
#include <core/Timeline.h>

#include <QFile>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace H2Core {

namespace {

constexpr int nMaxBars = 10000;

struct Bar {
	int nStart;
	int nEnd;
	int nDenominator;
};

struct MappedNote {
	int nTick;
	int nVelocity;
	std::shared_ptr<Instrument> pInstrument;
};

struct BarNoteEntry {
	int nPosition;
	Instrument::Id instrumentId;
	int nVelocity;
};

struct CanonicalBar {
	int nLength;
	int nDenominator;
	std::string sLayoutKey;
	std::vector<BarNoteEntry> entries;
	std::shared_ptr<Pattern> pPattern;
};

std::string makeKey(
	int nLength, int nDenominator,
	const std::vector<BarNoteEntry>& entries, bool bIncludeVelocity )
{
	std::ostringstream out;
	out << nLength << ":" << nDenominator;
	for ( const auto& entry : entries ) {
		out << "|" << entry.nPosition << ","
			<< static_cast<int>( entry.instrumentId );
		if ( bIncludeVelocity ) {
			out << "," << entry.nVelocity;
		}
	}
	return out.str();
}

int barLength( int nNumerator, int nDenominator )
{
	if ( nDenominator <= 0 || nNumerator <= 0 ) {
		return 4 * H2Core::nTicksPerQuarter;
	}
	const double fTicks = 4.0 * H2Core::nTicksPerQuarter *
						  static_cast<double>( nNumerator ) /
						  static_cast<double>( nDenominator );
	return std::max( 1, static_cast<int>( std::llround( fTicks ) ) );
}

/** Derives bar boundaries from the time signature changes in the MIDI file.
 *
 * A time signature change starts a new bar at its tick, even if it occurs
 * before the end of the currently active bar. */
std::vector<Bar> buildBars(
	int nMaxTick, const std::vector<std::pair<int, std::pair<int, int>>>&
					  timeSignatures )
{
	std::vector<Bar> bars;
	int nCursor = 0;
	int nNumerator = 4, nDenominator = 4;
	std::size_t nNextTs = 0;

	while ( nCursor <= nMaxTick &&
			static_cast<int>( bars.size() ) < nMaxBars ) {
		while ( nNextTs < timeSignatures.size() &&
			   timeSignatures[ nNextTs ].first <= nCursor ) {
			nNumerator = timeSignatures[ nNextTs ].second.first;
			nDenominator = timeSignatures[ nNextTs ].second.second;
			++nNextTs;
		}

		const int nFullLength = barLength( nNumerator, nDenominator );
		int nEnd = nCursor + nFullLength;
		if ( nNextTs < timeSignatures.size() &&
			 timeSignatures[ nNextTs ].first < nEnd ) {
			nEnd = std::max( nCursor + 1, timeSignatures[ nNextTs ].first );
		}
		bars.push_back( { nCursor, nEnd, nDenominator } );
		nCursor = nEnd;
	}
	return bars;
}

/** Returns the index of the bar containing @a nTick, or -1. */
int findBar( const std::vector<Bar>& bars, int nTick )
{
	for ( std::size_t i = 0; i < bars.size(); ++i ) {
		if ( nTick >= bars[ i ].nStart && nTick < bars[ i ].nEnd ) {
			return static_cast<int>( i );
		}
	}
	return -1;
}

bool velocitiesSimilar( int nA, int nB, int nTolerance )
{
	return std::abs( nA - nB ) <= nTolerance;
}

float clampBpm( float fBpm )
{
	return std::clamp( fBpm, 30.0f, 500.0f );
}

}  // namespace

std::map<Midi::Note, Instrument::Id> MidiImport::defaultNoteToInstrument(
	std::shared_ptr<Drumkit> pDrumkit )
{
	std::map<Midi::Note, Instrument::Id> map;
	if ( pDrumkit == nullptr || pDrumkit->getInstruments() == nullptr ) {
		return map;
	}
	const auto pInstruments = pDrumkit->getInstruments();
	for ( int i = 0; i < pInstruments->size(); ++i ) {
		const auto pInstrument = pInstruments->get( i );
		if ( pInstrument == nullptr ) {
			continue;
		}
		const auto note = pInstrument->getMidiOutNote();
		if ( note != Midi::NoteInvalid && map.find( note ) == map.end() ) {
			map[ note ] = pInstrument->getId();
		}
	}
	for ( int i = 0; i < pInstruments->size(); ++i ) {
		const auto pInstrument = pInstruments->get( i );
		if ( pInstrument == nullptr || pInstrument->getMidiOutNote() !=
										   Midi::NoteInvalid ) {
			continue;
		}
		const auto note = Midi::noteFromInt(
			static_cast<int>( Midi::NoteOffset ) + i );
		if ( note != Midi::NoteInvalid && map.find( note ) == map.end() ) {
			map[ note ] = pInstrument->getId();
		}
	}
	return map;
}

int MidiImport::tickToH2( int nTick, int nPPQ )
{
	if ( nPPQ <= 0 || nTick <= 0 ) {
		return 0;
	}
	const double fScaled = static_cast<double>( nTick ) *
						   static_cast<double>( H2Core::nTicksPerQuarter ) /
						   static_cast<double>( nPPQ );
	if ( fScaled >= static_cast<double>( std::numeric_limits<int>::max() ) ) {
		return std::numeric_limits<int>::max();
	}
	return static_cast<int>( std::llround( fScaled ) );
}

std::vector<MidiNoteUsage> MidiImport::collectNoteUsages(
	const QByteArray& smfData )
{
	SMFReader reader;
	if ( reader.read( smfData ) != SMFReader::Error::None ) {
		return {};
	}
	std::map<std::pair<int, int>, MidiNoteUsage> counts;
	for ( const auto& note : reader.getNotes() ) {
		const auto key = std::make_pair(
			static_cast<int>( note.channel ), static_cast<int>( note.note ) );
		auto it = counts.find( key );
		if ( it == counts.end() ) {
			counts[ key ] = { note.channel, note.note, 1 };
		}
		else {
			++it->second.nCount;
		}
	}
	std::vector<MidiNoteUsage> usages;
	usages.reserve( counts.size() );
	for ( const auto& [ key, usage ] : counts ) {
		usages.push_back( usage );
	}
	return usages;
}

MidiImportResult MidiImport::importFromData(
	const QByteArray& smfData,
	std::shared_ptr<Song> pBaseSong,
	const MidiImportOptions& options,
	Hydrogen* pHydrogen )
{
	MidiImportResult result;
	SMFReader reader;
	const auto error = reader.read( smfData );
	result.readerError = error;
	if ( error != SMFReader::Error::None ) {
		result.sError = reader.getErrorString();
		return result;
	}

	auto pSong = Song::getEmptySong( pHydrogen );
	pSong->setPath( "" );
	if ( pBaseSong != nullptr ) {
		if ( pBaseSong->getDrumkit() != nullptr ) {
			pSong->setDrumkit(
				std::make_shared<Drumkit>( pBaseSong->getDrumkit() ) );
		}
		pSong->setName( pBaseSong->getName() );
		pSong->setAuthor( pBaseSong->getAuthor() );
		pSong->setNotes( pBaseSong->getNotes() );
		pSong->setLicense( pBaseSong->getLicense() );
	}
	if ( !reader.getSongName().isEmpty() ) {
		pSong->setName( reader.getSongName() );
	}
	pSong->setMode( Song::Mode::Song );

	const auto pDrumkit = pSong->getDrumkit();
	if ( pDrumkit == nullptr || pDrumkit->getInstruments() == nullptr ) {
		result.sError = "No drumkit available for MIDI import";
		return result;
	}
	const auto defaultMap = defaultNoteToInstrument( pDrumkit );
	const auto pInstruments = pDrumkit->getInstruments();

	auto resolveInstrument = [&]( Midi::Note midiNote )
		-> std::shared_ptr<Instrument> {
		const auto explicitIt = options.noteToInstrument.find( midiNote );
		if ( explicitIt != options.noteToInstrument.end() ) {
			return pInstruments->find( explicitIt->second );
		}
		const auto defaultIt = defaultMap.find( midiNote );
		if ( defaultIt != defaultMap.end() ) {
			return pInstruments->find( defaultIt->second );
		}
		return nullptr;
	};

	std::vector<MappedNote> notes;
	notes.reserve( reader.getNotes().size() );
	int nMaxTick = 0;
	for ( const auto& note : reader.getNotes() ) {
		if ( options.bRestrictToDrumChannel &&
			 note.channel != options.drumChannel ) {
			++result.stats.nIgnoredNotes;
			continue;
		}
		const auto pInstrument = resolveInstrument( note.note );
		if ( pInstrument == nullptr ) {
			++result.stats.nIgnoredNotes;
			continue;
		}
		const int nTick = tickToH2( note.nTick, reader.getPPQ() );
		notes.push_back(
			{ nTick, static_cast<int>( note.velocity ), pInstrument } );
		nMaxTick = std::max( nMaxTick, nTick );
	}

	std::vector<std::pair<int, float>> tempos;
	for ( const auto& tempo : reader.getTempos() ) {
		const auto nTick = tickToH2( tempo.nTick, reader.getPPQ() );
		nMaxTick = std::max( nMaxTick, nTick );
		tempos.push_back( { nTick, clampBpm( tempo.fBpm ) } );
	}

	std::vector<std::pair<int, std::pair<int, int>>> timeSignatures;
	for ( const auto& ts : reader.getTimeSignatures() ) {
		const auto nTick = tickToH2( ts.nTick, reader.getPPQ() );
		nMaxTick = std::max( nMaxTick, nTick );
		timeSignatures.push_back(
			{ nTick, { ts.nNumerator, ts.nDenominator } } );
	}

	const bool bHasEvents =
		!notes.empty() || !tempos.empty() || !timeSignatures.empty();
	const auto bars =
		buildBars( bHasEvents ? nMaxTick : -1, timeSignatures );
	result.stats.nBars = static_cast<int>( bars.size() );
	const int nLastBarEnd = bars.empty() ? 0 : bars.back().nEnd;

	auto pPatternList = std::make_shared<PatternList>();
	auto pColumns =
		std::make_shared<std::vector<std::shared_ptr<PatternList>>>();
	std::vector<CanonicalBar> canonicalBars;
	std::map<std::string, std::size_t> exactIndex;

	const int nQuantize = std::max( 0, options.nQuantizeTicks );
	const int nTolerance =
		options.bDetectSimilarBars ? std::max( 0, options.nVelocityTolerance )
								   : 0;

	for ( std::size_t nBar = 0; nBar < bars.size(); ++nBar ) {
		const auto& bar = bars[ nBar ];
		auto pColumn = std::make_shared<PatternList>();
		std::vector<BarNoteEntry> entries;

		for ( const auto& note : notes ) {
			int nQuantized = note.nTick;
			if ( nQuantize > 0 ) {
				nQuantized = ( ( note.nTick + nQuantize / 2 ) / nQuantize ) *
							 nQuantize;
			}

			if ( nLastBarEnd <= 0 ) {
				continue;
			}

			nQuantized = std::clamp( nQuantized, 0, nLastBarEnd - 1 );
			
			if ( findBar( bars, nQuantized ) != static_cast<int>( nBar ) ) {
				continue;
			}
			entries.push_back( { nQuantized - bar.nStart,
								 note.pInstrument->getId(),
								 note.nVelocity } );
		}
		std::sort(
			entries.begin(), entries.end(),
			[]( const BarNoteEntry& a, const BarNoteEntry& b ) {
				return std::tie( a.nPosition, a.instrumentId, a.nVelocity ) <
					   std::tie( b.nPosition, b.instrumentId, b.nVelocity );
			} );

		const int nBarLength = bar.nEnd - bar.nStart;
		const auto sExactKey = makeKey(
			nBarLength, bar.nDenominator, entries, /*bIncludeVelocity=*/true );
		const auto sLayoutKey = makeKey(
			nBarLength, bar.nDenominator, entries,
			/*bIncludeVelocity=*/false );

		std::shared_ptr<Pattern> pReused;
		const auto exactIt = exactIndex.find( sExactKey );
		if ( exactIt != exactIndex.end() ) {
			pReused = canonicalBars[ exactIt->second ].pPattern;
			++result.stats.nExactReusedBars;
		}
		else if ( nTolerance > 0 ) {
			for ( const auto& canonical : canonicalBars ) {
				if ( canonical.nLength != nBarLength ||
					 canonical.nDenominator != bar.nDenominator ||
					 canonical.sLayoutKey != sLayoutKey ||
					 canonical.entries.size() != entries.size() ) {
					continue;
				}
				bool bMatch = true;
				for ( std::size_t i = 0; i < entries.size(); ++i ) {
					if ( !velocitiesSimilar(
							 entries[ i ].nVelocity,
							 canonical.entries[ i ].nVelocity, nTolerance ) ) {
						bMatch = false;
						break;
					}
				}
				if ( bMatch ) {
					pReused = canonical.pPattern;
					++result.stats.nSimilarReusedBars;
					break;
				}
			}
		}

		std::shared_ptr<Pattern> pPattern;
		if ( pReused != nullptr ) {
			pPattern = pReused;
		}
		else {
			pPattern = std::make_shared<Pattern>();
			pPattern->setName(
				QString( "Pattern %1" ).arg( canonicalBars.size() + 1 ) );
			pPattern->setLength( nBarLength );
			pPattern->setDenominator( bar.nDenominator );
			for ( const auto& entry : entries ) {
				const auto pInstrument =
					pInstruments->find( entry.instrumentId );
				if ( pInstrument == nullptr ) {
					continue;
				}
				pPattern->insertNote( std::make_shared<Note>(
					pInstrument, entry.nPosition,
					static_cast<float>( entry.nVelocity ) / 127.0f,
					PAN_DEFAULT, LENGTH_ENTIRE_SAMPLE ) );
			}
			exactIndex[ sExactKey ] = canonicalBars.size();
			canonicalBars.push_back( { nBarLength, bar.nDenominator,
									   sLayoutKey, entries, pPattern } );
			pPatternList->add( pPattern );
		}
		pColumn->add( pPattern );
		pColumns->push_back( pColumn );
	}

	result.stats.nUniquePatterns = static_cast<int>( canonicalBars.size() );
	pSong->setPatternList( pPatternList );
	pSong->setPatternGroupVector( pColumns );

	if ( !tempos.empty() ) {
		pSong->setBpm( tempos[ 0 ].second );
		if ( tempos.size() > 1 ) {
			pSong->setIsTimelineActivated( true );
			auto pTimeline = pSong->getTimeline();
			pTimeline->addTempoMarker( 0, tempos[ 0 ].second );
			for ( std::size_t i = 1; i < tempos.size(); ++i ) {
				const int nColumn = findBar( bars, tempos[ i ].first );
				if ( nColumn >= 0 ) {
					pTimeline->addTempoMarker(
						nColumn, tempos[ i ].second );
				}
			}
		}
	}

	result.pSong = pSong;
	result.bSuccess = true;
	return result;
}

MidiImportResult MidiImport::importFromFile(
	const QString& sPath,
	std::shared_ptr<Song> pBaseSong,
	const MidiImportOptions& options,
	Hydrogen* pHydrogen )
{
	QFile file( sPath );
	if ( !file.open( QIODevice::ReadOnly ) ) {
		MidiImportResult result;
		result.sError = QString( "Could not open MIDI file: %1" ).arg( sPath );
		result.readerError = SMFReader::Error::IoError;
		return result;
	}
	return importFromData( file.readAll(), pBaseSong, options, pHydrogen );
}

}  // namespace H2Core
