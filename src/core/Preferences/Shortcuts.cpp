/*
 * Hydrogen
 * Copyright(c) 2023-2023 The hydrogen development team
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
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */
#include <QCoreApplication>
#include <QStringList>
#include <QtGlobal>

#include <core/Preferences/Shortcuts.h>

#include <core/CommonStrings.h>
#include <core/config.h>
#include <core/Helpers/Xml.h>

#include <algorithm>

namespace H2Core {
Shortcuts::Shortcuts() :
	m_bRequiresDefaults( true ) {
}

Shortcuts::Shortcuts( const std::shared_ptr<Shortcuts> pOther ) {
	m_bRequiresDefaults = pOther->m_bRequiresDefaults;
	
	for ( const auto& it : pOther->m_actionInfoMap ) {
		m_actionInfoMap[ it.first ] = it.second;
	}
	for ( const auto& it : pOther->m_actionsMap ) {
		m_actionsMap[ it.first ] = it.second;
	}
}
Shortcuts::~Shortcuts() {
}

void Shortcuts::saveTo( XMLNode& node ) const {
	XMLNode shortcutsNode = node.createNode( "shortcuts" );
	for ( const auto& it : m_actionsMap ) {
		for ( const auto& aaction : it.second ) {
			XMLNode shortcutNode = shortcutsNode.createNode( "shortcut" );
			shortcutNode.write_string( "keySequence",
									   it.first.toPortableText() );
			shortcutNode.write_int( "action", static_cast<int>(aaction) );
		}
	}
}

std::shared_ptr<Shortcuts> Shortcuts::loadFrom( const XMLNode& node, bool bSilent ) {
	auto pShortcuts = std::make_shared<Shortcuts>();
	pShortcuts->createActionInfoMap();
	
	XMLNode shortcutsNode = node.firstChildElement( "shortcuts" );
	if ( shortcutsNode.isNull() ) {
		// The Undo/Redo defaults are resolved via
		// QKeySequence::keyBindings(), which requires a platform theme
		// and therefore a QGuiApplication. A bare QCoreApplication
		// (h2cli, unit tests) is not enough - Qt would segfault. Their
		// creation is therefore deferred till after the GUI bootstrap,
		// which injects them (m_bRequiresDefaults).
		WARNINGLOG( "shortcut node not found." );
		pShortcuts->m_bRequiresDefaults = true;
	}
	else {
		XMLNode shortcutNode = shortcutsNode.firstChildElement( "shortcut" );

		bool bShortcutsFound = false;
		while ( ! shortcutNode.isNull() ) {
			const QString sKeySequence = shortcutNode.read_string(
				"keySequence", "", false, false, bSilent );
			const auto keySequence =
				KeySequence::fromPortableText( sKeySequence );
			const int nAction = shortcutNode.read_int(
				"action", 0, false, false, bSilent );
			const auto action = static_cast<Action>( nAction );

			if ( keySequence.isEmpty() ) {
				if ( ! bSilent ) {
					WARNINGLOG( QString( "Skipping malformed shortcut [%1]" )
								   .arg( sKeySequence ) );
				}
			}
			// Configurations of older versions may still contain actions
			// which were removed since.
			else if ( pShortcuts->m_actionInfoMap.find( action ) ==
					  pShortcuts->m_actionInfoMap.end() ) {
				if ( ! bSilent ) {
					WARNINGLOG( QString( "Skipping unknown action [%1] of "
										 "shortcut [%2]" )
									.arg( nAction )
									.arg( sKeySequence ) );
				}
			}
			else {
				pShortcuts->insertShortcut( keySequence, action );
				bShortcutsFound = true;
			}
			shortcutNode = shortcutNode.nextSiblingElement( "shortcut" );
		}

		// A configuration without a single usable shortcut is as good
		// as none: it must not silently leave the user without any
		// bindings.
		pShortcuts->m_bRequiresDefaults = ! bShortcutsFound;
	}

	return pShortcuts;
}

void Shortcuts::createDefaultShortcuts( const KeySequence& undo,
										const KeySequence& redo ) {
	m_actionsMap.clear();

	// POSIX Locale for keyboardlayout QWERTZ: de_DE, de_AT, de_LU, de_CH, de
	//   locale for keyboardlayout AZERTY: fr_BE, fr_CA, fr_FR, fr_LU, fr_CH
	//   locale for keyboardlayout QWERTY: en_GB, en_US, en_ZA, usw.
	const QString sLocaleName = QLocale::system().name();

	enum class locales {
		de,
		fr,
		en
	};
	
	locales locale;
	if ( sLocaleName.contains( "de" ) || sLocaleName.contains( "DE" ) ) {
		locale = locales::de;
	}
	else if ( sLocaleName.contains( "fr" ) || sLocaleName.contains( "FR" ) ) {
		locale = locales::fr;
	}
	else {
		locale = locales::en;
	}
	
	// Global shortcuts
	insertShortcut( Qt::Key_F12, Action::Panic );
	insertShortcut( Qt::ControlModifier, Qt::Key_S, Action::SaveSong );
	insertShortcut( Qt::ControlModifier, Qt::ShiftModifier, Qt::Key_S,
					Action::SaveAsSong );
	insertShortcut( undo, Action::Undo );
	insertShortcut( redo, Action::Redo );
	insertShortcut( Qt::Key_Space, Action::PlayPauseToggle );
#ifndef Q_OS_MACX
	insertShortcut( Qt::ControlModifier, Qt::Key_Space, Action::PlayPauseToggleAtCursor );
#else
	insertShortcut( Qt::AltModifier, Qt::Key_Space, Action::PlayPauseToggleAtCursor );
#endif
	insertShortcut( Qt::Key_Comma, Action::BeatCounter );
	insertShortcut( Qt::Key_Backslash, Action::TapTempo );
	insertShortcut( Qt::Key_Plus, Action::BPMIncreaseCoarse );
	insertShortcut( Qt::Key_Minus, Action::BPMDecreaseCoarse );
	insertShortcut( Qt::Key_Backspace, Action::JumpToStart );
	insertShortcut( Qt::Key_F10, Action::JumpBarForward );
	insertShortcut( Qt::Key_F9, Action::JumpBarBackward );
	insertShortcut( Qt::Key_F6, Action::PlaylistNextSong );
	insertShortcut( Qt::Key_F5, Action::PlaylistPrevSong );

	// MainForm actions
	insertShortcut( Qt::ControlModifier, Qt::Key_N, Action::NewSong );
	insertShortcut( Qt::ControlModifier, Qt::Key_O, Action::OpenSong );
	insertShortcut( Qt::ControlModifier, Qt::Key_D, Action::OpenDemoSong );
	insertShortcut( Qt::ControlModifier, Qt::ShiftModifier, Qt::Key_P,
					Action::OpenPattern );
	insertShortcut( Qt::ControlModifier, Qt::Key_P, Action::ExportPattern );
	insertShortcut( Qt::ControlModifier, Qt::Key_E, Action::ExportSong );
	insertShortcut( Qt::ControlModifier, Qt::Key_M, Action::ExportMIDI );
	insertShortcut( Qt::ControlModifier, Qt::ShiftModifier, Qt::Key_M,
					Action::ImportMIDI );
	insertShortcut( Qt::ControlModifier, Qt::Key_L, Action::ExportLilyPond );
#ifndef Q_OS_MACX
	insertShortcut( Qt::ControlModifier, Qt::Key_Q, Action::Quit );
#endif
	insertShortcut( Qt::AltModifier, Qt::Key_D, Action::ShowDirector );
	insertShortcut( Qt::AltModifier, Qt::Key_M, Action::ShowMixer );
	insertShortcut( Qt::AltModifier, Qt::Key_I, Action::ShowRack );
	insertShortcut( Qt::AltModifier, Qt::Key_A, Action::ShowAutomation );
	insertShortcut( Qt::AltModifier, Qt::Key_F, Action::ShowFullscreen );
	insertShortcut( Qt::AltModifier, Qt::Key_P, Action::ShowPreferencesDialog );
	insertShortcut( Qt::ControlModifier, Qt::Key_Question, Action::OpenManual );

	// Virtual MIDI keyboard
	switch ( locale ) {
	case locales::de:
		insertShortcut( Qt::Key_Y, Action::VK_36_C2 );
		break;
	case locales::fr:
		insertShortcut( Qt::Key_W, Action::VK_36_C2 );
		break;
	default:
		insertShortcut( Qt::Key_Z, Action::VK_36_C2 );
	}
	insertShortcut( Qt::Key_S, Action::VK_37_C_sharp2 );
	insertShortcut( Qt::Key_X, Action::VK_38_D2 );
	insertShortcut( Qt::Key_D, Action::VK_39_D_sharp2 );
	insertShortcut( Qt::Key_C, Action::VK_40_E2 );
	insertShortcut( Qt::Key_V, Action::VK_41_F2 );
	insertShortcut( Qt::Key_G, Action::VK_42_F_sharp2 );
	insertShortcut( Qt::Key_B, Action::VK_43_G2 );
	insertShortcut( Qt::Key_H, Action::VK_44_G_sharp2 );
	insertShortcut( Qt::Key_N, Action::VK_45_A2 );
	insertShortcut( Qt::Key_J, Action::VK_46_A_sharp2 );
	switch ( locale ) {
	case locales::fr:
		insertShortcut( Qt::Key_Question, Action::VK_47_B2 );
		insertShortcut( Qt::Key_A, Action::VK_48_C3 );
		insertShortcut( Qt::Key_2, Action::VK_49_C_sharp3 );
		insertShortcut( Qt::Key_Z, Action::VK_50_D3 );
		break;
	default:
		insertShortcut( Qt::Key_M, Action::VK_47_B2 );
		insertShortcut( Qt::Key_Q, Action::VK_48_C3 );
		insertShortcut( Qt::Key_2, Action::VK_49_C_sharp3 );
		insertShortcut( Qt::Key_W, Action::VK_50_D3 );
	}
	insertShortcut( Qt::Key_3, Action::VK_51_D_sharp3 );
	insertShortcut( Qt::Key_E, Action::VK_52_E3 );
	insertShortcut( Qt::Key_R, Action::VK_53_F3 );
	insertShortcut( Qt::Key_5, Action::VK_54_F_sharp3 );
	insertShortcut( Qt::Key_T, Action::VK_55_G3 );
	insertShortcut( Qt::Key_6, Action::VK_56_G_sharp3 );
	switch ( locale ) {
	case locales::de:
		insertShortcut( Qt::Key_Z, Action::VK_57_A3 );
		break;
	default:
		insertShortcut( Qt::Key_Y, Action::VK_57_A3 );
	}
	insertShortcut( Qt::Key_7, Action::VK_58_A_sharp3 );
	insertShortcut( Qt::Key_U, Action::VK_59_B3 );

	// Playlist Editor
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::Key_A, Action::PlaylistAddSong );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::ShiftModifier, Qt::Key_A,
					Action::PlaylistAddCurrentSong );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::Key_D, Action::PlaylistRemoveSong );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::Key_N, Action::NewPlaylist );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::Key_O, Action::OpenPlaylist );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::Key_S, Action::SavePlaylist );
	insertShortcut( Qt::AltModifier, Qt::ControlModifier, Qt::ShiftModifier, Qt::Key_S,
					Action::SaveAsPlaylist );

}

