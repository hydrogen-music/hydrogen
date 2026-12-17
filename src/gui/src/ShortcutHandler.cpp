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

#include "DialogProvider.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "MainToolBar/BpmTap.h"
#include "MainToolBar/MainToolBar.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/ComponentEditor/ComponentView.h"
#include "Rack/InstrumentEditor.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongEditor/SongEditorPatternList.h"
#include "Widgets/InputCaptureDialog.h"

#include <QAction>
#include <QKeyEvent>
#include <QMenu>

#include <algorithm>
#include <memory>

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

bool ShortcutHandler::captureArgs( H2Core::Shortcuts::Action action,
								   const H2Core::Shortcuts::ActionInfo& info,
								   ShortcutArgs* pArgs ) {
	const auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	auto pParent = pHydrogenApp->getMainForm();
	const QString sTitle =
		pPref->getShortcuts()->describe( action, *pCommonStrings );

	if ( info.homeCategory == Shortcuts::Category::Command1Args ) {
		// Core actions with a single input argument

		auto inputType = InputCaptureDialog::Type::IntMidi;
		float fMax = 1;
		float fMin = 0;
		QString sLabel;

		switch ( action ) {
		case Shortcuts::Action::BPM:
			inputType = InputCaptureDialog::Type::Float;
			sLabel = pCommonStrings->getInputCaptureBpm();
			fMin = static_cast<float>(MIN_BPM);
			fMax = static_cast<float>(MAX_BPM);
			break;

		case Shortcuts::Action::MasterVolume:
			sLabel = pCommonStrings->getInputCaptureVolume();
			break;

		case Shortcuts::Action::JumpToBar:
			inputType = InputCaptureDialog::Type::Int;
			sLabel = pCommonStrings->getInputCaptureColumn();
			fMax = static_cast<float>(pSong->getPatternGroupVector()->size()) - 1;
			break;

		case Shortcuts::Action::SelectNextPattern:
		case Shortcuts::Action::SelectOnlyNextPattern:
		case Shortcuts::Action::SelectAndPlayPattern:
			inputType = InputCaptureDialog::Type::Int;
			sLabel = pCommonStrings->getInputCapturePattern();
			fMax = static_cast<float>(pSong->getPatternList()->size()) - 1;
			break;

		case Shortcuts::Action::PlaylistSong:
			inputType = InputCaptureDialog::Type::Int;
			sLabel = pCommonStrings->getInputCapturePattern();
			fMax = static_cast<float>(pHydrogen->getPlaylist()->size()) - 1;
			break;

		case Shortcuts::Action::TimelineDeleteMarker:
		case Shortcuts::Action::TimelineDeleteTag:
			inputType = InputCaptureDialog::Type::Int;
			sLabel = pCommonStrings->getInputCaptureColumn();
			fMax = static_cast<float>(pPref->getMaxBars()) - 1;
			break;

		case Shortcuts::Action::SelectInstrument:
		case Shortcuts::Action::StripVolumeIncrease:
		case Shortcuts::Action::StripVolumeDecrease:
		case Shortcuts::Action::StripMuteToggle:
		case Shortcuts::Action::StripSoloToggle:
			inputType = InputCaptureDialog::Type::Int;
			sLabel = pCommonStrings->getInputCaptureInstrument();
			fMax = static_cast<float>(pSong->getDrumkit()->getInstruments()->size()) - 1;
			break;
		default:
			WARNINGLOG( QString( "Action [%1] not properly prepared" )
						.arg( static_cast<int>(action) ) );
		}

		auto pInputCaptureDialog =
			new InputCaptureDialog( pParent, sTitle, sLabel, inputType, fMin, fMax );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg1 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;
	}
	else if ( info.homeCategory == Shortcuts::Category::Command2Args ) {
		// Core actions with two input arguments

		auto inputType1 = InputCaptureDialog::Type::IntMidi;
		auto inputType2 = InputCaptureDialog::Type::IntMidi;
		float fMax1 = 1;
		float fMin1 = 0;
		float fMax2 = 1;
		float fMin2 = 0;
		QString sLabel1, sLabel2;

		switch ( action ) {
		case Shortcuts::Action::StripVolume:
		case Shortcuts::Action::StripPan:
		case Shortcuts::Action::StripFilterCutoff:
			if ( action == Shortcuts::Action::StripVolume ) {
				sLabel1 = pCommonStrings->getInputCaptureVolume();
			}
			else if ( action == Shortcuts::Action::StripPan ) {
				sLabel1 = pCommonStrings->getNotePropertyPan();
			}
			else if ( action == Shortcuts::Action::StripFilterCutoff ) {
				sLabel1 = pCommonStrings->getInputCaptureFilterCutoff();
			}
			inputType2 = InputCaptureDialog::Type::Int;
			sLabel2 = pCommonStrings->getInputCaptureInstrument();
			fMax2 = static_cast<float>(pSong->getDrumkit()->getInstruments()->size()) - 1;
			break;

		case Shortcuts::Action::TimelineAddMarker:
		case Shortcuts::Action::TimelineAddTag:
		case Shortcuts::Action::ToggleGridCell:
			inputType1 = InputCaptureDialog::Type::Int;
			sLabel1 = pCommonStrings->getInputCaptureColumn();
			fMax1 = static_cast<float>(pSong->getPatternGroupVector()->size()) - 1;

			if ( action == Shortcuts::Action::TimelineAddTag ) {
				inputType2 = InputCaptureDialog::Type::String;
				sLabel2 = pCommonStrings->getInputCaptureTag();
			}
			else if ( action == Shortcuts::Action::TimelineAddMarker ) {
				inputType2 = InputCaptureDialog::Type::Float;
				sLabel2 = pCommonStrings->getInputCaptureBpm();
				fMin2 = static_cast<float>(MIN_BPM);
				fMax2 = static_cast<float>(MAX_BPM);
			}
			else if ( action == Shortcuts::Action::ToggleGridCell ) {
				inputType2 = InputCaptureDialog::Type::Int;
				sLabel2 = pCommonStrings->getInputCapturePattern();
				fMax2 = static_cast<float>(pSong->getPatternList()->size()) - 1;
			}
			break;
		default:
			WARNINGLOG( QString( "Action [%1] not properly prepared" )
						.arg( static_cast<int>(action) ) );
		}

		// Capture arguments
		auto pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, sLabel1, inputType1, fMin1, fMax1 );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg1 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;

		pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, sLabel2, inputType2, fMin2, fMax2 );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg2 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;
	}
	else if ( info.homeCategory == Shortcuts::Category::CommandManyArgs ) {
		// Core actions with more than three input arguments

		QString sLabel;
		if ( action == Shortcuts::Action::LayerPitch ) {
			sLabel = pCommonStrings->getPitchLabel();
		}
		else {
			sLabel = pCommonStrings->getGainLabel();
		}

		// Capture new parameter value
		auto pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, sLabel, InputCaptureDialog::Type::IntMidi );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg1 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;

		// Capture instrument number
		pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, pCommonStrings->getInputCaptureInstrument(),
			InputCaptureDialog::Type::Int, 0,
			static_cast<float>(pSong->getDrumkit()->getInstruments()->size()) - 1 );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg2 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;

		auto pInstrument = pSong->getDrumkit()->getInstruments()
			->get( pArgs->sArg2.toInt() );
		if ( pInstrument == nullptr ) {
			ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
					  .arg( pArgs->sArg2.toInt() ) );
			return false;
		}

		// Capture component number
		pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, pCommonStrings->getInputCaptureComponent(),
			InputCaptureDialog::Type::Int, 0,
			static_cast<float>( pInstrument->getComponents()->size()) - 1 );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg3 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;

		auto pComponent = pInstrument->getComponents()->at( pArgs->sArg3.toInt() );
		if ( pComponent == nullptr ) {
			ERRORLOG( QString( "Unable to retrieve component [%1] of instrument [%2]" )
					  .arg( pArgs->sArg3.toInt() ).arg( pArgs->sArg2.toInt() ) );
			return false;
		}

		// Capture layer number
		pInputCaptureDialog = new InputCaptureDialog(
			pParent, sTitle, pCommonStrings->getInputCaptureLayer(),
			InputCaptureDialog::Type::Int, 0,
			static_cast<float>( pComponent->getLayers().size()) - 1 );
		if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
			return false;
		}
		pArgs->sArg4 = pInputCaptureDialog->text();
		delete pInputCaptureDialog;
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
	switch ( pShortcuts->getActionInfo( action ).homeCategory ) {
	case Shortcuts::Category::Command1Args:
		executeCommand1Args( action, args );
		break;
	case Shortcuts::Category::Command2Args:
		executeCommand2Args( action, args );
		break;
	case Shortcuts::Category::CommandManyArgs:
		executeCommandManyArgs( action, args );
		break;
	case Shortcuts::Category::VirtualKeyboard:
		executeVirtualKeyboard( action );
		break;
	case Shortcuts::Category::MainMenu:
		executeMainMenu( action );
		break;
	case Shortcuts::Category::PlaylistEditor:
		executePlaylistEditor( action );
		break;
	case Shortcuts::Category::PatternEditor:
		executePatternEditor( action );
		break;
	case Shortcuts::Category::SongEditor:
		executeSongEditor( action, pQObject );
		break;
	case Shortcuts::Category::ComponentEditor:
		executeComponentEditor( action );
		break;
	case Shortcuts::Category::InstrumentEditor:
		executeInstrumentEditor( action );
		break;
	case Shortcuts::Category::MainToolBar:
		executeMainToolBar( action );
		break;
	case Shortcuts::Category::Mixer:
		executeMixer( action );
		break;
	case Shortcuts::Category::SoundLibrary:
		executeSoundLibrary( action );
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeMainToolBar( H2Core::Shortcuts::Action action )
{
	auto pAccess = HydrogenApp::pEngine();
	std::shared_ptr<MidiAction> pAction = nullptr;
	auto pMainToolBar = HydrogenApp::get_instance()->getMainToolBar();

	switch ( action ) {

	case Shortcuts::Action::Panic:
		HydrogenApp::pEngine()->getCoreActionController()->panic();
		break;

	case Shortcuts::Action::Play:
		pAction = std::make_shared<MidiAction>( MidiAction::Type::Play );
		break;
	case Shortcuts::Action::Pause:
		pAction = std::make_shared<MidiAction>( MidiAction::Type::Pause );
		break;
	case Shortcuts::Action::Stop:
		pAction = std::make_shared<MidiAction>( MidiAction::Type::Stop );
		break;
	case Shortcuts::Action::PlayPauseToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlayPauseToggle );
		break;
	case Shortcuts::Action::PlayStopToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlayStopToggle );
		break;

	case Shortcuts::Action::RecordReady:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::RecordReady );
		break;
	case Shortcuts::Action::RecordStrobe:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::RecordStrobe );
		break;
	case Shortcuts::Action::RecordStrobeToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::RecordStrobeToggle );
		break;
	case Shortcuts::Action::RecordExit:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::RecordExit );
		break;

	case Shortcuts::Action::JumpToStart:
		HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( 0 );
		break;
	case Shortcuts::Action::JumpBarForward:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::NextBar );
		break;
	case Shortcuts::Action::JumpBarBackward:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PreviousBar );
		break;

	case Shortcuts::Action::BPMIncreaseCoarse:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::BpmIncr );
		pAction->setFactor( 0.1 );
		break;
	case Shortcuts::Action::BPMDecreaseCoarse:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::BpmDecr );
		pAction->setFactor( 0.1 );
		break;
	case Shortcuts::Action::BPMIncreaseFine:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::BpmIncr );
		pAction->setFactor( 0.01 );
		break;
	case Shortcuts::Action::BPMDecreaseFine:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::BpmDecr );
		pAction->setFactor( 0.01 );
		break;

	case Shortcuts::Action::BeatCounter:
		HydrogenApp::pEngine()->handleBeatCounter();
		break;

	case Shortcuts::Action::TapTempo:
		HydrogenApp::pEngine()->onTapTempoAccelEvent();
		break;

	case Shortcuts::Action::MetronomeToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::ToggleMetronome );
		break;
	case Shortcuts::Action::JackTransportToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleJackTransport();
		break;
	case Shortcuts::Action::JackTimebaseToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleJackTimebaseControl();
		break;
	case Shortcuts::Action::SongModeToggle:
		pMainToolBar->setSongMode(
			HydrogenApp::pHydrogen()->getMode() == Song::Mode::Song
				? Song::Mode::Pattern
				: Song::Mode::Song
		);
		break;
	case Shortcuts::Action::LoopModeToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleLoopMode();
		break;

	case Shortcuts::Action::CountIn:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::CountIn );
		break;
	case Shortcuts::Action::CountInPauseToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::CountInPauseToggle );
		break;
	case Shortcuts::Action::CountInStopToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::CountInStopToggle );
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

	if ( pAction != nullptr ) {
		pAccess->handleMidiAction( pAction );
	}
}

