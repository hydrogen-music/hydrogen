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

#ifndef H2C_MIDI_IMPORT_H
#define H2C_MIDI_IMPORT_H

#include <core/Basics/Instrument.h>
#include <core/Midi/Midi.h>
#include <core/Midi/SMFReader.h>

#include <map>
#include <memory>
#include <QString>
#include <vector>

namespace H2Core {

class Drumkit;
class Hydrogen;
class Song;

/** Options for converting a Standard MIDI File into a Hydrogen song. */
struct MidiImportOptions {
	/** Quantization grid in Hydrogen ticks. 12 ticks = 1/16 of a 4/4 bar;
	 * 0 disables quantization. */
	int nQuantizeTicks = 12;

	/** Maximum velocity difference (on the 0..127 MIDI scale) for two bars
	 * to be considered similar and share one pattern. 0 disables similarity
	 * detection. */
	int nVelocityTolerance = 8;

	/** Whether to look for similar bars in addition to exact matches. */
	bool bDetectSimilarBars = true;

	/** If true, only notes on #drumChannel are imported. */
	bool bRestrictToDrumChannel = false;
	Midi::Channel drumChannel = Midi::ChannelDefault;

	/** Optional user-defined MIDI note to instrument id overrides. */
	std::map<Midi::Note, Instrument::Id> noteToInstrument;
};

struct MidiImportStats {
	int nBars = 0;
	int nUniquePatterns = 0;
	int nExactReusedBars = 0;
	int nSimilarReusedBars = 0;
	int nIgnoredNotes = 0;
};

struct MidiImportResult {
	bool bSuccess = false;
	QString sError;
	SMFReader::Error readerError = SMFReader::Error::None;
	std::shared_ptr<Song> pSong;
	MidiImportStats stats;
};

struct MidiNoteUsage {
	Midi::Channel channel = Midi::ChannelInvalid;
	Midi::Note note = Midi::NoteInvalid;
	int nCount = 0;
};

/** Imports a Standard MIDI File into a new Hydrogen song.
 *
 * The MIDI timeline is split into bar-based patterns according to the time
 * signature meta events. Bars with identical (or, depending on @a options,
 * similar) note content reuse a single pattern in the song's pattern list
 * instead of duplicating it.
 *
 * @param pBaseSong Optional song providing the drumkit and metadata. It is
 *   never modified; a new song instance is always returned.
 * @param pHydrogen Owning instance, may be nullptr.
 */
class MidiImport {
   public:
	static int tickToH2( int nTick, int nPPQ );

	static std::vector<MidiNoteUsage> collectNoteUsages(
		const QByteArray& smfData );

	/** Default note-to-instrument mapping used when no user override is
	 * given. Based on Instrument::getMidiOutNote(), with a GM offset
	 * fallback for instruments without a configured MIDI out note. */
	static std::map<Midi::Note, Instrument::Id> defaultNoteToInstrument(
		std::shared_ptr<Drumkit> pDrumkit );

	static MidiImportResult importFromData(
		const QByteArray& smfData,
		std::shared_ptr<Song> pBaseSong,
		const MidiImportOptions& options,
		Hydrogen* pHydrogen );

	static MidiImportResult importFromFile(
		const QString& sPath,
		std::shared_ptr<Song> pBaseSong,
		const MidiImportOptions& options,
		Hydrogen* pHydrogen );
};

}  // namespace H2Core

#endif