std::vector<Shortcuts::Action> Shortcuts::getActions( const KeySequence& keySequence ) const {
	auto it = m_actionsMap.find( keySequence );
	if ( it != m_actionsMap.end() ) {
		// Key found
		return it->second;
	}
	else {
		return std::vector<Action>();
	}
}

void Shortcuts::deleteShortcut( const KeySequence& keySequence,
								const Action& action ) {
	for ( auto it = m_actionsMap.begin(); it != m_actionsMap.end(); ) {
		if ( it->first == keySequence ) {
			for ( std::vector<Shortcuts::Action>::iterator itAction = it->second.begin();
				  itAction != it->second.end(); ) {
				if ( *itAction == action ) {
					itAction = it->second.erase( itAction );
				}
				else {
					++itAction;
				}
			}
			
			if ( it->second.size() == 0 ) {
				// No more actions assigned to this shortcut. Delete
				// it altogether.
				it = m_actionsMap.erase( it );
			}
			else {
				++it;
			}
		}
		else {
			++it;
		}
	}
}


Shortcuts::ActionInfo Shortcuts::getActionInfo( const Action& action ) const {
	auto it = m_actionInfoMap.find( action );
	if ( it != m_actionInfoMap.end() ) {
		// Action found
		return it->second;
	}
	else {
		return ActionInfo{ Category::None, {}, Description() };
	}
}

QString Shortcuts::describe( const Action& action,
							 const CommonStrings& commonStrings ) const {
	const auto it = m_actionInfoMap.find( action );
	if ( it == m_actionInfoMap.end() ) {
		return QString();
	}
	return it->second.description.resolve( commonStrings );
}

namespace {
QString resolveGetter( const CommonStrings& commonStrings,
					   Shortcuts::Description::Getter getter ) {
	if ( getter == nullptr ) {
		return QString();
	}
	return ( commonStrings.*getter )();
}
}	// namespace

QString Shortcuts::Description::Legacy::resolve(
	const CommonStrings& /*commonStrings*/ ) const {
	if ( sText == nullptr ) {
		return QString();
	}
	return QCoreApplication::translate( "Shortcuts", sText );
}

QString Shortcuts::Description::Common::resolve(
	const CommonStrings& commonStrings ) const {
	return resolveGetter( commonStrings, getter );
}

QString Shortcuts::Description::Composed::resolve(
	const CommonStrings& commonStrings ) const {
	const auto sPrefix = resolveGetter( commonStrings, prefix );
	const auto sEntry = resolveGetter( commonStrings, getter );
	if ( sPrefix.isEmpty() || sEntry.isEmpty() ) {
		return QString();
	}
	return QString( "%1: %2" ).arg( sPrefix ).arg( sEntry );
}

QString Shortcuts::Description::Stepped::resolve(
	const CommonStrings& commonStrings ) const {
	const auto sText = resolveGetter( commonStrings, getter );
	if ( sText.isEmpty() ) {
		return QString();
	}
	const QChar sign = direction == Direction::Increase
						   ? QChar( '+' )
						   : QChar( 0x2212 );	// minus sign
	const auto sStepped = QString( "%1 (%2)" ).arg( sText ).arg( sign );
	if ( prefix == nullptr ) {
		return sStepped;
	}
	const auto sPrefix = resolveGetter( commonStrings, prefix );
	if ( sPrefix.isEmpty() ) {
		return QString();
	}
	return QString( "%1: %2" ).arg( sPrefix ).arg( sStepped );
}

QString Shortcuts::Description::resolve(
	const CommonStrings& commonStrings ) const {
	return std::visit(
		[&commonStrings]( const auto& kind ) {
			return kind.resolve( commonStrings );
		},
		m_kind );
}

KeySequence Shortcuts::getKeySequence( const Action& action ) const {
	for ( const auto& it : m_actionsMap ) {
		for ( const auto& aaction : it.second ) {
			if ( aaction == action ) {
				return it.first;
			}
		}
	}
	return KeySequence();
}

std::vector<KeySequence> Shortcuts::getKeySequences( const Action& action ) const {
	std::vector<KeySequence> keySequences;
	
	for ( const auto& [kkeySequence, aactions] : m_actionsMap ) {
		for ( const auto& aaction : aactions ) {
			if ( aaction == action ) {
				keySequences.push_back( kkeySequence );
			}
		}
	}

	if ( keySequences.size() == 0 ) {
		keySequences.push_back( KeySequence() );
	}
	
	return keySequences;
}