void ShortcutHandler::executeMixer( H2Core::Shortcuts::Action action )
{
	auto pAccess = HydrogenApp::pEngine();
	std::shared_ptr<MidiAction> pAction = nullptr;

	switch ( action ) {
	case Shortcuts::Action::MasterMute:
		pAction = std::make_shared<MidiAction>( MidiAction::Type::Mute );
		break;
	case Shortcuts::Action::MasterUnmute:
		pAction = std::make_shared<MidiAction>( MidiAction::Type::Unmute );
		break;
	case Shortcuts::Action::MasterMuteToggle:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::MuteToggle );
		break;
	case Shortcuts::Action::MasterVolumeIncrease:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::MasterVolumeRelative );
		pAction->setValue( 1 );
		break;
	case Shortcuts::Action::MasterVolumeDecrease:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::MasterVolumeRelative );
		pAction->setValue( -1 );
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}

	if ( pAction != nullptr ) {
		pAccess->handleMidiAction( pAction );
	}
}

void ShortcutHandler::executeSoundLibrary( H2Core::Shortcuts::Action action )
{
	const auto pSoundLibraryDataBase =
		HydrogenApp::pHydrogen()->getSoundLibraryDatabase();

	switch ( action ) {
	case Shortcuts::Action::LoadNextDrumkit:
		MainForm::switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getNextDrumkit() ) );
		break;
	case Shortcuts::Action::LoadPrevDrumkit:
		MainForm::switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getPreviousDrumkit() ) );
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

