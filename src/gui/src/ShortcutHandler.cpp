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

#include "ShortcutHandler.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/Midi.h>
#include <core/Midi/MidiAction.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>

#include "DialogProvider.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "MainToolBar/BpmTap.h"
#include "MainToolBar/MainToolBar.h"
#include "Mixer/MasterLine.h"
#include "Mixer/Mixer.h"
#include "Mixer/MixerLine.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/ComponentEditor/ComponentView.h"
#include "Rack/InstrumentEditor.h"
#include "Rack/Rack.h"
#include "SampleEditor/SampleEditor.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "Rack/SoundLibrary/SoundLibraryTree.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongEditor/SongEditorPanelBpmWidget.h"
#include "SongEditor/SongEditorPanelTagWidget.h"
#include "SongEditor/SongEditorPatternList.h"
#include "SongEditor/SongEditorPositionRuler.h"
#include "Widgets/InputCaptureDialog.h"

#include <QAction>
#include <QKeyEvent>
#include <QMenu>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

using namespace H2Core;

// ADR 0026: under a plugin-host engine the host owns transport, tempo,
// playhead, timeline, and loop state, and the beat counter, tap tempo,
// and count-in features are deactivated. The shortcuts below would poke
// that state through the IPC command surface, so they are deactivated in
// the editor just like the transport buttons already are.
static bool isShortcutGatedUnderPluginHost(
	H2Core::Shortcuts::Action action )
{
	switch ( action ) {
	// Transport
	case Shortcuts::Action::Play:
	case Shortcuts::Action::Pause:
	case Shortcuts::Action::Stop:
	case Shortcuts::Action::PlayPauseToggle:
	case Shortcuts::Action::PlayStopToggle:
	case Shortcuts::Action::PlayPauseToggleAtCursor:
	// Playhead
	case Shortcuts::Action::JumpToStart:
	case Shortcuts::Action::JumpBarForward:
	case Shortcuts::Action::JumpBarBackward:
	case Shortcuts::Action::JumpToBar:
	// Tempo
	case Shortcuts::Action::BPMIncreaseCoarse:
	case Shortcuts::Action::BPMDecreaseCoarse:
	case Shortcuts::Action::BPMIncreaseFine:
	case Shortcuts::Action::BPMDecreaseFine:
	case Shortcuts::Action::BPM:
	// Deactivated features
	case Shortcuts::Action::BeatCounter:
	case Shortcuts::Action::TapTempo:
	// Playlist transport — already rejected engine-side; gated here too
	// so the editor stays consistent and skips the round trip
	case Shortcuts::Action::PlaylistNextSong:
	case Shortcuts::Action::PlaylistPrevSong:
	case Shortcuts::Action::PlaylistSong:
	// Timeline — deactivated under a plugin host
	case Shortcuts::Action::TimelineToggle:
	case Shortcuts::Action::TimelineAddMarker:
	case Shortcuts::Action::TimelineAddTag:
	case Shortcuts::Action::TimelineDeleteMarker:
	case Shortcuts::Action::TimelineDeleteTag:
	// JACK — bypassed in plugin mode
	case Shortcuts::Action::JackTransportToggle:
	case Shortcuts::Action::JackTimebaseToggle:
	// Loop mode — forced on by the host
	case Shortcuts::Action::LoopModeToggle:
	// Count-in — starts playback
	case Shortcuts::Action::CountIn:
	case Shortcuts::Action::CountInPauseToggle:
	case Shortcuts::Action::CountInStopToggle:
	// Compound select-and-play — the play half is transport
	case Shortcuts::Action::SelectAndPlayPattern:
		return true;
	default:
		return false;
	}
}

ShortcutHandler::ShortcutHandler( QObject* pParent ) : QObject( pParent ) {}

ShortcutHandler::~ShortcutHandler() {}

void ShortcutHandler::bind( QAction* pAction, H2Core::Shortcuts::Action action,
							Scope scope ) {
	if ( pAction == nullptr ) {
		ERRORLOG( "Invalid action" );
		return;
	}

	if ( scope == Scope::ContextMenu ) {
		// Keeps Qt from firing the action outside of its menu. There, the
		// key reaches handleKeyEvent(), which acts on the cursor or
		// selection instead of what the menu was opened on.
		pAction->setShortcutContext( Qt::WidgetShortcut );
		pAction->setShortcutVisibleInContextMenu( true );

		// Qt does not fire a widget shortcut of an open menu on all
		// platforms. eventFilter() does, unless Qt already consumed the key.
		auto pMenu = qobject_cast<QMenu*>( pAction->parent() );
		if ( pMenu != nullptr ) {
			pMenu->installEventFilter( this );
		}
		else {
			ERRORLOG( QString( "Context menu action [%1] not owned by a menu" )
						  .arg( pAction->text() ) );
		}
	}
	applyKeySequence( pAction, action );

	pruneBindings();
	for ( auto& binding : m_bindings ) {
		if ( binding.pAction == pAction ) {
			binding.action = action;
			return;
		}
	}
	m_bindings.push_back( { QPointer<QAction>( pAction ), action } );
}

void ShortcutHandler::onPreferencesChanged(
	const H2Core::Preferences::Changes& changes ) {
	if ( ! ( changes & Preferences::Changes::ShortcutTab ) ) {
		return;
	}

	pruneBindings();
	for ( const auto& binding : m_bindings ) {
		applyKeySequence( binding.pAction, binding.action );
	}
}

void ShortcutHandler::applyKeySequence( QAction* pAction,
										H2Core::Shortcuts::Action action ) {
	const auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	pAction->setShortcut(
		toQKeySequence( pShortcuts->getKeySequence( action ) ) );
}

bool ShortcutHandler::eventFilter( QObject* pWatched, QEvent* pEvent ) {
	auto pMenu = qobject_cast<QMenu*>( pWatched );
	if ( pMenu == nullptr || pEvent->type() != QEvent::KeyPress ) {
		return QObject::eventFilter( pWatched, pEvent );
	}

	const auto keySequence =
		keySequenceOf( static_cast<QKeyEvent*>( pEvent ) );
	if ( keySequence.isEmpty() ) {
		return false;
	}

	const auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	const auto menuActions = pMenu->actions();
	pruneBindings();
	for ( const auto& binding : m_bindings ) {
		QAction* pAction = binding.pAction;
		if ( !menuActions.contains( pAction ) || !pAction->isEnabled() ) {
			continue;
		}
		const auto keySequences = pShortcuts->getKeySequences( binding.action );
		if ( std::find( keySequences.begin(), keySequences.end(),
						keySequence ) == keySequences.end() ) {
			continue;
		}

		// Same order as a click: the menu closes before the entry fires.
		pMenu->hide();
		pAction->trigger();
		pEvent->accept();
		return true;
	}

	return false;
}

KeySequence ShortcutHandler::keySequenceOf( const QKeyEvent* pKeyEvent ) {
	int nKey = pKeyEvent->key();
	const Qt::KeyboardModifiers modifiers = pKeyEvent->modifiers();
	if ( modifiers & Qt::ShiftModifier ) {
		nKey += Qt::SHIFT;
	}
	if ( modifiers & Qt::ControlModifier ) {
		nKey += Qt::CTRL;
	}
	if ( modifiers & Qt::AltModifier ) {
		nKey += Qt::ALT;
	}
	if ( modifiers & Qt::MetaModifier ) {
		nKey += Qt::META;
	}
	return KeySequence( nKey );
}

void ShortcutHandler::pruneBindings() {
	m_bindings.erase(
		std::remove_if( m_bindings.begin(), m_bindings.end(),
						[]( const Binding& binding ) {
							return binding.pAction.isNull();
						} ),
		m_bindings.end() );
}

bool ShortcutHandler::handleKeyEvent( QObject* pQObject, QKeyEvent* pKeyEvent ) {
	
	const auto pPref = HydrogenApp::pPreferences();
	auto pShortcuts = pPref->getShortcuts();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	if ( pSong == nullptr ) {
		ERRORLOG( "no song" );
		return false;
	}

	const auto keySequence = keySequenceOf( pKeyEvent );
	if ( keySequence.isEmpty() ) {
		return false;
	}
	
	const auto actions = pShortcuts->getActions( keySequence );
	const auto actionInfoMap = pShortcuts->getActionInfoMap();
	for ( const auto& action : actions ) {

		if ( actionInfoMap.find( action ) == actionInfoMap.end() ) {
			continue;
		}

		ShortcutArgs args;
		if ( ! captureArgs( action, actionInfoMap.at( action ), &args ) ) {
			// Canceled by the user.
			return true;
		}

		executeShortcut( action, args, pQObject );
	}

	if ( actions.size() > 0 ) {
		// Event consumed by the actions triggered above.
		pKeyEvent->accept();
		return true;
	}

	return false;
}

bool ShortcutHandler::isBound( const QKeyEvent* pKeyEvent )
{
	const auto keySequence = keySequenceOf( pKeyEvent );
	return !keySequence.isEmpty() && !HydrogenApp::pPreferences()
											->getShortcuts()
											->getActions( keySequence )
											.empty();
}