void Shortcuts::createActionInfoMap() {
	m_actionInfoMap.clear();

	// Transport, master and drumkit actions (the former CommandNoArgs)
	insertActionInfo( Shortcuts::Action::Panic,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Pause transport and stop all playing notes" ) );
	insertActionInfo( Shortcuts::Action::Play,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Start playback" ) );
	insertActionInfo( Shortcuts::Action::Pause,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Pause playback" ) );
	insertActionInfo( Shortcuts::Action::Stop,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Stop playback" ) );
	insertActionInfo( Shortcuts::Action::PlayPauseToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Start/Pause playback" ) );
	insertActionInfo( Shortcuts::Action::PlayStopToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Start/Stop playback" ) );
	insertActionInfo( Shortcuts::Action::PlayPauseToggleAtCursor,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Start playback at keyboard cursor" ) );
	
	insertActionInfo( Shortcuts::Action::RecordReady,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Record toggling (if playback isn't running)" ) );
	insertActionInfo( Shortcuts::Action::RecordStrobe,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Record activation" ) );
	insertActionInfo( Shortcuts::Action::RecordStrobeToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Record toggling" ) );
	insertActionInfo( Shortcuts::Action::RecordExit,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Record deactivation" ) );
	
	insertActionInfo( Shortcuts::Action::MasterMute,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Mute master output" ) );
	insertActionInfo( Shortcuts::Action::MasterUnmute,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Unmute master output" ) );
	insertActionInfo( Shortcuts::Action::MasterMuteToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Mute toggling of master output" ) );
	insertActionInfo( Shortcuts::Action::MasterVolumeIncrease,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Increase volume of master output" ) );
	insertActionInfo( Shortcuts::Action::MasterVolumeDecrease,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Decrease volume of master output" ) );
	
	insertActionInfo( Shortcuts::Action::JumpToStart,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Move playhead to the beginnning of the song" ) );
	insertActionInfo( Shortcuts::Action::JumpBarForward,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Move playhead one bar forward" ) );
	insertActionInfo( Shortcuts::Action::JumpBarBackward,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Move playhead one bar backward" ) );
	
	insertActionInfo( Shortcuts::Action::BPMIncreaseCoarse,
					  QT_TRANSLATE_NOOP( "Shortcuts", "BPM increase (coarse)" ) );
	insertActionInfo( Shortcuts::Action::BPMDecreaseCoarse,
					  QT_TRANSLATE_NOOP( "Shortcuts", "BPM decrease (coarse)" ) );
	insertActionInfo( Shortcuts::Action::BPMIncreaseFine,
					  QT_TRANSLATE_NOOP( "Shortcuts", "BPM increase (fine)" ) );
	insertActionInfo( Shortcuts::Action::BPMDecreaseFine,
					  QT_TRANSLATE_NOOP( "Shortcuts", "BPM decrease (fine)" ) );
	
	insertActionInfo( Shortcuts::Action::BeatCounter,
					  QT_TRANSLATE_NOOP( "Shortcuts", "BeatCounter trigger" ) );
	insertActionInfo( Shortcuts::Action::TapTempo,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Tap Tempo trigger" ) );
	
	insertActionInfo( Shortcuts::Action::PlaylistNextSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Playlist: select next song" ) );
	insertActionInfo( Shortcuts::Action::PlaylistPrevSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Playlist: select previous song" ) );
	
	insertActionInfo( Shortcuts::Action::TimelineToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle Timeline" ) );
	insertActionInfo( Shortcuts::Action::MetronomeToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle Metronome" ) );
	insertActionInfo( Shortcuts::Action::JackTransportToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle JACK Transport" ) );
	insertActionInfo( Shortcuts::Action::JackTimebaseToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle JACK Timebase support" ) );
	insertActionInfo( Shortcuts::Action::SongModeToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle song/pattern mode" ) );
	insertActionInfo( Shortcuts::Action::LoopModeToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Toggle loop mode" ) );

	insertActionInfo( Shortcuts::Action::LoadNextDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Switch to next drumkit of soundlibrary" ) );
	insertActionInfo( Shortcuts::Action::LoadPrevDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Switch to previous drumkit of soundlibrary" ) );
	insertActionInfo(
		Shortcuts::Action::DrumkitTreeSelectAbove,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getActionSelectRowAbove } );
	insertActionInfo(
		Shortcuts::Action::DrumkitTreeSelectBelow,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getActionSelectRowBelow } );
	insertActionInfo(
		Shortcuts::Action::PatternTreeSelectAbove,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getActionSelectRowAbove } );
	insertActionInfo(
		Shortcuts::Action::PatternTreeSelectBelow,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getActionSelectRowBelow } );
	insertActionInfo(
		Shortcuts::Action::SongTreeSelectAbove,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getActionSelectRowAbove } );
	insertActionInfo(
		Shortcuts::Action::SongTreeSelectBelow,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getActionSelectRowBelow } );
	insertActionInfo(
		Shortcuts::Action::LibraryItemExpand,
		Description::Composed{ &CommonStrings::getSoundLibraryName,
							   &CommonStrings::getExpandItem } );
	insertActionInfo(
		Shortcuts::Action::LibraryItemCollapse,
		Description::Composed{ &CommonStrings::getSoundLibraryName,
							   &CommonStrings::getCollapseItem } );
	insertActionInfo(
		Shortcuts::Action::RescanSoundLibrary,
		Description::Common{ &CommonStrings::getRescanSoundLibrary } );
	insertActionInfo(
		Shortcuts::Action::FocusSoundLibrarySearch,
		Description::Composed{ &CommonStrings::getSoundLibraryName,
							   &CommonStrings::getSearchPlaceholder } );
	insertActionInfo(
		Shortcuts::Action::DrumkitLoad,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getMenuActionLoad } );
	insertActionInfo(
		Shortcuts::Action::DrumkitProperties,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getMenuActionProperties } );
	insertActionInfo(
		Shortcuts::Action::DrumkitDuplicate,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getMenuActionDuplicate } );
	insertActionInfo(
		Shortcuts::Action::DrumkitDelete,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getMenuActionDelete } );
	insertActionInfo(
		Shortcuts::Action::DrumkitExport,
		Description::Composed{ &CommonStrings::getDrumkitsLabel,
							   &CommonStrings::getMenuActionExport } );
	insertActionInfo(
		Shortcuts::Action::LibraryInstrumentAdd,
		Description::Composed{ &CommonStrings::getInstrumentButton,
							   &CommonStrings::getMenuActionAdd } );
	insertActionInfo(
		Shortcuts::Action::LibraryPatternAdd,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getMenuActionAdd } );
	insertActionInfo(
		Shortcuts::Action::LibraryPatternProperties,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getMenuActionProperties } );
	insertActionInfo(
		Shortcuts::Action::LibraryPatternDuplicate,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getMenuActionDuplicate } );
	insertActionInfo(
		Shortcuts::Action::LibraryPatternDelete,
		Description::Composed{ &CommonStrings::getPatternsLabel,
							   &CommonStrings::getMenuActionDelete } );
	insertActionInfo(
		Shortcuts::Action::LibrarySongLoad,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getMenuActionLoad } );
	insertActionInfo(
		Shortcuts::Action::LibrarySongProperties,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getMenuActionProperties } );
	insertActionInfo(
		Shortcuts::Action::LibrarySongDuplicate,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getMenuActionDuplicate } );
	insertActionInfo(
		Shortcuts::Action::LibrarySongDelete,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getMenuActionDelete } );
	insertActionInfo(
		Shortcuts::Action::LibrarySongOnlineImport,
		Description::Composed{ &CommonStrings::getSongsLabel,
							   &CommonStrings::getMenuActionOnlineImport } );
	insertActionInfo(
		Shortcuts::Action::LibraryFolderAdd,
		Description::Common{
			&CommonStrings::getMenuActionAddDirToSoundLibrary } );
	insertActionInfo(
		Shortcuts::Action::LibraryFolderRemove,
		Description::Common{
			&CommonStrings::getMenuActionRemoveDirFromSoundLibrary } );

	insertActionInfo(
		Shortcuts::Action::SampleStartMarkerLeft,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleStartFrame,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleStartMarkerRight,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleStartFrame,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopMarkerLeft,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleLoopFrame,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopMarkerRight,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleLoopFrame,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleEndMarkerLeft,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleEndFrame,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleEndMarkerRight,
		Description::Stepped{ &CommonStrings::getActionAdjustSampleEndFrame,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopCountIncrease,
		Description::Stepped{ &CommonStrings::getActionSetLoopCount,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopCountDecrease,
		Description::Stepped{ &CommonStrings::getActionSetLoopCount,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopModeNext,
		Description::Stepped{ &CommonStrings::getActionSetLoopMode,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleLoopModePrevious,
		Description::Stepped{ &CommonStrings::getActionSetLoopMode,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleLengthIncrease,
		Description::Stepped{ &CommonStrings::getActionSetSampleLength,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleLengthDecrease,
		Description::Stepped{ &CommonStrings::getActionSetSampleLength,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SamplePitchCoarseIncrease,
		Description::Stepped{ &CommonStrings::getActionSetSamplePitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::SamplePitchCoarseDecrease,
		Description::Stepped{ &CommonStrings::getActionSetSamplePitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::SamplePitchFineIncrease,
		Description::Stepped{ &CommonStrings::getActionSetSamplePitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::SamplePitchFineDecrease,
		Description::Stepped{ &CommonStrings::getActionSetSamplePitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::SampleCrispnessIncrease,
		Description::Stepped{ &CommonStrings::getActionSetCrispness,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SampleCrispnessDecrease,
		Description::Stepped{ &CommonStrings::getActionSetCrispness,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SampleEnvelopeTypeToggle,
		Description::Common{ &CommonStrings::getActionToggleEnvelopeType } );
	insertActionInfo(
		Shortcuts::Action::SampleApply,
		Description::Composed{ &CommonStrings::getSampleEditorName,
							   &CommonStrings::getApplyButton } );
	insertActionInfo(
		Shortcuts::Action::SamplePlay,
		Description::Composed{ &CommonStrings::getSampleEditorName,
							   &CommonStrings::getPlaySample } );
	insertActionInfo(
		Shortcuts::Action::SamplePlayOriginal,
		Description::Composed{ &CommonStrings::getSampleEditorName,
							   &CommonStrings::getPlayOriginalSample } );

	insertActionInfo( Shortcuts::Action::CountIn,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Count in and start playback" ) );
	insertActionInfo( Shortcuts::Action::CountInPauseToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Count in and start/pause playback" ) );
	insertActionInfo( Shortcuts::Action::CountInStopToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Count in and start/stop playback" ) );
	insertActionInfo(
		Shortcuts::Action::EditorInputModeSelect,
		Description::Common{ &CommonStrings::getSelectModeButton } );
	insertActionInfo(
		Shortcuts::Action::EditorInputModeDraw,
		Description::Common{ &CommonStrings::getDrawModeButton } );
	insertActionInfo(
		Shortcuts::Action::PatternMode,
		Description::Common{ &CommonStrings::getPatternMode } );
	insertActionInfo(
		Shortcuts::Action::SongMode,
		Description::Common{ &CommonStrings::getSongMode } );
	insertActionInfo(
		Shortcuts::Action::RubberBandBatchModeToggle,
		Description::Common{ &CommonStrings::getRubberBandBatchMode } );
	insertActionInfo(
		Shortcuts::Action::IpcConnectionToggle,
		Description::Common{ &CommonStrings::getActionToggleIpcConnection } );
	insertActionInfo(
		Shortcuts::Action::BeatCounterBeatLengthIncrease,
		Description::Stepped{ &CommonStrings::getActionBeatCounterNoteLength,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::BeatCounterBeatLengthDecrease,
		Description::Stepped{ &CommonStrings::getActionBeatCounterNoteLength,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::BeatCounterTotalBeatsIncrease,
		Description::Stepped{ &CommonStrings::getActionBeatCounterNumberOfTaps,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::BeatCounterTotalBeatsDecrease,
		Description::Stepped{ &CommonStrings::getActionBeatCounterNumberOfTaps,
							  Description::Direction::Decrease } );

	// Actions asking for arguments, formerly of the categories
	// `Command1Args`, `Command2Args` and `CommandManyArgs`.
	insertActionInfo( Shortcuts::Action::BPM,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Set BPM" ),
					  { Argument::Bpm } );
	insertActionInfo( Shortcuts::Action::MasterVolume,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Set volume of master output" ),
					  { Argument::Volume } );
	insertActionInfo( Shortcuts::Action::JumpToBar,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Set playhead position" ),
					  { Argument::Column } );

	insertActionInfo( Shortcuts::Action::SelectNextPattern,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Select next pattern" ),
					  { Argument::Pattern } );
	insertActionInfo( Shortcuts::Action::SelectOnlyNextPattern,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Select only next pattern" ),
					  { Argument::Pattern } );
	insertActionInfo(
		Shortcuts::Action::SelectAndPlayPattern,
		QT_TRANSLATE_NOOP( "Shortcuts",
						   "Select next pattern and start playback" ),
		{ Argument::Pattern } );

	insertActionInfo( Shortcuts::Action::PlaylistSong,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Select Playlist song" ),
					  { Argument::PlaylistSong } );

	insertActionInfo( Shortcuts::Action::TimelineDeleteMarker,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Timeline: delete tempo marker" ),
					  { Argument::Column } );
	insertActionInfo( Shortcuts::Action::TimelineDeleteTag,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Timeline: delete tag" ),
					  { Argument::Column } );
	insertActionInfo( Shortcuts::Action::TimelineAddMarker,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Timeline: add tempo marker" ),
					  { Argument::Column, Argument::Bpm } );
	insertActionInfo( Shortcuts::Action::TimelineAddTag,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Timeline: add tag" ),
					  { Argument::Column, Argument::TagText } );

	insertActionInfo( Shortcuts::Action::ToggleGridCell,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Toggle cell in song editor grid" ),
					  { Argument::Column, Argument::Pattern } );

	// The instrument is asked for first, then what it narrows down, and
	// the value last.
	insertActionInfo( Shortcuts::Action::SelectInstrument,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Set current instrument" ),
					  { Argument::Instrument } );
	insertActionInfo( Shortcuts::Action::StripVolumeIncrease,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Increase volume of instrument" ),
					  { Argument::Instrument } );
	insertActionInfo( Shortcuts::Action::StripVolumeDecrease,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Decrease volume of instrument" ),
					  { Argument::Instrument } );
	insertActionInfo( Shortcuts::Action::StripMuteToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Toggle instrument mute" ),
					  { Argument::Instrument } );
	insertActionInfo( Shortcuts::Action::StripSoloToggle,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Toggle instrument solo" ),
					  { Argument::Instrument } );
	insertActionInfo( Shortcuts::Action::StripVolume,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Set instrument volume" ),
					  { Argument::Instrument, Argument::Volume } );
	insertActionInfo( Shortcuts::Action::StripPan,
					  QT_TRANSLATE_NOOP( "Shortcuts", "Set instrument pan" ),
					  { Argument::Instrument, Argument::Pan } );
	insertActionInfo( Shortcuts::Action::StripFilterCutoff,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Set instrument filter cutoff" ),
					  { Argument::Instrument, Argument::FilterCutoff } );
	insertActionInfo( Shortcuts::Action::LayerPitch,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Set instrument layer pitch" ),
					  { Argument::Instrument, Argument::Component,
						Argument::Layer, Argument::Pitch } );
	insertActionInfo( Shortcuts::Action::LayerGain,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Set instrument layer gain" ),
					  { Argument::Instrument, Argument::Component,
						Argument::Layer, Argument::Gain } );

	// MainMenu
	insertActionInfo( Shortcuts::Action::NewSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Create empty song" ) );
	insertActionInfo( Shortcuts::Action::OpenSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open song from disk" ) );
	insertActionInfo( Shortcuts::Action::EditSongProperties,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Edit song properties" ) );
	insertActionInfo( Shortcuts::Action::OpenDemoSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open demo song" ) );
	insertActionInfo( Shortcuts::Action::SaveSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Save all modifications to the current song" ) );
	insertActionInfo( Shortcuts::Action::SaveAsSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Save all modifications to a new song" ) );
	insertActionInfo( Shortcuts::Action::OpenPattern,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open pattern from disk" ) );
	insertActionInfo( Shortcuts::Action::ExportPattern,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Write pattern to disk" ) );
	insertActionInfo( Shortcuts::Action::ExportSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Export song to audio file" ) );
	insertActionInfo( Shortcuts::Action::ExportProject,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Export song as self-contained .h2project bundle" ) );
	insertActionInfo( Shortcuts::Action::ExportMIDI,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Export song to MIDI file" ) );
	insertActionInfo(
		Shortcuts::Action::ImportMIDI,
		Description::Common{ &CommonStrings::getMenuActionImportMidi } );
	insertActionInfo( Shortcuts::Action::ExportLilyPond,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Export song to LilyPond file" ) );
	insertActionInfo( Shortcuts::Action::Quit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Quit Hydrogen" ) );
	
	insertActionInfo( Shortcuts::Action::Undo,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Undo the last modification" ) );
	insertActionInfo( Shortcuts::Action::Redo,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Redo the last modification" ) );
	insertActionInfo( Shortcuts::Action::ShowUndoHistory,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show modification history" ) );

	insertActionInfo( Shortcuts::Action::NewDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Create empty drumkit" ) );
	insertActionInfo( Shortcuts::Action::OpenDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open drumkit from soundlibrary" ) );
	insertActionInfo( Shortcuts::Action::EditDrumkitProperties,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Edit drumkit properties" ) );
	insertActionInfo( Shortcuts::Action::SaveDrumkitToSoundLibrary,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Save current drumkit to Sound Library" ) );
	insertActionInfo( Shortcuts::Action::ExportDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Export drumkit to disk" ) );
	insertActionInfo( Shortcuts::Action::ImportDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Import drumkit from disk" ) );
	insertActionInfo( Shortcuts::Action::ImportOnlineDrumkit,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Import drumkit from server" ) );

	insertActionInfo( Shortcuts::Action::AddInstrument,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Add instrument to current drumkit" ) );
	insertActionInfo( Shortcuts::Action::ClearAllInstruments,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Clear all instruments in current drumkit" ) );
	insertActionInfo( Shortcuts::Action::AddComponent,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Add component to current instrument" ) );

	insertActionInfo( Shortcuts::Action::ShowPlaylist,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show playlist editor" ) );
	insertActionInfo( Shortcuts::Action::ShowDirector,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show director" ) );
	insertActionInfo( Shortcuts::Action::ShowMixer,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show mixer" ) );
	insertActionInfo( Shortcuts::Action::ShowRack,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show instrument rack" ) );
	insertActionInfo( Shortcuts::Action::ShowAutomation,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show automation path" ) );
	insertActionInfo( Shortcuts::Action::ShowPlaybackTrack,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show playback track" ) );
	insertActionInfo( Shortcuts::Action::ShowFullscreen,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Toggle fullscreen mode" ) );
	
	insertActionInfo( Shortcuts::Action::ShowPreferencesDialog,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show preferences dialog" ) );

	insertActionInfo( Shortcuts::Action::ShowAudioEngineInfo,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show audio engine info dialog" ) );
	insertActionInfo( Shortcuts::Action::ShowFilesystemInfo,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show filesystem info dialog" ) );
	insertActionInfo( Shortcuts::Action::LogLevelNone,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Log Level = None" ) );
	insertActionInfo( Shortcuts::Action::LogLevelError,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Log Level = Error" ) );
	insertActionInfo( Shortcuts::Action::LogLevelWarning,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Log Level = Warning" ) );
	insertActionInfo( Shortcuts::Action::LogLevelInfo,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Log Level = Info" ) );
	insertActionInfo( Shortcuts::Action::LogLevelDebug,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Log Level = Debug" ) );
	insertActionInfo( Shortcuts::Action::OpenLogFile,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open log file" ) );
	insertActionInfo( Shortcuts::Action::DebugPrintObjects,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Print object debug count to log" ) );

	insertActionInfo( Shortcuts::Action::OpenManual,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open user manual" ) );
	insertActionInfo( Shortcuts::Action::ShowAbout,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show about dialog" ) );
	insertActionInfo( Shortcuts::Action::ShowReportBug,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Report bug in web browser" ) );
	insertActionInfo( Shortcuts::Action::ShowDonate,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Show donate dialog" ) );

	insertActionInfo( Shortcuts::Action::NewPattern,
					  Description::Composed{ &CommonStrings::getPattern,
											 &CommonStrings::getMenuActionNew } );
	insertActionInfo(
		Shortcuts::Action::EditPatternProperties,
		Description::Composed{ &CommonStrings::getPattern,
							   &CommonStrings::getMenuActionProperties } );
	insertActionInfo( Shortcuts::Action::SavePattern,
					  Description::Composed{ &CommonStrings::getPattern,
											 &CommonStrings::getMenuActionSave } );
	insertActionInfo(
		Shortcuts::Action::DuplicatePattern,
		Description::Common{ &CommonStrings::getActionDuplicatePattern } );
	insertActionInfo(
		Shortcuts::Action::ImportOnlinePattern,
		Description::Composed{ &CommonStrings::getPattern,
							   &CommonStrings::getMenuActionOnlineImport } );
	insertActionInfo(
		Shortcuts::Action::SaveAsDrumkit,
		Description::Composed{ &CommonStrings::getDrumkitLabel,
							   &CommonStrings::getMenuActionSaveAs } );
	insertActionInfo( Shortcuts::Action::ShowMidiControlDialog,
					  Description::Common{ &CommonStrings::getMidiControl } );

	// Virtual VK keyboard
	insertActionInfo( Shortcuts::Action::VK_36_C2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 36 (C2)" ) );
	insertActionInfo( Shortcuts::Action::VK_37_C_sharp2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 37 (C#2)" ) );
	insertActionInfo( Shortcuts::Action::VK_38_D2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 38 (D2)" ) );
	insertActionInfo( Shortcuts::Action::VK_39_D_sharp2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 39 (D#2)" ) );
	insertActionInfo( Shortcuts::Action::VK_40_E2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 40 (E2)" ) );
	insertActionInfo( Shortcuts::Action::VK_41_F2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 41 (F2)" ) );
	insertActionInfo( Shortcuts::Action::VK_42_F_sharp2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 42 (F#2)" ) );
	insertActionInfo( Shortcuts::Action::VK_43_G2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 43 (G2)" ) );
	insertActionInfo( Shortcuts::Action::VK_44_G_sharp2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 44 (G#2)" ) );
	insertActionInfo( Shortcuts::Action::VK_45_A2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 45 (A2)" ) );
	insertActionInfo( Shortcuts::Action::VK_46_A_sharp2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 46 (A#2)" ) );
	insertActionInfo( Shortcuts::Action::VK_47_B2,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 47 (B2)" ) );
	insertActionInfo( Shortcuts::Action::VK_48_C3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 48 (C3)" ) );
	insertActionInfo( Shortcuts::Action::VK_49_C_sharp3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 49 (C#3)" ) );
	insertActionInfo( Shortcuts::Action::VK_50_D3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 50 (D3)" ) );
	insertActionInfo( Shortcuts::Action::VK_51_D_sharp3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 51 (D#3)" ) );
	insertActionInfo( Shortcuts::Action::VK_52_E3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 52 (E3)" ) );
	insertActionInfo( Shortcuts::Action::VK_53_F3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 53 (F3)" ) );
	insertActionInfo( Shortcuts::Action::VK_54_F_sharp3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 54 (F#3)" ) );
	insertActionInfo( Shortcuts::Action::VK_55_G3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 55 (G3)" ) );
	insertActionInfo( Shortcuts::Action::VK_56_G_sharp3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 56 (G#3)" ) );
	insertActionInfo( Shortcuts::Action::VK_57_A3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 57 (A3)" ) );
	insertActionInfo( Shortcuts::Action::VK_58_A_sharp3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 58 (A#3)" ) );
	insertActionInfo( Shortcuts::Action::VK_59_B3,
					  QT_TRANSLATE_NOOP( "Shortcuts", "VK Note-on Pitch 59 (B3)" ) );

	// Playlist Editor
	insertActionInfo( Shortcuts::Action::PlaylistAddSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Add song to Playlist" ) );
	insertActionInfo( Shortcuts::Action::PlaylistAddCurrentSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Add current song to Playlist" ) );
	insertActionInfo( Shortcuts::Action::PlaylistRemoveSong,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Remove song from Playlist" ) );
	insertActionInfo( Shortcuts::Action::NewPlaylist,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Create new Playlist" ) );
	insertActionInfo( Shortcuts::Action::OpenPlaylist,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Open Playlist from disk" ) );
	insertActionInfo( Shortcuts::Action::SavePlaylist,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Save modifications to Playlist" ) );
	insertActionInfo( Shortcuts::Action::SaveAsPlaylist,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Save modifications to new Playlist" ) );

#ifndef WIN32
	insertActionInfo( Shortcuts::Action::PlaylistAddScript,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Add script to Playlist" ) );
	insertActionInfo( Shortcuts::Action::PlaylistEditScript,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Edit script" ) );
	insertActionInfo( Shortcuts::Action::PlaylistRemoveScript,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Remove script from Playlist" ) );
	insertActionInfo( Shortcuts::Action::PlaylistCreateScript,
					  QT_TRANSLATE_NOOP( "Shortcuts",
										 "Create script for Playlist" ) );
#endif

	insertActionInfo(
		Shortcuts::Action::AlignNotesToGrid,
		Description::Common{ &CommonStrings::getActionAlignNotesToGrid } );
	insertActionInfo(
		Shortcuts::Action::RandomizeNoteVelocity,
		Description::Common{ &CommonStrings::getActionRandomizeVelocity } );
	insertActionInfo(
		Shortcuts::Action::ClearNotesInRow,
		Description::Common{ &CommonStrings::getActionClearAllNotesInRow } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowAll,
		Description::Common{ &CommonStrings::getActionFillAllNotes } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery2nd,
		Description::Common{ &CommonStrings::getActionFillEverySecondNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery3rd,
		Description::Common{ &CommonStrings::getActionFillEveryThirdNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery4th,
		Description::Common{ &CommonStrings::getActionFillEveryFourthNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery6th,
		Description::Common{ &CommonStrings::getActionFillEverySixthNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery8th,
		Description::Common{ &CommonStrings::getActionFillEveryEighthNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery12th,
		Description::Common{ &CommonStrings::getActionFillEveryTwelfthNote } );
	insertActionInfo(
		Shortcuts::Action::FillNotesInRowEvery16th,
		Description::Common{ &CommonStrings::getActionFillEverySixteenthNote } );
	insertActionInfo(
		Shortcuts::Action::SelectNotesInRow,
		Description::Common{ &CommonStrings::getActionSelectNotes } );
	insertActionInfo(
		Shortcuts::Action::DuplicateInstrument,
		Description::Common{ &CommonStrings::getActionDuplicateInstrument } );
	insertActionInfo(
		Shortcuts::Action::RenameInstrument,
		Description::Common{ &CommonStrings::getActionRenameInstrument } );
	insertActionInfo(
		Shortcuts::Action::DeleteInstrument,
		Description::Common{ &CommonStrings::getActionDeleteInstrument } );
	insertActionInfo(
		Shortcuts::Action::SelectNextInstrumentRow,
		Description::Common{ &CommonStrings::getActionSelectRowBelow } );
	insertActionInfo(
		Shortcuts::Action::SelectPreviousInstrumentRow,
		Description::Common{ &CommonStrings::getActionSelectRowAbove } );
	insertActionInfo(
		Shortcuts::Action::SelectPreviousPitch,
		Description::Common{ &CommonStrings::getActionSelectPitchBelow } );
	insertActionInfo(
		Shortcuts::Action::SelectNextPitch,
		Description::Common{ &CommonStrings::getActionSelectPitchAbove } );

	insertActionInfo(
		Shortcuts::Action::FillClearPatternRowCells,
		Description::Common{ &CommonStrings::getActionFillClearCells } );
	insertActionInfo(
		Shortcuts::Action::SelectPatternRowCells,
		Description::Common{ &CommonStrings::getActionSelectCells } );
	insertActionInfo(
		Shortcuts::Action::ReplacePattern,
		Description::Common{ &CommonStrings::getActionReplacePattern } );
	insertActionInfo(
		Shortcuts::Action::DeletePattern,
		Description::Common{ &CommonStrings::getActionRemovePattern } );
	insertActionInfo(
		Shortcuts::Action::RenamePattern,
		Description::Composed{ &CommonStrings::getPattern,
							   &CommonStrings::getMenuActionRename } );
	insertActionInfo(
		Shortcuts::Action::ToggleVirtualPattern,
		Description::Common{ &CommonStrings::getActionModifyVirtualPatterns } );
	insertActionInfo(
		Shortcuts::Action::SelectNextPatternRow,
		Description::Common{ &CommonStrings::getActionSelectPatternBelow } );
	insertActionInfo(
		Shortcuts::Action::SelectPreviousPatternRow,
		Description::Common{ &CommonStrings::getActionSelectPatternAbove } );

	insertActionInfo(
		Shortcuts::Action::PlaybackTrackVolumeIncrease,
		Description::Stepped{ &CommonStrings::getActionSetPlaybackTrackVolume,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::PlaybackTrackVolumeDecrease,
		Description::Stepped{ &CommonStrings::getActionSetPlaybackTrackVolume,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::PlaybackTrackLoad,
		Description::Common{ &CommonStrings::getActionAddPlaybackTrack } );
	insertActionInfo(
		Shortcuts::Action::PlaybackTrackDelete,
		Description::Common{ &CommonStrings::getActionDeletePlaybackTrack } );
	insertActionInfo(
		Shortcuts::Action::PlaybackTrackEdit,
		Description::Common{ &CommonStrings::getActionEditPlaybackTrack } );
	insertActionInfo(
		Shortcuts::Action::PlaybackTrackMuteToggle,
		Description::Common{
			&CommonStrings::getActionTogglePlaybackTrackMute } );

	insertActionInfo(
		Shortcuts::Action::TimelineEditTag,
		Description::Common{ &CommonStrings::getActionEditTag } );
	insertActionInfo(
		Shortcuts::Action::TimelineEditTempoMarker,
		Description::Common{ &CommonStrings::getActionEditTempoMarker } );
	insertActionInfo(
		Shortcuts::Action::ClearPatternSequence,
		Description::Common{ &CommonStrings::getActionClearPatternSequence } );
	insertActionInfo(
		Shortcuts::Action::SelectedPatternMode,
		Description::Common{ &CommonStrings::getSelectedPatternMode } );
	insertActionInfo(
		Shortcuts::Action::StackedPatternMode,
		Description::Common{ &CommonStrings::getStackedPatternMode } );
	insertActionInfo(
		Shortcuts::Action::PatternEditorLockedToggle,
		Description::Common{
			&CommonStrings::getActionTogglePatternEditorLock } );
	// Named after their editor, as the pattern editor zooms as well.
	insertActionInfo(
		Shortcuts::Action::SongEditorZoomIn,
		Description::Composed{ &CommonStrings::getSongEditorName,
							   &CommonStrings::getZoomIn } );
	insertActionInfo(
		Shortcuts::Action::SongEditorZoomOut,
		Description::Composed{ &CommonStrings::getSongEditorName,
							   &CommonStrings::getZoomOut } );

	insertActionInfo(
		Shortcuts::Action::PatternEditorEditModeToggle,
		Description::Common{ &CommonStrings::getEditModeButton } );
	insertActionInfo(
		Shortcuts::Action::ShowDrumPatternEditor,
		Description::Common{ &CommonStrings::getShowDrumkitEditorToolTip } );
	insertActionInfo(
		Shortcuts::Action::ShowPianoRollEditor,
		Description::Common{ &CommonStrings::getShowPianoRollEditorToolTip } );
	insertActionInfo(
		Shortcuts::Action::HearNewNotesToggle,
		Description::Common{ &CommonStrings::getHearNewNotes } );
	insertActionInfo(
		Shortcuts::Action::QuantizeEventsToggle,
		Description::Common{ &CommonStrings::getQuantizeEvents } );
	insertActionInfo(
		Shortcuts::Action::GridResolutionIncrease,
		Description::Stepped{ &CommonStrings::getSelectGridResolution,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::GridResolutionDecrease,
		Description::Stepped{ &CommonStrings::getSelectGridResolution,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::NotePropertySelectNext,
		Description::Stepped{ &CommonStrings::getSelectNoteProperties,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::NotePropertySelectPrevious,
		Description::Stepped{ &CommonStrings::getSelectNoteProperties,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::PatternEditorZoomIn,
		Description::Composed{ &CommonStrings::getPatternEditorName,
							   &CommonStrings::getZoomIn } );
	insertActionInfo(
		Shortcuts::Action::PatternEditorZoomOut,
		Description::Composed{ &CommonStrings::getPatternEditorName,
							   &CommonStrings::getZoomOut } );
	insertActionInfo(
		Shortcuts::Action::PatternSizeNumeratorIncrease,
		Description::Stepped{ &CommonStrings::getPatternSizeNumerator,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::PatternSizeNumeratorDecrease,
		Description::Stepped{ &CommonStrings::getPatternSizeNumerator,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::PatternSizeDenominatorIncrease,
		Description::Stepped{ &CommonStrings::getPatternSizeDenominator,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::PatternSizeDenominatorDecrease,
		Description::Stepped{ &CommonStrings::getPatternSizeDenominator,
							  Description::Direction::Decrease } );

	insertActionInfo(
		Shortcuts::Action::InstrumentMuteToggle,
		Description::Common{ &CommonStrings::getActionToggleStripMute } );
	insertActionInfo(
		Shortcuts::Action::InstrumentSoloToggle,
		Description::Common{ &CommonStrings::getActionToggleStripSolo } );
	insertActionInfo(
		Shortcuts::Action::InstrumentVolumeIncrease,
		Description::Stepped{ &CommonStrings::getActionSetStripVolume,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentVolumeDecrease,
		Description::Stepped{ &CommonStrings::getActionSetStripVolume,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPanIncrease,
		Description::Stepped{ &CommonStrings::getActionSetStripPan,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPanDecrease,
		Description::Stepped{ &CommonStrings::getActionSetStripPan,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPlaySample,
		Description::Common{ &CommonStrings::getPlaySample } );
	insertActionInfo(
		Shortcuts::Action::StopAllSamples,
		Description::Common{ &CommonStrings::getStopAllSamples } );
	insertActionInfo(
		Shortcuts::Action::HumanizeVelocityIncrease,
		Description::Stepped{ &CommonStrings::getActionSetHumanizeVelocity,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::HumanizeVelocityDecrease,
		Description::Stepped{ &CommonStrings::getActionSetHumanizeVelocity,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::HumanizeTimeIncrease,
		Description::Stepped{ &CommonStrings::getActionSetHumanizeTime,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::HumanizeTimeDecrease,
		Description::Stepped{ &CommonStrings::getActionSetHumanizeTime,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::SwingIncrease,
		Description::Stepped{ &CommonStrings::getActionSetSwing,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::SwingDecrease,
		Description::Stepped{ &CommonStrings::getActionSetSwing,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::ShowInstrumentPeaksToggle,
		Description::Common{ &CommonStrings::getShowInstrumentPeaks } );
	insertActionInfo(
		Shortcuts::Action::ShowMixerSettings,
		Description::Common{ &CommonStrings::getMixerSettings } );

	insertActionInfo(
		Shortcuts::Action::SelectNextComponent,
		Description::Common{ &CommonStrings::getActionSelectNextComponent } );
	insertActionInfo(
		Shortcuts::Action::SelectPreviousComponent,
		Description::Common{
			&CommonStrings::getActionSelectPreviousComponent } );
	insertActionInfo(
		Shortcuts::Action::SelectNextLayer,
		Description::Common{ &CommonStrings::getActionSelectNextLayer } );
	insertActionInfo(
		Shortcuts::Action::SelectPreviousLayer,
		Description::Common{ &CommonStrings::getActionSelectPreviousLayer } );
	insertActionInfo(
		Shortcuts::Action::ToggleComponentLayers,
		Description::Common{ &CommonStrings::getActionShowHideLayers } );
	insertActionInfo(
		Shortcuts::Action::RenameComponent,
		Description::Common{ &CommonStrings::getActionRenameComponent } );
	insertActionInfo(
		Shortcuts::Action::DuplicateComponent,
		Description::Common{ &CommonStrings::getActionDuplicateComponent } );
	insertActionInfo(
		Shortcuts::Action::DeleteComponent,
		Description::Common{ &CommonStrings::getActionDeleteComponent } );
	insertActionInfo(
		Shortcuts::Action::ComponentMuteToggle,
		Description::Common{ &CommonStrings::getActionToggleComponentMute } );
	insertActionInfo(
		Shortcuts::Action::ComponentSoloToggle,
		Description::Common{ &CommonStrings::getActionToggleComponentSolo } );
	insertActionInfo(
		Shortcuts::Action::ComponentGainIncrease,
		Description::Stepped{ &CommonStrings::getActionSetComponentGain,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::ComponentGainDecrease,
		Description::Stepped{ &CommonStrings::getActionSetComponentGain,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::CycleSampleSelection,
		Description::Common{ &CommonStrings::getActionSetSampleSelection } );
	insertActionInfo(
		Shortcuts::Action::AddLayer,
		Description::Common{ &CommonStrings::getActionAddInstrumentLayer } );
	insertActionInfo(
		Shortcuts::Action::ReplaceLayer,
		Description::Common{
			&CommonStrings::getActionReplaceInstrumentLayer } );
	insertActionInfo(
		Shortcuts::Action::DuplicateLayer,
		Description::Common{
			&CommonStrings::getActionDuplicateInstrumentLayer } );
	insertActionInfo(
		Shortcuts::Action::DeleteLayer,
		Description::Common{
			&CommonStrings::getActionDeleteInstrumentLayer } );
	insertActionInfo(
		Shortcuts::Action::EditLayer,
		Description::Common{ &CommonStrings::getActionEditInstrumentLayer } );
	insertActionInfo(
		Shortcuts::Action::LayerMuteToggle,
		Description::Common{ &CommonStrings::getActionToggleLayerMute } );
	insertActionInfo(
		Shortcuts::Action::LayerSoloToggle,
		Description::Common{ &CommonStrings::getActionToggleLayerSolo } );
	insertActionInfo(
		Shortcuts::Action::LayerGainIncrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerGain,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::LayerGainDecrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerGain,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::LayerPitchCoarseIncrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerPitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::LayerPitchCoarseDecrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerPitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::LayerPitchFineIncrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerPitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::LayerPitchFineDecrease,
		Description::Stepped{ &CommonStrings::getActionSetLayerPitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPitchCoarseIncrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentPitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPitchCoarseDecrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentPitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchCoarseLabel } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPitchFineIncrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentPitch,
							  Description::Direction::Increase,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::InstrumentPitchFineDecrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentPitch,
							  Description::Direction::Decrease,
							  &CommonStrings::getPitchFineLabel } );
	insertActionInfo(
		Shortcuts::Action::InstrumentRandomPitchIncrease,
		Description::Stepped{ &CommonStrings::getActionSetRandomPitch,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentRandomPitchDecrease,
		Description::Stepped{ &CommonStrings::getActionSetRandomPitch,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentFilterToggle,
		Description::Common{ &CommonStrings::getActionToggleFilter } );
	insertActionInfo(
		Shortcuts::Action::InstrumentFilterCutoffIncrease,
		Description::Stepped{ &CommonStrings::getActionSetFilterCutoff,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentFilterCutoffDecrease,
		Description::Stepped{ &CommonStrings::getActionSetFilterCutoff,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentFilterResonanceIncrease,
		Description::Stepped{ &CommonStrings::getActionSetFilterResonance,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentFilterResonanceDecrease,
		Description::Stepped{ &CommonStrings::getActionSetFilterResonance,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentAttackIncrease,
		Description::Stepped{ &CommonStrings::getActionSetAttack,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentAttackDecrease,
		Description::Stepped{ &CommonStrings::getActionSetAttack,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentDecayIncrease,
		Description::Stepped{ &CommonStrings::getActionSetDecay,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentDecayDecrease,
		Description::Stepped{ &CommonStrings::getActionSetDecay,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentSustainIncrease,
		Description::Stepped{ &CommonStrings::getActionSetSustain,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentSustainDecrease,
		Description::Stepped{ &CommonStrings::getActionSetSustain,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentReleaseIncrease,
		Description::Stepped{ &CommonStrings::getActionSetRelease,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentReleaseDecrease,
		Description::Stepped{ &CommonStrings::getActionSetRelease,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentGainIncrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentGain,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentGainDecrease,
		Description::Stepped{ &CommonStrings::getActionSetInstrumentGain,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMuteGroupIncrease,
		Description::Stepped{ &CommonStrings::getActionSetMuteGroup,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMuteGroupDecrease,
		Description::Stepped{ &CommonStrings::getActionSetMuteGroup,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentStopNoteToggle,
		Description::Common{ &CommonStrings::getActionToggleStopNotes } );
	insertActionInfo(
		Shortcuts::Action::InstrumentApplyVelocityToggle,
		Description::Common{ &CommonStrings::getActionToggleApplyVelocity } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMidiOutChannelIncrease,
		Description::Stepped{ &CommonStrings::getActionSetMidiOutChannel,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMidiOutChannelDecrease,
		Description::Stepped{ &CommonStrings::getActionSetMidiOutChannel,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMidiOutNoteIncrease,
		Description::Stepped{ &CommonStrings::getActionSetMidiOutNote,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentMidiOutNoteDecrease,
		Description::Stepped{ &CommonStrings::getActionSetMidiOutNote,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatGroupIncrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatGroup,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatGroupDecrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatGroup,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatMinRangeIncrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatMinRange,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatMinRangeDecrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatMinRange,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatMaxRangeIncrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatMaxRange,
							  Description::Direction::Increase } );
	insertActionInfo(
		Shortcuts::Action::InstrumentHihatMaxRangeDecrease,
		Description::Stepped{ &CommonStrings::getActionSetHihatMaxRange,
							  Description::Direction::Decrease } );
	insertActionInfo(
		Shortcuts::Action::CutNotesInRowAllPatterns,
		Description::Composed{ &CommonStrings::getActionEditAllPatterns,
							   &CommonStrings::getActionCutAllNotes } );
	insertActionInfo(
		Shortcuts::Action::CopyNotesInRowAllPatterns,
		Description::Composed{ &CommonStrings::getActionEditAllPatterns,
							   &CommonStrings::getActionCopyNotes } );
	insertActionInfo(
		Shortcuts::Action::PasteNotesInRowAllPatterns,
		Description::Composed{ &CommonStrings::getActionEditAllPatterns,
							   &CommonStrings::getActionPasteAllNotes } );
	insertActionInfo(
		Shortcuts::Action::ClearNotesInRowAllPatterns,
		Description::Composed{ &CommonStrings::getActionEditAllPatterns,
							   &CommonStrings::getActionClearAllNotes } );

	// Actions offered by more than one GUI element.
	addExtraCategories( Action::NewPattern, { Category::SongEditor } );
	for ( const auto action :
		  { Action::ShowPlaylist, Action::ShowDirector, Action::ShowMixer,
			Action::ShowRack, Action::ShowAutomation, Action::ShowPlaybackTrack,
			Action::ShowPreferencesDialog, Action::ShowMidiControlDialog } ) {
		addExtraCategories( action, { Category::MainToolBar } );
	}
	for ( const auto action :
		  { Action::ImportDrumkit, Action::ImportOnlineDrumkit,
			Action::ImportOnlinePattern } ) {
		addExtraCategories( action, { Category::SoundLibrary } );
	}
	addExtraCategories(
		Action::PlayPauseToggleAtCursor, { Category::PatternEditor }
	);
	addExtraCategories( Action::SelectInstrument, { Category::Mixer } );
	addExtraCategories( Action::StripFilterCutoff, { Category::Mixer } );
	// Also offered by the sidebar of the pattern editor.
	for ( const auto action :
		  { Action::InstrumentMuteToggle, Action::InstrumentSoloToggle } ) {
		addExtraCategories( action, { Category::PatternEditor } );
	}
	// Move the selection between the strips.
	for ( const auto action :
		  { Action::SelectNextInstrumentRow,
			Action::SelectPreviousInstrumentRow } ) {
		addExtraCategories( action, { Category::Mixer } );
	}
}

QString Shortcuts::categoryToQString( const Category& category,
									  const CommonStrings& commonStrings ) {
	const char* sLegacy = nullptr;

	switch ( category ) {
	case Category::None:
		return QString();
	case Category::MainMenu:
		sLegacy = QT_TRANSLATE_NOOP( "Shortcuts", "Main Window" );
		break;
	case Category::VirtualKeyboard:
		sLegacy = QT_TRANSLATE_NOOP( "Shortcuts", "Virtual Keyboard" );
		break;
	case Category::PlaylistEditor:
		sLegacy = QT_TRANSLATE_NOOP( "Shortcuts", "PlaylistEditor" );
		break;
	case Category::PatternEditor:
		return commonStrings.getPatternEditorName();
	case Category::SongEditor:
		return commonStrings.getSongEditorName();
	case Category::ComponentEditor:
		return commonStrings.getComponentEditorName();
	case Category::InstrumentEditor:
		return commonStrings.getInstrumentEditorName();
	case Category::MainToolBar:
		return commonStrings.getMainToolBarName();
	case Category::Mixer:
		return commonStrings.getMixerTab();
	case Category::SoundLibrary:
		return commonStrings.getSoundLibraryName();
	case Category::SampleEditor:
		return commonStrings.getSampleEditorName();
	case Category::All:
		sLegacy = QT_TRANSLATE_NOOP( "Shortcuts", "All Categories" );
		break;
	}

	if ( sLegacy == nullptr ) {
		return QString();
	}
	return QCoreApplication::translate( "Shortcuts", sLegacy );
}

QString Shortcuts::categoriesToQString(
	const ActionInfo& info,
	const CommonStrings& commonStrings
)
{
	if ( info.homeCategory == Category::None ) {
		return QString();
	}
	QStringList labels{ categoryToQString( info.homeCategory, commonStrings ) };
	for ( const auto category : info.extraCategories ) {
		labels << categoryToQString( category, commonStrings );
	}
	return labels.join( ", " );
}

void Shortcuts::insertShortcut( Qt::Key key, const Action& action ) {
	insertShortcut( KeySequence( int( key ) ), action );
}

void Shortcuts::insertShortcut( Qt::KeyboardModifier modifier, Qt::Key key,
								const Action& action ) {
	insertShortcut( KeySequence( int( modifier ) | int( key ) ), action );
}

void Shortcuts::insertShortcut( Qt::KeyboardModifier modifier1,
								Qt::KeyboardModifier modifier2, Qt::Key key,
								const Action& action ) {
	insertShortcut(
		KeySequence( int( modifier1 ) | int( modifier2 ) | int( key ) ),
		action );
}

void Shortcuts::insertShortcut( Qt::KeyboardModifier modifier1,
								Qt::KeyboardModifier modifier2,
								Qt::KeyboardModifier modifier3, Qt::Key key,
								const Action& action ) {
	insertShortcut( KeySequence( int( modifier1 ) | int( modifier2 ) |
								  int( modifier3 ) | int( key ) ),
					action );
}

void Shortcuts::insertShortcut( const KeySequence& keySequence,
								const Action& action ) {
	auto it = m_actionsMap.find( keySequence );
	if ( it != m_actionsMap.end() ) {
		// Key found

		bool bAlreadyContained = false;
		for ( const auto& aactionContained : it->second ) {
			if ( aactionContained == action ) {
				bAlreadyContained = true;
				break;
			}
		}

		if ( ! bAlreadyContained ) {
			it->second.push_back( action );
		}
	}
	else {
		std::vector<Action> v;
		v.push_back( action );
		m_actionsMap[ keySequence ] = v;
	}
}

void Shortcuts::insertActionInfo( const Action& action,
								  const Description& description ) {
	const auto category = categoryOf( action );
	if ( category == Category::None ) {
		ERRORLOG( QString( "Action [%1] is outside of all category blocks" )
					  .arg( static_cast<int>( action ) ) );
		return;
	}
	m_actionInfoMap[ action ] = { category, {}, description };
}

void Shortcuts::addExtraCategories(
	const Action& action,
	const std::vector<Category>& extraCategories
)
{
	auto it = m_actionInfoMap.find( action );
	if ( it == m_actionInfoMap.end() ) {
		ERRORLOG( QString( "Action [%1] has no info yet" )
					  .arg( static_cast<int>( action ) ) );
		return;
	}
	auto& info = it->second;
	for ( const auto category : extraCategories ) {
		if ( category == Category::None || category == Category::All ||
			 info.hasCategory( category ) ) {
			ERRORLOG( QString( "Invalid extra category [%1] for action [%2]" )
						  .arg( static_cast<int>( category ) )
						  .arg( static_cast<int>( action ) ) );
			continue;
		}
		info.extraCategories.push_back( category );
	}
}

bool Shortcuts::ActionInfo::hasCategory( const Category& category ) const
{
	if ( category == Category::None ) {
		return false;
	}
	return homeCategory == category ||
		   std::find(
			   extraCategories.begin(), extraCategories.end(), category
		   ) != extraCategories.end();
}

void Shortcuts::insertActionInfo( const Action& action, const char* sLegacy ) {
	insertActionInfo( action, Description( Description::Legacy{ sLegacy } ) );
}

void Shortcuts::insertActionInfo( const Action& action, const char* sLegacy,
								  const std::vector<Argument>& arguments ) {
	insertActionInfo( action, sLegacy );
	auto it = m_actionInfoMap.find( action );
	if ( it != m_actionInfoMap.end() ) {
		it->second.arguments = arguments;
	}
}

QString Shortcuts::toQString( const QString& sPrefix, bool bShort ) const {

	QString s = Base::sPrintIndention;
	QString sOutput;
	if ( ! bShort ) {
		sOutput = QString( "%1[Shortcuts]\n" ).arg( sPrefix )
			.append( QString( "%1%2m_actionInfoMap: \n" ).arg( sPrefix ).arg( s ) );
		for ( const auto& it : m_actionInfoMap ) {
			sOutput.append( QString( "%1%2%2Action: %3 : [category: %4]\n" )
							.arg( sPrefix ).arg( s )
							.arg( static_cast<int>(it.first) )
							.arg( static_cast<int>(it.second.homeCategory) ) );
		}
		sOutput.append( QString( "%1%2m_actionsMap: \n" ).arg( sPrefix ).arg( s ) );
		for ( const auto& it : m_actionsMap ) {
		sOutput.append( QString( "%1%2%2KeySequence: %3 : [" )
						.arg( sPrefix ).arg( s )
						.arg( it.first.toPortableText() ) );
			for ( const auto& aaction : it.second ) {
				sOutput.append( QString( ", Action: %1" )
								.arg( static_cast<int>(aaction ) ) );
			}
			sOutput.append( "]\n" );
		}
	}
	else {
		sOutput = QString( "[Shortcuts]" )
			.append( QString( " m_actionInfoMap: [" ) );
		for ( const auto& it : m_actionInfoMap ) {
			sOutput.append( QString( " , Action: %1 : [category: %2]" )
							.arg( static_cast<int>(it.first) )
							.arg( static_cast<int>(it.second.homeCategory) ) );
		}
		sOutput.append( QString( "], m_actionsMap: [" ) );
		for ( const auto& it : m_actionsMap ) {
			sOutput.append( QString( ", KeySequence: %1 : [" )
							.arg( it.first.toPortableText() ) );
			for ( const auto& aaction : it.second ) {
				sOutput.append( QString( ", Action: %1" )
								.arg( static_cast<int>(aaction ) ) );
			}
			sOutput.append( "]" );
		}
		sOutput.append( "]" );
	}

	return std::move( sOutput );
}

};