void ShortcutHandler::executeCommand1Args( H2Core::Shortcuts::Action action,
										   const ShortcutArgs& args ) {
	auto pAccess = HydrogenApp::pEngine();

	const QString& sArg = args.sArg1;

	switch ( action ) {
	case Shortcuts::Action::BPM:
		HydrogenApp::pEngine()->getCoreActionController()->setBpm( sArg.toFloat() );
		break;
	case Shortcuts::Action::JumpToBar:
		HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( sArg.toInt() );
		break;
	case Shortcuts::Action::SelectInstrument: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::SelectInstrument );
		pAction->setValue( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::MasterVolume: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::MasterVolumeAbsolute );
		pAction->setValue( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}

	case Shortcuts::Action::SelectNextPattern: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::SelectNextPattern );
		pAction->setPattern( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::SelectOnlyNextPattern: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::SelectOnlyNextPattern );
		pAction->setPattern( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::SelectAndPlayPattern: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::SelectAndPlayPattern );
		pAction->setPattern( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}

	case Shortcuts::Action::PlaylistSong: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlaylistSong );
		pAction->setSong( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}

	case Shortcuts::Action::StripVolumeIncrease: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::StripVolumeRelative );
		pAction->setInstrument( sArg.toInt() );
		pAction->setValue( 1 );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::StripVolumeDecrease: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::StripVolumeRelative );
		pAction->setInstrument( sArg.toInt() );
		pAction->setValue( -1 );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::StripMuteToggle: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::StripMuteToggle );
		pAction->setInstrument( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::StripSoloToggle: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::StripSoloToggle );
		pAction->setInstrument( sArg.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}

	case Shortcuts::Action::TimelineDeleteMarker:
		HydrogenApp::pEngine()->getCoreActionController()->deleteTempoMarker( sArg.toInt() );
		break;
	case Shortcuts::Action::TimelineDeleteTag:
		HydrogenApp::pEngine()->getCoreActionController()->deleteTag( sArg.toInt() );
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeCommand2Args( H2Core::Shortcuts::Action action,
										   const ShortcutArgs& args ) {
	auto pAccess = HydrogenApp::pEngine();

	const QString& sArg1 = args.sArg1;
	const QString& sArg2 = args.sArg2;

	switch ( action ) {
	case Shortcuts::Action::StripVolume: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::StripVolumeAbsolute );
		pAction->setValue( sArg1.toInt() );
		pAction->setInstrument( sArg2.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::StripPan: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PanAbsolute );
		pAction->setValue( sArg1.toInt() );
		pAction->setInstrument( sArg2.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}
	case Shortcuts::Action::StripFilterCutoff: {
		auto pAction = std::make_shared<MidiAction>(
			MidiAction::Type::FilterCutoffLevelAbsolute );
		pAction->setValue( sArg1.toInt() );
		pAction->setInstrument( sArg2.toInt() );
		pAccess->handleMidiAction( pAction );
		break;
	}

	case Shortcuts::Action::TimelineAddMarker:
		HydrogenApp::pEngine()->getCoreActionController()->addTempoMarker(
			sArg1.toInt(), sArg2.toFloat() );
		break;
	case Shortcuts::Action::TimelineAddTag:
		HydrogenApp::pEngine()->getCoreActionController()->addTag(
			sArg1.toInt(), sArg2 );
		break;
	case Shortcuts::Action::ToggleGridCell:
		HydrogenApp::pEngine()->getCoreActionController()->toggleGridCell(
			GridPoint( sArg1.toInt(), sArg2.toInt() ) );
		break;
	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}
}

