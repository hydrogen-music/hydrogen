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

#include <core/Midi/SMFReader.h>

#include <core/Object.h>

#include <QFile>
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <utility>

namespace H2Core {

namespace {

struct ByteReader {
	const QByteArray& data;
	int nPos = 0;

	int available() const
	{
		return data.size() - nPos;
	}

	int readByte( int& nValue )
	{
		if ( nPos >= data.size() ) {
			return -1;
		}
		nValue = static_cast<unsigned char>( data.at( nPos ) );
		++nPos;
		return 0;
	}

	int readWord( int& nValue )
	{
		int nHigh = 0, nLow = 0;
		if ( readByte( nHigh ) != 0 || readByte( nLow ) != 0 ) {
			return -1;
		}
		nValue = ( nHigh << 8 ) | nLow;
		return 0;
	}

	int readDWord( qint64& nValue )
	{
		int nB0 = 0, nB1 = 0, nB2 = 0, nB3 = 0;
		if ( readByte( nB0 ) != 0 || readByte( nB1 ) != 0 ||
			 readByte( nB2 ) != 0 || readByte( nB3 ) != 0 ) {
			return -1;
		}
		nValue = ( static_cast<qint64>( nB0 ) << 24 ) |
				 ( static_cast<qint64>( nB1 ) << 16 ) |
				 ( static_cast<qint64>( nB2 ) << 8 ) |
				 static_cast<qint64>( nB3 );
		return 0;
	}