bool ShortcutHandler::captureArgs( H2Core::Shortcuts::Action action,
								   const H2Core::Shortcuts::ActionInfo& info,
								   ShortcutArgs* pArgs ) {
	using Argument = Shortcuts::Argument;
	const auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	auto pParent = pHydrogenApp->getMainForm();
	const QString sTitle =
		pPref->getShortcuts()->describe( action, *pCommonStrings );

	// Set once asked for, to narrow down the arguments asked for later.
	std::shared_ptr<Instrument> pInstrument = nullptr;
	std::shared_ptr<InstrumentComponent> pComponent = nullptr;

	for ( const auto argument : info.arguments ) {
		auto type = InputCaptureDialog::Type::Int;
		float fMin = 0;
		float fMax = 0;
		QString sLabel;

		switch ( argument ) {
		case Argument::Bpm:
			type = InputCaptureDialog::Type::Float;
			sLabel = pCommonStrings->getInputCaptureBpm();
			fMin = static_cast<float>( MIN_BPM );
			fMax = static_cast<float>( MAX_BPM );
			break;
		case Argument::Column:
			sLabel = pCommonStrings->getInputCaptureColumn();
			// Tempo markers and tags may be placed beyond the end of the
			// song, as in their dialogs.
			if ( action == Shortcuts::Action::TimelineAddMarker ||
				 action == Shortcuts::Action::TimelineDeleteMarker ||
				 action == Shortcuts::Action::TimelineAddTag ||
				 action == Shortcuts::Action::TimelineDeleteTag ) {
				fMax = static_cast<float>( pPref->getMaxBars() ) - 1;
			}
			else {
				fMax = static_cast<float>(
						   pSong->getPatternGroupVector()->size() ) - 1;
			}
			break;
		case Argument::Pattern:
			sLabel = pCommonStrings->getInputCapturePattern();
			fMax = static_cast<float>( pSong->getPatternList()->size() ) - 1;
			break;
		case Argument::PlaylistSong:
			sLabel = pCommonStrings->getInputCaptureSong();
			fMax = static_cast<float>( pHydrogen->getPlaylist()->size() ) - 1;
			break;
		case Argument::Instrument:
			sLabel = pCommonStrings->getInputCaptureInstrument();
			fMax = static_cast<float>(
					   pSong->getDrumkit()->getInstruments()->size() ) - 1;
			break;
		case Argument::Component:
			if ( pInstrument == nullptr ) {
				ERRORLOG( "Component asked for without instrument" );
				return false;
			}
			sLabel = pCommonStrings->getInputCaptureComponent();
			fMax = static_cast<float>(
					   pInstrument->getComponents()->size() ) - 1;
			break;
		case Argument::Layer:
			if ( pComponent == nullptr ) {
				ERRORLOG( "Layer asked for without component" );
				return false;
			}
			sLabel = pCommonStrings->getInputCaptureLayer();
			fMax = static_cast<float>( pComponent->getLayers().size() ) - 1;
			break;
		case Argument::Volume:
			type = InputCaptureDialog::Type::IntMidi;
			sLabel = pCommonStrings->getInputCaptureVolume();
			break;
		case Argument::Pan:
			type = InputCaptureDialog::Type::IntMidi;
			sLabel = pCommonStrings->getNotePropertyPan();
			break;
		// In the unit and range of the widget setting the value.
		case Argument::FilterCutoff:
			type = InputCaptureDialog::Type::Float;
			sLabel = pCommonStrings->getInputCaptureFilterCutoff();
			fMin = InstrumentEditor::fFilterCutoffMinimum;
			fMax = InstrumentEditor::fFilterCutoffMaximum;
			break;
		case Argument::Pitch:
			type = InputCaptureDialog::Type::Float;
			sLabel = pCommonStrings->getPitchLabel();
			fMin = Instrument::fPitchOffsetMinimum;
			fMax = Instrument::fPitchOffsetMaximum;
			break;
		case Argument::Gain:
			type = InputCaptureDialog::Type::Float;
			sLabel = pCommonStrings->getGainLabel();
			fMin = ComponentView::fLayerGainMinimum;
			fMax = ComponentView::fLayerGainMaximum;
			break;
		case Argument::TagText:
			type = InputCaptureDialog::Type::String;
			sLabel = pCommonStrings->getInputCaptureTag();
			break;
		}

		std::unique_ptr<InputCaptureDialog> pDialog(
			new InputCaptureDialog( pParent, sTitle, sLabel, type, fMin, fMax )
		);
		if ( DialogProvider::exec( pDialog.get() ) == QDialog::Rejected ) {
			return false;
		}
		const QString sValue = pDialog->text();
		pArgs->set( argument, sValue );

		if ( argument == Argument::Instrument ) {
			pInstrument =
				pSong->getDrumkit()->getInstruments()->get( sValue.toInt() );
			if ( pInstrument == nullptr ) {
				ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
							  .arg( sValue ) );
				return false;
			}
		}
		else if ( argument == Argument::Component ) {
			pComponent = pInstrument->getComponent( sValue.toInt() );
			if ( pComponent == nullptr ) {
				ERRORLOG( QString( "Unable to retrieve component [%1]" )
							  .arg( sValue ) );
				return false;
			}
		}
	}

	return true;
}

