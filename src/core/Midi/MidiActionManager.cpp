/*
 * Hydrogen
 * Copyright(c) 2002-2008 by Alex >Comix< Cominu [comix@users.sourceforge.net]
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

#include "MidiActionManager.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/EventQueue.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include "Midi/Midi.h"

#include <algorithm>

namespace H2Core {

MidiActionManager::MidiActionManager( Hydrogen* pHydrogen )
									   : m_pHydrogen( pHydrogen )
									   , m_nTickIntervalIndex( 0 )
									   , m_bMidiClockReady( false )
									   , m_bPendingStart( false )
									   , m_bWorkerShutdown( false )
{
	m_tickIntervals.resize( MidiActionManager::nMidiClockIntervals );
	for ( int ii = 0; ii < m_tickIntervals.size(); ++ii ) {
		m_tickIntervals[ ii ] = 0;
	}

	m_nLastBpmChangeCCParameter = -1;
	/*
		the m_actionMap holds all Action identifiers which hydrogen is able to interpret.
		it holds pointer to member function
	*/
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::BeatCounter,
					   std::make_pair( &MidiActionManager::beatcounter, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::BpmCcRelative,
					   std::make_pair( &MidiActionManager::bpmCcRelative, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::BpmDecr,
					   std::make_pair( &MidiActionManager::bpmDecrease, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::BpmFineCcRelative,
					   std::make_pair( &MidiActionManager::bpmFineCcRelative, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::BpmIncr,
					   std::make_pair( &MidiActionManager::bpmIncrease, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::ClearPattern,
					   std::make_pair( &MidiActionManager::clearPattern, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::ClearSelectedInstrument,
					   std::make_pair( &MidiActionManager::clearSelectedInstrument, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::CountIn,
					   std::make_pair( &MidiActionManager::countIn, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::CountInPauseToggle,
					   std::make_pair( &MidiActionManager::countInPauseToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::CountInStopToggle,
					   std::make_pair( &MidiActionManager::countInStopToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::FilterCutoffLevelAbsolute,
					   std::make_pair( &MidiActionManager::filterCutoffLevelAbsolute, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::GainLevelAbsolute,
					   std::make_pair( &MidiActionManager::gainLevelAbsolute, 3 ) ));
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationSwingAbsolute,
		std::make_pair( &MidiActionManager::humanizationSwingAbsolute, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationSwingRelative,
		std::make_pair( &MidiActionManager::humanizationSwingRelative, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationTimingAbsolute,
		std::make_pair( &MidiActionManager::humanizationTimingAbsolute, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationTimingRelative,
		std::make_pair( &MidiActionManager::humanizationTimingRelative, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationVelocityAbsolute,
		std::make_pair( &MidiActionManager::humanizationVelocityAbsolute, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::HumanizationVelocityRelative,
		std::make_pair( &MidiActionManager::humanizationVelocityRelative, 0 )
	) );
	m_midiActionMap.insert( std::make_pair(
		MidiAction::Type::InstrumentPitch,
		std::make_pair( &MidiActionManager::instrumentPitch, 1 )
	) );
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::LoadNextDrumkit,
					   std::make_pair( &MidiActionManager::loadNextDrumkit, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::LoadPrevDrumkit,
					   std::make_pair( &MidiActionManager::loadPrevDrumkit, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::MasterVolumeRelative,
					   std::make_pair( &MidiActionManager::masterVolumeRelative, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::MasterVolumeAbsolute,
					   std::make_pair( &MidiActionManager::masterVolumeAbsolute, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::Mute,
					   std::make_pair( &MidiActionManager::mute, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::MuteToggle,
					   std::make_pair( &MidiActionManager::muteToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::NextBar,
					   std::make_pair( &MidiActionManager::nextBar, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PanAbsolute,
					   std::make_pair( &MidiActionManager::panAbsolute, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PanAbsoluteSym,
					   std::make_pair( &MidiActionManager::panAbsoluteSym, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PanRelative,
					   std::make_pair( &MidiActionManager::panRelative, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::Pause,
					   std::make_pair( &MidiActionManager::pause, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PitchLevelAbsolute,
					   std::make_pair( &MidiActionManager::pitchLevelAbsolute, 3 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::Play,
					   std::make_pair( &MidiActionManager::play, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PlaylistNextSong,
					   std::make_pair( &MidiActionManager::playlistNextSong, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PlaylistPrevSong,
					   std::make_pair( &MidiActionManager::playlistPreviousSong, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PlaylistSong,
					   std::make_pair( &MidiActionManager::playlistSong, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PlayPauseToggle,
					   std::make_pair( &MidiActionManager::playPauseToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PlayStopToggle,
					   std::make_pair( &MidiActionManager::playStopToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::PreviousBar,
					   std::make_pair( &MidiActionManager::previousBar, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::RecordExit,
					   std::make_pair( &MidiActionManager::recordExit, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::RecordReady,
					   std::make_pair( &MidiActionManager::recordReady, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::RecordStrobe,
					   std::make_pair( &MidiActionManager::recordStrobe, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::RecordStrobeToggle,
					   std::make_pair( &MidiActionManager::recordStrobeToggle, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::RedoAction,
					   std::make_pair( &MidiActionManager::redoAction, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectAndPlayPattern,
					   std::make_pair( &MidiActionManager::selectAndPlayPattern, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectInstrument,
					   std::make_pair( &MidiActionManager::selectInstrument, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectNextPattern,
					   std::make_pair( &MidiActionManager::selectNextPattern, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectNextPatternCcAbsolute,
					   std::make_pair( &MidiActionManager::selectNextPatternCcAbsolute, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectNextPatternRelative,
					   std::make_pair( &MidiActionManager::selectNextPatternRelative, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectOnlyNextPattern,
					   std::make_pair( &MidiActionManager::selectOnlyNextPattern, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::SelectOnlyNextPatternCcAbsolute,
					   std::make_pair( &MidiActionManager::selectOnlyNextPatternCcAbsolute, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::Stop,
					   std::make_pair( &MidiActionManager::stop, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::StripMuteToggle,
					   std::make_pair( &MidiActionManager::stripMuteToggle, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::StripSoloToggle,
					   std::make_pair( &MidiActionManager::stripSoloToggle, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::StripVolumeAbsolute,
					   std::make_pair( &MidiActionManager::stripVolumeAbsolute, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::StripVolumeRelative,
					   std::make_pair( &MidiActionManager::stripVolumeRelative, 1 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::TapTempo,
					   std::make_pair( &MidiActionManager::tapTempo, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::TimingClockTick,
					   std::make_pair( &MidiActionManager::timingClockTick, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::ToggleMetronome,
					   std::make_pair( &MidiActionManager::toggleMetronome, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::UndoAction,
					   std::make_pair( &MidiActionManager::undoAction, 0 ) ));
	m_midiActionMap.insert(
		std::make_pair( MidiAction::Type::Unmute,
					   std::make_pair( &MidiActionManager::unmute, 0 ) ));

	for ( const auto& ppAction : m_midiActionMap ) {
		auto ret = m_midiActions.insert( ppAction.first );
		if ( ! ret.second ) {
			ERRORLOG( QString( "Unable to insert [%1]" )
					  .arg( MidiAction::typeToQString( ppAction.first ) ) );
		}
	}

	m_pWorkerThread = std::make_shared< std::thread >(
		MidiActionManager::workerThread, ( void* )this );
}

MidiActionManager::~MidiActionManager() {
	m_bWorkerShutdown = true;
	if ( m_pWorkerThread != nullptr ) {
		{
			std::scoped_lock lock{ m_workerThreadMutex };
			m_workerThreadCV.notify_all();
		}
		m_pWorkerThread->join();
		m_pWorkerThread = nullptr;
	}
}

bool MidiActionManager::play( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( pHydrogen->getAudioEngine()->getState() == AudioEngine::State::Ready ||
		 pHydrogen->getAudioEngine()->getState() == AudioEngine::State::CountIn ) {
		pHydrogen->sequencerPlay();
	}
	return true;
}

bool MidiActionManager::pause( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	pHydrogen->sequencerStop();
	return true;
}

bool MidiActionManager::stop( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	pHydrogen->sequencerStop();
	return m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
}

bool MidiActionManager::playPauseToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;
	if ( pHydrogen->getSong() == nullptr ) {
		return false;
	}

	switch ( pHydrogen->getAudioEngine()->getState() ) {
	case AudioEngine::State::Ready:
	case AudioEngine::State::CountIn:
		pHydrogen->sequencerPlay();
		break;

	case AudioEngine::State::Playing:
		pHydrogen->sequencerStop();
		break;

	default:
		ERRORLOG( "AudioEngine not ready yet." );
		return false;
	}

	return true;
}

bool MidiActionManager::playStopToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;
	if ( pHydrogen->getSong() == nullptr ) {
		return false;
	}

	switch ( pHydrogen->getAudioEngine()->getState() ) {
	case AudioEngine::State::Ready:
	case AudioEngine::State::CountIn:
		pHydrogen->sequencerPlay();
		break;

	case AudioEngine::State::Playing:
		pHydrogen->sequencerStop();
		m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
		break;

	default:
		ERRORLOG( "AudioEngine not ready yet." );
		return false;
	}

	return true;
}

//mutes the master, not a single strip
bool MidiActionManager::mute( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->setMasterIsMuted( true );
}

bool MidiActionManager::unmute( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->setMasterIsMuted( false );
}

bool MidiActionManager::muteToggle( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->setMasterIsMuted( !pHydrogen->getSong()->getIsMuted() );
}

bool MidiActionManager::stripMuteToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if ( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->setStripIsMuted(
		nLine, !pInstr->isMuted(), false );
}

bool MidiActionManager::stripSoloToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if ( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->setStripIsSoloed(
		nLine, !pInstr->isSoloed(), false );
}

bool MidiActionManager::beatcounter( std::shared_ptr<MidiAction> pAction ) {
	if ( pAction == nullptr ) {
		return false;
	}

	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	return pHydrogen->handleBeatCounter( pAction->getTimePoint() );
}

bool MidiActionManager::tapTempo( std::shared_ptr<MidiAction> pAction ) {
	if ( pAction == nullptr ) {
		return false;
	}

	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	pHydrogen->onTapTempoAccelEvent( pAction->getTimePoint() );
	return true;
}

bool MidiActionManager::timingClockTick( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;
	auto pAudioEngine = pHydrogen->getAudioEngine();

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( pAction == nullptr ) {
		return false;
	}

	const auto tick = QTime::currentTime();
	// In seconds
	const double fInterval = std::chrono::duration_cast<std::chrono::microseconds>(
		pAction->getTimePoint() - m_lastTick ).count() / 1000.0 / 1000.0;
	m_lastTick = pAction->getTimePoint();

	if ( fInterval >= 60.0 * 2 / static_cast<float>(MIN_BPM) / 24.0 ) {
		// Waiting time was too long. We start all over again.
		m_bMidiClockReady = false;
		m_nTickIntervalIndex = 0;

		// We return early since we do not want this large interval to be part
		// of the average.
		return true;
	}

	m_tickIntervals[
		std::clamp( m_nTickIntervalIndex, 0,
					static_cast<int>(m_tickIntervals.size()) - 1 ) ] = fInterval;

	++m_nTickIntervalIndex;
	if ( m_nTickIntervalIndex >= MidiActionManager::nMidiClockIntervals ) {
		m_nTickIntervalIndex = 0;

		// We got at least 10 messages. Let's start averaging.
		if ( ! m_bMidiClockReady ) {
			m_bMidiClockReady = true;
		}
	}

	if ( m_bMidiClockReady ) {
		double fAverageInterval = 0;
		for ( const auto& nnInterval : m_tickIntervals ) {
			fAverageInterval += static_cast<double>(nnInterval);
		}
		const float fBpm = static_cast<float>(
			60.0 * static_cast<double>(m_tickIntervals.size()) /
			fAverageInterval / 24.0 );

		pAudioEngine->lock( RIGHT_HERE );
		pAudioEngine->setNextBpm( fBpm );
		pAudioEngine->unlock();
	}

	if ( m_bPendingStart ) {
		if ( pHydrogen->getAudioEngine()->getState() ==
			 AudioEngine::State::Ready ) {
			pHydrogen->sequencerPlay();
		}

		m_bPendingStart = false;
	}

	return true;
}

void MidiActionManager::resetTimingClockTicks() {
	m_bMidiClockReady = false;
	m_nTickIntervalIndex = 0;
	m_lastTick = TimePoint();
}

bool MidiActionManager::selectNextPattern( std::shared_ptr<MidiAction> pAction ) {
	bool ok;
	return nextPatternSelection( pAction->getPattern() );
}


bool MidiActionManager::selectNextPatternRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	bool ok;
	return nextPatternSelection( pHydrogen->getSelectedPatternNumber() +
								 pAction->getPattern() );
}

bool MidiActionManager::selectNextPatternCcAbsolute( std::shared_ptr<MidiAction> pAction ) {
	bool ok;
	return nextPatternSelection( pAction->getValue() );
}

bool MidiActionManager::nextPatternSelection( int nPatternNumber ) {
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( nPatternNumber > pSong->getPatternList()->size() - 1 ||
		nPatternNumber < 0 ) {
		ERRORLOG( QString( "Provided value [%1] out of bound [0,%2]" ).arg( nPatternNumber )
				  .arg( pSong->getPatternList()->size() - 1 ) );
		return false;
	}

	if ( pHydrogen->getPatternMode() == Song::PatternMode::Selected ) {
		pHydrogen->setSelectedPatternNumber(
			nPatternNumber, true, Event::Trigger::Default );
	}
	else if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
		pHydrogen->toggleNextPattern( nPatternNumber );
	}

	return true;
}

bool MidiActionManager::selectOnlyNextPattern( std::shared_ptr<MidiAction> pAction ) {
	bool ok;
	return onlyNextPatternSelection( pAction->getPattern() );
}

bool MidiActionManager::selectOnlyNextPatternCcAbsolute( std::shared_ptr<MidiAction> pAction ) {
	bool ok;
	return onlyNextPatternSelection( pAction->getValue() );
}

bool MidiActionManager::onlyNextPatternSelection( int nPatternNumber ) {
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( nPatternNumber > pSong->getPatternList()->size() -1 ||
		nPatternNumber < 0 ) {
		if ( pHydrogen->getPatternMode() == Song::PatternMode::Selected ) {
			ERRORLOG( QString( "Provided pattern number [%1] out of bound [0,%2]." )
					  .arg( nPatternNumber )
					  .arg( pSong->getPatternList()->size() - 1 ) );
			return false;
		}
		else {
			INFOLOG( QString( "Provided pattern number [%1] out of bound [0,%2]. All patterns will be deselected." )
					 .arg( nPatternNumber )
					 .arg( pSong->getPatternList()->size() - 1 ) );
		}
	}

	if ( pHydrogen->getPatternMode() == Song::PatternMode::Selected ) {
		return nextPatternSelection( nPatternNumber );
	}

	return pHydrogen->flushAndAddNextPattern( nPatternNumber );
}

bool MidiActionManager::selectAndPlayPattern( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( ! selectNextPattern( pAction ) ) {
		return false;
	}

	if ( pHydrogen->getAudioEngine()->getState() == AudioEngine::State::Ready ||
		 pHydrogen->getAudioEngine()->getState() == AudioEngine::State::CountIn ) {
		pHydrogen->sequencerPlay();
	}

	return true;
}

bool MidiActionManager::selectInstrument( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	int  nInstrumentNumber = pAction->getValue() ;

	if ( pSong->getDrumkit()->getInstruments()->size() < nInstrumentNumber ) {
		nInstrumentNumber = pSong->getDrumkit()->getInstruments()->size() -1;
	} else if ( nInstrumentNumber < 0 ) {
		nInstrumentNumber = 0;
	}

	pHydrogen->setSelectedInstrumentNumber( nInstrumentNumber );
	return true;
}

//sets the volume of a master output to a given level (percentage)
bool MidiActionManager::masterVolumeAbsolute( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	int nVolume = pAction->getValue();

	if ( nVolume != 0 ) {
		pSong->setVolume( 1.5* ( (float) (nVolume / static_cast<float>( Midi::ParameterMaximum ) ) ));
	} else {
		pSong->setVolume( 0 );
	}

	return true;
}

//increments/decrements the volume of the whole song
bool MidiActionManager::masterVolumeRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	int nVolume = pAction->getValue();

	// Clamped to the range of the master fader. Without, increasing at the
	// maximum would decrease the volume and decreasing could go below 0.
	if ( nVolume == 1 ) {
		pSong->setVolume( std::min( pSong->getVolume() + 0.05f, 1.5f ) );
	}
	else if ( nVolume != 0 ) {
		pSong->setVolume( std::max( pSong->getVolume() - 0.05f, 0.0f ) );
	}
	else {
		pSong->setVolume( 0 );
	}

	return true;
}

//sets the volume of a mixer strip to a given level (percentage)
bool MidiActionManager::stripVolumeAbsolute( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nVolume = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if ( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	if ( nVolume != 0 ) {
		pInstr->setVolume( 1.5* ( (float) (nVolume / static_cast<float>( Midi::ParameterMaximum ) ) ));
	} else {
		pInstr->setVolume( 0 );
	}

	pHydrogen->setSelectedInstrumentNumber(nLine);
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

//increments/decrements the volume of one mixer strip
bool MidiActionManager::stripVolumeRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nVolume = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );

	if ( pInstr == nullptr) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	// Clamped to the range of the strip fader. Without, increasing at the
	// maximum would decrease the volume and decreasing could go below 0.
	if ( nVolume == 1 ) {
		pInstr->setVolume( std::min( pInstr->getVolume() + 0.1f, 1.5f ) );
	}
	else if ( nVolume != 0 ) {
		pInstr->setVolume( std::max( pInstr->getVolume() - 0.1f, 0.0f ) );
	}
	else {
		pInstr->setVolume( 0 );
	}

	pHydrogen->setSelectedInstrumentNumber( nLine );
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

// sets the absolute panning of a given mixer channel
bool MidiActionManager::panAbsolute( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nPanValue = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	pInstr->setPanWithRangeFrom0To1(
		(float) nPanValue / static_cast<float>( Midi::ParameterMaximum )
	);

	pHydrogen->setSelectedInstrumentNumber(nLine);

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

// sets the absolute panning of a given mixer channel
bool MidiActionManager::panAbsoluteSym( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nPanValue = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if ( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	pInstr->setPan(
		(float) nPanValue / static_cast<float>( Midi::ParameterMaximum )
	);

	pHydrogen->setSelectedInstrumentNumber( nLine );
	m_pHydrogen->getEventQueue()->pushEvent(
		Event::Type::InstrumentParametersChanged, nLine
	);

	return true;
}


// changes the panning of a given mixer channel
// this is useful if the panning is set by a rotary control knob
bool MidiActionManager::panRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nPanValue = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if ( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	float fPan = pInstr->getPan();

	if ( nPanValue == 1 && fPan < PAN_MAX ) {
		pInstr->setPan( fPan + 0.1 );
	}
	else if ( nPanValue != 1 && fPan > PAN_MIN ) {
		pInstr->setPan( fPan - 0.1 );
	}

	pHydrogen->setSelectedInstrumentNumber(nLine);
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

bool MidiActionManager::gainLevelAbsolute( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nGainValue = pAction->getValue();
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nComponentId = pAction->getComponent();
	const int nLayerId = pAction->getLayer();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	auto pComponent =  pInstr->getComponent( nComponentId );
	if( pComponent == nullptr) {
		ERRORLOG( QString( "Unable to retrieve component (Par. 2) [%1]" ).arg( nComponentId ) );
		return false;
	}

	auto pLayer = pComponent->getLayer( nLayerId );
	if( pLayer == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve layer (Par. 3) [%1]" ).arg( nLayerId ) );
		return false;
	}

	if ( nGainValue != 0 ) {
		pLayer->setGain( 5.0* ( (float) (nGainValue / static_cast<float>( Midi::ParameterMaximum ) ) ) );
	} else {
		pLayer->setGain( 0 );
	}

	pHydrogen->setSelectedInstrumentNumber( nLine );
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

bool MidiActionManager::humanizationSwingAbsolute(
	std::shared_ptr<MidiAction> pAction
)
{
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setSwing(
		nValue != 0 ? ( static_cast<float>( nValue ) /
						static_cast<float>( Midi::ParameterMaximum ) )
					: 0.0
	);
	return true;
}

bool MidiActionManager::humanizationSwingRelative(
	std::shared_ptr<MidiAction> pAction
)
{
	auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return false;
	}
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setSwing(
		pSong->getSwingFactor() + ( nValue == 1 ? 0.05 : -0.05 )
	);
	return true;
}

bool MidiActionManager::humanizationTimingAbsolute(
	std::shared_ptr<MidiAction> pAction
)
{
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setHumanizeTime(
		nValue != 0 ? ( static_cast<float>( nValue ) /
						static_cast<float>( Midi::ParameterMaximum ) )
					: 0.0
	);
	return true;
}

bool MidiActionManager::humanizationTimingRelative(
	std::shared_ptr<MidiAction> pAction
)
{
	auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return false;
	}
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setHumanizeTime(
		pSong->getHumanizeTimeValue() + ( nValue == 1 ? 0.05 : -0.05 )
	);
	return true;
}

bool MidiActionManager::humanizationVelocityAbsolute(
	std::shared_ptr<MidiAction> pAction
)
{
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setHumanizeVelocity(
		nValue != 0 ? ( static_cast<float>( nValue ) /
						static_cast<float>( Midi::ParameterMaximum ) )
					: 0.0
	);
	return true;
}

bool MidiActionManager::humanizationVelocityRelative(
	std::shared_ptr<MidiAction> pAction
)
{
	auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return false;
	}
	bool ok;
	const int nValue = pAction->getValue();
	m_pHydrogen->getCoreActionController()->setHumanizeVelocity(
		pSong->getHumanizeVelocityValue() + ( nValue == 1 ? 0.05 : -0.05 )
	);
	return true;
}

bool MidiActionManager::pitchLevelAbsolute( std::shared_ptr<MidiAction> pAction
)
{
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nPitchValue = pAction->getValue();
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nComponentId = pAction->getComponent();
	const int nLayerId = pAction->getLayer();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	auto pComponent =  pInstr->getComponent( nComponentId );
	if( pComponent == nullptr) {
		ERRORLOG( QString( "Unable to retrieve component (Par. 2) [%1]" ).arg( nComponentId ) );
		return false;
	}

	auto pLayer = pComponent->getLayer( nLayerId );
	if( pLayer == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve layer (Par. 3) [%1]" ).arg( nLayerId ) );
		return false;
	}

	if ( nPitchValue != 0 ) {
		pLayer->setPitchOffset(
			( Instrument::fPitchOffsetMaximum - Instrument::fPitchOffsetMinimum ) *
			( (float) (nPitchValue / static_cast<float>( Midi::ParameterMaximum ) ) ) + Instrument::fPitchOffsetMinimum );
	} else {
		pLayer->setPitchOffset( Instrument::fPitchOffsetMinimum );
	}

	pHydrogen->setSelectedInstrumentNumber( nLine );
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}

bool MidiActionManager::instrumentPitch( std::shared_ptr<MidiAction> pAction ) {

	bool ok;
	float fPitch;
	const int nInstrument =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? m_pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nPitchMidi = pAction->getValue();
	if ( nPitchMidi != 0 ) {
		fPitch = ( Instrument::fPitchOffsetMaximum - Instrument::fPitchOffsetMinimum ) *
			( (float) (nPitchMidi / static_cast<float>( Midi::ParameterMaximum ) ) ) + Instrument::fPitchOffsetMinimum;
	} else {
		fPitch = Instrument::fPitchOffsetMinimum;
	}

	return m_pHydrogen->getCoreActionController()->setInstrumentPitch( nInstrument, fPitch );
}

bool MidiActionManager::filterCutoffLevelAbsolute( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();

	// Preventive measure to avoid bad things.
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	bool ok;
	const int nLine =
		pAction->getInstrument() == MidiAction::nCurrentSelectionParameter
			? pHydrogen->getSelectedInstrumentNumber()
			: pAction->getInstrument();
	const int nFilterCutoffValue = pAction->getValue();

	auto pInstrList = pSong->getDrumkit()->getInstruments();

	auto pInstr = pInstrList->get( nLine );
	if( pInstr == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument (Par. 1) [%1]" ).arg( nLine ) );
		return false;
	}

	pInstr->setFilterActive( true );
	if( nFilterCutoffValue != 0 ) {
		pInstr->setFilterCutoff( ( (float) (nFilterCutoffValue / static_cast<float>( Midi::ParameterMaximum ) ) ) );
	} else {
		pInstr->setFilterCutoff( 0 );
	}

	pHydrogen->setSelectedInstrumentNumber( nLine );
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::InstrumentParametersChanged, nLine );

	return true;
}


/*
 * increments/decrements the BPM
 * this is useful if the bpm is set by a rotary control knob
 */
bool MidiActionManager::bpmCcRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}
	if ( pHydrogen->getTempoSource() != Hydrogen::Tempo::Song ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );
		return true;
	}

	auto pAudioEngine = pHydrogen->getAudioEngine();
	const float fBpm = pAudioEngine->getPlayhead()->getBpm();

	//this MidiAction should be triggered only by CC commands

	bool ok;
	const float fFactor = pAction->getFactor();
	//this value should be 1 to decrement and something other then 1 to increment the bpm
	const int nCcParameter = pAction->getValue();

	if( m_nLastBpmChangeCCParameter == -1) {
		m_nLastBpmChangeCCParameter = nCcParameter;
	}

	if ( m_nLastBpmChangeCCParameter >= nCcParameter &&
		 fBpm - fFactor > MIN_BPM ) {
		m_pHydrogen->getCoreActionController()->setBpm( fBpm - 1*fFactor );
	}

	if ( m_nLastBpmChangeCCParameter < nCcParameter
		 && fBpm + fFactor < MAX_BPM ) {
		m_pHydrogen->getCoreActionController()->setBpm( fBpm + 1*fFactor );
	}

	m_nLastBpmChangeCCParameter = nCcParameter;

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );

	return true;
}

/*
 * increments/decrements the BPM
 * this is useful if the bpm is set by a rotary control knob
 */
bool MidiActionManager::bpmFineCcRelative( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}
	if ( pHydrogen->getTempoSource() != Hydrogen::Tempo::Song ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );
		return true;
	}

	auto pAudioEngine = pHydrogen->getAudioEngine();
	const float fBpm = pAudioEngine->getPlayhead()->getBpm();

	//this MidiAction should be triggered only by CC commands
	bool ok;
	const float fFactor = pAction->getFactor();
	//this value should be 1 to decrement and something other then 1 to increment the bpm
	const int nCcParameter = pAction->getValue();

	if( m_nLastBpmChangeCCParameter == -1) {
		m_nLastBpmChangeCCParameter = nCcParameter;
	}

	if ( m_nLastBpmChangeCCParameter >= nCcParameter &&
		 fBpm - fFactor > MIN_BPM ) {
		m_pHydrogen->getCoreActionController()->setBpm( fBpm - 0.01*fFactor );
	}
	if ( m_nLastBpmChangeCCParameter < nCcParameter
		 && fBpm + fFactor < MAX_BPM ) {
		m_pHydrogen->getCoreActionController()->setBpm( fBpm + 0.01*fFactor );
	}

	m_nLastBpmChangeCCParameter = nCcParameter;

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );

	return true;
}

bool MidiActionManager::bpmIncrease( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}
	if ( pHydrogen->getTempoSource() != Hydrogen::Tempo::Song ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );
		return true;
	}

	auto pAudioEngine = pHydrogen->getAudioEngine();
	const float fBpm = pAudioEngine->getPlayhead()->getBpm();

	const float fFactor = pAction->getFactor();

	m_pHydrogen->getCoreActionController()->setBpm( fBpm + 1 * fFactor );

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );

	return true;
}

bool MidiActionManager::bpmDecrease( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}
	if ( pHydrogen->getTempoSource() != Hydrogen::Tempo::Song ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );
		return true;
	}

	auto pAudioEngine = pHydrogen->getAudioEngine();
	const float fBpm = pAudioEngine->getPlayhead()->getBpm();

	const float fFactor = pAction->getFactor();

	m_pHydrogen->getCoreActionController()->setBpm( fBpm - 1 * fFactor );

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, -1 );

	return true;
}

bool MidiActionManager::nextBar( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	auto pAudioEngine = pHydrogen->getAudioEngine();

	if ( pSong->getMode() == Song::Mode::Pattern ) {
		// Restart transport at the beginning of the pattern
		m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
		if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			pAudioEngine->lock( RIGHT_HERE );
			pAudioEngine->updatePlayingPatterns( Event::Trigger::Default );
			pAudioEngine->unlock();
		}
	}
	else {
		const int nTotalColumns = pSong->getPatternGroupVector()->size();
		int nNewColumn = 1 +
			std::max( 0, pAudioEngine->getPlayhead()->getColumn() );
		if ( nNewColumn >= nTotalColumns ) {
			if ( pSong->getLoopMode() == Song::LoopMode::Enabled ) {
				// Transport exceeds length of the song and is wrapped
				// to the beginning again.
				m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
			}
			else {
				// With loop mode disabled this command won't have any
				// effect in the last column.
			}
		}
		else {
			m_pHydrogen->getCoreActionController()->locateToColumn( nNewColumn );
		}
	}

	return true;
}


bool MidiActionManager::previousBar( std::shared_ptr<MidiAction>  ) {
	auto pHydrogen = m_pHydrogen;

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( pSong->getMode() == Song::Mode::Pattern ) {
		// Restart transport at the beginning of the pattern. Does not
		// trigger activation of pending stacked patterns.
		m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
	}
	else {
		int nNewColumn = pHydrogen->getAudioEngine()->
			getPlayhead()->getColumn() - 1;

		if ( nNewColumn < 0 ) {
			if ( pSong->getLoopMode() == Song::LoopMode::Enabled ) {
				// In case the song is looped, assume periodic
				// boundary conditions and move to the last column.
				m_pHydrogen->getCoreActionController()->locateToColumn(
					pSong->getPatternGroupVector()->size() - 1 );
			}
			else {
				m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
			}
		}
		else {
			m_pHydrogen->getCoreActionController()->locateToColumn( nNewColumn );
		}
	}
	return true;
}

bool MidiActionManager::setSongFromPlaylist( int nSongNumber ) {
	auto pHydrogen = m_pHydrogen;

	auto pPlaylist = pHydrogen->getPlaylist();
	if ( pPlaylist == nullptr ) {
		ERRORLOG( "Invalid current playlist" );
		return false;
	}

	if ( nSongNumber >= 0 && nSongNumber <= pPlaylist->size() - 1 ) {
		if ( pPlaylist->getActiveSongNumber() != nSongNumber ) {
			auto pSong = m_pHydrogen->getCoreActionController()->loadSong(
				pPlaylist->getSongFileNameByNumber( nSongNumber ) );

			if ( pSong == nullptr ||
				 ! m_pHydrogen->getCoreActionController()->setSong( pSong ) ) {
				ERRORLOG( QString( "Unable to set song [%1] of playlist" )
						  .arg( nSongNumber ) );
				return false;
			}
			m_pHydrogen->getCoreActionController()->activatePlaylistSong( nSongNumber );
		}
	} else {
		// Preventive measure to avoid bad things.
		if ( pHydrogen->getPlaylist()->size() == 0 ) {
			___ERRORLOG( QString( "No songs added to the current playlist yet" ) );
		}
		else {
			___ERRORLOG( QString( "Provided song number [%1] out of bound [0,%2]" )
						 .arg( nSongNumber )
						 .arg( pHydrogen->getPlaylist()->size() - 1 ) );
		}
		return false;
	}
	return true;
}

bool MidiActionManager::playlistSong( std::shared_ptr<MidiAction> pAction ) {
	bool ok;
	const int nSongNumber = pAction->getSong();
	return setSongFromPlaylist( nSongNumber );
}

bool MidiActionManager::playlistNextSong( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	int songnumber = pHydrogen->getPlaylist()->getActiveSongNumber();
	return setSongFromPlaylist( ++songnumber );
}

bool MidiActionManager::playlistPreviousSong( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	int songnumber = pHydrogen->getPlaylist()->getActiveSongNumber();
	return setSongFromPlaylist( --songnumber );
}

bool MidiActionManager::recordReady( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	if ( pHydrogen->getAudioEngine()->getState() != AudioEngine::State::Playing ) {
		return m_pHydrogen->getCoreActionController()->toggleRecordMode();
	}
	return true;
}

bool MidiActionManager::recordStrobeToggle( std::shared_ptr<MidiAction>  ) {
	return m_pHydrogen->getCoreActionController()->toggleRecordMode();
}

bool MidiActionManager::recordStrobe( std::shared_ptr<MidiAction>  ) {
	return m_pHydrogen->getCoreActionController()->activateRecordMode( true );
}

bool MidiActionManager::recordExit( std::shared_ptr<MidiAction> ) {
	return m_pHydrogen->getCoreActionController()->activateRecordMode( false );
}

bool MidiActionManager::toggleMetronome( std::shared_ptr<MidiAction> ) {
	auto pHydrogen = m_pHydrogen;

	// Preventive measure to avoid bad things.
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}

	// Use the wrapper in CAC over a plain setting of the parameter in
	// order to send MIDI feedback
	m_pHydrogen->getCoreActionController()->setMetronomeIsActive(
		! m_pHydrogen->getPreferences()->m_bUseMetronome );

	return true;
}

bool MidiActionManager::undoAction( std::shared_ptr<MidiAction> ) {
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::UndoRedo, 0);// 0 = undo
	return true;
}

bool MidiActionManager::redoAction( std::shared_ptr<MidiAction> ) {
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::UndoRedo, 1);// 1 = redo
	return true;
}

bool MidiActionManager::loadNextDrumkit( std::shared_ptr<MidiAction> ) {
	auto pHydrogen = m_pHydrogen;
	auto pNextDrumkit =
		pHydrogen->getSoundLibraryDatabase()->getNextDrumkit();
	if ( pNextDrumkit == nullptr ) {
		// Error already logged in SoundLibraryDatabase.
		return false;
	}
	// Pass copy to allow kit in the SoundLibraryDatabase to stay in a pristine
	// shape.
	return m_pHydrogen->getCoreActionController()->setDrumkit(
		std::make_shared<Drumkit>( pNextDrumkit ) );
}

bool MidiActionManager::loadPrevDrumkit( std::shared_ptr<MidiAction> ) {
	auto pHydrogen = m_pHydrogen;
	auto pPrevDrumkit =
		pHydrogen->getSoundLibraryDatabase()->getPreviousDrumkit();
	if ( pPrevDrumkit == nullptr ) {
		// Error already logged in SoundLibraryDatabase.
		return false;
	}
	// Pass copy to allow kit in the SoundLibraryDatabase to stay in a pristine
	// shape.
	return m_pHydrogen->getCoreActionController()->setDrumkit(
		std::make_shared<Drumkit>( pPrevDrumkit ) );
}

int MidiActionManager::getParameterNumber( const MidiAction::Type& type ) const {
	if ( type == MidiAction::Type::Null ) {
        return 0;
	}

	auto foundActionPair = m_midiActionMap.find( type );
	if ( foundActionPair != m_midiActionMap.end() ) {
		return foundActionPair->second.second;
	}
	else {
		ERRORLOG( QString( "MIDI MidiAction type [%1] couldn't be found" )
				  .arg( MidiAction::typeToQString( type ) ) );
	}

	return -1;
}

bool MidiActionManager::clearSelectedInstrument( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "no song set" );
		return false;
	}

	const int nInstr = pHydrogen->getSelectedInstrumentNumber();
	if ( nInstr == -1 ) {
		WARNINGLOG( "No instrument selected" );
		return false;
	}

	return m_pHydrogen->getCoreActionController()->clearInstrumentInPattern( nInstr );
}

bool MidiActionManager::clearPattern( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;

	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "no song set" );
		return false;
	}

	const int nPattern = pHydrogen->getSelectedPatternNumber();

	auto pPattern = pSong->getPatternList()->get( nPattern );
	if ( pPattern == nullptr ) {
		ERRORLOG( QString( "Couldn't find pattern [%1]" ).arg( nPattern ) );
		return false;
	}

	auto pAudioEngine = m_pHydrogen->getAudioEngine();
	pAudioEngine->lock( RIGHT_HERE );

	pPattern->clear();

	pAudioEngine->unlock();

	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::PatternChanged, 0 );

	return true;
}

bool MidiActionManager::countIn( std::shared_ptr<MidiAction> ) {
	return m_pHydrogen->getCoreActionController()->startCountIn();
}

bool MidiActionManager::countInPauseToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;
	auto pAudioEngine = pHydrogen->getAudioEngine();
	switch ( pAudioEngine->getState() ) {
	case AudioEngine::State::Ready:
		m_pHydrogen->getCoreActionController()->startCountIn();
		break;

	case AudioEngine::State::CountIn:
		pAudioEngine->stop();
		break;

	case AudioEngine::State::Playing:
		pHydrogen->sequencerStop();
		break;

	default:
		ERRORLOG( "AudioEngine not ready yet." );
		return false;
	}

	return true;
}

bool MidiActionManager::countInStopToggle( std::shared_ptr<MidiAction> pAction ) {
	auto pHydrogen = m_pHydrogen;
	auto pAudioEngine = pHydrogen->getAudioEngine();
	switch ( pAudioEngine->getState() ) {
	case AudioEngine::State::Ready:
		m_pHydrogen->getCoreActionController()->startCountIn();
		break;

	case AudioEngine::State::CountIn:
		pAudioEngine->stop();
		break;

	case AudioEngine::State::Playing:
		m_pHydrogen->getCoreActionController()->locateToColumn( 0 );
		pHydrogen->sequencerStop();
		break;

	default:
		ERRORLOG( "AudioEngine not ready yet." );
		return false;
	}

	return true;
}

// Playlist navigation makes no sense for a plugin instance - the host owns the
// session - so these MIDI actions are disabled under a plugin host (ADR 0026).
static bool isPlaylistAction( MidiAction::Type type ) {
	return type == MidiAction::Type::PlaylistSong ||
		   type == MidiAction::Type::PlaylistNextSong ||
		   type == MidiAction::Type::PlaylistPrevSong;
}

bool MidiActionManager::isEditorLocal( const MidiAction::Type& type )
{
	return type == MidiAction::Type::UndoAction ||
		   type == MidiAction::Type::RedoAction;
}

bool MidiActionManager::handleMidiActionsAsync( const std::vector<std::shared_ptr<MidiAction>>& midiActions ) {

	bool bResult = false;

	for ( const auto& ppMidiAction : midiActions ) {
		if ( ppMidiAction != nullptr ) {
			if ( handleMidiActionAsync( ppMidiAction ) ) {
				bResult = true;
			}
		}
	}

	return bResult;
}

bool MidiActionManager::handleMidiActionAsync( const std::shared_ptr<MidiAction> pAction ) {

	auto pHydrogen = m_pHydrogen;
	if ( pAction == nullptr || m_pWorkerThread == nullptr ) {
		return false;
	}

	if ( pHydrogen->isUnderPluginHost() && isPlaylistAction( pAction->getType() ) ) {
		return false;
	}

	//pAction->timePoint = Clock::now();

	// Check whether there is an actual action associated with the MidiAction.
	if ( m_midiActionMap.find( pAction->getType() ) == m_midiActionMap.end() ) {
		return false;
	}

    std::scoped_lock lock{ m_workerThreadMutex };

	m_actionQueue.push_back( pAction );
	if ( m_actionQueue.size() > MidiActionManager::nActionQueueMaxSize ) {
		QString sWarning( "Message queue is full. Dropping first message" );
		const auto pAction = m_actionQueue.front();
		if ( pAction != nullptr ) {
			sWarning.append( QString( " %1" ).arg( pAction->toQString() ) );
		}
		m_actionQueue.pop_front();
		WARNINGLOG( sWarning );
	}

	m_workerThreadCV.notify_all();

	return true;
}

bool MidiActionManager::handleMidiActionSync( const std::shared_ptr<MidiAction> pAction ) {

	auto pHydrogen = m_pHydrogen;
	/*
		return false if Midiaction is null
		(for example if no MidiAction exists for an event)
	*/
	if ( pAction == nullptr ) {
		return false;
	}

	if ( pHydrogen->isUnderPluginHost() && isPlaylistAction( pAction->getType() ) ) {
		return false;
	}

	auto foundActionPair = m_midiActionMap.find( pAction->getType() );
	if( foundActionPair != m_midiActionMap.end() ) {
		action_f Midiaction = foundActionPair->second.first;
		return (this->*Midiaction)(pAction);
	}
	else {
		ERRORLOG( QString( "MIDI MidiAction type [%1] couldn't be found" )
				  .arg( MidiAction::typeToQString( pAction->getType() ) ) );
	}

	return false;
}

int MidiActionManager::getActionQueueSize() {
	std::scoped_lock lock{ m_workerThreadMutex };
	return m_actionQueue.size();
}

void MidiActionManager::workerThread( void* pInstance ) {
	auto pMidiActionManager = static_cast<MidiActionManager*>( pInstance );
	if ( pMidiActionManager == nullptr ) {
		ERRORLOG( "Invalid instance provided. Shutting down." );
		return;
	}

	// This thread serves one engine instance for its whole life, so a single
	// scope at entry routes its logging to that instance's logger (ADR 0015, T1.6).
	Logger::Scope loggerScope( pMidiActionManager->m_pHydrogen->getLogger() );

	while ( ! pMidiActionManager->m_bWorkerShutdown ) {
		std::unique_lock lock{ pMidiActionManager->m_workerThreadMutex };
		pMidiActionManager->m_workerThreadCV.wait(
			lock, [&]{ return pMidiActionManager->m_actionQueue.size() > 0 ||
					pMidiActionManager->m_bWorkerShutdown; } );

		if ( pMidiActionManager->m_bWorkerShutdown ) {
			return;
		}

		while ( pMidiActionManager->m_actionQueue.size() > 0 ) {
			const auto pAction = pMidiActionManager->m_actionQueue.front();
			pMidiActionManager->m_actionQueue.pop_front();
			if ( pAction == nullptr ) {
				continue;
			}

			auto foundActionPair = pMidiActionManager->m_midiActionMap.find(
				pAction->getType() );
			if ( foundActionPair != pMidiActionManager->m_midiActionMap.end() ) {
				auto midiAction = foundActionPair->second.first;
				(pMidiActionManager->*midiAction)( pAction );
			}
			else {
				ERRORLOG( QString( "MIDI MidiAction type [%1] couldn't be found" )
						  .arg( MidiAction::typeToQString(
									pAction->getType() ) ) );
			}
		}
	}
}

};