	/** Standard MIDI Files limit variable-length quantities to four bytes. */
	int readVarLen( qint64& nValue )
	{
		nValue = 0;
		for ( int i = 0; i < 4; ++i ) {
			int nByte = 0;
			if ( readByte( nByte ) != 0 ) {
				return -1;
			}
			nValue = ( nValue << 7 ) | ( nByte & 0x7F );
			if ( ( nByte & 0x80 ) == 0 ) {
				return 0;
			}
		}
		// The fourth byte had its continuation bit set: invalid VLQ.
		return -1;
	}
};

struct ActiveNote {
	int nTick;
	Midi::Parameter velocity;
	int nTrack;
};

using ActiveNotes = std::map<
	std::pair<int, int>, std::deque<ActiveNote>>;

void closeNote(
	ActiveNotes& activeNotes,
	int nChannel,
	int nNote,
	int nEndTick,
	std::vector<SMFReader::Note>& notes )
{
	const auto key = std::make_pair( nChannel, nNote );
	auto it = activeNotes.find( key );
	if ( it == activeNotes.end() || it->second.empty() ) {
		return;
	}
	const auto active = it->second.front();
	it->second.pop_front();
	if ( it->second.empty() ) {
		activeNotes.erase( it );
	}
	notes.push_back( { active.nTick,
					   std::max( 0, nEndTick - active.nTick ),
					   Midi::noteFromIntClamp( nNote ),
					   active.velocity,
					   Midi::channelFromIntClamp( nChannel + 1 ),
					   active.nTrack } );
}

}  // namespace

SMFReader::SMFReader() = default;

SMFReader::~SMFReader() = default;

void SMFReader::reset()
{
	m_error = Error::None;
	m_nPPQ = 480;
	m_nFormat = 0;
	m_nTrackCount = 0;
	m_sSongName.clear();
	m_notes.clear();
	m_tempos.clear();
	m_timeSignatures.clear();
}

QString SMFReader::getErrorString() const
{
	switch ( m_error ) {
	case Error::None:
		return QString();
	case Error::InvalidHeader:
		return "Invalid Standard MIDI File header";
	case Error::InvalidDivision:
		return "Unsupported SMF time division (SMPTE not supported)";
	case Error::UnsupportedFormat:
		return "Unsupported SMF format";
	case Error::TruncatedTrack:
		return "Truncated SMF track";
	case Error::MissingEndOfTrack:
		return "SMF track is missing the End of Track meta event";
	case Error::MalformedEvent:
		return "Malformed SMF event";
	case Error::IoError:
		return "Could not read MIDI file";
	}
	return "Unknown MIDI import error";
}

SMFReader::Error SMFReader::readFile( const QString& sPath )
{
	reset();
	QFile file( sPath );
	if ( !file.open( QIODevice::ReadOnly ) ) {
		m_error = Error::IoError;
		return m_error;
	}
	return read( file.readAll() );
}

SMFReader::Error SMFReader::read( const QByteArray& data )
{
	reset();

	ByteReader header{ data, 0 };
	if ( data.size() < 14 || data.left( 4 ) != "MThd" ) {
		m_error = Error::InvalidHeader;
		return m_error;
	}
	header.nPos += 4;
	qint64 nHeaderLength = 0;
	if ( header.readDWord( nHeaderLength ) != 0 || nHeaderLength < 6 ||
		 nHeaderLength > data.size() - 8 ) {
		m_error = Error::InvalidHeader;
		return m_error;
	}
	int nFormat = 0, nTracks = 0, nDivision = 0;
	if ( header.readWord( nFormat ) != 0 || header.readWord( nTracks ) != 0 ||
		 header.readWord( nDivision ) != 0 ) {
		m_error = Error::InvalidHeader;
		return m_error;
	}
	if ( nFormat < 0 || nFormat > 2 ) {
		m_error = Error::UnsupportedFormat;
		return m_error;
	}
	// Bit 15 set indicates SMPTE ticks; only metrical PPQ is supported.
	if ( ( nDivision & 0x8000 ) != 0 || nDivision == 0 ) {
		m_error = Error::InvalidDivision;
		return m_error;
	}
	m_nFormat = nFormat;
	m_nPPQ = nDivision;
	m_nTrackCount = nTracks;

	ByteReader reader{ data, 8 + static_cast<int>( nHeaderLength ) };
	int nTrackOffset = 0;
	for ( int nTrack = 0; nTrack < nTracks; ++nTrack ) {
		// Skip unknown chunks between tracks.
		while ( reader.available() >= 8 &&
				reader.data.mid( reader.nPos, 4 ) != "MTrk" ) {
			int nTag = 0;
			qint64 nSkip = 0;
			if ( reader.readByte( nTag ) != 0 ||
				 reader.readDWord( nSkip ) != 0 || nSkip < 0 ) {
				m_error = Error::TruncatedTrack;
				return m_error;
			}
			reader.nPos += 3;  // remaining bytes of the four-byte chunk tag
			if ( nSkip > reader.available() ) {
				m_error = Error::TruncatedTrack;
				return m_error;
			}
			reader.nPos += static_cast<int>( nSkip );
		}
		if ( reader.available() < 8 ||
			 reader.data.mid( reader.nPos, 4 ) != "MTrk" ) {
			m_error = Error::TruncatedTrack;
			return m_error;
		}
		reader.nPos += 4;
		qint64 nTrackLength = 0;
		if ( reader.readDWord( nTrackLength ) != 0 || nTrackLength < 0 ||
			 nTrackLength > reader.available() ) {
			m_error = Error::TruncatedTrack;
			return m_error;
		}
		const int nEndPos = reader.nPos + static_cast<int>( nTrackLength );

		ActiveNotes activeNotes;
		int nRunningStatus = 0;
		qint64 nTrackTick = nTrackOffset;
		bool bEndOfTrack = false;

		while ( reader.nPos < nEndPos ) {
			qint64 nDelta = 0;
			if ( reader.readVarLen( nDelta ) != 0 ) {
				m_error = Error::MalformedEvent;
				return m_error;
			}
			nTrackTick += nDelta;

			int nStatus = 0;
			if ( reader.readByte( nStatus ) != 0 ) {
				m_error = Error::MalformedEvent;
				return m_error;
			}
			if ( ( nStatus & 0x80 ) != 0 ) {
				nRunningStatus = nStatus;
			}
			else {
				if ( nRunningStatus == 0 ) {
					m_error = Error::MalformedEvent;
					return m_error;
				}
				--reader.nPos;
				nStatus = nRunningStatus;
			}

			if ( nStatus == 0xFF ) {
				int nMetaType = 0;
				qint64 nMetaLength = 0;
				if ( reader.readByte( nMetaType ) != 0 ||
					 reader.readVarLen( nMetaLength ) != 0 ||
					 nMetaLength > nEndPos - reader.nPos ) {
					m_error = Error::MalformedEvent;
					return m_error;
				}
				const int nDataStart = reader.nPos;
				const int nDataLen = static_cast<int>( nMetaLength );
				if ( nMetaType == 0x2F ) {
					bEndOfTrack = true;
					reader.nPos = nEndPos;
					break;
				}
				else if ( nMetaType == 0x51 && nDataLen >= 3 ) {
					const int nMicros =
						( static_cast<unsigned char>(
							  reader.data.at( nDataStart ) ) << 16 ) |
						( static_cast<unsigned char>(
							  reader.data.at( nDataStart + 1 ) ) << 8 ) |
						static_cast<unsigned char>(
							reader.data.at( nDataStart + 2 ) );
					if ( nMicros > 0 ) {
						m_tempos.push_back(
							{ static_cast<int>( nTrackTick ),
							  60000000.0f / static_cast<float>( nMicros ) } );
					}
				}
				else if ( nMetaType == 0x58 && nDataLen >= 2 ) {
					const int nNumerator = static_cast<unsigned char>(
						reader.data.at( nDataStart ) );
					const int nDenominatorExp = static_cast<unsigned char>(
						reader.data.at( nDataStart + 1 ) );
					if ( nNumerator > 0 && nDenominatorExp <= 8 ) {
						m_timeSignatures.push_back(
							{ static_cast<int>( nTrackTick ), nNumerator,
							  1 << nDenominatorExp } );
					}
				}
				else if ( nMetaType == 0x03 && nDataLen > 0 &&
						  m_sSongName.isEmpty() ) {
					m_sSongName = QString::fromUtf8(
						reader.data.constData() + nDataStart, nDataLen );
				}
				reader.nPos += nDataLen;
				// Meta events cancel running status.
				nRunningStatus = 0;
				continue;
			}

			if ( nStatus == 0xF0 || nStatus == 0xF7 ) {
				qint64 nSysexLength = 0;
				if ( reader.readVarLen( nSysexLength ) != 0 ||
					 nSysexLength > nEndPos - reader.nPos ) {
					m_error = Error::MalformedEvent;
					return m_error;
				}
				reader.nPos += static_cast<int>( nSysexLength );
				nRunningStatus = 0;
				continue;
			}

			if ( nStatus < 0x80 ) {
				m_error = Error::MalformedEvent;
				return m_error;
			}

			const int nType = nStatus & 0xF0;
			const int nChannel0 = nStatus & 0x0F;
			const int nDataBytes =
				( nType == 0xC0 || nType == 0xD0 ) ? 1 : 2;
			std::array<int, 2> data{};
			for ( int i = 0; i < nDataBytes; ++i ) {
				if ( reader.readByte( data[ i ] ) != 0 ) {
					m_error = Error::MalformedEvent;
					return m_error;
				}
			}
			if ( ( nType != 0xC0 && nType != 0xD0 ) &&
				 ( data[ 0 ] > 127 || data[ 1 ] > 127 ) ) {
				m_error = Error::MalformedEvent;
				return m_error;
			}

			if ( nType == 0x90 && data[ 1 ] > 0 ) {
				activeNotes[ std::make_pair( nChannel0, data[ 0 ] ) ]
					.push_back( { static_cast<int>( nTrackTick ),
								  Midi::parameterFromIntClamp( data[ 1 ] ),
								  nTrack } );
			}
			else if ( nType == 0x80 || ( nType == 0x90 && data[ 1 ] == 0 ) ) {
				closeNote( activeNotes, nChannel0, data[ 0 ],
						   static_cast<int>( nTrackTick ), m_notes );
			}
		}

		if ( !bEndOfTrack ) {
			m_error = Error::MissingEndOfTrack;
			return m_error;
		}

		// Note-ons without a matching note-off last until the end of the track.
		for ( auto& [ key, queue ] : activeNotes ) {
			while ( !queue.empty() ) {
				const auto active = queue.front();
				queue.pop_front();
				m_notes.push_back(
					{ active.nTick,
					  std::max( 0, static_cast<int>( nTrackTick ) -
									   active.nTick ),
					  Midi::noteFromIntClamp( key.second ),
					  active.velocity,
					  Midi::channelFromIntClamp( key.first + 1 ),
					  active.nTrack } );
			}
		}

		reader.nPos = nEndPos;
		if ( m_nFormat == 2 ) {
			// Format 2 consists of sequentially independent tracks.
			nTrackOffset = static_cast<int>( nTrackTick );
		}
	}

	std::stable_sort(
		m_notes.begin(), m_notes.end(),
		[]( const Note& a, const Note& b ) { return a.nTick < b.nTick; } );
	std::stable_sort(
		m_tempos.begin(), m_tempos.end(),
		[]( const Tempo& a, const Tempo& b ) { return a.nTick < b.nTick; } );
	std::stable_sort(
		m_timeSignatures.begin(), m_timeSignatures.end(),
		[]( const TimeSignature& a, const TimeSignature& b ) {
			return a.nTick < b.nTick;
		} );

	return Error::None;
}

}  // namespace H2Core