void ShortcutHandler::executeShortcut( H2Core::Shortcuts::Action action,
									   const ShortcutArgs& args,
									   QObject* pQObject ) {

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	// ADR 0026: gated shortcuts must not poke the host's engine through
	// the IPC command surface.
	if ( pHydrogen->isUnderPluginHost() &&
		 isShortcutGatedUnderPluginHost( action ) ) {
		INFOLOG( QString( "Shortcut [%1] is deactivated under a plugin host" )
				 .arg( static_cast<int>( action ) ) );
		return;
	}

	if ( pSong == nullptr ) {
		ERRORLOG( "no song" );
		return;
	}

	const auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	const auto info = pShortcuts->getActionInfo( action );
	for ( const auto argument : info.arguments ) {
		if ( ! args.contains( argument ) ) {
			ERRORLOG( QString( "Argument [%1] of action [%2] is missing" )
						  .arg( static_cast<int>( argument ) )
						  .arg( static_cast<int>( action ) ) );
			return;
		}
	}

	showElementOf( action, info.homeCategory );

	switch ( info.homeCategory ) {
	case Shortcuts::Category::VirtualKeyboard:
		executeVirtualKeyboard( action );
		break;
	case Shortcuts::Category::MainMenu:
		executeMainMenu( action );
		break;
	case Shortcuts::Category::PlaylistEditor:
		executePlaylistEditor( action, args );
		break;
	case Shortcuts::Category::PatternEditor:
		executePatternEditor( action, args );
		break;
	case Shortcuts::Category::SongEditor:
		executeSongEditor( action, args, pQObject );
		break;
	case Shortcuts::Category::ComponentEditor:
		executeComponentEditor( action, args );
		break;
	case Shortcuts::Category::InstrumentEditor:
		executeInstrumentEditor( action, args );
		break;
	case Shortcuts::Category::MainToolBar:
		executeMainToolBar( action, args );
		break;
	case Shortcuts::Category::Mixer:
		executeMixer( action, args );
		break;
	case Shortcuts::Category::SoundLibrary:
		executeSoundLibrary( action );
		break;
	case Shortcuts::Category::SampleEditor:
		executeSampleEditor( action );
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

namespace {
/** The kind of artifact a library action is about, so the sound library
 * shows its inner tab. Empty for actions about no particular kind. */
std::optional<SoundLibraryInfo::Type> libraryTypeOf(
	H2Core::Shortcuts::Action action
)
{
	switch ( action ) {
	case Shortcuts::Action::LoadNextDrumkit:
	case Shortcuts::Action::LoadPrevDrumkit:
	case Shortcuts::Action::DrumkitTreeSelectAbove:
	case Shortcuts::Action::DrumkitTreeSelectBelow:
	case Shortcuts::Action::DrumkitLoad:
	case Shortcuts::Action::DrumkitProperties:
	case Shortcuts::Action::DrumkitDuplicate:
	case Shortcuts::Action::DrumkitDelete:
	case Shortcuts::Action::DrumkitExport:
	case Shortcuts::Action::LibraryInstrumentAdd:
		return SoundLibraryInfo::Type::Drumkit;
	case Shortcuts::Action::PatternTreeSelectAbove:
	case Shortcuts::Action::PatternTreeSelectBelow:
	case Shortcuts::Action::LibraryPatternAdd:
	case Shortcuts::Action::LibraryPatternProperties:
	case Shortcuts::Action::LibraryPatternDuplicate:
	case Shortcuts::Action::LibraryPatternDelete:
		return SoundLibraryInfo::Type::Pattern;
	case Shortcuts::Action::SongTreeSelectAbove:
	case Shortcuts::Action::SongTreeSelectBelow:
	case Shortcuts::Action::LibrarySongLoad:
	case Shortcuts::Action::LibrarySongProperties:
	case Shortcuts::Action::LibrarySongDuplicate:
	case Shortcuts::Action::LibrarySongDelete:
	case Shortcuts::Action::LibrarySongOnlineImport:
		return SoundLibraryInfo::Type::Song;
	default:
		return std::nullopt;
	}
}

bool isPlaybackTrackAction( H2Core::Shortcuts::Action action )
{
	switch ( action ) {
	case Shortcuts::Action::PlaybackTrackVolumeIncrease:
	case Shortcuts::Action::PlaybackTrackVolumeDecrease:
	case Shortcuts::Action::PlaybackTrackLoad:
	case Shortcuts::Action::PlaybackTrackDelete:
	case Shortcuts::Action::PlaybackTrackEdit:
	case Shortcuts::Action::PlaybackTrackMuteToggle:
		return true;
	default:
		return false;
	}
}
}  // namespace

void ShortcutHandler::showElementOf( H2Core::Shortcuts::Action action,
									 H2Core::Shortcuts::Category category )
{
	auto pHydrogenApp = HydrogenApp::get_instance();

	Rack::Tab tab;
	switch ( category ) {
	case Shortcuts::Category::Mixer:
		pHydrogenApp->showMixer( true );
		return;
	case Shortcuts::Category::SongEditor:
		// While hidden, the widgets of the playback track are not updated.
		// Showing them updates them first.
		if ( isPlaybackTrackAction( action ) &&
			 !HydrogenApp::pPreferences()->getShowPlaybackTrack() ) {
			auto pSongEditorPanel = pHydrogenApp->getSongEditorPanel();
			if ( pSongEditorPanel != nullptr ) {
				pSongEditorPanel->showPlaybackTrack( true );
			}
		}
		return;
	case Shortcuts::Category::InstrumentEditor:
		tab = Rack::Tab::InstrumentEditor;
		break;
	case Shortcuts::Category::ComponentEditor:
		tab = Rack::Tab::ComponentEditor;
		break;
	case Shortcuts::Category::SoundLibrary:
		tab = Rack::Tab::SoundLibrary;
		break;
	default:
		return;
	}

	auto pRack = pHydrogenApp->getRack();
	if ( pRack == nullptr ) {
		ERRORLOG( "no Rack" );
		return;
	}
	pHydrogenApp->showRack( true );
	pRack->showTab( tab );

	const auto libraryType = libraryTypeOf( action );
	if ( libraryType.has_value() ) {
		pRack->getSoundLibraryPanel()->showTab( *libraryType );
	}
}

void ShortcutHandler::executeMainToolBar( H2Core::Shortcuts::Action action,
										  const ShortcutArgs& args )
{
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	auto pMainToolBar = HydrogenApp::get_instance()->getMainToolBar();
	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto state = pHydrogen->getAudioEngine()->getState();
	const bool bStopped = state == AudioEngine::State::Ready ||
						  state == AudioEngine::State::CountIn;
	const bool bPlaying = state == AudioEngine::State::Playing;

	switch ( action ) {
	// Nothing in the GUI does the same.
	case Shortcuts::Action::Panic:
		pController->panic();
		break;
	case Shortcuts::Action::RecordStrobe:
		pController->activateRecordMode( true );
		break;
	case Shortcuts::Action::RecordStrobeToggle:
		pController->toggleRecordMode();
		break;
	case Shortcuts::Action::RecordExit:
		pController->activateRecordMode( false );
		break;

	case Shortcuts::Action::Play:
		if ( bStopped ) {
			pMainToolBar->startPlayback( false );
		}
		break;
	case Shortcuts::Action::Pause:
		pMainToolBar->pausePlayback();
		break;
	case Shortcuts::Action::Stop:
		pMainToolBar->stopPlayback();
		break;
	case Shortcuts::Action::PlayPauseToggle:
		if ( bStopped ) {
			pMainToolBar->startPlayback( false );
		}
		else if ( bPlaying ) {
			pMainToolBar->pausePlayback();
		}
		break;
	case Shortcuts::Action::PlayStopToggle:
		if ( bStopped ) {
			pMainToolBar->startPlayback( false );
		}
		else if ( bPlaying ) {
			pMainToolBar->stopPlayback();
		}
		break;
	case Shortcuts::Action::CountIn:
		pMainToolBar->startPlayback( true );
		break;
	// Pressing again during the count-in aborts it.
	case Shortcuts::Action::CountInPauseToggle:
		if ( state == AudioEngine::State::Ready ) {
			pMainToolBar->startPlayback( true );
		}
		else if ( state == AudioEngine::State::CountIn || bPlaying ) {
			pMainToolBar->pausePlayback();
		}
		break;
	case Shortcuts::Action::CountInStopToggle:
		if ( state == AudioEngine::State::Ready ) {
			pMainToolBar->startPlayback( true );
		}
		else if ( state == AudioEngine::State::CountIn || bPlaying ) {
			pMainToolBar->stopPlayback();
		}
		break;

	case Shortcuts::Action::RecordReady:
		pMainToolBar->setRecordMode( !pHydrogen->getRecordEnabled() );
		break;

	case Shortcuts::Action::JumpToStart:
		pMainToolBar->jumpToStart();
		break;
	case Shortcuts::Action::JumpBarForward:
		pMainToolBar->jumpBarForward();
		break;
	case Shortcuts::Action::JumpBarBackward:
		pMainToolBar->jumpBarBackward();
		break;

	case Shortcuts::Action::BPMIncreaseCoarse:
		pMainToolBar->stepBpm( 0.1 );
		break;
	case Shortcuts::Action::BPMDecreaseCoarse:
		pMainToolBar->stepBpm( -0.1 );
		break;
	case Shortcuts::Action::BPMIncreaseFine:
		pMainToolBar->stepBpm( 0.01 );
		break;
	case Shortcuts::Action::BPMDecreaseFine:
		pMainToolBar->stepBpm( -0.01 );
		break;
	case Shortcuts::Action::BPM:
		pMainToolBar->setBpm(
			args.get( Shortcuts::Argument::Bpm ).toDouble()
		);
		break;

	// Like the tap button, unavailable while something else controls the
	// tempo.
	case Shortcuts::Action::BeatCounter:
		if ( BpmTap::isTapAvailable() ) {
			pMainToolBar->getBpmTap()->countBeat();
		}
		break;
	case Shortcuts::Action::TapTempo:
		if ( BpmTap::isTapAvailable() ) {
			pMainToolBar->getBpmTap()->tapTempo();
		}
		break;

	case Shortcuts::Action::MetronomeToggle:
		pMainToolBar->setMetronome(
			!HydrogenApp::pPreferences()->m_bUseMetronome
		);
		break;
	case Shortcuts::Action::JackTransportToggle:
		pMainToolBar->toggleJackTransport();
		break;
	case Shortcuts::Action::JackTimebaseToggle:
		pMainToolBar->toggleJackTimebase();
		break;
	case Shortcuts::Action::SongModeToggle:
		pMainToolBar->setSongMode(
			pHydrogen->getMode() == Song::Mode::Song ? Song::Mode::Pattern
													 : Song::Mode::Song
		);
		break;
	case Shortcuts::Action::LoopModeToggle:
		pMainToolBar->setLoopMode(
			pHydrogen->getSong()->getLoopMode() != Song::LoopMode::Enabled
		);
		break;

	case Shortcuts::Action::EditorInputModeSelect:
		pMainToolBar->setInput( Editor::Input::Select );
		break;
	case Shortcuts::Action::EditorInputModeDraw:
		pMainToolBar->setInput( Editor::Input::Draw );
		break;
	case Shortcuts::Action::PatternMode:
		pMainToolBar->setSongMode( Song::Mode::Pattern );
		break;
	case Shortcuts::Action::SongMode:
		pMainToolBar->setSongMode( Song::Mode::Song );
		break;
	case Shortcuts::Action::RubberBandBatchModeToggle:
		pMainToolBar->toggleRubberBandBatchMode();
		break;
	case Shortcuts::Action::IpcConnectionToggle:
		pMainToolBar->toggleIpcConnection();
		break;
	case Shortcuts::Action::BeatCounterBeatLengthIncrease:
	case Shortcuts::Action::BeatCounterBeatLengthDecrease:
	case Shortcuts::Action::BeatCounterTotalBeatsIncrease:
	case Shortcuts::Action::BeatCounterTotalBeatsDecrease:
		stepBeatCounter( action );
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeMixer( H2Core::Shortcuts::Action action,
									const ShortcutArgs& args )
{
	using Argument = Shortcuts::Argument;
	auto pMixer = HydrogenApp::get_instance()->getMixer();
	if ( pMixer == nullptr || pMixer->getMasterLine() == nullptr ) {
		ERRORLOG( "no Mixer" );
		return;
	}
	auto pMasterLine = pMixer->getMasterLine();
	// Range of the master and strip faders.
	const float fMaximumVolume = 1.5;

	// The strip of the selected instrument. The mixer was shown before, so
	// its strips are up to date.
	auto stripAction = [&]( const std::function<void( MixerLine* )>& apply ) {
		auto pLine = pMixer->getMixerLine(
			HydrogenApp::pHydrogen()->getSelectedInstrumentNumber()
		);
		if ( pLine != nullptr ) {
			apply( pLine );
		}
	};
	// The strip of the instrument asked for. Like their widgets, the
	// actions select it.
	auto instrumentStripAction =
		[&]( const std::function<void( MixerLine* )>& apply ) {
			auto pLine = pMixer->getMixerLine(
				args.get( Argument::Instrument ).toInt()
			);
			if ( pLine != nullptr ) {
				apply( pLine );
			}
		};
	// Values asked for are MIDI values, like the ones of the MIDI actions.
	auto fromMidi = []( const QString& sValue ) {
		return sValue.toFloat() / static_cast<float>( Midi::ParameterMaximum );
	};

	switch ( action ) {
	case Shortcuts::Action::InstrumentMuteToggle:
		stripAction( []( MixerLine* pLine ) { pLine->toggleMute(); } );
		return;
	case Shortcuts::Action::InstrumentSoloToggle:
		stripAction( []( MixerLine* pLine ) { pLine->toggleSolo(); } );
		return;
	case Shortcuts::Action::InstrumentVolumeIncrease:
		stripAction( []( MixerLine* pLine ) { pLine->stepVolume( 1 ); } );
		return;
	case Shortcuts::Action::InstrumentVolumeDecrease:
		stripAction( []( MixerLine* pLine ) { pLine->stepVolume( -1 ); } );
		return;
	case Shortcuts::Action::InstrumentPanIncrease:
		stripAction( []( MixerLine* pLine ) { pLine->stepPan( 1 ); } );
		return;
	case Shortcuts::Action::InstrumentPanDecrease:
		stripAction( []( MixerLine* pLine ) { pLine->stepPan( -1 ); } );
		return;
	case Shortcuts::Action::InstrumentPlaySample:
		stripAction( []( MixerLine* pLine ) { pLine->playSample(); } );
		return;
	case Shortcuts::Action::StopAllSamples:
		stripAction( []( MixerLine* pLine ) { pLine->stopAllSamples(); } );
		return;
	case Shortcuts::Action::MasterMute:
		pMasterLine->setMuted( true );
		return;
	case Shortcuts::Action::MasterUnmute:
		pMasterLine->setMuted( false );
		return;
	case Shortcuts::Action::MasterMuteToggle:
		pMasterLine->toggleMute();
		return;
	case Shortcuts::Action::MasterVolumeIncrease:
		pMasterLine->stepVolume( 1 );
		return;
	case Shortcuts::Action::MasterVolumeDecrease:
		pMasterLine->stepVolume( -1 );
		return;
	case Shortcuts::Action::MasterVolume:
		pMasterLine->setVolume(
			fMaximumVolume * fromMidi( args.get( Argument::Volume ) )
		);
		return;
	case Shortcuts::Action::HumanizeVelocityIncrease:
		pMasterLine->stepHumanizeVelocity( 1 );
		return;
	case Shortcuts::Action::HumanizeVelocityDecrease:
		pMasterLine->stepHumanizeVelocity( -1 );
		return;
	case Shortcuts::Action::HumanizeTimeIncrease:
		pMasterLine->stepHumanizeTime( 1 );
		return;
	case Shortcuts::Action::HumanizeTimeDecrease:
		pMasterLine->stepHumanizeTime( -1 );
		return;
	case Shortcuts::Action::SwingIncrease:
		pMasterLine->stepSwing( 1 );
		return;
	case Shortcuts::Action::SwingDecrease:
		pMasterLine->stepSwing( -1 );
		return;
	case Shortcuts::Action::ShowInstrumentPeaksToggle:
		pMixer->toggleShowInstrumentPeaks();
		return;
	case Shortcuts::Action::ShowMixerSettings:
		pMixer->openMixerSettingsDialog();
		return;

	case Shortcuts::Action::StripVolumeIncrease:
		instrumentStripAction(
			[]( MixerLine* pLine ) { pLine->stepVolume( 1 ); }
		);
		return;
	case Shortcuts::Action::StripVolumeDecrease:
		instrumentStripAction(
			[]( MixerLine* pLine ) { pLine->stepVolume( -1 ); }
		);
		return;
	case Shortcuts::Action::StripMuteToggle:
		instrumentStripAction(
			[]( MixerLine* pLine ) { pLine->toggleMute(); }
		);
		return;
	case Shortcuts::Action::StripSoloToggle:
		instrumentStripAction(
			[]( MixerLine* pLine ) { pLine->toggleSolo(); }
		);
		return;
	case Shortcuts::Action::StripVolume:
		instrumentStripAction( [&]( MixerLine* pLine ) {
			pLine->setVolume(
				fMaximumVolume * fromMidi( args.get( Argument::Volume ) )
			);
		} );
		return;
	case Shortcuts::Action::StripPan:
		instrumentStripAction( [&]( MixerLine* pLine ) {
			pLine->setPan(
				PAN_MIN +
				( PAN_MAX - PAN_MIN ) * fromMidi( args.get( Argument::Pan ) )
			);
		} );
		return;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeSampleEditor( H2Core::Shortcuts::Action action )
{
	auto pEditor = HydrogenApp::get_instance()->getSampleEditor();
	if ( pEditor == nullptr ) {
		return;
	}
	using Slider = SampleEditor::Slider;
	// Steps of the pitch spin box: a semitone and a cent.
	constexpr double fCoarse = 1.0;
	constexpr double fFine = 0.01;

	switch ( action ) {
	case Shortcuts::Action::SampleStartMarkerLeft:
		pEditor->stepMarker( Slider::Start, -1 );
		break;
	case Shortcuts::Action::SampleStartMarkerRight:
		pEditor->stepMarker( Slider::Start, 1 );
		break;
	case Shortcuts::Action::SampleLoopMarkerLeft:
		pEditor->stepMarker( Slider::Loop, -1 );
		break;
	case Shortcuts::Action::SampleLoopMarkerRight:
		pEditor->stepMarker( Slider::Loop, 1 );
		break;
	case Shortcuts::Action::SampleEndMarkerLeft:
		pEditor->stepMarker( Slider::End, -1 );
		break;
	case Shortcuts::Action::SampleEndMarkerRight:
		pEditor->stepMarker( Slider::End, 1 );
		break;
	case Shortcuts::Action::SampleLoopCountIncrease:
		pEditor->stepLoopCount( 1 );
		break;
	case Shortcuts::Action::SampleLoopCountDecrease:
		pEditor->stepLoopCount( -1 );
		break;
	case Shortcuts::Action::SampleLoopModeNext:
		pEditor->stepLoopMode( 1 );
		break;
	case Shortcuts::Action::SampleLoopModePrevious:
		pEditor->stepLoopMode( -1 );
		break;
	case Shortcuts::Action::SampleLengthIncrease:
		pEditor->stepLength( 1 );
		break;
	case Shortcuts::Action::SampleLengthDecrease:
		pEditor->stepLength( -1 );
		break;
	case Shortcuts::Action::SamplePitchCoarseIncrease:
		pEditor->stepPitch( fCoarse );
		break;
	case Shortcuts::Action::SamplePitchCoarseDecrease:
		pEditor->stepPitch( -fCoarse );
		break;
	case Shortcuts::Action::SamplePitchFineIncrease:
		pEditor->stepPitch( fFine );
		break;
	case Shortcuts::Action::SamplePitchFineDecrease:
		pEditor->stepPitch( -fFine );
		break;
	case Shortcuts::Action::SampleCrispnessIncrease:
		pEditor->stepCrispness( 1 );
		break;
	case Shortcuts::Action::SampleCrispnessDecrease:
		pEditor->stepCrispness( -1 );
		break;
	case Shortcuts::Action::SampleEnvelopeTypeToggle:
		pEditor->toggleEnvelopeType();
		break;
	case Shortcuts::Action::SampleApply:
		pEditor->apply();
		break;
	case Shortcuts::Action::SamplePlay:
		pEditor->play();
		break;
	case Shortcuts::Action::SamplePlayOriginal:
		pEditor->playOriginal();
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
						.arg( static_cast<int>( action ) ) );
	}
}

void ShortcutHandler::executeSoundLibrary( H2Core::Shortcuts::Action action )
{
	const auto pSoundLibraryDataBase =
		HydrogenApp::pHydrogen()->getSoundLibraryDatabase();
	auto pRack = HydrogenApp::get_instance()->getRack();
	if ( pRack == nullptr || pRack->getSoundLibraryPanel() == nullptr ) {
		ERRORLOG( "no sound library" );
		return;
	}
	auto pPanel = pRack->getSoundLibraryPanel();

	switch ( action ) {
	case Shortcuts::Action::LoadNextDrumkit:
		MainForm::switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getNextDrumkit() ) );
		break;
	case Shortcuts::Action::LoadPrevDrumkit:
		MainForm::switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getPreviousDrumkit() ) );
		break;
	case Shortcuts::Action::DrumkitTreeSelectAbove:
	case Shortcuts::Action::PatternTreeSelectAbove:
	case Shortcuts::Action::SongTreeSelectAbove:
	case Shortcuts::Action::DrumkitTreeSelectBelow:
	case Shortcuts::Action::PatternTreeSelectBelow:
	case Shortcuts::Action::SongTreeSelectBelow: {
		const bool bBelow =
			action == Shortcuts::Action::DrumkitTreeSelectBelow ||
			action == Shortcuts::Action::PatternTreeSelectBelow ||
			action == Shortcuts::Action::SongTreeSelectBelow;
		// Its tree was shown before.
		pPanel->getCurrentTree()->selectAdjacentItem( bBelow );
		break;
	}
	case Shortcuts::Action::LibraryItemExpand:
		pPanel->getCurrentTree()->setCurrentItemExpanded( true );
		break;
	case Shortcuts::Action::LibraryItemCollapse:
		pPanel->getCurrentTree()->setCurrentItemExpanded( false );
		break;
	case Shortcuts::Action::RescanSoundLibrary:
		pPanel->rescan();
		break;
	case Shortcuts::Action::FocusSoundLibrarySearch:
		pPanel->focusSearch();
		break;
	// Context menu entries. Their tree was shown before, while the folder
	// entries act on the shown one.
	case Shortcuts::Action::DrumkitLoad:
	case Shortcuts::Action::DrumkitProperties:
	case Shortcuts::Action::DrumkitDuplicate:
	case Shortcuts::Action::DrumkitDelete:
	case Shortcuts::Action::DrumkitExport:
	case Shortcuts::Action::LibraryInstrumentAdd:
	case Shortcuts::Action::LibraryPatternAdd:
	case Shortcuts::Action::LibraryPatternProperties:
	case Shortcuts::Action::LibraryPatternDuplicate:
	case Shortcuts::Action::LibraryPatternDelete:
	case Shortcuts::Action::LibrarySongLoad:
	case Shortcuts::Action::LibrarySongProperties:
	case Shortcuts::Action::LibrarySongDuplicate:
	case Shortcuts::Action::LibrarySongDelete:
	case Shortcuts::Action::LibrarySongOnlineImport:
	case Shortcuts::Action::LibraryFolderRemove:
		pPanel->getCurrentTree()->triggerMenuEntry( action );
		break;
	case Shortcuts::Action::LibraryFolderAdd:
		// Does not depend on the current item.
		pPanel->getCurrentTree()->actionAddFolder();
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::stepBeatCounter( H2Core::Shortcuts::Action action )
{
	// Like the tap button, the BeatCounter is unavailable while something
	// else controls the tempo.
	if ( !BpmTap::isTapAvailable() ) {
		return;
	}
	auto pBpmTap = HydrogenApp::get_instance()->getMainToolBar()->getBpmTap();
	switch ( action ) {
	case Shortcuts::Action::BeatCounterBeatLengthIncrease:
		pBpmTap->stepBeatLength( 1 );
		break;
	case Shortcuts::Action::BeatCounterBeatLengthDecrease:
		pBpmTap->stepBeatLength( -1 );
		break;
	case Shortcuts::Action::BeatCounterTotalBeatsIncrease:
		pBpmTap->stepTotalBeats( 1 );
		break;
	case Shortcuts::Action::BeatCounterTotalBeatsDecrease:
		pBpmTap->stepTotalBeats( -1 );
		break;
	default:
		ERRORLOG( QString( "Action [%1] is no BeatCounter action" )
					  .arg( static_cast<int>( action ) ) );
	}
}

void ShortcutHandler::executeVirtualKeyboard( H2Core::Shortcuts::Action action ) {
	HydrogenApp::pEngine()->getCoreActionController()->handleNote(
		Midi::noteFromIntClamp(
			static_cast<int>( action ) -
			static_cast<int>( Shortcuts::Action::VK_36_C2 ) +
			static_cast<int>( Midi::NoteOffset )
		),
		Midi::ChannelAll, VELOCITY_DEFAULT, false
	);
}

void ShortcutHandler::executeMainMenu( H2Core::Shortcuts::Action action ) {
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pMainForm = pHydrogenApp->getMainForm();
	if ( pMainForm == nullptr ) {
		ERRORLOG( "no MainForm" );
		return;
	}

	switch ( action ) {
	case Shortcuts::Action::NewSong:
		pMainForm->action_file_new();
		break;
	case Shortcuts::Action::OpenSong:
		pMainForm->action_file_open();
		break;
	case Shortcuts::Action::EditSongProperties:
		pMainForm->action_file_songProperties();
		break;
	case Shortcuts::Action::OpenDemoSong:
		pMainForm->action_file_openDemo();
		break;
	case Shortcuts::Action::SaveSong:
		pMainForm->action_file_save();
		break;
	case Shortcuts::Action::SaveAsSong:
		pMainForm->action_file_save_as();
		break;
	case Shortcuts::Action::NewPattern:
		pMainForm->action_pattern_new();
		break;
	case Shortcuts::Action::OpenPattern:
		pMainForm->action_pattern_open();
		break;
	case Shortcuts::Action::EditPatternProperties:
		pMainForm->action_pattern_properties();
		break;
	case Shortcuts::Action::SavePattern:
		pMainForm->action_pattern_save();
		break;
	case Shortcuts::Action::ExportPattern:
		pMainForm->action_pattern_save_as();
		break;
	case Shortcuts::Action::DuplicatePattern:
		pMainForm->action_pattern_duplicate();
		break;
	case Shortcuts::Action::ImportOnlinePattern:
		pMainForm->action_pattern_onlineImport();
		break;
	case Shortcuts::Action::ExportSong:
		pMainForm->action_file_export();
		break;
	case Shortcuts::Action::ExportProject:
		pMainForm->action_file_export_project();
		break;
	case Shortcuts::Action::ExportMIDI:
		pMainForm->action_file_export_midi();
		break;
	case Shortcuts::Action::ImportMIDI:
		pMainForm->action_file_import_midi();
		break;
	case Shortcuts::Action::ExportLilyPond:
		pMainForm->action_file_export_lilypond();
		break;
	case Shortcuts::Action::Quit:
		pMainForm->action_file_exit();
		break;

	case Shortcuts::Action::Undo:
		pMainForm->action_undo();
		break;
	case Shortcuts::Action::Redo:
		pMainForm->action_redo();
		break;
	case Shortcuts::Action::ShowUndoHistory:
		pMainForm->openUndoStack();
		break;

	case Shortcuts::Action::NewDrumkit:
		pMainForm->action_drumkit_new();
		break;
	case Shortcuts::Action::OpenDrumkit:
		pMainForm->action_drumkit_open();
		break;
	case Shortcuts::Action::EditDrumkitProperties:
		pMainForm->action_drumkit_properties();
		break;
	case Shortcuts::Action::SaveDrumkitToSoundLibrary:
		pMainForm->action_drumkit_save();
		break;
	case Shortcuts::Action::SaveAsDrumkit:
		pMainForm->action_drumkit_save_as();
		break;
	case Shortcuts::Action::ExportDrumkit:
		pMainForm->action_drumkit_export();
		break;
	case Shortcuts::Action::ImportDrumkit:
		pMainForm->action_drumkit_import();
		break;
	case Shortcuts::Action::ImportOnlineDrumkit:
		pMainForm->action_drumkit_onlineImport();
		break;

	case Shortcuts::Action::AddInstrument:
		pMainForm->action_drumkit_addInstrument();
		break;
	case Shortcuts::Action::ClearAllInstruments:
		pMainForm->action_drumkit_new();
		break;
	case Shortcuts::Action::AddComponent: {
		auto pComponentEditor = pHydrogenApp->getComponentEditor();
		if ( pComponentEditor != nullptr ) {
			pComponentEditor->addComponent();
		}
		break;
	}

	case Shortcuts::Action::ShowPlaylist:
		pMainForm->action_window_showPlaylistEditor();
		break;
	case Shortcuts::Action::ShowDirector:
		pMainForm->action_window_show_DirectorWidget();
		break;
	case Shortcuts::Action::ShowMixer:
		pMainForm->action_window_showMixer();
		break;
	case Shortcuts::Action::ShowRack:
		pMainForm->action_window_showRack();
		break;
	case Shortcuts::Action::ShowAutomation:
		pMainForm->action_window_showAutomationArea();
		break;
	case Shortcuts::Action::ShowPlaybackTrack:
		pMainForm->action_window_showPlaybackTrack();
		break;
	case Shortcuts::Action::ShowFullscreen:
		pMainForm->action_window_toggleFullscreen();
		break;
	case Shortcuts::Action::ShowPreferencesDialog:
		pMainForm->showPreferencesDialog();
		break;
	case Shortcuts::Action::ShowMidiControlDialog: {
		auto pMainToolBar = pHydrogenApp->getMainToolBar();
		if ( pMainToolBar != nullptr ) {
			pMainToolBar->setMidiControlDialogVisible( true );
		}
		break;
	}

	case Shortcuts::Action::ShowAudioEngineInfo:
		pMainForm->action_debug_showAudioEngineInfo();
		break;
	case Shortcuts::Action::ShowFilesystemInfo:
		pMainForm->action_debug_showFilesystemInfo();
		break;
	case Shortcuts::Action::LogLevelNone:
		pMainForm->action_debug_logLevel_none();
		break;
	case Shortcuts::Action::LogLevelError:
		pMainForm->action_debug_logLevel_error();
		break;
	case Shortcuts::Action::LogLevelWarning:
		pMainForm->action_debug_logLevel_warn();
		break;
	case Shortcuts::Action::LogLevelInfo:
		pMainForm->action_debug_logLevel_info();
		break;
	case Shortcuts::Action::LogLevelDebug:
		pMainForm->action_debug_logLevel_debug();
		break;
	case Shortcuts::Action::OpenLogFile:
		pMainForm->action_debug_openLogfile();
		break;
	case Shortcuts::Action::DebugPrintObjects:
		pMainForm->action_debug_printObjects();
		break;

	case Shortcuts::Action::OpenManual:
		pMainForm->showUserManual();
		break;
	case Shortcuts::Action::ShowAbout:
		pMainForm->action_help_about();
		break;
	case Shortcuts::Action::ShowReportBug:
		pMainForm->action_report_bug();
		break;
	case Shortcuts::Action::ShowDonate:
		pMainForm->action_donate();
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executePatternEditor( H2Core::Shortcuts::Action action,
											const ShortcutArgs& args ) {
	auto pPatternEditorPanel = HydrogenApp::get_instance()->getPatternEditorPanel();
	if ( pPatternEditorPanel == nullptr ) {
		ERRORLOG( "no PatternEditorPanel" );
		return;
	}
	// Works without a visible editor as well.
	if ( action == Shortcuts::Action::SelectInstrument ) {
		pPatternEditorPanel->selectInstrument(
			args.get( Shortcuts::Argument::Instrument ).toInt()
		);
		return;
	}
	auto pEditor = pPatternEditorPanel->getVisibleEditor();
	if ( pEditor == nullptr ) {
		ERRORLOG( "no visible pattern editor" );
		return;
	}

	// Like the popup of the row, acting on the selected row. In the piano
	// roll, the line of the cursor takes the place of the line clicked.
	auto applyRowAction = [&]( PatternEditorPanel::RowAction rowAction ) {
		pPatternEditorPanel->applyRowAction(
			rowAction, pPatternEditorPanel->getSelectedRowDB(),
			pPatternEditorPanel->getInstance() == Editor::Instance::PianoRoll
				? pEditor->getCursorPitch()
				: Note::Pitch::Invalid
		);
	};

	auto selectRow = [&]( int nRow ) {
		const int nRows = pPatternEditorPanel->getRowNumberDB();
		if ( nRows > 0 ) {
			pPatternEditorPanel->setSelectedRowDB(
				std::clamp( nRow, 0, nRows - 1 ) );
		}
	};

	// Only the piano roll has a pitch cursor.
	auto movePitch = [&]( int nDelta ) {
		if ( pPatternEditorPanel->getInstance() ==
			 Editor::Instance::PianoRoll ) {
			pEditor->setCursorPitch( Note::Pitch::fromFloatClamp(
				static_cast<float>( pEditor->getCursorPitch() ) + nDelta ) );
		}
	};

	switch ( action ) {
	case Shortcuts::Action::PatternEditorEditModeToggle:
		pPatternEditorPanel->toggleEditMode();
		return;
	case Shortcuts::Action::ShowDrumPatternEditor:
		pPatternEditorPanel->setInstance( Editor::Instance::DrumPattern );
		return;
	case Shortcuts::Action::ShowPianoRollEditor:
		pPatternEditorPanel->setInstance( Editor::Instance::PianoRoll );
		return;
	case Shortcuts::Action::HearNewNotesToggle:
		pPatternEditorPanel->setHearNewNotes(
			!HydrogenApp::pPreferences()->getHearNewNotes()
		);
		return;
	case Shortcuts::Action::QuantizeEventsToggle:
		pPatternEditorPanel->setQuantizeEvents(
			!HydrogenApp::pPreferences()->getQuantizeEvents()
		);
		return;
	case Shortcuts::Action::GridResolutionIncrease:
		pPatternEditorPanel->stepGridResolution( 1 );
		return;
	case Shortcuts::Action::GridResolutionDecrease:
		pPatternEditorPanel->stepGridResolution( -1 );
		return;
	case Shortcuts::Action::NotePropertySelectNext:
		pPatternEditorPanel->stepNoteProperty( 1 );
		return;
	case Shortcuts::Action::NotePropertySelectPrevious:
		pPatternEditorPanel->stepNoteProperty( -1 );
		return;
	case Shortcuts::Action::PatternEditorZoomIn:
		pPatternEditorPanel->zoomIn();
		return;
	case Shortcuts::Action::PatternEditorZoomOut:
		pPatternEditorPanel->zoomOut();
		return;
	case Shortcuts::Action::PatternSizeNumeratorIncrease:
		pPatternEditorPanel->stepPatternSizeNumerator( 1 );
		return;
	case Shortcuts::Action::PatternSizeNumeratorDecrease:
		pPatternEditorPanel->stepPatternSizeNumerator( -1 );
		return;
	case Shortcuts::Action::PatternSizeDenominatorIncrease:
		pPatternEditorPanel->stepPatternSizeDenominator( 1 );
		return;
	case Shortcuts::Action::PatternSizeDenominatorDecrease:
		pPatternEditorPanel->stepPatternSizeDenominator( -1 );
		return;
	case Shortcuts::Action::AlignNotesToGrid:
		if ( pEditor->shortcutSetup() ) {
			pEditor->alignToGrid();
		}
		break;
	case Shortcuts::Action::RandomizeNoteVelocity:
		if ( pEditor->shortcutSetup() ) {
			pEditor->randomizeVelocity();
		}
		break;
	case Shortcuts::Action::ClearNotesInRow:
		applyRowAction( PatternEditorPanel::RowAction::ClearNotes );
		break;
	case Shortcuts::Action::FillNotesInRowAll:
		applyRowAction( PatternEditorPanel::RowAction::FillAllNotes );
		break;
	case Shortcuts::Action::FillNotesInRowEvery2nd:
		applyRowAction( PatternEditorPanel::RowAction::FillEverySecondNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery3rd:
		applyRowAction( PatternEditorPanel::RowAction::FillEveryThirdNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery4th:
		applyRowAction( PatternEditorPanel::RowAction::FillEveryFourthNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery6th:
		applyRowAction( PatternEditorPanel::RowAction::FillEverySixthNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery8th:
		applyRowAction( PatternEditorPanel::RowAction::FillEveryEighthNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery12th:
		applyRowAction( PatternEditorPanel::RowAction::FillEveryTwelfthNote );
		break;
	case Shortcuts::Action::FillNotesInRowEvery16th:
		applyRowAction( PatternEditorPanel::RowAction::FillEverySixteenthNote );
		break;
	case Shortcuts::Action::SelectNotesInRow:
		applyRowAction( PatternEditorPanel::RowAction::SelectNotes );
		break;
	case Shortcuts::Action::CutNotesInRowAllPatterns:
		applyRowAction( PatternEditorPanel::RowAction::CutNotesAllPatterns );
		break;
	case Shortcuts::Action::CopyNotesInRowAllPatterns:
		applyRowAction( PatternEditorPanel::RowAction::CopyNotesAllPatterns );
		break;
	case Shortcuts::Action::PasteNotesInRowAllPatterns:
		applyRowAction( PatternEditorPanel::RowAction::PasteNotesAllPatterns );
		break;
	case Shortcuts::Action::ClearNotesInRowAllPatterns:
		applyRowAction( PatternEditorPanel::RowAction::ClearNotesAllPatterns );
		break;
	case Shortcuts::Action::DuplicateInstrument:
		applyRowAction( PatternEditorPanel::RowAction::DuplicateInstrument );
		break;
	case Shortcuts::Action::RenameInstrument:
		applyRowAction( PatternEditorPanel::RowAction::RenameInstrument );
		break;
	case Shortcuts::Action::DeleteInstrument:
		applyRowAction( PatternEditorPanel::RowAction::DeleteInstrument );
		break;
	case Shortcuts::Action::SelectNextInstrumentRow:
		// Unlike the Down key, this changes the row in the piano roll too.
		selectRow( pPatternEditorPanel->getSelectedRowDB() + 1 );
		break;
	case Shortcuts::Action::SelectPreviousInstrumentRow:
		selectRow( pPatternEditorPanel->getSelectedRowDB() - 1 );
		break;
	case Shortcuts::Action::SelectNextPitch:
		movePitch( 1 );
		break;
	case Shortcuts::Action::SelectPreviousPitch:
		movePitch( -1 );
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeSongEditor( H2Core::Shortcuts::Action action,
										 const ShortcutArgs& args,
										 QObject* pQObject ) {
	using Argument = Shortcuts::Argument;
	const int nColumn = args.get( Argument::Column ).toInt();
	const int nPattern = args.get( Argument::Pattern ).toInt();

	auto pSongEditorPanel = HydrogenApp::get_instance()->getSongEditorPanel();
	if ( pSongEditorPanel == nullptr ) {
		ERRORLOG( "no SongEditorPanel" );
		return;
	}
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pPatternListWidget = pSongEditorPanel->getSongEditorPatternList();

	// Like a click into the pattern list.
	auto selectNextPattern = [&]() {
		if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			pPatternListWidget->toggleNextPattern( nPattern );
		}
		else {
			pPatternListWidget->selectPattern( nPattern );
		}
	};

	// Unlike the pattern list actions below, these do not act on the
	// selected pattern.
	switch ( action ) {
	case Shortcuts::Action::PlayPauseToggleAtCursor:
		startPlaybackAtCursor( pQObject );
		return;
	case Shortcuts::Action::TimelineToggle:
		pSongEditorPanel->toggleTimeline();
		return;
	case Shortcuts::Action::PlaybackTrackVolumeIncrease:
		pSongEditorPanel->stepPlaybackTrackVolume( 1 );
		return;
	case Shortcuts::Action::PlaybackTrackVolumeDecrease:
		pSongEditorPanel->stepPlaybackTrackVolume( -1 );
		return;
	case Shortcuts::Action::PlaybackTrackLoad:
		pSongEditorPanel->loadPlaybackTrack();
		return;
	case Shortcuts::Action::PlaybackTrackDelete:
		pSongEditorPanel->deletePlaybackTrack();
		return;
	case Shortcuts::Action::PlaybackTrackEdit:
		pSongEditorPanel->editPlaybackTrack();
		return;
	case Shortcuts::Action::PlaybackTrackMuteToggle:
		pSongEditorPanel->togglePlaybackTrackMute();
		return;
	case Shortcuts::Action::TimelineEditTag:
		pSongEditorPanel->editTag();
		return;
	case Shortcuts::Action::TimelineEditTempoMarker:
		pSongEditorPanel->editTempoMarker();
		return;
	case Shortcuts::Action::ClearPatternSequence:
		pSongEditorPanel->clearSequence();
		return;
	case Shortcuts::Action::SelectedPatternMode:
		pSongEditorPanel->setPatternMode( Song::PatternMode::Selected );
		return;
	case Shortcuts::Action::StackedPatternMode:
		pSongEditorPanel->setPatternMode( Song::PatternMode::Stacked );
		return;
	case Shortcuts::Action::PatternEditorLockedToggle:
		pSongEditorPanel->togglePatternEditorLocked();
		return;
	case Shortcuts::Action::SongEditorZoomIn:
		pSongEditorPanel->zoomIn();
		return;
	case Shortcuts::Action::SongEditorZoomOut:
		pSongEditorPanel->zoomOut();
		return;
	case Shortcuts::Action::JumpToBar:
		pSongEditorPanel->getSongEditorPositionRuler()->locateToColumn(
			nColumn
		);
		return;
	case Shortcuts::Action::SelectNextPattern:
		selectNextPattern();
		return;
	case Shortcuts::Action::SelectOnlyNextPattern:
		if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			// Nothing in the GUI drops the other next patterns.
			auto pAction = std::make_shared<MidiAction>(
				MidiAction::Type::SelectOnlyNextPattern
			);
			pAction->setPattern( nPattern );
			HydrogenApp::pEngine()->handleMidiAction( pAction );
		}
		else {
			pPatternListWidget->selectPattern( nPattern );
		}
		return;
	case Shortcuts::Action::SelectAndPlayPattern:
		selectNextPattern();
		if ( pHydrogen->getAudioEngine()->getState() ==
			 H2Core::AudioEngine::State::Ready ) {
			HydrogenApp::get_instance()->getMainToolBar()->startPlayback(
				false
			);
		}
		return;
	// Like the ruler, which edits tempo markers only while the Timeline is
	// enabled.
	case Shortcuts::Action::TimelineAddMarker:
		if ( pHydrogen->isTimelineEnabled() ) {
			SongEditorPanelBpmWidget::setTempoMarker(
				nColumn, nColumn, args.get( Argument::Bpm ).toFloat()
			);
		}
		return;
	case Shortcuts::Action::TimelineDeleteMarker:
		if ( pHydrogen->isTimelineEnabled() ) {
			SongEditorPanelBpmWidget::deleteTempoMarker( nColumn );
		}
		return;
	case Shortcuts::Action::TimelineAddTag:
		SongEditorPanelTagWidget::setTag(
			nColumn, args.get( Argument::TagText )
		);
		return;
	case Shortcuts::Action::TimelineDeleteTag:
		SongEditorPanelTagWidget::setTag( nColumn, "" );
		return;
	case Shortcuts::Action::ToggleGridCell:
		pSongEditorPanel->getSongEditor()->editCell(
			GridPoint( nColumn, nPattern ), Editor::Action::Toggle
		);
		return;
	default:
		break;
	}

	auto pPatternList = pSongEditorPanel->getSongEditorPatternList();
	auto pSongEditor = pSongEditorPanel->getSongEditor();
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pPatternList == nullptr || pSongEditor == nullptr ||
		 pSong == nullptr || pSong->getPatternList() == nullptr ) {
		return;
	}

	const int nPatterns = pSong->getPatternList()->size();
	const int nSelected = HydrogenApp::pEngine()->getSelectedPatternNumber();
	if ( nPatterns == 0 || nSelected < 0 || nSelected >= nPatterns ) {
		// Nothing to act on.
		return;
	}

	auto selectRow = [&]( int nRow ) {
		pSongEditor->setCursorTo( GridPoint(
			pSongEditor->getCursorPosition().getColumn(),
			std::clamp( nRow, 0, nPatterns - 1 ) ) );
		pSongEditor->updateKeyboardHoveredElements();
		if ( ! HydrogenApp::get_instance()->hideKeyboardCursor() ) {
			pSongEditor->ensureCursorIsVisible();
		}
		pSongEditor->updateAllComponents( Editor::Update::Transient );
	};

	switch ( action ) {
	case Shortcuts::Action::FillClearPatternRowCells:
		pPatternList->patternPopup_fill( nSelected );
		break;
	case Shortcuts::Action::SelectPatternRowCells:
		pSongEditor->selectAllCellsInRow( nSelected );
		break;
	case Shortcuts::Action::ReplacePattern:
		pPatternList->patternPopup_replace( nSelected );
		break;
	case Shortcuts::Action::DeletePattern:
		pPatternList->patternPopup_delete( nSelected );
		break;
	case Shortcuts::Action::RenamePattern:
		pPatternList->inlineEditPatternName( nSelected );
		break;
	case Shortcuts::Action::ToggleVirtualPattern:
		pPatternList->patternPopup_virtualPattern( nSelected );
		break;
	case Shortcuts::Action::SelectNextPatternRow:
		selectRow( nSelected + 1 );
		break;
	case Shortcuts::Action::SelectPreviousPatternRow:
		selectRow( nSelected - 1 );
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executePlaylistEditor( H2Core::Shortcuts::Action action,
											 const ShortcutArgs& args ) {
	auto pPlaylistEditor = HydrogenApp::get_instance()->getPlaylistEditor();
	if ( pPlaylistEditor == nullptr ) {
		ERRORLOG( "no PlaylistEditor" );
		return;
	}

	// Switching songs works without the editor being shown.
	if ( action == Shortcuts::Action::PlaylistSong ||
		 action == Shortcuts::Action::PlaylistNextSong ||
		 action == Shortcuts::Action::PlaylistPrevSong ) {
		const auto pPlaylist = HydrogenApp::pEngine()->getPlaylist();
		if ( pPlaylist == nullptr ) {
			ERRORLOG( "no playlist" );
			return;
		}
		const int nActive = pPlaylist->getActiveSongNumber();
		int nIndex;
		if ( action == Shortcuts::Action::PlaylistSong ) {
			nIndex = args.get( Shortcuts::Argument::PlaylistSong ).toInt();
		}
		else if ( action == Shortcuts::Action::PlaylistNextSong ) {
			nIndex = nActive + 1;
		}
		else {
			nIndex = nActive - 1;
		}
		// The active song is not loaded again.
		if ( nIndex != nActive && nIndex >= 0 &&
			 nIndex < pPlaylist->size() ) {
			pPlaylistEditor->loadSong( nIndex );
		}
		return;
	}

	switch ( action ) {
	case Shortcuts::Action::PlaylistAddSong:
		pPlaylistEditor->addSong();
		break;
	case Shortcuts::Action::PlaylistAddCurrentSong:
		pPlaylistEditor->addCurrentSong();
		break;
	case Shortcuts::Action::PlaylistRemoveSong:
		pPlaylistEditor->removeSong();
		break;
	case Shortcuts::Action::NewPlaylist:
		pPlaylistEditor->newPlaylist();
		break;
	case Shortcuts::Action::OpenPlaylist:
		pPlaylistEditor->openPlaylist();
		break;
	case Shortcuts::Action::SavePlaylist:
		pPlaylistEditor->savePlaylist();
		break;
	case Shortcuts::Action::SaveAsPlaylist:
		pPlaylistEditor->savePlaylistAs();
		break;
	case Shortcuts::Action::PlaylistAddScript:
		pPlaylistEditor->loadScript();
		break;
	case Shortcuts::Action::PlaylistEditScript:
		pPlaylistEditor->editScript();
		break;
	case Shortcuts::Action::PlaylistRemoveScript:
		pPlaylistEditor->removeScript();
		break;
	case Shortcuts::Action::PlaylistCreateScript:
		pPlaylistEditor->newScript();
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::startPlaybackAtCursor( QObject* pObject ) {

	Hydrogen* pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	HydrogenApp* pHydrogenApp = HydrogenApp::get_instance();
	auto pAudioEngine = pHydrogen->getAudioEngine();

	if ( pSong == nullptr ) {
		return;
	}

	if ( pObject->inherits( "SongEditorPanel" ) ) {
			
		if ( pHydrogen->getMode() != Song::Mode::Song ) {
			pHydrogenApp->getMainToolBar()->setSongMode( Song::Mode::Song );
		}

		const int nCursorColumn = pHydrogenApp->getSongEditorPanel()->
			getSongEditor()->getCursorPosition().getColumn();

		// Within the core locating to a position beyond the length of
		// the song with loop mode enabled is a valid
		// operation. The resulting location will the wrapped as if
		// transport was looped. This is important when allowing
		// external applications to relocate but it is not what we
		// want in here.
		if ( nCursorColumn >= pSong->getPatternGroupVector()->size() ) {
			ERRORLOG( QString( "Cursor column [%1] is outside of the current song [0,%2]" )
					  .arg( nCursorColumn )
					  .arg( pSong->getPatternGroupVector()->size() - 1 ) );
			return;
		}
		
		if ( ! HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( nCursorColumn ) ) {
			// Cursor is at a position it is not allowed to locate to.
			return;
		}
			
	} else if ( pObject->inherits( "PatternEditorPanel" ) ) {
		// Covers both the PatternEditor and the
		// NotePropertiesRuler.
			
		if ( pHydrogen->getMode() != Song::Mode::Pattern ) {
			pHydrogenApp->getMainToolBar()->setSongMode( Song::Mode::Pattern );
		}

		// To provide a similar behaviour as when pressing
		// [backspace], transport is relocated to the beginning of
		// the song.
		const int nCursorColumn = pHydrogenApp->getPatternEditorPanel()->getCursorColumn();
		
		if ( ! HydrogenApp::pEngine()->getCoreActionController()->locateToTick( nCursorColumn ) ) {
			// Cursor is at a position it is not allowed to locate to.
			return;
		}
	} else {
		ERRORLOG( QString( "Unknown object class" ) );
	}

	if ( pAudioEngine->getState() == H2Core::AudioEngine::State::Ready ||
		 pAudioEngine->getState() == H2Core::AudioEngine::State::CountIn ) {
		pHydrogenApp->getMainToolBar()->startPlayback( false );
	}
}

void ShortcutHandler::executeInstrumentEditor(
	H2Core::Shortcuts::Action action,
	const ShortcutArgs& args
)
{
	auto pEditor = HydrogenApp::get_instance()->getInstrumentEditor();
	if ( pEditor == nullptr ) {
		return;
	}

	// Selects the instrument asked for, as a click on its row does, and
	// acts on it.
	if ( action == Shortcuts::Action::StripFilterCutoff ) {
		const int nInstrument =
			args.get( Shortcuts::Argument::Instrument ).toInt();
		auto pSong = HydrogenApp::pHydrogen()->getSong();
		if ( pSong->getDrumkit()->getInstruments()->get( nInstrument ) ==
			 nullptr ) {
			ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
						  .arg( nInstrument ) );
			return;
		}
		HydrogenApp::pEngine()->setSelectedInstrumentNumber(
			nInstrument, Event::Trigger::Default
		);
		// The selection reaches the editor by event only.
		pEditor->updateEditor();
		pEditor->setFilterCutoff(
			args.get( Shortcuts::Argument::FilterCutoff ).toFloat()
		);
		return;
	}
	using Stepped = InstrumentEditor::Stepped;
	using Toggled = InstrumentEditor::Toggled;

	switch ( action ) {
	// Consecutive presses changing a value are merged into a single undo
	// step, like turning the rotary. Coarse and fine change the same pitch.
	case Shortcuts::Action::InstrumentPitchCoarseIncrease:
		pEditor->step( Stepped::PitchCoarse, 1 );
		return;
	case Shortcuts::Action::InstrumentPitchCoarseDecrease:
		pEditor->step( Stepped::PitchCoarse, -1 );
		return;
	case Shortcuts::Action::InstrumentPitchFineIncrease:
		pEditor->step( Stepped::PitchFine, 1 );
		return;
	case Shortcuts::Action::InstrumentPitchFineDecrease:
		pEditor->step( Stepped::PitchFine, -1 );
		return;
	case Shortcuts::Action::InstrumentRandomPitchIncrease:
		pEditor->step( Stepped::RandomPitch, 1 );
		return;
	case Shortcuts::Action::InstrumentRandomPitchDecrease:
		pEditor->step( Stepped::RandomPitch, -1 );
		return;
	case Shortcuts::Action::InstrumentFilterCutoffIncrease:
		pEditor->step( Stepped::FilterCutoff, 1 );
		return;
	case Shortcuts::Action::InstrumentFilterCutoffDecrease:
		pEditor->step( Stepped::FilterCutoff, -1 );
		return;
	case Shortcuts::Action::InstrumentFilterResonanceIncrease:
		pEditor->step( Stepped::FilterResonance, 1 );
		return;
	case Shortcuts::Action::InstrumentFilterResonanceDecrease:
		pEditor->step( Stepped::FilterResonance, -1 );
		return;
	case Shortcuts::Action::InstrumentAttackIncrease:
		pEditor->step( Stepped::Attack, 1 );
		return;
	case Shortcuts::Action::InstrumentAttackDecrease:
		pEditor->step( Stepped::Attack, -1 );
		return;
	case Shortcuts::Action::InstrumentDecayIncrease:
		pEditor->step( Stepped::Decay, 1 );
		return;
	case Shortcuts::Action::InstrumentDecayDecrease:
		pEditor->step( Stepped::Decay, -1 );
		return;
	case Shortcuts::Action::InstrumentSustainIncrease:
		pEditor->step( Stepped::Sustain, 1 );
		return;
	case Shortcuts::Action::InstrumentSustainDecrease:
		pEditor->step( Stepped::Sustain, -1 );
		return;
	case Shortcuts::Action::InstrumentReleaseIncrease:
		pEditor->step( Stepped::Release, 1 );
		return;
	case Shortcuts::Action::InstrumentReleaseDecrease:
		pEditor->step( Stepped::Release, -1 );
		return;
	case Shortcuts::Action::InstrumentGainIncrease:
		pEditor->step( Stepped::Gain, 1 );
		return;
	case Shortcuts::Action::InstrumentGainDecrease:
		pEditor->step( Stepped::Gain, -1 );
		return;
	case Shortcuts::Action::InstrumentMuteGroupIncrease:
		pEditor->step( Stepped::MuteGroup, 1 );
		return;
	case Shortcuts::Action::InstrumentMuteGroupDecrease:
		pEditor->step( Stepped::MuteGroup, -1 );
		return;
	case Shortcuts::Action::InstrumentMidiOutChannelIncrease:
		pEditor->step( Stepped::MidiOutChannel, 1 );
		return;
	case Shortcuts::Action::InstrumentMidiOutChannelDecrease:
		pEditor->step( Stepped::MidiOutChannel, -1 );
		return;
	case Shortcuts::Action::InstrumentMidiOutNoteIncrease:
		pEditor->step( Stepped::MidiOutNote, 1 );
		return;
	case Shortcuts::Action::InstrumentMidiOutNoteDecrease:
		pEditor->step( Stepped::MidiOutNote, -1 );
		return;
	case Shortcuts::Action::InstrumentHihatGroupIncrease:
		pEditor->step( Stepped::HihatGroup, 1 );
		return;
	case Shortcuts::Action::InstrumentHihatGroupDecrease:
		pEditor->step( Stepped::HihatGroup, -1 );
		return;
	case Shortcuts::Action::InstrumentHihatMinRangeIncrease:
		pEditor->step( Stepped::HihatMinRange, 1 );
		return;
	case Shortcuts::Action::InstrumentHihatMinRangeDecrease:
		pEditor->step( Stepped::HihatMinRange, -1 );
		return;
	case Shortcuts::Action::InstrumentHihatMaxRangeIncrease:
		pEditor->step( Stepped::HihatMaxRange, 1 );
		return;
	case Shortcuts::Action::InstrumentHihatMaxRangeDecrease:
		pEditor->step( Stepped::HihatMaxRange, -1 );
		return;
	case Shortcuts::Action::InstrumentFilterToggle:
		pEditor->toggle( Toggled::Filter );
		break;
	case Shortcuts::Action::InstrumentStopNoteToggle:
		pEditor->toggle( Toggled::StopNotes );
		break;
	case Shortcuts::Action::InstrumentApplyVelocityToggle:
		pEditor->toggle( Toggled::ApplyVelocity );
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
						.arg( static_cast<int>( action ) ) );
		return;
	}

	// Each toggle is a step of its own.
	HydrogenApp::get_instance()->endUndoContext();
}

void ShortcutHandler::executeComponentEditor(
	H2Core::Shortcuts::Action action,
	const ShortcutArgs& args
)
{
	auto pComponentEditor = HydrogenApp::get_instance()->getComponentEditor();
	if ( pComponentEditor == nullptr ) {
		ERRORLOG( "no ComponentEditor" );
		return;
	}

	if ( action == Shortcuts::Action::LayerPitch ||
		 action == Shortcuts::Action::LayerGain ) {
		executeLayerValue( action, args, pComponentEditor );
		return;
	}

	switch ( action ) {
	case Shortcuts::Action::SelectNextComponent:
		pComponentEditor->moveCurrentComponent( 1 );
		break;
	case Shortcuts::Action::SelectPreviousComponent:
		pComponentEditor->moveCurrentComponent( -1 );
		break;
	case Shortcuts::Action::SelectNextLayer:
		pComponentEditor->moveSelectedLayer( 1 );
		break;
	case Shortcuts::Action::SelectPreviousLayer:
		pComponentEditor->moveSelectedLayer( -1 );
		break;
	default:
		executeComponentView( action, pComponentEditor->getCurrentView() );
	}
}

void ShortcutHandler::executeLayerValue(
	H2Core::Shortcuts::Action action,
	const ShortcutArgs& args,
	ComponentEditor* pComponentEditor
)
{
	using Argument = Shortcuts::Argument;
	auto pSong = HydrogenApp::pHydrogen()->getSong();

	const int nInstrument = args.get( Argument::Instrument ).toInt();
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrument );
	if ( pInstrument == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
				  .arg( nInstrument ) );
		return;
	}

	const int nComponent = args.get( Argument::Component ).toInt();
	auto pComponent = pInstrument->getComponent( nComponent );
	if ( pComponent == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve component [%1] of instrument "
						   "[%2]" )
					  .arg( nComponent )
					  .arg( nInstrument ) );
		return;
	}

	const int nLayer = args.get( Argument::Layer ).toInt();
	if ( pComponent->getLayer( nLayer ) == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve layer [%1] of component [%2] "
						   "of instrument [%3]" )
					  .arg( nLayer )
					  .arg( nComponent )
					  .arg( nInstrument ) );
		return;
	}

	// Selects instrument, component and layer, as clicks on them do, and
	// acts on the selected layer.
	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		nInstrument, Event::Trigger::Default
	);
	pComponentEditor->showLayer( nComponent, nLayer );
	auto pView = pComponentEditor->getCurrentView();
	if ( pView == nullptr ) {
		ERRORLOG( "no ComponentView" );
		return;
	}
	if ( action == Shortcuts::Action::LayerPitch ) {
		pView->setLayerPitch( args.get( Argument::Pitch ).toFloat() );
	}
	else {
		pView->setLayerGain( args.get( Argument::Gain ).toFloat() );
	}
}

void ShortcutHandler::executeComponentView(
	H2Core::Shortcuts::Action action,
	ComponentView* pView
)
{
	if ( pView == nullptr ) {
		return;
	}

	switch ( action ) {
	case Shortcuts::Action::ReplaceLayer:
	case Shortcuts::Action::DuplicateLayer:
	case Shortcuts::Action::DeleteLayer:
	case Shortcuts::Action::EditLayer:
	case Shortcuts::Action::LayerMuteToggle:
	case Shortcuts::Action::LayerSoloToggle:
	case Shortcuts::Action::LayerGainIncrease:
	case Shortcuts::Action::LayerGainDecrease:
	case Shortcuts::Action::LayerPitchCoarseIncrease:
	case Shortcuts::Action::LayerPitchCoarseDecrease:
	case Shortcuts::Action::LayerPitchFineIncrease:
	case Shortcuts::Action::LayerPitchFineDecrease:
		if ( !pView->hasSelectedLayer() ) {
			return;
		}
		break;
	default:
		break;
	}

	switch ( action ) {
	case Shortcuts::Action::ToggleComponentLayers:
		pView->toggleExpanded();
		break;
	case Shortcuts::Action::RenameComponent:
		pView->startRenaming();
		break;
	case Shortcuts::Action::DuplicateComponent:
		pView->duplicateComponent();
		break;
	case Shortcuts::Action::DeleteComponent:
		pView->deleteComponent();
		break;
	case Shortcuts::Action::ComponentMuteToggle:
		pView->toggleMute();
		break;
	case Shortcuts::Action::ComponentSoloToggle:
		pView->toggleSolo();
		break;
	case Shortcuts::Action::AddLayer:
		pView->addNewLayer();
		break;
	case Shortcuts::Action::ReplaceLayer:
		pView->replaceLayer( pView->getSelectedLayer(), "" );
		break;
	case Shortcuts::Action::DuplicateLayer:
		pView->duplicateLayer();
		break;
	case Shortcuts::Action::DeleteLayer:
		pView->removeLayerButtonClicked();
		break;
	case Shortcuts::Action::EditLayer:
		pView->showSampleEditor();
		break;
	case Shortcuts::Action::LayerMuteToggle:
		pView->toggleLayerMute();
		break;
	case Shortcuts::Action::LayerSoloToggle:
		pView->toggleLayerSolo();
		break;
	// Consecutive presses changing gain or sample selection are merged into
	// a single undo step, like turning the rotary. The step ends with the
	// next edit of another property, undo, redo or the mouse leaving the
	// view.
	case Shortcuts::Action::ComponentGainIncrease:
		pView->stepGain( 1 );
		return;
	case Shortcuts::Action::ComponentGainDecrease:
		pView->stepGain( -1 );
		return;
	case Shortcuts::Action::CycleSampleSelection:
		pView->cycleSampleSelection();
		return;
	case Shortcuts::Action::LayerGainIncrease:
		pView->stepLayerGain( 1 );
		return;
	case Shortcuts::Action::LayerGainDecrease:
		pView->stepLayerGain( -1 );
		return;
	// Coarse and fine change the same pitch and are merged as well.
	case Shortcuts::Action::LayerPitchCoarseIncrease:
		pView->stepLayerPitchCoarse( 1 );
		return;
	case Shortcuts::Action::LayerPitchCoarseDecrease:
		pView->stepLayerPitchCoarse( -1 );
		return;
	case Shortcuts::Action::LayerPitchFineIncrease:
		pView->stepLayerPitchFine( 1 );
		return;
	case Shortcuts::Action::LayerPitchFineDecrease:
		pView->stepLayerPitchFine( -1 );
		return;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
						.arg( static_cast<int>( action ) ) );
		return;
	}

	// Each toggle is a step of its own. Without closing the context, all
	// presses on the same property would be merged.
	HydrogenApp::get_instance()->endUndoContext();
}