void ShortcutHandler::executeCommandManyArgs( H2Core::Shortcuts::Action action,
											  const ShortcutArgs& args ) {
	auto pAccess = HydrogenApp::pEngine();
	auto pSong = HydrogenApp::pHydrogen()->getSong();

	auto midiActionType = MidiAction::Type::Null;
	if ( action == Shortcuts::Action::LayerPitch ) {
		midiActionType = MidiAction::Type::PitchLevelAbsolute;
	}
	else {
		midiActionType = MidiAction::Type::GainLevelAbsolute;
	}

	const int nInstrument = args.sArg2.toInt();
	auto pInstrument = pSong->getDrumkit()->getInstruments()->get( nInstrument );
	if ( pInstrument == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
				  .arg( nInstrument ) );
		return;
	}

	const int nComponent = args.sArg3.toInt();
	auto pComponent = pInstrument->getComponents()->at( nComponent );
	if ( pComponent == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve component [%1] of instrument [%2]" )
				  .arg( nComponent ).arg( nInstrument ) );
		return;
	}

	const int nLayer = args.sArg4.toInt();
	auto pLayer = pComponent->getLayer( nLayer );
	if ( pLayer == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve layer [%1] of component [%2] of instrument [%3]" )
				  .arg( nLayer ).arg( nComponent ).arg( nInstrument ) );
		return;
	}

	auto pAction = std::make_shared<MidiAction>( midiActionType );
	pAction->setValue( args.sArg1.toInt() );
	pAction->setInstrument( nInstrument );
	pAction->setComponent( nComponent );
	pAction->setLayer( nLayer );
	pAccess->handleMidiAction( pAction );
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

