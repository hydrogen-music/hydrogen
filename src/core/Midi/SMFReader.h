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

#ifndef H2C_SMF_READER_H
#define H2C_SMF_READER_H

#include <core/Midi/Midi.h>
#include <core/Object.h>

#include <QString>
#include <vector>

namespace H2Core {

/** Parses Standard MIDI Files (SMF format 0, 1 and 2) into note, tempo and
 * time signature events in the file's native PPQ ticks.
 *
 * Format 2 tracks are concatenated sequentially; formats 0 and 1 are
 * simultaneous. Note durations are resolved using per-channel/per-pitch
 * FIFO note stacks so overlapping notes are paired correctly. */
class SMFReader : public Object<SMFReader> {
	H2_OBJECT( SMFReader )
   public:
	enum class Error {
		None = 0,
		InvalidHeader,
		InvalidDivision,
		UnsupportedFormat,
		TruncatedTrack,
		MissingEndOfTrack,
		MalformedEvent,
		IoError
	};

	struct Note {
		int nTick = 0;
		int nDuration = 0;
		Midi::Note note = Midi::NoteInvalid;
		Midi::Parameter velocity = Midi::ParameterInvalid;
		Midi::Channel channel = Midi::ChannelInvalid;
		int nTrack = 0;
	};

	struct Tempo {
		int nTick = 0;
		float fBpm = 120.0f;
	};

	struct TimeSignature {
		int nTick = 0;
		int nNumerator = 4;
		int nDenominator = 4;
	};

	SMFReader();
	~SMFReader();

	Error read( const QByteArray& data );
	Error readFile( const QString& sPath );

	void reset();

	Error getError() const;
	QString getErrorString() const;
	int getPPQ() const;
	int getFormat() const;
	int getTrackCount() const;
	QString getSongName() const;
	const std::vector<Note>& getNotes() const;
	const std::vector<Tempo>& getTempos() const;
	const std::vector<TimeSignature>& getTimeSignatures() const;

   private:
	Error m_error = Error::None;
	int m_nPPQ = 480;
	int m_nFormat = 0;
	int m_nTrackCount = 0;
	QString m_sSongName;
	std::vector<Note> m_notes;
	std::vector<Tempo> m_tempos;
	std::vector<TimeSignature> m_timeSignatures;
};

inline SMFReader::Error SMFReader::getError() const
{
	return m_error;
}

inline int SMFReader::getPPQ() const
{
	return m_nPPQ;
}

inline int SMFReader::getFormat() const
{
	return m_nFormat;
}

inline int SMFReader::getTrackCount() const
{
	return m_nTrackCount;
}

inline QString SMFReader::getSongName() const
{
	return m_sSongName;
}

inline const std::vector<SMFReader::Note>& SMFReader::getNotes() const
{
	return m_notes;
}

inline const std::vector<SMFReader::Tempo>& SMFReader::getTempos() const
{
	return m_tempos;
}

inline const std::vector<SMFReader::TimeSignature>&
SMFReader::getTimeSignatures() const
{
	return m_timeSignatures;
}

}  // namespace H2Core

#endif