void ShortcutHandler::executePatternEditor( H2Core::Shortcuts::Action action ) {
	auto pPatternEditorPanel = HydrogenApp::get_instance()->getPatternEditorPanel();
	if ( pPatternEditorPanel == nullptr ) {
		ERRORLOG( "no PatternEditorPanel" );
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
										 QObject* pQObject ) {
	// Unlike the pattern list actions below, these do not act on the
	// selected pattern.
	switch ( action ) {
	case Shortcuts::Action::PlayPauseToggleAtCursor:
		startPlaybackAtCursor( pQObject );
		return;
	case Shortcuts::Action::TimelineToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleTimeline();
		return;
	default:
		break;
	}

	auto pSongEditorPanel = HydrogenApp::get_instance()->getSongEditorPanel();
	if ( pSongEditorPanel == nullptr ) {
		ERRORLOG( "no SongEditorPanel" );
		return;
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

void ShortcutHandler::executePlaylistEditor( H2Core::Shortcuts::Action action ) {
	// Switching songs works without the editor as well.
	std::shared_ptr<MidiAction> pAction = nullptr;
	switch ( action ) {
	case Shortcuts::Action::PlaylistNextSong:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlaylistNextSong );
		break;
	case Shortcuts::Action::PlaylistPrevSong:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlaylistPrevSong );
		break;
	default:
		break;
	}
	if ( pAction != nullptr ) {
		HydrogenApp::pEngine()->handleMidiAction( pAction );
		return;
	}

	auto pPlaylistEditor = HydrogenApp::get_instance()->getPlaylistEditor();
	if ( pPlaylistEditor == nullptr ) {
		ERRORLOG( "no PlaylistEditor" );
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
			HydrogenApp::pEngine()->getCoreActionController()->activateSongMode( true );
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
			HydrogenApp::pEngine()->getCoreActionController()->activateSongMode( false );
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
		HydrogenApp::pEngine()->sequencerPlay();
	}
}

void ShortcutHandler::executeInstrumentEditor(
	H2Core::Shortcuts::Action action
)
{
	auto pEditor = HydrogenApp::get_instance()->getInstrumentEditor();
	if ( pEditor == nullptr ) {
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
	H2Core::Shortcuts::Action action
)
{
	auto pComponentEditor = HydrogenApp::get_instance()->getComponentEditor();
	if ( pComponentEditor == nullptr ) {
		ERRORLOG( "no ComponentEditor" );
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
