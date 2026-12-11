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

#include "MainForm.h"
#include "DialogProvider.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/EventQueue.h>
#include <core/Helpers/Filesystem.h>
#include <core/Helpers/H2Project.h>
#include <core/H2Exception.h>
#include <core/Hydrogen.h>
#include <core/Lilipond/Lilypond.h>
#include <core/Midi/MidiAction.h>
#include <core/Midi/MidiActionManager.h>
#include <core/Midi/MidiMessage.h>
#include <core/Midi/SMF.h>
#include <core/OscServer.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>
#include <core/Timeline.h>
#include <core/Version.h>

#include "AboutDialog.h"
#include "AudioEngineInfoForm.h"
#include <core/CommonStrings.h>
#include "Director.h"
#include "DrumkitPropertiesDialog.h"
#include "ExportMidiDialog.h"
#include "ExportSongDialog.h"
#include "HydrogenApp.h"
#include "MainToolBar/MainToolBar.h"
#include "Mixer/Mixer.h"
#include "OnlineImportDialog/OnlineImportDialog.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PatternPropertiesDialog.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/DrumkitOpenDialog.h"
#include "Skin.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongPropertiesDialog.h"
#include "UndoActions.h"
#include "Widgets/FileDialog.h"
#include "Widgets/InfoBar.h"
#include "Widgets/InputCaptureDialog.h"

#include <QtGui>
#include <QtWidgets>
#ifndef H2CORE_HAVE_QT6
  #include <QTextCodec>
#endif

#ifndef WIN32
#include <sys/time.h>
#include <sys/socket.h>
#endif

#include <memory>
#include <cassert>

using namespace H2Core;

int MainForm::sigusr1Fd[2];

MainForm::MainForm( QApplication * pQApplication, const QString& sSongFileName,
					const QString& sPlaylistFileName )
	: QMainWindow( nullptr )
	, m_sPreviousAutoSaveSongFile( "" )
	, m_bUnsavedChangesHandled( false )
{
	const auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = HydrogenApp::pHydrogen();

	setObjectName( "MainForm" );

#ifndef WIN32
	if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sigusr1Fd)) {
		qFatal("Couldn't create HUP socketpair");
	}
	snUsr1 = new QSocketNotifier(sigusr1Fd[1], QSocketNotifier::Read, this);
	connect(snUsr1, SIGNAL(activated(int)), this, SLOT( handleSigUsr1() ));
#endif

	m_pQApp = pQApplication;

	m_pQApp->processEvents();

	/////////// Load song and playlist
	auto openFile = [=]( const Filesystem::Artifact& type, const QString& sPath,
						 const QString& sLastPath ) {
		bool bRet = false;
		if ( sPath.isEmpty() ) {
			bRet = HydrogenApp::openFile( type, sLastPath );
		}
		else if ( ! sPath.isEmpty() ) {
			bRet = HydrogenApp::openFile( type, sPath );
		}
		return bRet;
	};

	if ( ! HydrogenApp::isConnectViaIpcMode() ) {
		// When using the Non Session Management system, the new Song
		// will be loaded by the NSM client singleton itself and not
		// by the MainForm. The latter will just access the already
		// loaded Song.
		if ( !pHydrogen->isUnderSessionManagement() ) {
			bool bOk;
			const auto sLastSongPath = pPref->getLastSongPath();
			if ( ( !sSongFileName.isEmpty() &&
				   sSongFileName.endsWith( Filesystem::sProjectSuffix ) ) ||
				 ( sSongFileName.isEmpty() &&
				   sLastSongPath.endsWith( Filesystem::sProjectSuffix ) ) ) {
				bOk = openFile(
					Filesystem::Artifact::Project, sSongFileName,
					pPref->getLastSongPath()
				);
			}
			else {
				bOk = openFile(
					Filesystem::Artifact::Song, sSongFileName,
					pPref->getLastSongPath()
				);
			}

			if ( !bOk ) {
				// Fall back to an empty song.
				HydrogenApp::openSong(
					H2Core::Song::getEmptySong( HydrogenApp::pHydrogen() )
				);
			}
		}

		// We need no fallback for the playlist as a new one corresponds to an
		// empty one.
		openFile(
			Filesystem::Artifact::Playlist, sPlaylistFileName,
			pPref->getLastPlaylistPath()
		);
	}
	else {
		// When connecting to a headless version of Hydrogen our (GUI) state is
		// not authoritative but the one hold by the engine. We have to refetch
		// everything to ensure we hold a valid representation within the
		// mirror. The actual sync is performed after the HydrogenApp has been
		// constructed (see below).
	}

	QFont font( pPref->getFontTheme()->m_sApplicationFontFamily,
			   getPointSize( pPref->getFontTheme()->m_fontSize ) );
	setFont( font );
	m_pQApp->setFont( font );

	// Setup undo stack
	auto pUndoStack = new QUndoStack( this );

	h2app = new HydrogenApp( this, pUndoStack );

	showDevelWarning();
	h2app->addEventListener( this );
	createMenuBar();
	// The menu bar will be created anew each time the shortcuts are altered in
	// the Preferences. But we need to wire the corresponding actions only once
	// or they are triggered each 1 + N times the number of shortcut changes.
	connect( pUndoStack, &QUndoStack::canUndoChanged,
			 []( bool bCanUndo ) {
				 auto pUndoAction =
					 HydrogenApp::get_instance()->getMainForm()->m_pUndoAction;
				 if ( pUndoAction != nullptr ) {
					 pUndoAction->setEnabled( bCanUndo );
				 }
			 } );
	connect( pUndoStack, &QUndoStack::canRedoChanged,
			 []( bool bCanRedo ) {
				 auto pRedoAction =
					 HydrogenApp::get_instance()->getMainForm()->m_pRedoAction;
				 if ( pRedoAction != nullptr ) {
					 pRedoAction->setEnabled( bCanRedo );
				 }
			 } );

	checkMidiSetup();
	checkMissingSamples();
	checkNecessaryDirectories();

	h2app->showStatusBarMessage( tr("Hydrogen Ready.") );

	// we need to do all this to support the keyboard playing
	// for all the window modes
	h2app->getMixer()->installEventFilter (this);
	h2app->getPatternEditorPanel()->installEventFilter (this);
	h2app->getSongEditorPanel()->installEventFilter (this);
	h2app->getMainToolBar()->installEventFilter(this);
	h2app->getRack()->installEventFilter(this);
	h2app->getAudioEngineInfoForm()->installEventFilter(this);
	h2app->getDirector()->installEventFilter(this);
	installEventFilter( this );

	connect( &m_AutosaveTimer, SIGNAL(timeout()), this, SLOT(onAutoSaveTimer()));
	startAutosaveTimer();

	//playlist display timer
	QTimer *playlistDisplayTimer = new QTimer(this);
	connect( playlistDisplayTimer, SIGNAL( timeout() ), this, SLOT( onPlaylistDisplayTimer() ) );
	playlistDisplayTimer->start(30000);	// update player control at
	// ~ playlist display timer

	auto pCommonStrings = h2app->getCommonStrings();

	m_pUndoView = new QUndoView( pUndoStack );
	m_pUndoView->setWindowTitle( QString( "Hydrogen - %1" )
								 .arg( pCommonStrings->getUndoHistoryTitle() ) );

	// Check whether the audio driver could be loaded based on the content of
	// the config file (ADR 0029). When connected via IPC, the engine (and its
	// audio driver) live in the headless engine process; the editor only
	// mirrors it through a passive driver that never "runs", so this warning
	// does not apply — and as a *modal* dialog it would block the editor's
	// startup forever (headless, no user to dismiss it), so the window never
	// appears.
	if ( ! HydrogenApp::isConnectViaIpcMode() &&
		 ! HydrogenApp::pHydrogen()->isUnderPluginHost() &&
		 ! HydrogenApp::pEngine()->getAudioDriverInfo().isRunning ) {
		DialogProvider::warning(
			this, "Hydrogen",
			QString( "%1 [%2]\n%3" )
				.arg( pCommonStrings->getAudioDriverStartError() )
				.arg( Preferences::audioDriverToQString( pPref->m_audioDriver )
				)
				.arg( pCommonStrings->getAudioDriverErrorHint() )
		);
	}
}

MainForm::~MainForm()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->getAudioEngine()->getState() ==
		 H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}
	
	hide();

	delete m_pUndoView;

	if (h2app != nullptr) {
		delete h2app;
		h2app = nullptr;
	}

}

void MainForm::updateMenuBar() {
	auto pHydrogenApp = HydrogenApp::get_instance();

	m_pViewMixerAction->setChecked( pHydrogenApp->getMixer()->isVisible() );
	m_pViewRackAction->setChecked(
		pHydrogenApp->getRack()->isVisible() );
}

void MainForm::updateAutomationPathVisibility() {
	m_pViewAutomationPathAction->setChecked(
		HydrogenApp::get_instance()->getSongEditorPanel()
		->getAutomationPathView()->isVisible() );
}

///
/// Create the menubar
///
void MainForm::createMenuBar()
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pShortcuts = pPref->getShortcuts();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	// menubar
	QMenuBar *pMenubar = new QMenuBar( this );
	pMenubar->setObjectName( "MainMenu" );

	// FILE menu
	m_pFileMenu = pMenubar->addMenu( tr( "Pro&ject" ) );

	// Then under session management a couple of options will be named
	// differently and some must be even omitted. 
	const bool bUnderSessionManagement =
		HydrogenApp::pEngine()->isUnderSessionManagement();
	
	QString sLabelNew, sLabelOpen, sLabelOpenRecent, sLabelSaveAs, sLabelOpenDemo;
	
	if ( bUnderSessionManagement ) {
		/*: When Hydrogen is under session management the path the
		song is stored to can not be changed by the user. This option
		allows to replace the current song with an empty one.*/
		sLabelNew = tr( "Replace With &New Song" );
		/*: When Hydrogen is under session management the path the
		song is stored to can not be changed by the user. This option
		allows to replace the current song with one chosen by the
		user via a file browser widget.*/
		sLabelOpen = tr( "Imp&ort Into Session" );
		/*: When Hydrogen is under session management the path the
		song is stored to can not be changed by the user. This option
		allows to replace the current song with one chosen recently
		used by the user.*/
		sLabelOpenRecent = tr( "Import &Recent Into Session" );
		sLabelOpenDemo = tr( "Import &Demo Into Session" );
		/*: When Hydrogen is under session management the path the
		song is stored to can not be changed by the user. This option
		allows the user store the current song in a .h2song anywhere
		on her system. The filepath of the current song won't be
		altered.*/
		sLabelSaveAs = tr( "Export From Session &As..." );
	}
	else {
		sLabelNew = tr( "&New" );
		sLabelOpen = tr( "&Open" );
		sLabelOpenRecent = tr( "Open &Recent" );
		sLabelSaveAs = tr( "Save &As..." );
		sLabelOpenDemo = tr( "Open &Demo" );
	}
	
	auto pActionFileNew = m_pFileMenu->addAction(
		sLabelNew, this, SLOT( action_file_new() ) );
	pActionFileNew->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::NewSong ) ) );

	auto pActionOpenSong = m_pFileMenu->addAction(
		sLabelOpen, this, SLOT( action_file_open() ) );
	pActionOpenSong->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenSong ) ) );
	auto pActionOpenDemoSong = m_pFileMenu->addAction(
		sLabelOpenDemo, this, SLOT( action_file_openDemo() ) );
	pActionOpenDemoSong->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenDemoSong ) ) );
	m_pRecentFilesMenu = m_pFileMenu->addMenu( sLabelOpenRecent );

	m_pFileMenu->addSeparator();				// -----

	auto pActionSongProperties = m_pFileMenu->addAction(
		tr( "Song Properties" ), this, SLOT( action_file_songProperties() ) );
	pActionSongProperties->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::EditSongProperties ) ) );

	auto pActionSongSave = m_pFileMenu->addAction(
		tr( "&Save" ), this, SLOT( action_file_save() ) );
	pActionSongSave->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveSong ) ) );
	auto pActionSongSaveAs = m_pFileMenu->addAction(
		sLabelSaveAs, this, SLOT( action_file_save_as() ) );
	pActionSongSaveAs->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveAsSong ) ) );
	
	m_pFileMenu->addSeparator();				// -----

	auto pActionExportMidi = m_pFileMenu->addAction(
		tr( "Export &MIDI File" ), this, SLOT( action_file_export_midi() ) );
	pActionExportMidi->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ExportMIDI ) ) );
	auto pActionExportSong = m_pFileMenu->addAction(
		tr( "&Export Song" ), this, SLOT( action_file_export() ) );
	pActionExportSong->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ExportSong ) ) );
	auto pActionExportProject = m_pFileMenu->addAction(
		pCommonStrings->getExportProject(), this, SLOT( action_file_export_project() ) );
	pActionExportProject->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ExportProject ) ) );
	auto pActionExportLilyPond = m_pFileMenu->addAction(
		tr( "Export &LilyPond File" ), this, SLOT( action_file_export_lilypond() ) );
	pActionExportLilyPond->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ExportLilyPond ) ) );


#ifndef Q_OS_MACX
	m_pFileMenu->addSeparator();				// -----

	auto pActionQuit = m_pFileMenu->addAction(
		tr("&Quit"), this, SLOT( action_file_exit() ) );
	pActionQuit->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::Quit ) ) );
#endif

	updateRecentUsedSongList();
	connect( m_pRecentFilesMenu, SIGNAL( triggered(QAction*) ), this,
			 SLOT( action_file_open_recent(QAction*) ) );
	// ~ FILE menu

	// Undo menu
	m_pUndoMenu = pMenubar->addMenu( pCommonStrings->getUndoMenuUndo() );
	m_pUndoAction = m_pUndoMenu->addAction(
		pCommonStrings->getUndoMenuUndo(), this, SLOT( action_undo() ) );
	m_pUndoAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::Undo ) ) );
	m_pUndoAction->setEnabled( h2app->m_pUndoStack->canUndo() );
	m_pRedoAction = m_pUndoMenu->addAction(
		pCommonStrings->getUndoMenuRedo(), this, SLOT( action_redo() ) );
	m_pRedoAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::Redo ) ) );
	m_pRedoAction->setEnabled( h2app->m_pUndoStack->canRedo() );

	auto pActionUndoHistory = m_pUndoMenu->addAction(
		pCommonStrings->getUndoMenuHistory(), this, SLOT( openUndoStack() ) );
	pActionUndoHistory->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowUndoHistory ) ) );

	// Pattern menu
	m_pPatternMenu = pMenubar->addMenu( tr( "Pa&ttern" ) );
	auto pActionPatternNew = m_pPatternMenu->addAction(
		tr( "&New" ), this, SLOT( action_pattern_new() ) );
	// pActionPatternNew->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::NewPattern ) ) );

	auto pActionPatternOpen = m_pPatternMenu->addAction(
		tr( "&Open" ), this, SLOT( action_pattern_open() ) );
	// pActionPatternOpen->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenPattern ) ) );

	m_pPatternMenu->addSeparator();				// -----

	m_pPatternPropertiesAction = m_pPatternMenu->addAction(
		tr( "&Properties" ), this, SLOT( action_pattern_properties() ) );
	// pActionPatternProperties->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::EditPatternProperties ) ) );
	m_pSavePatternAction = m_pPatternMenu->addAction(
		tr( "&Save" ), this, SLOT( action_pattern_save() ) );
	// pActionPatternSave->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SavePatternToSoundLibrary ) ) );

	m_pSavePatternAsAction = m_pPatternMenu->addAction(
		sLabelSaveAs, this, SLOT( action_pattern_save_as() ) );
	// pActionPatternSaveAs->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveAsPattern ) ) );

	m_pPatternMenu->addSeparator();				// -----

	m_pDuplicatePatternAction = m_pPatternMenu->addAction(
		tr( "&Duplicate" ), this, SLOT( action_pattern_duplicate() ) );
	// pActionDuplicatePattern->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::DuplicatePattern ) ) );

	m_pPatternMenu->addSeparator();				// -----

	m_pPatternMenu->addAction(
		tr( "On&line Import" ), this, SLOT( action_pattern_onlineImport() ) );

	// DRUMKITS MENU
	m_pDrumkitMenu = pMenubar->addMenu( tr( "Drum&kit" ) );
	auto pActionDrumkitNew = m_pDrumkitMenu->addAction(
		tr( "&New" ), this, SLOT( action_drumkit_new() ) );
	pActionDrumkitNew->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::NewDrumkit ) ) );

	auto pActionDrumkitOpen = m_pDrumkitMenu->addAction(
		tr( "&Open" ), this, SLOT( action_drumkit_open() ) );
	pActionDrumkitOpen->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenDrumkit ) ) );

	m_pDrumkitMenu->addSeparator();				// -----

	auto pActionDrumkitProperties = m_pDrumkitMenu->addAction(
		tr( "&Properties" ), this, SLOT( action_drumkit_properties() ) );
	pActionDrumkitProperties->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::EditDrumkitProperties ) ) );

	auto pActionDrumkitSave = m_pDrumkitMenu->addAction(
		tr( "&Save" ), this, SLOT( action_drumkit_save() ) );
	// pActionDrumkitSave->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveDrumkitToSoundLibrary ) ) );

	auto pActionDrumkitSaveAs = m_pDrumkitMenu->addAction(
		sLabelSaveAs, this, SLOT( action_drumkit_save_as() ) );
	// pActionDrumkitSaveAs->setShortcut(
	// 	Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveDrumkitToSoundLibrary ) ) );

	if ( bUnderSessionManagement ) {
		auto pActionDrumkitSaveSession = m_pDrumkitMenu->addAction(
			tr( "Save &To Session" ), this,
			SLOT( action_drumkit_save_to_session() ) );
		pActionDrumkitSaveSession->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::SaveDrumkitToSession ) ) );
	}

	m_pDrumkitMenu->addSeparator();				// -----

	auto pActionDrumkitExport = m_pDrumkitMenu->addAction(
		tr( "&Export" ), this, SLOT( action_drumkit_export() ) );
	pActionDrumkitExport->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ExportDrumkit ) ) );
	auto pActionDrumkitImport = m_pDrumkitMenu->addAction(
		tr( "&Import" ), this, SLOT( action_drumkit_import() ) );
	pActionDrumkitImport->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ImportDrumkit ) ) );
	auto pActionDrumkitOnlineImport = m_pDrumkitMenu->addAction(
		tr( "On&line Import" ), this, SLOT( action_drumkit_onlineImport() ) );
	pActionDrumkitOnlineImport->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ImportOnlineDrumkit ) ) );

	// VIEW MENU
	m_pViewMenu = pMenubar->addMenu( tr( "&View" ) );

	m_pViewPlaylistEditorAction = m_pViewMenu->addAction(
		tr("Play&list Editor"), this, SLOT( action_window_showPlaylistEditor() ) );
		m_pViewPlaylistEditorAction->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowPlaylist ) ) );
	m_pViewPlaylistEditorAction->setCheckable( true );
	m_pViewDirectorAction = m_pViewMenu->addAction(
		tr("&Director"), this, SLOT( action_window_show_DirectorWidget() ) );
	m_pViewDirectorAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowDirector ) ) );
	m_pViewDirectorAction->setCheckable( true );

	m_pFileMenu->addSeparator();
	m_pViewMixerAction = m_pViewMenu->addAction(
		tr("&Mixer"), this, SLOT( action_window_showMixer() ) );
	m_pViewMixerAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowMixer ) ) );
	m_pViewMixerAction->setCheckable( true );
	m_pViewMixerAction->setChecked( pPref->getMixerProperties().visible );

	m_pViewRackAction = m_pViewMenu->addAction(
		tr("&Rack"), this, SLOT( action_window_showRack() ) );
	m_pViewRackAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowRack ) ) );
	m_pViewRackAction->setCheckable( true );
	m_pViewRackAction->setChecked(
		pPref->getRackProperties().visible );

	m_pViewAutomationPathAction = m_pViewMenu->addAction(
		tr("&Automation Path"), this, SLOT( action_window_showAutomationArea() ) );
	m_pViewAutomationPathAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowAutomation ) ) );
	m_pViewAutomationPathAction->setCheckable( true );
	if ( pPref->getShowAutomationArea() ){
		m_pViewAutomationPathAction->setChecked(true);	
	} else {
		m_pViewAutomationPathAction->setChecked(false);
	}

	m_pViewPlaybackTrackAction = m_pViewMenu->addAction(
		tr("&Playback Track"), this, SLOT( action_window_showPlaybackTrack() ) );
	m_pViewPlaybackTrackAction->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowPlaybackTrack ) ) );
	m_pViewPlaybackTrackAction->setCheckable( true );
    m_pViewPlaybackTrackAction->setChecked( pPref->getShowPlaybackTrack() );

	m_pViewMenu->addSeparator();				// -----

	auto pActionFullScreen = m_pViewMenu->addAction(
		tr("&Full screen"), this, SLOT( action_window_toggleFullscreen() ) );
	pActionFullScreen->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowFullscreen ) ) );


	// Options menu
	m_pOptionsMenu = pMenubar->addMenu( tr( "&Options" ));

	auto pActionMidiControlDialog =
		m_pOptionsMenu->addAction( pCommonStrings->getMidiControl() );
	connect( pActionMidiControlDialog, &QAction::triggered, []() {
		HydrogenApp::get_instance()->getMainToolBar()
			->setMidiControlDialogVisible( true );
	} );
	auto pActionPreferences = m_pOptionsMenu->addAction(
		tr("&Preferences"), this, SLOT( showPreferencesDialog() ) );
	pActionPreferences->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowPreferencesDialog ) ) );

	// ~ Tools menu


	Logger *pLogger = Logger::get_instance();
	if ( pLogger->bit_mask() >= 1 ) {
		// DEBUG menu
		m_pDebugMenu = pMenubar->addMenu( tr("De&bug") );
		auto pActionEngineInfo = m_pDebugMenu->addAction(
			tr( "Show &Audio Engine Info" ), this,
			SLOT( action_debug_showAudioEngineInfo() ) );
		pActionEngineInfo->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowAudioEngineInfo ) ) );
		auto pActionFilesystemInfo = m_pDebugMenu->addAction(
			tr( "Show &Filesystem Info" ), this,
			SLOT( action_debug_showFilesystemInfo() ) );
		pActionFilesystemInfo->setShortcut(
				Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowFilesystemInfo ) ) );
		
		m_pLogLevelMenu = m_pDebugMenu->addMenu( tr( "&Log Level" ) );		
		auto pActionDebugLevelNone = m_pLogLevelMenu->addAction(
			tr( "&None" ), this, SLOT( action_debug_logLevel_none() ) );
		pActionDebugLevelNone->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::LogLevelNone ) ) );
		auto pActionDebugLevelError = m_pLogLevelMenu->addAction(
			tr( "&Error" ), this, SLOT( action_debug_logLevel_error() ) );
		pActionDebugLevelError->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::LogLevelError ) ) );
		auto pActionDebugLevelWarning = m_pLogLevelMenu->addAction(
			tr( "&Warning" ), this, SLOT( action_debug_logLevel_warn() ) );
		pActionDebugLevelWarning->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::LogLevelWarning ) ) );
		auto pActionDebugLevelInfo = m_pLogLevelMenu->addAction(
			tr( "&Info" ), this, SLOT( action_debug_logLevel_info() ) );
		pActionDebugLevelInfo->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::LogLevelInfo ) ) );
		auto pActionDebugLevelDebug = m_pLogLevelMenu->addAction(
			tr( "&Debug" ), this, SLOT( action_debug_logLevel_debug() ) );
		pActionDebugLevelDebug->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::LogLevelDebug ) ) );

		auto pActionOpenLogFile = m_pDebugMenu->addAction(
			tr( "&Open Log File" ), this, SLOT( action_debug_openLogfile() ) );
		pActionOpenLogFile->setShortcut(
			Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenLogFile ) ) );
		
		if ( pLogger->bit_mask() == 8 ) { // hydrogen -V8 list object map in console
			auto pActionPrintObjects = m_pDebugMenu->addAction(
				tr( "&Print Objects" ), this, SLOT( action_debug_printObjects() ) );
			pActionPrintObjects->setShortcut(
				Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::DebugPrintObjects ) ) );
		}
		// ~ DEBUG menu
	}

	// INFO menu
	m_pInfoMenu = pMenubar->addMenu( tr( "I&nfo" ) );
	auto pActionUserManual = m_pInfoMenu->addAction(
		tr("User &Manual"), this, SLOT( showUserManual() ) );
	pActionUserManual->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::OpenManual ) ) );
	m_pInfoMenu->addSeparator();
	auto pActionAbout = m_pInfoMenu->addAction(
		tr("&About"), this, SLOT( action_help_about() ) );
	pActionAbout->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowAbout ) ) );
	auto pActionReportBug = m_pInfoMenu->addAction(
		tr("&Report Bug"), this, SLOT( action_report_bug() ) );
	pActionReportBug->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowReportBug ) ) );
	auto pActionDonate = m_pInfoMenu->addAction(
		tr("&Donate"), this, SLOT( action_donate() ) );
	pActionDonate->setShortcut(
		Skin::toQKeySequence( pShortcuts->getKeySequence( Shortcuts::Action::ShowDonate ) ) );
	// ~ INFO menu

	setMenuBar( pMenubar );
}

void MainForm::startAutosaveTimer() {
	int nAutosavesPerHour = HydrogenApp::pPreferences()->m_nAutosavesPerHour;

	if ( nAutosavesPerHour > 360 ) {
		ERRORLOG( QString( "Too many autosaves per hour set [%1]. Using 360 - once a second - instead." )
					  .arg( nAutosavesPerHour ) );
		nAutosavesPerHour = 360;
	}

	// The timer always runs: besides the song/playlist autosave it drives
	// the debounced write-through of preference changes (ADR 0023). With
	// song autosave disabled it keeps ticking at a slow floor for the
	// write-through alone.
	const int nIntervalMs = nAutosavesPerHour > 0
		? static_cast<int>( std::round(
			  60 * 60 * 1000 / static_cast<float>( nAutosavesPerHour ) ) )
		: 60 * 1000;
	m_AutosaveTimer.start( nIntervalMs );
}

void MainForm::action_donate()
{
	QMessageBox donationDialog;
	donationDialog.setText( tr( "Hydrogen is an open source project which is developed by multiple people in their spare time. By making a donation you can say 'thank you' to the involved persons." ) );
	donationDialog.setStandardButtons( QMessageBox::Cancel );
	const auto pDonateButton =
		donationDialog.addButton( tr( "&Donate!" ), QMessageBox::AcceptRole );
		
	DialogProvider::exec( &donationDialog );
	if ( donationDialog.clickedButton() == pDonateButton ) {
		QDesktopServices::openUrl(QUrl::fromEncoded("https://www.paypal.com/cgi-bin/webscr?cmd=_donations&business=sebastian%2emoors%40gmail%2ecom&lc=DE&item_name=Hydrogen%20donation&no_note=0&currency_code=EUR&bn=PP%2dDonationsBF%3abtn_donateCC_LG%2egif%3aNonHostedGuest"));
	}
}

void MainForm::action_file_exit() {
	closeAll();
}

void MainForm::action_file_new()
{
	const bool bUnderSessionManagement = HydrogenApp::pEngine()->isUnderSessionManagement();
	
	Hydrogen * pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->getAudioEngine()->getState() == H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}

	if ( ! HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Song ) ) {
		return;
	}
	
	std::shared_ptr<Song> pSong = Song::getEmptySong( HydrogenApp::pHydrogen() );

	if ( bUnderSessionManagement ) {
		// Just a single click will allow the user to discard the
		// current song and replace it with an empty one with no way
		// of undoing the action. Therefore, a warning popup will
		// check whether the action was intentional.
		QMessageBox confirmationBox;
		confirmationBox.setText( tr( "Replace current song with empty one?" ) );
		confirmationBox.setInformativeText( tr( "You won't be able to undo this action after saving the new song! Please export the current song from the session first in order to keep it." ) );
		confirmationBox.setStandardButtons( QMessageBox::Yes | QMessageBox::No );
		confirmationBox.setDefaultButton( QMessageBox::No );
		
		int confirmationChoice = DialogProvider::exec( &confirmationBox );
		
		if ( confirmationChoice == QMessageBox::No ) {
			return;
		}
	}

	// Since the user explicitly chooses to open an empty song, we do
	// not attempt to recover the autosave file generated while last
	// working on an empty song but, instead, remove the corresponding
	// autosave file in order to start fresh.
	QFileInfo fileInfo( Filesystem::emptyPath( Filesystem::Artifact::Song ) );
	QString sBaseName( fileInfo.completeBaseName() );
	if ( sBaseName.startsWith( "." ) ) {
		sBaseName.remove( 0, 1 );
	}
	QFileInfo autoSaveFile( QString( "%1/.%2.autosave%3" )
							.arg( fileInfo.absoluteDir().absolutePath() )
							.arg( sBaseName ).arg( Filesystem::sSongSuffix ) );
	if ( autoSaveFile.exists() ) {
		Filesystem::rm( autoSaveFile.absoluteFilePath() );
	}
	
	HydrogenApp::openSong( pSong );

	// Ensure we are not removing an autosave file belonging to the previous
	// song.
	m_sPreviousAutoSaveSongFile = "";
}

bool MainForm::action_file_save_as( const QString& sSuggestedPath )
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	auto pPref = HydrogenApp::pPreferences();

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return false;
	}

	bool bKeepMissingSamples = false;
	if ( !songSaveSanityChecks( &bKeepMissingSamples ) ) {
		return false;
	}

	// Used to decide whether the autosave file of a never-saved song has to
	// be cleaned up afterwards.
	const QString sLastPath = pSong->getPath();

	// Deduce the default path upfront instead of pre-seeding it into the
	// song: the dialog receives it as an explicit default and the save
	// command below adopts whatever the user chose. The mirror-local song is
	// never re-pointed behind the engine's back (batch 2t).
	QString sDefaultPath = sSuggestedPath;
	if ( sDefaultPath.isEmpty() ) {
		if ( sLastPath == Filesystem::emptyPath( Filesystem::Artifact::Song ) ||
			 pSong->getBackedByProject() || sLastPath.isEmpty() ) {
			// In case the song is not backed by a .h2song file yet, we default
			// to the file in the last used folder to store songs in (or the
			// user-level song folder after first boot).
			QString sDir = pPref->getLastSaveSongAsDirectory();
			if ( sDir.isEmpty() ) {
				sDir = Filesystem::userSongsDir();
			}
			sDefaultPath = QString( "%1/%2%3" )
							   .arg( sDir )
							   .arg( pSong->getName() )
							   .arg( Filesystem::sSongSuffix );
		}
		else {
			sDefaultPath = sLastPath;
		}
	}

	SongPropertiesDialog dialog(
		this, pSong,
		static_cast<SongPropertiesDialog::Action>(
			SongPropertiesDialog::Action::ModifyViaUndo |
			SongPropertiesDialog::Action::SaveAs
		),
		sDefaultPath
	);
	if ( DialogProvider::exec( &dialog ) != QDialog::Accepted ) {
		return false;
	}

	const QString sNewPath = dialog.getChosenPath();
	const bool bUnderSessionManagement = pHydrogen->isUnderSessionManagement();
	if ( !HydrogenApp::pEngine()->getCoreActionController()->saveSongAs(
			 sNewPath, bKeepMissingSamples,
			 bUnderSessionManagement
				 ? CoreActionController::PathPolicy::Keep
				 : CoreActionController::PathPolicy::Adopt
		 ) ) {
		ERRORLOG( "Unable to save song" );
		return false;
	}
	pPref->setLastSaveSongAsDirectory(
		QFileInfo( sNewPath ).absoluteDir().absolutePath()
	);

#ifdef H2CORE_HAVE_OSC
	// When Hydrogen is under session management, we only copy a
	// backup of the song to a different place but keep working on
	// the original.
	if ( bUnderSessionManagement ) {
		h2app->showStatusBarMessage( tr( "Song exported as: " ) + sNewPath );
	}
	else {
		h2app->showStatusBarMessage(
			tr( "Song saved as: " ) + sNewPath
		);
	}
#else
	h2app->showStatusBarMessage( tr( "Song saved as: " ) + sNewPath );
#endif

	if ( sLastPath == Filesystem::emptyPath( Filesystem::Artifact::Song ) ) {
		// In case we stored the song for the first time, we remove the
		// autosave file corresponding to the empty one. Else, it might be
		// loaded later when clicking "New Song" while not generating a new
		// autosave file.
		const QString sAutoSaveFile = Filesystem::getAutoSavePath(
			Filesystem::Artifact::Song, sLastPath
		);
		if ( Filesystem::fileExists( sAutoSaveFile, true ) ) {
			Filesystem::rm( sAutoSaveFile );
		}
	}

	return true;
}

bool MainForm::action_file_save( bool bTriggerMessage )
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return false;
	}

	// In case the song was not saved yet or is associated with a project, do so
	// via the properties dialog.
	const QString sPath = pSong->getPath();
	if ( sPath.isEmpty() ||
		 sPath == Filesystem::emptyPath( Filesystem::Artifact::Song ) ||
		 pSong->getBackedByProject() ) {
		// The empty song is treated differently in order to allow
		// recovering changes and unsaved sessions. Therefore the
		// users are ask to store a new song using a different file
		// name.
		return action_file_save_as();
	}
	else if ( Filesystem::DetermineContext( pSong->getPath(), HydrogenApp::pHydrogen() ) ==
			  Filesystem::Context::System ) {
		// Although the system-level sound library paths are valid, the user
		// does not have sufficient permission to write to it. Instead, the
		// artifact will be copied to the user-level counterpart. The
		// redirected path is suggested to the save-as dialog instead of
		// being written into the song upfront (batch 2t).
		auto sSuggestedPath = pSong->getPath();
		sSuggestedPath.replace( Filesystem::systemDataPath(), Filesystem::userDataPath() );
		return action_file_save_as( sSuggestedPath );
	}

	bool bKeepMissingSamples = false;
	if ( ! songSaveSanityChecks( &bKeepMissingSamples ) ) {
		return false;
	}

	if ( ! HydrogenApp::pEngine()->getCoreActionController()->saveSong( bKeepMissingSamples ) ) {
		DialogProvider::warning( this, "Hydrogen", tr( "Could not save song." ) );
		return false;
	}

	if ( bTriggerMessage ) {
		h2app->showStatusBarMessage(
			tr( "Song saved into" ) + QString( ": " ) + sPath
		);
	}

	return true;
}

void MainForm::action_help_about() {
	AboutDialog *dialog = new AboutDialog( nullptr );
	DialogProvider::exec( dialog );
}

void MainForm::action_report_bug()
{
	QDesktopServices::openUrl(QString("https://github.com/hydrogen-music/hydrogen/issues"));
}

// Find and open (a translation of) the manual appropriate for the user's preferences and locale
void MainForm::showUserManual()
{
	QString sDocPath = H2Core::Filesystem::systemDocumentationDir();
	QString sPreferredLanguage = HydrogenApp::pPreferences()->getPreferredLanguage();
	QStringList languages;

	if ( !sPreferredLanguage.isNull() ) {
		languages << sPreferredLanguage;
	}
	languages << QLocale::system().uiLanguages()
			  << "en"; // English as fallback

	// Find manual in filesystem
	for ( const QString& sLang : languages ) {
		QStringList sCandidates ( sLang );
		QStringList s = sLang.split('-');
		if ( s.size() != 1 ) {
			sCandidates << s[0];
		}
		for ( const QString& sCandidate : sCandidates ) {
			QString sManualPath = QString( "%1/manual_%2.html" ) .arg( sDocPath ).arg( sCandidate );
			if ( Filesystem::fileExists( sManualPath ) ) {
				QDesktopServices::openUrl( QUrl::fromLocalFile( sManualPath ) );
				return;
			}
		}
	}

	// No manual found, not even the default English one. This must be a broken installation, so let's open
	// the online manual as a sensible fallback option.

	QDesktopServices::openUrl( QString( "http://hydrogen-music.org/documentation/manual/manual_en.html" ) );

}

void MainForm::action_file_open() {
	QString sPath = HydrogenApp::pPreferences()->getLastOpenSongDirectory();
	if ( ! Filesystem::dirReadable( sPath, false ) ){
		sPath = Filesystem::userSongsDir();
	}

	QString sWindowTitle;
	if ( HydrogenApp::pEngine()->isUnderSessionManagement() ) {
		sWindowTitle = tr( "Import song into Session" );
	} else {
		sWindowTitle = tr( "Open song" );
	}

	openSongWithDialog( sWindowTitle, sPath, false );
}

void MainForm::action_file_openDemo()
{
	QString sWindowTitle;
	if ( ! HydrogenApp::pEngine()->isUnderSessionManagement() ) {
		sWindowTitle = tr( "Open Demo Song" );
	} else {
		sWindowTitle = tr( "Import Demo Song into Session" );
	}

	openSongWithDialog( sWindowTitle, Filesystem::demosDir(), true );
}

bool MainForm::prepareSongOpening() {
	
	auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->getAudioEngine()->getState() ==
		 H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}

	return HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Song );
}

void MainForm::openSongWithDialog( const QString& sWindowTitle, const QString& sPath, bool bIsDemo ) {
	// Check for unsaved changes.
	if ( ! prepareSongOpening() ) {
		return;
	}
	
	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	FileDialog fd(this);
	fd.setAcceptMode( QFileDialog::AcceptOpen );
	fd.setFileMode( QFileDialog::ExistingFile );
	fd.setDirectory( sPath );
	fd.setNameFilters(
		QStringList() << Filesystem::sSongFilter
					  << QString( "%1 %2" )
							 .arg( pCommonStrings->getHydrogenProject() )
							 .arg( Filesystem::sProjectFilter )
	);
	fd.setWindowTitle( sWindowTitle );

	QString sFileName;
	if ( DialogProvider::exec( &fd ) == QDialog::Accepted ) {
		if ( ! bIsDemo ) {
			HydrogenApp::pPreferences()->setLastOpenSongDirectory( fd.directory().absolutePath() );
		}
		sFileName = fd.selectedFiles().first();
	}

	if ( !sFileName.isEmpty() ) {
		// Demos are opened as scratch copies (path cleared) so a plain save
		// does not overwrite the shipped file — handled inside openFile in
		// a single crossing (batch 2t).
		HydrogenApp::get_instance()->openFile(
			Filesystem::Artifact::Song, sFileName,
			bIsDemo && ! pHydrogen->isUnderSessionManagement()
		);
	}

	// Ensure we are not removing an autosave file belonging to the previous
	// song.
	m_sPreviousAutoSaveSongFile = "";
}

void MainForm::showPreferencesDialog()
{
	h2app->showPreferencesDialog();
}

void MainForm::action_window_showPlaylistEditor()
{
	h2app->showPlaylistEditor();
}

// function to update director status in menu bar
void MainForm::update_playlist_checkbox()
{
	bool isVisible = HydrogenApp::get_instance()->getPlaylistEditor()->isVisible();
	m_pViewPlaylistEditorAction->setChecked( isVisible );
}

void MainForm::action_window_show_DirectorWidget()
{
	h2app->showDirector();
}

// function to update director status in menu bar
void MainForm::update_director_checkbox()
{
	bool isVisible = HydrogenApp::get_instance()->getDirector()->isVisible();
	m_pViewDirectorAction->setChecked( isVisible );
}

void MainForm::action_window_toggleFullscreen()
{
	if( this->isFullScreen() ){
		this->showNormal();
	} else {
		this->showFullScreen();
	}
}

void MainForm::action_window_showMixer() {
	h2app->showMixer( ! HydrogenApp::get_instance()->getMixer()->isVisible() );
}

void MainForm::action_debug_showAudioEngineInfo()
{
	h2app->showAudioEngineInfoForm();
}

void MainForm::action_debug_showFilesystemInfo()
{
	h2app->showFilesystemInfoForm();
}

void MainForm::action_debug_logLevel_none()
{
	Logger* pLogger = Logger::get_instance();
	pLogger->set_bit_mask( Logger::None );
}

void MainForm::action_debug_logLevel_error()
{
	Logger* pLogger = Logger::get_instance();
	pLogger->set_bit_mask( Logger::Error );
}

void MainForm::action_debug_logLevel_warn()
{
	Logger* pLogger = Logger::get_instance();
	pLogger->set_bit_mask( Logger::Error | Logger::Warning );
}

void MainForm::action_debug_logLevel_info()
{
	Logger* pLogger = Logger::get_instance();
	pLogger->set_bit_mask( Logger::Error | Logger::Warning | Logger::Info );
}

void MainForm::action_debug_logLevel_debug()
{
	Logger* pLogger = Logger::get_instance();
	pLogger->set_bit_mask( Logger::Error | Logger::Warning | Logger::Info | Logger::Debug );
}

void MainForm::action_debug_openLogfile()
{
	QDesktopServices::openUrl( QUrl::fromLocalFile( Filesystem::logFilePath() ) );
}


///
/// Shows the song editor
///
void MainForm::action_window_showSongEditor()
{
	bool isVisible = h2app->getSongEditorPanel()->isVisible();
	h2app->getSongEditorPanel()->setHidden( isVisible );
}

void MainForm::action_window_showPlaybackTrack()
{
	h2app->getSongEditorPanel()->showPlaybackTrack(
		!HydrogenApp::pPreferences()->getShowPlaybackTrack()
	);
}

void MainForm::action_window_showAutomationArea()
{
	h2app->getSongEditorPanel()->toggleAutomationAreaVisibility();
}

void MainForm::action_pattern_new() {
	SongEditorPanel::addNewPattern();
}

void MainForm::action_pattern_open()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pPref = HydrogenApp::pPreferences();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
	  return;
	}

	QString sPath = pPref->getLastOpenPatternDirectory();
	if ( !Filesystem::dirReadable( sPath, false ) ) {
		sPath = Filesystem::userPatternsDir();
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	FileDialog fd( this );
	fd.setAcceptMode( QFileDialog::AcceptOpen );
	fd.setFileMode( QFileDialog::ExistingFiles );
	fd.setDirectory( sPath );
	fd.setNameFilter( Filesystem::sPatternFilter );

	fd.setWindowTitle( pCommonStrings->getActionInsertPattern() );

	if ( DialogProvider::exec( &fd ) == QDialog::Accepted ) {
		pPref->setLastOpenPatternDirectory( fd.directory().absolutePath() );

		for ( const auto& ssPath : fd.selectedFiles() ) {
			auto pNewPattern = Pattern::load(
				ssPath, false, pHydrogen->getSoundLibraryDatabase()
			);
			if ( pNewPattern == nullptr ) {
				DialogProvider::critical(
					this, "Hydrogen",
					HydrogenApp::get_instance()
						->getCommonStrings()
						->getPatternLoadError()
				);
			}
			else {
				int nRow;
				if ( pHydrogen->getSelectedPatternNumber() == -1 ) {
					nRow = pSong->getPatternList()->size();
				}
				else {
					nRow = pHydrogen->getSelectedPatternNumber() + 1;
				}

				HydrogenApp::get_instance()->pushUndoCommand(
					new SE_insertPatternAction(
						SE_insertPatternAction::Type::Insert, nRow, pNewPattern,
						nullptr
					)
				);
			}
		}
	}
}

void MainForm::action_pattern_properties( int nPatternRow )
{
	const auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	if ( nPatternRow == -1 ) {
		nPatternRow = pHydrogen->getSelectedPatternNumber();
	}

	if ( nPatternRow == -1 ) {
		DialogProvider::warning( this, "Hydrogen", tr("No pattern selected.") );
		return;
	}

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ){
		return;
	}

	auto pPattern =
		std::make_shared<Pattern>( pSong->getPatternList()->get( nPatternRow )
		);
	if ( pPattern == nullptr ) {
		ERRORLOG( QString( "Pattern [%1] could not be retrieved" )
				  .arg( nPatternRow ) );
		return;
	}

	// Since we act on one of the currently loaded patterns, we have to modify
	// its meta data using an undo action as well.
	PatternPropertiesDialog dialog(
		this, pPattern, nPatternRow,
			PatternPropertiesDialog::Action::ModifyViaUndo);
	DialogProvider::exec( &dialog );
}

void MainForm::action_pattern_duplicate( int nPatternRow )
{
	const auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	if ( nPatternRow == -1 ) {
		nPatternRow = pHydrogen->getSelectedPatternNumber();
	}

	if ( nPatternRow == -1 ) {
		DialogProvider::warning( this, "Hydrogen", tr("No pattern selected.") );
		return;
	}

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ){
		return;
	}

	auto pPattern =
		std::make_shared<Pattern>( pSong->getPatternList()->get( nPatternRow )
		);
	if ( pPattern == nullptr ) {
		ERRORLOG( QString( "Pattern [%1] could not be retrieved" )
				  .arg( nPatternRow ) );
		return;
	}

	PatternPropertiesDialog dialog(
		this, pPattern, nPatternRow,
		static_cast<PatternPropertiesDialog::Action>(
			PatternPropertiesDialog::Action::ModifyViaUndo |
			PatternPropertiesDialog::Action::Duplicate
		)
	);
	if ( DialogProvider::exec( &dialog ) != QDialog::Accepted ) {
		return;
	}

	pHydrogenApp->beginUndoMacro( pCommonStrings->getActionDuplicatePattern() );
	pHydrogenApp->pushUndoCommand( new SE_insertPatternAction(
		SE_insertPatternAction::Type::Duplicate, nPatternRow + 1, pPattern,
		nullptr
	) );

	// Duplicate all activations of the corresponding row as well. Because we
	// will select the newly created patterns, we should clear the former
	// selection first.
	pHydrogenApp->getSongEditorPanel()
		->getSongEditor()
		->m_selection.clearSelection();

	const auto pPatternGroupVector = pSong->getPatternGroupVector();
	for ( int nnColumn = 0; nnColumn < pPatternGroupVector->size();
		  ++nnColumn ) {
		const auto ppColumn = pPatternGroupVector->at( nnColumn );
		if ( ppColumn != nullptr ) {
			for ( int nnPattern = 0; nnPattern < ppColumn->size();
				  ++nnPattern ) {
				const auto ppPattern = ppColumn->get( nnPattern );
				if ( ppPattern != nullptr && ppPattern == pPattern ) {
					pHydrogenApp->pushUndoCommand(
						new SE_addOrRemovePatternCellAction(
							GridPoint( nnColumn, nPatternRow + 1 ),
							Editor::Action::Add,
							Editor::ActionModifier::AddToSelection
						)
					);
				}
			}
		}
	}
	pHydrogenApp->endUndoMacro();
}

void MainForm::action_pattern_save( int nPatternRow )
{
	const auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	if ( nPatternRow == -1 ) {
		nPatternRow = pHydrogen->getSelectedPatternNumber();
	}

	if ( nPatternRow == -1 ) {
		DialogProvider::warning( this, "Hydrogen", tr("No pattern selected.") );
		return;
	}

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ){
		return;
	}

	auto pPattern = pSong->getPatternList()->get( nPatternRow );
	if ( pPattern == nullptr ) {
		ERRORLOG(
			QString( "Pattern [%1] could not be retrieved" ).arg( nPatternRow )
		);
		return;
	}
	else if ( pPattern->getPath().isEmpty() ) {
		action_pattern_save_as( nPatternRow );
		return;
	}
	else if ( Filesystem::DetermineContext( pPattern->getPath(), HydrogenApp::pHydrogen() ) ==
			  Filesystem::Context::System ) {
		// Although the system-level sound library paths are valid, the user
		// does not have sufficient permission to write to it. Instead, the
		// artifact will be copied to the user-level counterpart. The
		// redirect happens on the copy inside action_pattern_save_as() —
		// mutating the live pattern here would only reach the mirror.
		action_pattern_save_as( nPatternRow );
		return;
	}

	if ( !pPattern->save( pPattern->getPath(), pSong->getDrumkit() ) ) {
		DialogProvider::warning(
			this, "Hydrogen",
			QString( "%1\n\n%2" )
				.arg( pCommonStrings->getErrorPatternSaved() )
				.arg( pPattern->getPath() )
		);
	}
	else {
		// Done in the GUI instead of Pattern::save() itself because this only
		// concerns patterns of the current song. Routed through the engine
		// access so the flip crosses to the authoritative engine too.
		HydrogenApp::pEngine()->setPatternModified( false, nPatternRow );
		pHydrogenApp->showStatusBarMessage(
			pCommonStrings->getStatusPatternLoaded()
		);
		HydrogenApp::pEngine()->updateSoundLibrary(
			SoundLibraryInfo::Type::Pattern );
	}
}

void MainForm::action_pattern_save_as( int nPatternRow )
{
	const auto pHydrogen = HydrogenApp::pHydrogen();
	auto pPref = HydrogenApp::pPreferences();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	if ( nPatternRow == -1 ) {
		nPatternRow = pHydrogen->getSelectedPatternNumber();
	}

	if ( nPatternRow == -1 ) {
		DialogProvider::warning( this, "Hydrogen", tr("No pattern selected.") );
		return;
	}

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ){
		return;
	}

	auto pPattern =
		std::make_shared<Pattern>( pSong->getPatternList()->get( nPatternRow )
		);
	if ( pPattern == nullptr ) {
		ERRORLOG( QString( "Pattern [%1] could not be retrieved" )
				  .arg( nPatternRow ) );
		return;
	}

	// System-level paths are valid but not user-writable; default the
	// dialog to the user-level counterpart instead. This happens on the
	// copy — a cancelled dialog leaves the live pattern (and the
	// engine's copy of it) untouched.
	if ( Filesystem::DetermineContext( pPattern->getPath(), HydrogenApp::pHydrogen() ) ==
		 Filesystem::Context::System ) {
		auto sPath = pPattern->getPath();
		sPath.replace( Filesystem::systemDataPath(), Filesystem::userDataPath() );
		pPattern->setPath( sPath );
	}

	// In case the original pattern does not feature license and/or author, fall
	// back to the ones set in the song. This way user can just set those
	// parameters once in the SongPropertiesDialog and reuse those values in
	// here.
	if ( pPattern->getAuthor().isEmpty() &&
		 pSong->getAuthor() != "hydrogen" &&
		 pSong->getAuthor() != Song::sDefaultAuthor ) {
		pPattern->setAuthor( pSong->getAuthor() );
	}
	if ( pPattern->getLicense().isEmpty() &&
		 !pSong->getLicense().isEmpty() ) {
		pPattern->setLicense( pSong->getLicense() );
	}

	// In case the pattern is not backed by a file yet, we default to the file
	// in the last used folder to store a pattern in (or the user-level pattern
	// folder after first boot).
	if ( pPattern->getPath().isEmpty() ) {
		QString sDir = pPref->getLastExportPatternAsDirectory();
		if ( sDir.isEmpty() ) {
			sDir = Filesystem::userPatternsDir();
		}
		pPattern->setPath( QString( "%1/%2%3" )
							   .arg( sDir )
							   .arg( pPattern->getName() )
							   .arg( Filesystem::sPatternSuffix ) );
	}

	// Since we act on one of the currently loaded patterns, we have to modify
	// its meta data using an undo action as well.
	PatternPropertiesDialog dialog(
		this, pPattern, nPatternRow,
		static_cast<PatternPropertiesDialog::Action>(
			PatternPropertiesDialog::Action::ModifyViaUndo |
			PatternPropertiesDialog::Action::SaveAs
		)
	);
	if ( DialogProvider::exec( &dialog ) != QDialog::Accepted ) {
		return;
	}

	if ( pPattern->save( pPattern->getPath(), pSong->getDrumkit() ) ) {
		// Done in the GUI instead of Pattern::save() itself because this only
		// concerns patterns of the current song. We have to change the is
		// modified state on the original pattern and not the copy we did in
		// order to not leak any information in case saving did fail. Routed
		// through the engine access so the flip crosses to the authoritative
		// engine too.
		HydrogenApp::pEngine()->setPatternModified( false, nPatternRow );
		pPref->setLastExportPatternAsDirectory(
			QFileInfo( pPattern->getPath() ).absoluteDir().absolutePath()
		);
		HydrogenApp::pEngine()->updateSoundLibrary(
			SoundLibraryInfo::Type::Pattern );
	}
	else {
		DialogProvider::warning(
			this, "Hydrogen", pCommonStrings->getErrorPatternSaved()
		);
	}
}

void MainForm::action_drumkit_open()
{
	DrumkitOpenDialog dialog( this );
	DialogProvider::exec( &dialog );
}


void MainForm::action_drumkit_new()
{
	switch( DialogProvider::information(
				this, "Hydrogen",
				tr( "Replace the drumkit of the current song with an empty one?" ),
				QMessageBox::Cancel | QMessageBox::Ok, QMessageBox::Cancel ) ) {
	case QMessageBox::Ok:
		// ok btn pressed
		break;
	case QMessageBox::Cancel:
		// cancel btn pressed
		return;
	default:
		// Not reached
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	// Remove all instruments
	auto pNewDrumkit = Drumkit::getEmptyDrumkit();

	pHydrogenApp->pushUndoCommand(
		new SE_switchDrumkitAction(
			pNewDrumkit, HydrogenApp::pEngine()->getSong()->getDrumkit(),
			SE_switchDrumkitAction::Type::NewDrumkit ) );
	pHydrogenApp->showStatusBarMessage( pCommonStrings->getActionNewDrumkit() );
}

void MainForm::action_drumkit_addInstrument(
	std::shared_ptr<H2Core::Instrument> pInstrument )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	if ( pInstrument == nullptr ) {
		pInstrument = std::make_shared<Instrument>();
	}

	// In case we add an instrument to a row already containing types notes, the
	// instrument ID of these notes will be mapped to the one registered to the
	// new instrument. However, when removing the instrument again in an undo
	// action, this ID change is not done automatically but has to be covered in
	// a dedicated action.
	std::vector< std::pair< int, std::vector< std::shared_ptr<Note> > > > affectedNotes;
	if ( ! pInstrument->getType().isEmpty() ) {
		for ( int nn = 0; nn < pSong->getPatternList()->size(); ++nn ) {
			auto ppPattern = pSong->getPatternList()->get( nn );
			if ( ppPattern != nullptr &&
				 ppPattern->getAllNotesOfType( pInstrument->getType() ).size() > 0 ) {
				auto notes = ppPattern->getAllNotesOfType(
					pInstrument->getType() );
				// Ensure we do not loose the ID when the note is mapped.
				std::vector< std::shared_ptr<Note> > copiedNotes;
				for ( const auto& ppNote : notes ) {
					if ( ppNote != nullptr ) {
						copiedNotes.push_back( std::make_shared<Note>( ppNote ) );
					}
				}
				affectedNotes.push_back(std::make_pair( nn, copiedNotes ) );
			}
		}
	}

	if ( affectedNotes.size() > 0 ) {
		pHydrogenApp->beginUndoMacro( pCommonStrings->getActionAddInstrument() );
	}

	// If the instrument was not added to a particular row, ensure it uses an id
	// not already present in both the notes within the current song (since the
	// user action was explicitly _not_ to add an instrument to a row but a new
	// one) and the instruments in the current drumkit (to prevent supplying an
	// invalid ID and triggering the fallback in Drumkit::addInstrument which
	// could end up using an ID of a note again).
	if ( pInstrument->getType().isEmpty() &&
		 pInstrument->getId() == Instrument::EmptyId ) {
		std::set<int> presentIds;
		for ( const auto& ppInstrument :
			  *pSong->getDrumkit()->getInstruments() ) {
			if ( ppInstrument != nullptr ) {
				presentIds.insert( static_cast<int>( ppInstrument->getId() ) );
			}
		}

		for ( const auto& ppPattern : *pSong->getPatternList() ) {
			for ( const auto& [_, ppNote] : *ppPattern->getNotes() ) {
				// We only have to take those note not bearing a type into
				// account. A type will always take precedence in mapping and
				// even though the note could have the same ID as the empty,
				// untyped instrument, it will never be associated with it.
				if ( ppNote != nullptr && ppNote->getType().isEmpty() ) {
					presentIds.insert(
						static_cast<int>( ppNote->getInstrumentId() )
					);
				}
			}
		}

		// Pick an unique ID for the new instrument.
		for ( int ii = 0; ii < presentIds.size() + 1; ++ii ) {
			if ( presentIds.find( ii ) == presentIds.end() ) {
				pInstrument->setId( static_cast<Instrument::Id>( ii ) );
				break;
			}
		}
	}

	pHydrogenApp->pushUndoCommand( new SE_addInstrumentAction(
		pInstrument, -1, SE_addInstrumentAction::Type::AddEmptyInstrument,
		Event::nInvalidId
	) );

	if ( affectedNotes.size() > 0 ) {
		// After the action was pushed and the corresponding redo executed, the
		// instrument has its proper ID within the Drumkit. We can use it set up
		// the note undo actions.
		for ( const auto& [ nnPatternNumber, nnotes ] : affectedNotes ) {
			for ( const auto& ppNote : nnotes ) {
				if ( ppNote != nullptr ) {
					pHydrogenApp->pushUndoCommand(
						new SE_editNotePropertiesAction(
							PatternEditor::Property::InstrumentId,
							nnPatternNumber,
							ppNote->getPosition(),
							pInstrument->getId(),
							ppNote->getInstrumentId(),
							ppNote->getType(),
							ppNote->getType(),
							ppNote->getVelocity(),
							ppNote->getVelocity(),
							ppNote->getPan(),
							ppNote->getPan(),
							ppNote->getLeadLag(),
							ppNote->getLeadLag(),
							ppNote->getProbability(),
							ppNote->getProbability(),
							ppNote->getLength(),
							ppNote->getLength(),
							ppNote->getKey(),
							ppNote->getKey(),
							ppNote->getOctave(),
							ppNote->getOctave() ) );
				}
			}
		}
		pHydrogenApp->endUndoMacro();
	}

	pHydrogenApp->showStatusBarMessage(
		pCommonStrings->getActionAddInstrument() );

	// Select the new instrument. It will be appended to the instrument list of
	// the current drumkit.
	auto pPatternEditorPanel = pHydrogenApp->getPatternEditorPanel();
	pPatternEditorPanel->updateDB();
	pPatternEditorPanel->setSelectedRowDB(
		pSong->getDrumkit()->getInstruments()->size() - 1 );
	pPatternEditorPanel->updateEditors( Editor::Update::Background );
	pPatternEditorPanel->ensureCursorIsVisible();
}

void MainForm::action_drumkit_duplicateInstrument( int nInstrumentIndex )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	Hydrogen* pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pSelectedInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentIndex );
	if ( pSelectedInstrument == nullptr ) {
		ERRORLOG( QString( "Could not find instrument corresponding to index [%1]" )
				  .arg( nInstrumentIndex ) );
		return;
	}

	auto pNewInstrument = std::make_shared<Instrument>( pSelectedInstrument );
	pNewInstrument->setName(
		Filesystem::appendNumberOrIncrement( pNewInstrument->getName() ) );

	// Duplicate the instrument and insert the new one below.
	auto pAction = new SE_addInstrumentAction(
		pNewInstrument, nInstrumentIndex + 1,
	  SE_addInstrumentAction::Type::DuplicateInstrument, Event::nInvalidId );
	pHydrogenApp->pushUndoCommand( pAction );

	// Select the new instrument. Via pEngine() so the selection also reaches
	// the authoritative engine (ADR 0018).
	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		pSong->getDrumkit()->getInstruments()->index( pNewInstrument ),
		Event::Trigger::Default );

	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" ).arg( pCommonStrings->getActionDuplicateInstrument() )
		.arg( pSelectedInstrument->getName() ) );
}

void MainForm::action_drumkit_deleteInstrument( int nInstrumentIndex )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	Hydrogen* pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pSelectedInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentIndex );
	if ( pSelectedInstrument == nullptr ) {
		ERRORLOG( QString( "Could not find instrument corresponding to index [%1]" )
				  .arg( nInstrumentIndex ) );
		return;
	}

	// If there is just a single instrument, we will replace it with an empty
	// one instead of deleting it.
	if ( pSong->getDrumkit()->getInstruments()->size() == 1 ) {
		auto pAction = new SE_replaceInstrumentAction(
			std::make_shared<Instrument>(), pSelectedInstrument,
			SE_replaceInstrumentAction::Type::DeleteLastInstrument,
			pSelectedInstrument->getName() );
		pHydrogenApp->pushUndoCommand( pAction );
	}
	else {
		auto pAction = new SE_deleteInstrumentAction(
			pSelectedInstrument, nInstrumentIndex );
		pHydrogenApp->pushUndoCommand( pAction );
	}
	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" ).arg( pCommonStrings->getActionDeleteInstrument() )
		.arg( pSelectedInstrument->getName() ) );
}

void MainForm::action_drumkit_renameInstrument( int nInstrumentIndex,
											   const QString& sNewName )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentIndex );
	if ( pInstrument == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument in row [%1]" )
				  .arg( nInstrumentIndex ) );
		return;
	}

	const QString sOldName = pInstrument->getName();
	auto pNewInstrument = std::make_shared<Instrument>(pInstrument);
	pNewInstrument->setName( sNewName );

	pHydrogenApp->pushUndoCommand(
		new SE_replaceInstrumentAction(
			pNewInstrument, pInstrument,
			SE_replaceInstrumentAction::Type::RenameInstrument,
			sNewName, sOldName ) );

	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2] -> [%3]" )
		.arg( pCommonStrings->getActionRenameInstrument() )
		.arg( sOldName ).arg( sNewName ) );
}

void MainForm::action_drumkit_export() {

	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	
	const auto pDrumkit = pSong->getDrumkit();
	if ( pDrumkit == nullptr ){
		return;
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	// The song drumkit we want to export is a somewhat floating one. It does
	// not contain samples by itself but is composed of instruments that either
	// borrow their samples from kits in the Sound Library or access them using
	// absolute paths. To allow exporting it, we save it to a temporary folder
	// and proceed with a regular export from there.
	QTemporaryDir tmpDir;
    if ( ! tmpDir.isValid() ) {
		ERRORLOG( "Unable to create tmp folder" );
		DialogProvider::critical( nullptr, "Hydrogen",
							   pCommonStrings->getExportDrumkitFailure() );
		return;
    }

	QApplication::setOverrideCursor( Qt::WaitCursor );

	INFOLOG( QString( "Saving song kit to temporary folder [%1] for export" )
			 .arg( tmpDir.path() ) );

	const QString sTmpDrumkitPath =
		Filesystem::drumkitPathFromDir( tmpDir.path() );

	auto pNewDrumkit = std::make_shared<Drumkit>( pDrumkit );
	pNewDrumkit->setPath( sTmpDrumkitPath );

	if ( ! pNewDrumkit->save( sTmpDrumkitPath ) ) {
		QApplication::restoreOverrideCursor();
		ERRORLOG( QString( "Unable to save kit to tmp folder [%1]" )
				  .arg( sTmpDrumkitPath ) );
		DialogProvider::critical( nullptr, "Hydrogen",
							   pCommonStrings->getExportDrumkitFailure() );
		return;
	}

	QApplication::restoreOverrideCursor();

	exportDrumkit( pNewDrumkit );
}

void MainForm::exportDrumkit( std::shared_ptr<Drumkit> pDrumkit ) {
	if ( ! HydrogenApp::checkDrumkitLicense( pDrumkit ) ) {
		ERRORLOG( "User cancelled dialog due to licensing issues." );
		return;
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	auto pPref = HydrogenApp::pPreferences();

	QString sPath = pPref->getLastExportDrumkitDirectory();
	if ( ! Filesystem::dirWritable( sPath, false ) ){
		sPath = QDir::homePath();
	}

	const QString sTitle = QString( "%1 [%2]" )
		.arg( tr( "Export Drumkit" ) )
		.arg( pDrumkit != nullptr ? pDrumkit->getName() : tr( "invalid drumkit" ) );

	FileDialog fd( nullptr );
	fd.setWindowTitle( sTitle );
	fd.setDirectory( sPath );
	fd.selectFile( pDrumkit->getExportName() );
	fd.setFileMode( QFileDialog::AnyFile );
	fd.setNameFilter( Filesystem::sDrumkitFilter );
	fd.setAcceptMode( QFileDialog::AcceptSave );
	fd.setDefaultSuffix( Filesystem::sDrumkitSuffix );

	if ( DialogProvider::exec( &fd ) != QDialog::Accepted ) {
		return;
	}

	QFileInfo fileInfo( fd.selectedFiles().first() );
	pPref->setLastExportDrumkitDirectory( fileInfo.path() );
	QString sFilePath = fileInfo.absoluteFilePath();

	if ( ! Filesystem::dirWritable(
			 fileInfo.absoluteDir().absolutePath(), false ) ) {
		DialogProvider::warning( nullptr, "Hydrogen",
							  pCommonStrings->getFileDialogMissingWritePermissions(),
							  QMessageBox::Ok );
		return;
	}

	if ( Filesystem::fileExists( sFilePath, true ) ) {
		if ( DialogProvider::warning(
				 nullptr, "Hydrogen",
				 tr( "The file [%1] does already exist and will be overwritten.")
				 .arg( sFilePath ),
				 QMessageBox::Ok | QMessageBox::Cancel,
				 QMessageBox::Cancel ) == QMessageBox::Cancel ) {
			return;
		}
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);

	if ( ! pDrumkit->exportTo( sFilePath ) ) {
		QApplication::restoreOverrideCursor();

#ifndef H2CORE_HAVE_QT6
		// Check whether encoding might be the problem in here.
		auto pCodec = QTextCodec::codecForLocale();
		if ( ! pCodec->canEncode( sFilePath ) ) {
			DialogProvider::critical(
				nullptr, "Hydrogen", QString( "%1\n\n%2\n\n%3: [%4]" )
				.arg( pCommonStrings->getExportDrumkitFailure() )
				.arg( sFilePath )
				.arg( pCommonStrings->getEncodingError() )
				.arg( QString( pCodec->name() ) ) );
		}
		else {
			DialogProvider::critical( nullptr, "Hydrogen",
								   pCommonStrings->getExportDrumkitFailure() );
		}
#else
		DialogProvider::critical( nullptr, "Hydrogen",
							   pCommonStrings->getExportDrumkitFailure() );
#endif

		return;
	}

	QApplication::restoreOverrideCursor();
	DialogProvider::information( nullptr, "Hydrogen",
							  tr("Drumkit exported to") + "\n" +
							  sFilePath );
}

bool MainForm::checkDrumkitPathEncoding( const QString& sPath,
										 const QString& sContext ) {

#ifndef H2CORE_HAVE_QT6
	// Check whether encoding might be the problem in here.
	auto pCodec = QTextCodec::codecForLocale();
	if ( ! pCodec->canEncode( sPath ) ) {
		DialogProvider::critical(
			nullptr, "Hydrogen", QString( "%1\n\n%2\n\n%3: [%4]" )
			.arg( sContext ).arg( sPath )
			.arg( HydrogenApp::get_instance()->getCommonStrings()
				  ->getEncodingError() )
			.arg( QString( pCodec->name() ) ) );
		return false;
	}
#endif

	return true;
}


void MainForm::action_drumkit_import( bool bLoad ) {
	auto pPreferences = HydrogenApp::pPreferences();

	QString sPath = pPreferences->getLastImportDrumkitDirectory();
	if ( ! H2Core::Filesystem::dirReadable( sPath, false ) ){
		sPath = QDir::homePath();
	}

	FileDialog fd(this);
	fd.setAcceptMode( QFileDialog::AcceptOpen );
	fd.setFileMode( QFileDialog::ExistingFile );
	fd.setNameFilter( "Hydrogen drumkit (*.h2drumkit)" );
	fd.setDirectory( sPath );

	fd.setWindowTitle( tr( "Import drumkit" ) );

	QString sFileName = "";
	if ( DialogProvider::exec( &fd ) == QDialog::Accepted ) {
		sFileName = fd.selectedFiles().first();
	} else {
		// Closed
		return;
	}

	if ( sFileName.isEmpty() ) {
		ERRORLOG( "No drumkit file selected." );
		return;
	}

	pPreferences->setLastImportDrumkitDirectory( fd.directory().absolutePath() );

	loadDrumkit( sFileName, bLoad );
}

void MainForm::loadDrumkit( const QString& sFileName, bool bLoad ) {
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSoundLibraryDatabase = pHydrogen->getSoundLibraryDatabase();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	QApplication::setOverrideCursor( Qt::WaitCursor );

	QString sImportedDir;
	bool bEncodingIssues;
	if ( ! H2Core::Drumkit::install( sFileName, "", &sImportedDir,
									 &bEncodingIssues, false ) ) {
		QApplication::restoreOverrideCursor();
		if ( checkDrumkitPathEncoding(
				 sFileName, pCommonStrings->getImportDrumkitFailure() ) ) {
			// In case it was not an encoding error, we have to
			// create and error window ourselves.
			DialogProvider::critical(
				nullptr, "Hydrogen", QString( "%1\n\n%2" )
				.arg( pCommonStrings->getImportDrumkitFailure() )
				.arg( sFileName ) );
		}

		return;
	}

	// update the drumkit list
	HydrogenApp::pEngine()->updateSoundLibrary(
		SoundLibraryInfo::Type::Drumkit );

	if ( bLoad ) {
#ifdef H2CORE_HAVE_LIBARCHIVE
		if ( ! sImportedDir.isEmpty() ) {
			auto pDrumkit = pSoundLibraryDatabase->getDrumkit(
				Filesystem::drumkitDirFromPath( sImportedDir )
			);
			if ( pDrumkit == nullptr ) {
				ERRORLOG( QString( "Unable to load freshly imported kit [%1]" )
						  .arg( sFileName ) );
			}
			else {

				// Pass copy to allow kit in the SoundLibraryDatabase to stay in
				// a pristine shape.
				if ( ! switchDrumkit( std::make_shared<Drumkit>( pDrumkit ) ) ) {
					ERRORLOG( QString( "Unable to switch to freshly imported kit [%1]" )
							  .arg( sFileName ) );
				}
			}
		}
		else {
			ERRORLOG( QString( "Unable to determine imported path for [%1]" )
					  .arg( sFileName ) );
		}
#else
		WARNINGLOG( "Imported drumkit was not loaded. This feature is only supported when compiled with libarchive." );
#endif
	}

	QApplication::restoreOverrideCursor();
	if ( ! bEncodingIssues ) {
		DialogProvider::information( this, "Hydrogen",
								  QString( "%1 [%2]" )
								  .arg( pCommonStrings->getImportDrumkitSuccess() )
								  .arg( sImportedDir ) );
	}
	else {
		DialogProvider::warning(
			this, "Hydrogen",
			QString( "%1 [%2]%3" ).arg( pCommonStrings->getImportDrumkitSuccess() )
			.arg( sImportedDir )
			.arg( pCommonStrings->getImportDrumkitEncodingFailure() ) );
	}
}

void MainForm::action_drumkit_onlineImport()
{
	OnlineImportDialog dialog( this, H2Core::OnlineArtifact::Type::Drumkit );
	DialogProvider::exec( &dialog );
}

void MainForm::action_pattern_onlineImport()
{
	OnlineImportDialog dialog( this, H2Core::OnlineArtifact::Type::Pattern );
	DialogProvider::exec( &dialog );
}

void MainForm::action_drumkit_save()
{
	const auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pDrumkit = pSong->getDrumkit();

	if ( pDrumkit->getPath().isEmpty() ) {
		action_drumkit_save_as();
		return;
	}
	else if ( Filesystem::DetermineContext( pDrumkit->getPath(), HydrogenApp::pHydrogen() ) ==
			  Filesystem::Context::System ) {
		// Although the system-level sound library paths are valid, the user
		// does not have sufficient permission to write to it. Instead, the
		// artifact will be copied to the user-level counterpart.
		auto sPath = pDrumkit->getPath();
		sPath.replace( Filesystem::systemDataPath(), Filesystem::userDataPath() );
		pDrumkit->setPath( sPath );
		action_drumkit_save_as();
		return;
	}

	if ( ! pDrumkit->save() ) {
		DialogProvider::warning(
			this, "Hydrogen",
			QString( "%1\n\n%2" )
			.arg( pCommonStrings->getErrorDrumkitSaved() )
			.arg( pDrumkit->getPath() )
							 );

	}
	else {
		HydrogenApp::pEngine()->setDrumkitModified( false );
		pHydrogenApp->showStatusBarMessage(
			QString( "%1 [%2]" )
				.arg( pCommonStrings->getStatusPatternLoaded() )
				.arg( pDrumkit->getName() )
		);
		HydrogenApp::pEngine()->updateSoundLibrary(
			SoundLibraryInfo::Type::Drumkit );
	}
}

void MainForm::action_drumkit_save_as()
{
	auto pPref = HydrogenApp::pPreferences();
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pDrumkit = std::make_shared<Drumkit>( pSong->getDrumkit() );

	// In case the drumkit is not backed by a file yet, we default to the file
	// in the last used folder to store a drumkit in (or the user-level drumkit
	// folder after first boot).
	QString sPath = pDrumkit->getPath();
	if ( pDrumkit->getPath().isEmpty() ) {
		QString sDir = pPref->getLastSaveDrumkitAsDirectory();
		if ( sDir.isEmpty() ) {
			sDir = Filesystem::userPatternsDir();
		}
		sPath = Filesystem::drumkitPathFromDir(
			QString( "%1/%2" ).arg( sDir ).arg( pDrumkit->getName() )
		);
	}

	DrumkitPropertiesDialog dialog(
		this, pDrumkit,
		static_cast<DrumkitPropertiesDialog::Action>(
			DrumkitPropertiesDialog::Action::ModifyViaUndo |
			DrumkitPropertiesDialog::Action::SaveAs
		),
		sPath
	);
	if ( DialogProvider::exec( &dialog ) == QDialog::Accepted ) {
		// We have to change the is modified state on the original pattern and
		// not the copy we did in order to not leak any information in case
		// saving did fail.
		HydrogenApp::pEngine()->setDrumkitModified( false );

		pPref->setLastSaveDrumkitAsDirectory(
			Filesystem::drumkitDirFromPath( pDrumkit->getPath() )
		);
	}
}

void MainForm::action_drumkit_save_to_session()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}
	DrumkitPropertiesDialog dialog(
		this, std::make_shared<Drumkit>( pSong->getDrumkit() ),
		static_cast<DrumkitPropertiesDialog::Action>(
			DrumkitPropertiesDialog::Action::ModifyViaUndo |
			DrumkitPropertiesDialog::Action::NsmSession |
			DrumkitPropertiesDialog::Action::SaveAs
		),
		pSong->getDrumkit()->getPath()
	);
	DialogProvider::exec( &dialog );
}

///
/// Window close event
///
void MainForm::closeEvent( QCloseEvent* ev ) {
	if ( ! handleUnsavedChangesDuringShutdown() ) {
		// don't close!!!
		ev->ignore();
		return;
	}

	closeAll();
	ev->accept();
}



void MainForm::action_file_export()
{
	if ( HydrogenApp::pEngine()->getAudioEngine()->getState() == H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}

	ExportSongDialog *dialog = new ExportSongDialog(this);
	DialogProvider::exec( dialog );
	delete dialog;
}

void MainForm::action_file_export_project() {
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	auto pPref = HydrogenApp::pPreferences();

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	// Default to the song's name with .h2project extension in the last used
	// export directory (or the user-level songs folder).
	QString sDir = pPref->getLastExportSongDirectory();
	if ( sDir.isEmpty() ) {
		sDir = Filesystem::userSongsDir();
	}
	const QString sDefaultName = QString( "%1%2" )
		.arg( pSong->getName() )
		.arg( Filesystem::sProjectSuffix );

	FileDialog dialog( this );
	dialog.setWindowTitle( pCommonStrings->getExportProject() );
	dialog.setFileMode( FileDialog::AnyFile );
	dialog.setAcceptMode( FileDialog::AcceptSave );
	dialog.setNameFilter( QString( "%1 (*%2)" )
							  .arg( pCommonStrings->getHydrogenProject() )
							  .arg( Filesystem::sProjectSuffix ) );
	dialog.setDirectory( sDir );
	dialog.selectFile( sDefaultName );

	if ( DialogProvider::exec( &dialog ) != QDialog::Accepted ) {
		return;
	}

	QString sPath = dialog.selectedFiles().value( 0 );
	if ( sPath.isEmpty() ) {
		return;
	}

	pPref->setLastExportSongDirectory( QFileInfo( sPath ).absolutePath() );

	QApplication::setOverrideCursor( Qt::WaitCursor );
	bool bOk = H2Project::save( pSong, sPath, false );
	QApplication::restoreOverrideCursor();

	if ( bOk ) {
		DialogProvider::information(
			this, "Hydrogen",
			QString( "%1 [%2]" ).arg( tr( "Project exported to" ) )
				.arg( sPath ) );
	}
	else {
		DialogProvider::warning(
			this, "Hydrogen",
			pCommonStrings->getExportProjectFailure() );
	}
}



void MainForm::action_window_showRack() {
	h2app->showRack(
		! HydrogenApp::get_instance()->getRack()->isVisible() );
}

void MainForm::saveWindowProperties() {
	// save window properties in the preferences files
	auto pPreferences = HydrogenApp::pPreferences();

	// mainform
	pPreferences->setMainFormProperties( h2app->getWindowProperties( this ) );
	// Save mixer properties
	pPreferences->setMixerProperties( h2app->getWindowProperties( h2app->getMixer() ) );
	// save pattern editor properties
	pPreferences->setPatternEditorProperties( h2app->getWindowProperties( h2app->getPatternEditorPanel() ) );
	// save song editor properties
	pPreferences->setSongEditorProperties( h2app->getWindowProperties( h2app->getSongEditorPanel() ) );
	pPreferences->setRackProperties( h2app->getWindowProperties( h2app->getRack() ) );
	// save audio engine info properties
	pPreferences->setAudioEngineInfoProperties( h2app->getWindowProperties( h2app->getAudioEngineInfoForm() ) );

	pPreferences->setPlaylistEditorProperties(
		h2app->getWindowProperties( h2app->getPlaylistEditor() ) );
	pPreferences->setDirectorProperties(
		h2app->getWindowProperties( h2app->getDirector() ) );
}

void MainForm::closeAll(){
	if ( ! handleUnsavedChangesDuringShutdown() ) {
		return;
	}

	auto pHydrogen = HydrogenApp::pHydrogen();
	pHydrogen->setFullyOperational( false );

	disconnect( h2app->m_pUndoStack, nullptr, nullptr, nullptr );

	saveWindowProperties();
	m_pQApp->quit();
}


void MainForm::onPreferencesChanged( const H2Core::Preferences::Changes& changes ) {
	if ( changes & H2Core::Preferences::Changes::Font ) {
		const auto pFontTheme = HydrogenApp::pPreferences()->getFontTheme();
	
		QFont font( pFontTheme->m_sApplicationFontFamily,
					getPointSize( pFontTheme->m_fontSize ) );
		m_pQApp->setFont( font );
		menuBar()->setFont( font );

		m_pFileMenu->setFont( font );
		m_pUndoMenu->setFont( font );
		m_pPatternMenu->setFont( font );
		m_pDrumkitMenu->setFont( font );
		m_pViewMenu->setFont( font );
		m_pOptionsMenu->setFont( font );
		if ( m_pDebugMenu != nullptr ) {
			m_pDebugMenu->setFont( font );
		}
		m_pInfoMenu->setFont( font );

		Skin::setPalette( m_pQApp );
	}

	if ( changes & H2Core::Preferences::Changes::Colors ) {
		Skin::setPalette( m_pQApp );
	}

	if ( changes & H2Core::Preferences::Changes::GeneralTab ) {
		startAutosaveTimer();
	}
	
	if ( changes & H2Core::Preferences::Changes::ShortcutTab ) {
		createMenuBar();
	}
}
	
bool MainForm::handleUnsavedChangesDuringShutdown() {
	if ( ! m_bUnsavedChangesHandled &&
		 ( ! HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Song ) ||
		   ! HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Playlist ) ) ) {
		return false;
	}

	m_bUnsavedChangesHandled = true;

	return true;
}

bool MainForm::songSaveSanityChecks( bool* pKeepMissingSamples )
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	if ( pSong == nullptr || pKeepMissingSamples == nullptr ) {
		return false;
	}

	*pKeepMissingSamples = true;
	if ( pSong->hasMissingSamples() &&
		 !pSong->getWasAskedAboutMissingSamples() ) {
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();

		QMessageBox missingSampleBox( this );
		missingSampleBox.setWindowTitle( "Hydrogen" );
		missingSampleBox.setText(
			tr( "Some samples used by this song failed to load."
				" Do you wish to keep or discard them? " )
		);
		missingSampleBox.setTextFormat( Qt::RichText );

		missingSampleBox.addButton(
			pCommonStrings->getButtonKeep(), QMessageBox::AcceptRole
		);
		auto pDiscardButton = missingSampleBox.addButton(
			pCommonStrings->getButtonDiscard(), QMessageBox::YesRole
		);
		auto pRejectButton = missingSampleBox.addButton(
			pCommonStrings->getButtonCancel(), QMessageBox::RejectRole
		);
		DialogProvider::exec( &missingSampleBox );

		if ( missingSampleBox.clickedButton() == pDiscardButton ) {
			*pKeepMissingSamples = false;
		}
		else if ( missingSampleBox.clickedButton() == pRejectButton ) {
			return false;
		}

		// Only ask once per song.
		pSong->setWasAskedAboutMissingSamples( true );
	}

	// Clear the pattern editor selection to resolve any duplicates
	HydrogenApp::get_instance()
		->getPatternEditorPanel()
		->getDrumPatternEditor()
		->clearSelection();

	return true;
}

void MainForm::updateRecentUsedSongList()
{
	m_pRecentFilesMenu->clear();

	const QStringList recentUsedSongs =
		HydrogenApp::pPreferences()->getRecentFiles();

	for ( const auto& ssPath : recentUsedSongs ) {
		if ( ! ssPath.isEmpty() ) {
			QAction *pAction = new QAction( this  );
			pAction->setText( ssPath );
			m_pRecentFilesMenu->addAction( pAction );
		}
	}
}



void MainForm::action_file_open_recent(QAction *pAction)
{
	// Check for unsaved changes.
	if ( ! prepareSongOpening() ) {
		return;
	}
	
	HydrogenApp::get_instance()->openFile(
		Filesystem::Artifact::Song, pAction->text() );

	m_sPreviousAutoSaveSongFile = "";
}

void MainForm::checkMissingSamples()
{
	if ( HydrogenApp::pEngine()->getSong()->hasMissingSamples() ) {
		m_pMissingSamplesInfoBar = h2app->addInfoBar();
		m_pMissingSamplesInfoBar->setTitle( tr( "Song drumkit samples" ) );
		m_pMissingSamplesInfoBar->setText( tr( "Some samples used in this song could not be loaded. This may be because it uses an older default drumkit. This might be fixed by opening a new drumkit." ) );

		QPushButton *fix = m_pMissingSamplesInfoBar->addButton( tr( "Open drumkit" ) );
		QObject::connect( fix, SIGNAL( clicked() ),
						  this, SLOT( onFixMissingSamples() ) );
		m_pMissingSamplesInfoBar->show();
	}
}


void MainForm::checkMidiSetup()
{
	std::shared_ptr<Song> pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong->getDrumkit()->getInstruments()->hasAllMidiNotesSame() ) {
		WARNINGLOG( "Incorrect MIDI setup" );

		m_pMidiSetupInfoBar = h2app->addInfoBar();
		m_pMidiSetupInfoBar->reset();
		m_pMidiSetupInfoBar->setTitle( tr("MIDI setup advice") );
		m_pMidiSetupInfoBar->setText( tr("MIDI out notes are not configured for this drumkit, so exporting this song to MIDI file may fail. Would you like Hydrogen to automatically fix this by assigning default values?") );
		QPushButton *fix = m_pMidiSetupInfoBar->addButton( tr("Set default values") );
		QObject::connect( fix, SIGNAL(clicked()), this, SLOT(onFixMidiSetup()) );
		m_pMidiSetupInfoBar->show();
	} else {
		m_pMidiSetupInfoBar = nullptr;
	}
}

void MainForm::checkNecessaryDirectories()
{
	// Make sure that all directories which are needed by Hydrogen are existing
	// and usable.
	QString sTempDir = Filesystem::tmpDir();

	// In plugin-editor mode this modal warning would block the editor's startup
	// forever (headless, no user to dismiss it), so the window never appears —
	// the same hazard as the audio-driver warning above. Skip it; the editor
	// shares the headless engine's environment and is not the right place to
	// surface this.
	if( !HydrogenApp::isConnectViaIpcMode() &&
		!HydrogenApp::pHydrogen()->isUnderPluginHost() &&
		!Filesystem::dirWritable(sTempDir))
	{
		DialogProvider::warning( this, "Hydrogen", tr("Could not write to temporary directory %1.").arg(sTempDir) );
	}
}

void MainForm::onFixMidiSetup()
{
	INFOLOG( "Fixing MIDI setup" );
	auto pEngine = HydrogenApp::pEngine();
	auto pSong = pEngine->getSong();
	if ( pSong != nullptr ) {
		pEngine->getCoreActionController()->setDefaultMidiOutNotes();

		m_pMidiSetupInfoBar->hide();
	}
}


void MainForm::onFixMissingSamples()
{
	INFOLOG( "Fixing MIDI setup" );
	DrumkitOpenDialog dialog( this );
	DialogProvider::exec( &dialog );

	m_pMissingSamplesInfoBar->hide();
}

bool MainForm::eventFilter( QObject *o, QEvent *e )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	auto pHydrogen = HydrogenApp::pHydrogen();
	
	if ( e->type() == QEvent::FileOpen ) {
		// Mac OS always opens files (including via double click in Finder) via a FileOpenEvent.
		QFileOpenEvent *fe = dynamic_cast<QFileOpenEvent*>(e);
		assert( fe != nullptr );
		QString sFileName = fe->file();

		if ( sFileName.endsWith( H2Core::Filesystem::sSongSuffix ) ) {
			if ( HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Song ) ) {
				HydrogenApp::openFile( Filesystem::Artifact::Song, sFileName );
			}

		}
		else if ( sFileName.endsWith( H2Core::Filesystem::sDrumkitSuffix ) ) {
			loadDrumkit( sFileName, true );
		}
		else if ( sFileName.endsWith( H2Core::Filesystem::sPlaylistSuffix ) ) {
			if ( HydrogenApp::handleUnsavedChanges( Filesystem::Artifact::Playlist ) ) {
				HydrogenApp::openFile( Filesystem::Artifact::Playlist, sFileName );
			}
		}
		return true;

	} else if ( e->type() == QEvent::KeyPress ) {
		// special processing for key press
		QKeyEvent* pKeyEvent = dynamic_cast<QKeyEvent*>(e);
		assert( pKeyEvent != nullptr );

		return handleKeyEvent( o, pKeyEvent );
	}
	else {
		return false; // standard event processing
	}
}

/// print the object map
void MainForm::action_debug_printObjects()
{
	INFOLOG( "[action_debug_printObjects]" );
	Base::write_objects_map_to_cerr();
}






void MainForm::action_file_export_midi()
{
	if ( HydrogenApp::pEngine()->getAudioEngine()->getState() == H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}

	ExportMidiDialog *dialog = new ExportMidiDialog(this);
	DialogProvider::exec( dialog );
	delete dialog;
}




void MainForm::action_file_export_lilypond()
{
	auto pPref = HydrogenApp::pPreferences();
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	if ( HydrogenApp::pEngine()->getAudioEngine()->getState() ==
		 H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
	}

	DialogProvider::information(
		this,
		"Hydrogen",
		tr( "\nThe LilyPond export is an experimental feature.\n"
		"It should work like a charm provided that you use the "
		"GMRockKit, and that you do not use triplet.\n" ),
		QMessageBox::Ok );

	QString sPath = pPref->getLastExportLilypondDirectory();
	if ( ! Filesystem::dirWritable( sPath, false ) ){
		sPath = Filesystem::userDataPath();
	}

	FileDialog fd( this );
	fd.setFileMode( QFileDialog::AnyFile );
	fd.setNameFilter( tr( "LilyPond file (*.ly)" ) );
	fd.setDirectory( sPath );
	fd.selectFile( pSong->getName() + ".ly" );
	fd.setWindowTitle( tr( "Export LilyPond file" ) );
	fd.setAcceptMode( QFileDialog::AcceptSave );

	QString sFileName;
	if ( DialogProvider::exec( &fd ) == QDialog::Accepted ) {
		pPref->setLastExportLilypondDirectory( fd.directory().absolutePath() );
		sFileName = fd.selectedFiles().first();
	}

	if ( !sFileName.isEmpty() ) {
		if ( sFileName.endsWith( ".ly" ) == false ) {
			sFileName += ".ly";
		}

		LilyPond ly;
		ly.extractData( *pSong );
		ly.write( sFileName );
	}
}

void MainForm::errorEvent( int nErrorCode )
{
	QString msg;
	switch (nErrorCode) {
	case Hydrogen::ERROR_STARTING_DRIVER:
		msg = tr( "Error starting audio driver" );
		break;

	case Hydrogen::JACK_SERVER_SHUTDOWN:
		msg = tr( "Jack driver: server shutdown" );
		break;

	case Hydrogen::JACK_CANNOT_ACTIVATE_CLIENT:
		msg = tr( "Jack driver: cannot activate client" );
		break;

	case Hydrogen::JACK_CANNOT_CONNECT_OUTPUT_PORT:
		msg = tr( "Jack driver: cannot connect output port" );
		break;

	case Hydrogen::JACK_CANNOT_CLOSE_CLIENT:
		msg = tr( "Jack driver: cannot disconnect client" );
		break;

	case Hydrogen::JACK_ERROR_IN_PORT_REGISTER:
		msg = tr( "Jack driver: error in port register" );
		break;
		
	case Hydrogen::OSC_CANNOT_CONNECT_TO_PORT:
#ifdef H2CORE_HAVE_OSC
		// The engine-access handle resolves the fallback port in both modes
		// (local server in standalone, IPC query in the editor split).
		msg = QString( tr( "OSC Server: Cannot connect to given port, using port %1 instead" ) )
			.arg( HydrogenApp::pEngine()->getOscTemporaryPort() );
#else
		// Not translated since this one should never the triggered.
		msg = "Missing OSC support";
#endif
		break;

	case Hydrogen::PLAYBACK_TRACK_INVALID:
		msg = tr( "Playback track couldn't be read" );
		break;

	case Hydrogen::NSM_CANNOT_OPEN_SESSION:
		msg = tr( "NSM session could not be opened. Hydrogen continues without session management." );
		break;

	default:
		msg = QString( tr( "Unknown error %1" ) ).arg( nErrorCode );
	}
	DialogProvider::information( this, "Hydrogen", msg );
}

void MainForm::action_file_songProperties()
{
    auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	SongPropertiesDialog dialog(
		this, pSong, SongPropertiesDialog::Action::ModifyViaUndo
	);
	if ( DialogProvider::exec( &dialog ) ) {
		// Ensure the update name is taken into account in the window
		// title.
		HydrogenApp::get_instance()->updateWindowTitle();
	}
}


void MainForm::action_window_showPatternEditor()
{
	bool isVisible = HydrogenApp::get_instance()->getPatternEditorPanel()->isVisible();
	HydrogenApp::get_instance()->getPatternEditorPanel()->setHidden( isVisible );
}


void MainForm::showDevelWarning()
{
	auto pPreferences = HydrogenApp::pPreferences();
	bool isDevelWarningEnabled = pPreferences->getShowDevelWarning();

	//set this to 'false' for the case that you want to make a release..
	if ( H2CORE_IS_DEVEL_BUILD ) {
		if ( !HydrogenApp::isConnectViaIpcMode() && isDevelWarningEnabled ) {
			auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

			QString msg = tr( "You're using a development version of Hydrogen, please help us reporting bugs or suggestions in the hydrogen-devel mailing list.<br><br>Thank you!" );
			QMessageBox develMessageBox( this );
			develMessageBox.setText( msg );
			develMessageBox.addButton( pCommonStrings->getButtonOk(),
									   QMessageBox::YesRole );
			const auto pMuteButton = develMessageBox.addButton(
				pCommonStrings->getMutableDialog(), QMessageBox::AcceptRole );

			DialogProvider::exec( &develMessageBox );
			if ( develMessageBox.clickedButton() == pMuteButton ) {
				//don't show warning again
				pPreferences->setShowDevelWarning( false );
			}
		}
	} else {
		// Release builds
		if ( !isDevelWarningEnabled ) {
			// Running a release build, we should re-enable the development-build warning if it's been
			// disabled, since the user might have tried a release build at some time in the past, then
			// continued working happily with a release build. They will still benefit from knowing that a
			// *new* release build they're trying is in fact a release build.
			pPreferences->setShowDevelWarning( true );
		}
	}
}

void MainForm::onAutoSaveTimer()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pPlaylist = pHydrogen->getPlaylist();

	// Debounced write-through of preference changes (ADR 0023): bounds the
	// crash-loss window of changes without an explicit save trigger. First,
	// so an early return in the song part below cannot skip it.
	auto pPref = HydrogenApp::pPreferences();
	if ( pPref->hasPendingChanges() ) {
		// A failed save must not pass silently (ADR 0023 - bounded retry,
		// never block).
		if ( ! pPref->save( false ) ) {
			DialogProvider::warning(
				this, "Hydrogen",
				HydrogenApp::get_instance()->getCommonStrings()
					->getPreferencesSaveFailure() );
		}
	}

	// Song/playlist autosave is opt-in via the autosave rate; the timer
	// keeps running for the write-through alone when it is disabled.
	if ( HydrogenApp::pPreferences()->m_nAutosavesPerHour < 1 ) {
		return;
	}

	if ( pSong != nullptr && pSong->getIsModified() ) {
		// In case the song was loaded from a .h2project bundle, the user must
		// save it to a .h2song file first.
		if ( pSong->getBackedByProject() ) {
			switch ( DialogProvider::information(
				this, "Hydrogen",
				tr( "The song was loaded from a .h2project bundle. Please "
					"either save it to allow for autosaving or disable "
					"autosave within the Preferences." ),
				QMessageBox::Cancel | QMessageBox::Save, QMessageBox::Cancel
			) ) {
				case QMessageBox::Save:
					action_file_save_as();
					break;
				case QMessageBox::Cancel:
					return;
				default:
					// Not reached
					return;
			}
		}
		else {
			const QString sOldPath = pSong->getPath();

			const QString sAutoSavePath = Filesystem::getAutoSavePath(
				Filesystem::Artifact::Song, pSong->getPath()
			);
			if ( sAutoSavePath != m_sPreviousAutoSaveSongFile ) {
				if ( !m_sPreviousAutoSaveSongFile.isEmpty() ) {
					QFile file( m_sPreviousAutoSaveSongFile );
					file.remove();
				}
				m_sPreviousAutoSaveSongFile = sAutoSavePath;
			}

			pSong->save(
				sAutoSavePath, /* bKeepMissingSamples */ true,
				/* bSilent */ true
			);

			// Song::save() adopts the target path — the autosave file must
			// not become the song's backing path (an autosave is not a
			// save). Editor-local recovery write; nothing crossed.
			pSong->setPath( sOldPath );
			HydrogenApp::pEngine()->setSongModified( true );
		}
	}

	if ( pPlaylist != nullptr && pPlaylist->getIsModified() ) {
		const QString sOldPath = pPlaylist->getPath();

		const QString sAutoSavePath = Filesystem::getAutoSavePath(
			Filesystem::Artifact::Playlist, pPlaylist->getPath() );
		if ( sAutoSavePath != m_sPreviousAutoSavePlaylistFile ) {
			if ( ! m_sPreviousAutoSavePlaylistFile.isEmpty() ) {
				QFile file( m_sPreviousAutoSavePlaylistFile );
				file.remove();
			}
			m_sPreviousAutoSavePlaylistFile = sAutoSavePath;
		}

		pPlaylist->saveAs( sAutoSavePath, HydrogenApp::pEngine()->getPreferences() );

		// Playlist::saveAs() adopts the target path — restore the backing
		// path (an autosave is not a save).
		pPlaylist->setPath( sOldPath );
		// An autosave is not a save: the playlist stays dirty. Routed
		// through the engine access so the engine's copy stays in sync.
		HydrogenApp::pEngine()->setPlaylistIsModified( true );

	}
}


void MainForm::onPlaylistDisplayTimer()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pPlaylist = pHydrogen->getPlaylist();
	auto pSong = pHydrogen->getSong();
	if( pPlaylist->size() == 0) {
		return;
	}
	if ( pSong == nullptr ) {
		return;
	}
	
	int songnumber = pPlaylist->getActiveSongNumber();
	QString songname;
	if ( songnumber == -1 ) {
		return;
	}

	if ( pSong->getName() == Song::sDefaultName ){
		songname = pSong->getPath();
	} else {
		songname = pSong->getName();
	}
	QString message = (tr("Playlist: Song No. %1").arg( songnumber + 1)) +
		QString("  ---  Songname: ") + songname + QString("  ---  Author: ") +
		pSong->getAuthor();
	HydrogenApp::get_instance()->showStatusBarMessage( message );
}

void MainForm::usr1SignalHandler(int)
{
	char a = 1;
	int nRes = ::write(sigusr1Fd[0], &a, sizeof(a));
	if ( nRes < 0 ) {
		ERRORLOG( "Unable to write to signal handler" );
	}
}

void MainForm::handleSigUsr1()
{
	snUsr1->setEnabled(false);
	char tmp;
	int nRes = ::read(sigusr1Fd[1], &tmp, sizeof(tmp));
	if ( nRes < 0 ) {
		ERRORLOG( "Unable to write to signal handler" );
	}

	action_file_save();
	snUsr1->setEnabled(true);
}

void MainForm::openUndoStack()
{
	m_pUndoView->show();
	m_pUndoView->setAttribute(Qt::WA_QuitOnClose, false);
}

void MainForm::action_undo(){
	// Be sure to close an existing context (cusotm macro).
	h2app->endUndoContext();
	h2app->m_pUndoStack->undo();
}

void MainForm::action_redo(){
	// Be sure to close an existing context (cusotm macro).
	h2app->endUndoContext();
	h2app->m_pUndoStack->redo();
}

void MainForm::requestPreferencesSaveEvent() {
	auto pHydrogen = HydrogenApp::pHydrogen();
	ASSERT_NO_EDITOR_MODE( pHydrogen );

	// Write the state of the GUI to the Preferences.
	saveWindowProperties();

	// This only saves the local Preferences and not the one of the
	// authoritative engine connected via IPC. This is intentional. This method
	// is intended to not be triggered in editor mode. Instead, the
	// authoritative engine takes care of saving its own preferences at teardown
	// or OSC / NSM command.
	HydrogenApp::pPreferences()->save( false );
}

void MainForm::updatePreferencesEvent( int nValue ) {
	if ( nValue == 1 ) {
		updateRecentUsedSongList();
	}
}

void MainForm::soundLibraryScanProgressEvent( int nValue ) {
	// The percentage is appended outside the translated string. The
	// stable caller tag makes consecutive reports replace each other in
	// the status message history instead of flooding it; the final 100%
	// message expires like any other status message.
	h2app->showStatusBarMessage(
		h2app->getCommonStrings()->getScanningSoundLibrary() + " ... " +
		QString::number( nValue ) + "%",
		"MainForm::soundLibraryScanProgressEvent" );
}

void MainForm::undoRedoActionEvent( int nEvent ){
	if( nEvent == 0 ) {
		h2app->m_pUndoStack->undo();
	} else if(nEvent == 1) {
		h2app->m_pUndoStack->redo();
	}
}

void MainForm::action_drumkit_properties()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}
	DrumkitPropertiesDialog dialog(
		this, std::make_shared<Drumkit>( pSong->getDrumkit() ),
		DrumkitPropertiesDialog::Action::ModifyViaUndo,
		pSong->getDrumkit()->getPath()
	);
	DialogProvider::exec( &dialog );
}

void MainForm::selectedPatternChangedEvent() {
	const auto pHydrogen = HydrogenApp::pHydrogen();

	const auto pSong = pHydrogen->getSong();
	const int nPattern = pHydrogen->getSelectedPatternNumber();

	const bool bDisable = nPattern == -1 || pSong == nullptr ||
						  pSong->getPatternList()->get( nPattern ) == nullptr;

	m_pPatternPropertiesAction->setEnabled( !bDisable );
	m_pDuplicatePatternAction->setEnabled( !bDisable );
	m_pSavePatternAction->setEnabled( !bDisable );
	m_pSavePatternAsAction->setEnabled( !bDisable );
}

void MainForm::updateSongEvent( int nValue ) {
	if ( nValue == 0 || nValue == 1 ) {
		// A new song was set.
		updateRecentUsedSongList();
	}
}

void MainForm::quitEvent( int ) {
	closeAll();
}

void MainForm::startPlaybackAtCursor( QObject* pObject ) {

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

bool MainForm::switchDrumkit( std::shared_ptr<H2Core::Drumkit> pTargetKit ) {

	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "No song set yet" );
		return false;
	}
	if ( pTargetKit == nullptr ) {
		ERRORLOG( "Invalid target kit" );
		return false;
	}

	pTargetKit->setContext( Filesystem::Context::Song );

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	pHydrogenApp->pushUndoCommand(
		new SE_switchDrumkitAction(
			pTargetKit, pSong->getDrumkit(),
			SE_switchDrumkitAction::Type::SwitchDrumkit ) );

	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" ).arg( pCommonStrings->getActionLoadDrumkit() )
		.arg( pTargetKit->getName() ) );

	return true;
}

bool MainForm::handleKeyEvent( QObject* pQObject, QKeyEvent* pKeyEvent ) {
	
	const auto pPref = HydrogenApp::pPreferences();
	auto pShortcuts = pPref->getShortcuts();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();

	if ( pSong == nullptr ) {
		ERRORLOG( "no song" );
		return false;
	}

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
	const auto keySequence = KeySequence( nKey );
	if ( keySequence.isEmpty() ) {
		return false;
	}
	
	const auto actions = pShortcuts->getActions( keySequence );
	const auto actionInfoMap = pShortcuts->getActionInfoMap();
	for ( const auto& action : actions ) {

		if ( actionInfoMap.find( action ) == actionInfoMap.end() ) {
			continue;
		}

		const QString sTitle = actionInfoMap.at( action ).sDescription;
		ShortcutArgs args;

		if ( static_cast<int>(action) >= static_cast<int>(Shortcuts::Action::VK_36_C2) &&
			 static_cast<int>(action) <= static_cast<int>(Shortcuts::Action::VK_59_B3) ) {
			// Virtual keyboard — no arguments needed
		}
		else if ( static_cast<int>(action) >
				  static_cast<int>(Shortcuts::Action::FirstWith1Args) &&
				  static_cast<int>(action) <
				  static_cast<int>(Shortcuts::Action::LastWith1Args) ) {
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
				new InputCaptureDialog( this, sTitle, sLabel, inputType, fMin, fMax );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg1 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;
		}
		else if ( static_cast<int>(action) >
				  static_cast<int>(Shortcuts::Action::FirstWith2Args) &&
				  static_cast<int>(action) <
				  static_cast<int>(Shortcuts::Action::LastWith2Args) ) {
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
				this, sTitle, sLabel1, inputType1, fMin1, fMax1 );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg1 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;

			pInputCaptureDialog = new InputCaptureDialog(
				this, sTitle, sLabel2, inputType2, fMin2, fMax2 );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg2 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;
		}
		else if ( action == Shortcuts::Action::LayerPitch ||
				  action == Shortcuts::Action::LayerGain ) {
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
				this, sTitle, sLabel, InputCaptureDialog::Type::IntMidi );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg1 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;

			// Capture instrument number
			pInputCaptureDialog = new InputCaptureDialog(
				this, sTitle, pCommonStrings->getInputCaptureInstrument(),
				InputCaptureDialog::Type::Int, 0,
				static_cast<float>(pSong->getDrumkit()->getInstruments()->size()) - 1 );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg2 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;

			auto pInstrument = pSong->getDrumkit()->getInstruments()
				->get( args.sArg2.toInt() );
			if ( pInstrument == nullptr ) {
				ERRORLOG( QString( "Unable to retrieve instrument [%1]" )
						  .arg( args.sArg2.toInt() ) );
				return true;
			}

			// Capture component number
			pInputCaptureDialog = new InputCaptureDialog(
				this, sTitle, pCommonStrings->getInputCaptureComponent(),
				InputCaptureDialog::Type::Int, 0,
				static_cast<float>( pInstrument->getComponents()->size()) - 1 );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg3 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;

			auto pComponent = pInstrument->getComponents()->at( args.sArg3.toInt() );
			if ( pComponent == nullptr ) {
				ERRORLOG( QString( "Unable to retrieve component [%1] of instrument [%2]" )
						  .arg( args.sArg3.toInt() ).arg( args.sArg2.toInt() ) );
				return true;
			}

			// Capture layer number
			pInputCaptureDialog = new InputCaptureDialog(
				this, sTitle, pCommonStrings->getInputCaptureLayer(),
				InputCaptureDialog::Type::Int, 0,
				static_cast<float>( pComponent->getLayers().size()) - 1 );
			if ( DialogProvider::exec( pInputCaptureDialog ) == QDialog::Rejected ) {
				return true;
			}
			args.sArg4 = pInputCaptureDialog->text();
			delete pInputCaptureDialog;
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

void MainForm::executeShortcut( H2Core::Shortcuts::Action action,
								 const ShortcutArgs& args,
								 QObject* pQObject ) {

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pAccess = HydrogenApp::pEngine();
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	const auto pSoundLibraryDataBase = pHydrogen->getSoundLibraryDatabase();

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

	if ( static_cast<int>(action) >= static_cast<int>(Shortcuts::Action::VK_36_C2) &&
		 static_cast<int>(action) <= static_cast<int>(Shortcuts::Action::VK_59_B3) ) {
		// Virtual keyboard
		HydrogenApp::pEngine()->getCoreActionController()->handleNote(
			Midi::noteFromIntClamp(
				static_cast<int>( action ) -
				static_cast<int>( Shortcuts::Action::VK_36_C2 ) +
				static_cast<int>( Midi::NoteOffset )
			),
			Midi::ChannelAll, VELOCITY_DEFAULT, false
		);
		return;
	}

	if ( static_cast<int>(action) >
		 static_cast<int>(Shortcuts::Action::FirstWith1Args) &&
		 static_cast<int>(action) <
		 static_cast<int>(Shortcuts::Action::LastWith1Args) ) {
		// Core actions with a single input argument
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
		return;
	}

	if ( static_cast<int>(action) >
		 static_cast<int>(Shortcuts::Action::FirstWith2Args) &&
		 static_cast<int>(action) <
		 static_cast<int>(Shortcuts::Action::LastWith2Args) ) {
		// Core actions with two input arguments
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
		return;
	}

	if ( action == Shortcuts::Action::LayerPitch ||
		 action == Shortcuts::Action::LayerGain ) {
		// Core actions with more than three input arguments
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
		return;
	}

	// Actions without input arguments
	std::shared_ptr<MidiAction> pAction = nullptr;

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
	case Shortcuts::Action::PlayPauseToggleAtCursor:
		startPlaybackAtCursor( pQObject );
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

	case Shortcuts::Action::PlaylistNextSong:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlaylistNextSong );
		break;
	case Shortcuts::Action::PlaylistPrevSong:
		pAction = std::make_shared<MidiAction>(
			MidiAction::Type::PlaylistPrevSong );
		break;

	case Shortcuts::Action::TimelineToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleTimeline();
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
		HydrogenApp::pEngine()->getCoreActionController()->toggleSongMode();
		break;
	case Shortcuts::Action::LoopModeToggle:
		HydrogenApp::pEngine()->getCoreActionController()->toggleLoopMode();
		break;

	case Shortcuts::Action::LoadNextDrumkit:
		switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getNextDrumkit() ) );
		break;
	case Shortcuts::Action::LoadPrevDrumkit:
		switchDrumkit( std::shared_ptr<Drumkit>(
						   pSoundLibraryDataBase->getPreviousDrumkit() ) );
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

		//////////////////////////////////////////////////////
		// GUI Actions

	case Shortcuts::Action::NewSong:
		action_file_new();
		break;
	case Shortcuts::Action::OpenSong:
		action_file_open();
		break;
	case Shortcuts::Action::EditSongProperties:
		action_file_songProperties();
		break;
	case Shortcuts::Action::OpenDemoSong:
		action_file_openDemo();
		break;
	case Shortcuts::Action::SaveSong:
		action_file_save();
		break;
	case Shortcuts::Action::SaveAsSong:
		action_file_save_as();
		break;
	case Shortcuts::Action::OpenPattern:
		action_pattern_open();
		break;
	case Shortcuts::Action::ExportPattern:
		action_pattern_save_as();
		break;
	case Shortcuts::Action::ExportSong:
		action_file_export();
		break;
	case Shortcuts::Action::ExportProject:
		action_file_export_project();
		break;
	case Shortcuts::Action::ExportMIDI:
		action_file_export_midi();
		break;
	case Shortcuts::Action::ExportLilyPond:
		action_file_export_lilypond();
		break;
	case Shortcuts::Action::Quit:
		action_file_exit();
		break;

	case Shortcuts::Action::Undo:
		action_undo();
		break;
	case Shortcuts::Action::Redo:
		action_redo();
		break;
	case Shortcuts::Action::ShowUndoHistory:
		openUndoStack();
		break;

	case Shortcuts::Action::NewDrumkit:
		action_drumkit_new();
		break;
	case Shortcuts::Action::OpenDrumkit:
		action_drumkit_open();
		break;
	case Shortcuts::Action::EditDrumkitProperties:
		action_drumkit_properties();
		break;
	case Shortcuts::Action::SaveDrumkitToSoundLibrary:
		action_drumkit_save();
		break;
	case Shortcuts::Action::ExportDrumkit:
		action_drumkit_export();
		break;
	case Shortcuts::Action::ImportDrumkit:
		action_drumkit_import();
		break;
	case Shortcuts::Action::ImportOnlineDrumkit:
		action_drumkit_onlineImport();
		break;

	case Shortcuts::Action::AddInstrument:
		action_drumkit_addInstrument();
		break;
	case Shortcuts::Action::ClearAllInstruments:
		action_drumkit_new();
		break;
	case Shortcuts::Action::AddComponent: {
		auto pComponentEditor = pHydrogenApp->getComponentEditor();
		if ( pComponentEditor != nullptr ) {
			pComponentEditor->addComponent();
		}
		break;
	}

	case Shortcuts::Action::ShowPlaylist:
		action_window_showPlaylistEditor();
		break;
	case Shortcuts::Action::ShowDirector:
		action_window_show_DirectorWidget();
		break;
	case Shortcuts::Action::ShowMixer:
		action_window_showMixer();
		break;
	case Shortcuts::Action::ShowRack:
		action_window_showRack();
		break;
	case Shortcuts::Action::ShowAutomation:
		action_window_showAutomationArea();
		break;
	case Shortcuts::Action::ShowPlaybackTrack:
		action_window_showPlaybackTrack();
		break;
	case Shortcuts::Action::ShowFullscreen:
		action_window_toggleFullscreen();
		break;
	case Shortcuts::Action::ShowPreferencesDialog:
		showPreferencesDialog();
		break;

	case Shortcuts::Action::ShowAudioEngineInfo:
		action_debug_showAudioEngineInfo();
		break;
	case Shortcuts::Action::ShowFilesystemInfo:
		action_debug_showFilesystemInfo();
		break;
	case Shortcuts::Action::LogLevelNone:
		action_debug_logLevel_none();
		break;
	case Shortcuts::Action::LogLevelError:
		action_debug_logLevel_error();
		break;
	case Shortcuts::Action::LogLevelWarning:
		action_debug_logLevel_warn();
		break;
	case Shortcuts::Action::LogLevelInfo:
		action_debug_logLevel_info();
		break;
	case Shortcuts::Action::LogLevelDebug:
		action_debug_logLevel_debug();
		break;
	case Shortcuts::Action::OpenLogFile:
		action_debug_openLogfile();
		break;
	case Shortcuts::Action::DebugPrintObjects:
		action_debug_printObjects();
		break;

	case Shortcuts::Action::OpenManual:
		showUserManual();
		break;
	case Shortcuts::Action::ShowAbout:
		action_help_about();
		break;
	case Shortcuts::Action::ShowReportBug:
		action_report_bug();
		break;
	case Shortcuts::Action::ShowDonate:
		action_donate();
		break;

	// Playlist dialog related actions
	case Shortcuts::Action::PlaylistAddSong:
		pHydrogenApp->getPlaylistEditor()->addSong();
		break;
	case Shortcuts::Action::PlaylistAddCurrentSong:
		pHydrogenApp->getPlaylistEditor()->addCurrentSong();
		break;
	case Shortcuts::Action::PlaylistRemoveSong:
		pHydrogenApp->getPlaylistEditor()->removeSong();
		break;
	case Shortcuts::Action::NewPlaylist:
		pHydrogenApp->getPlaylistEditor()->newPlaylist();
		break;
	case Shortcuts::Action::OpenPlaylist:
		pHydrogenApp->getPlaylistEditor()->openPlaylist();
		break;
	case Shortcuts::Action::SavePlaylist:
		pHydrogenApp->getPlaylistEditor()->savePlaylist();
		break;
	case Shortcuts::Action::SaveAsPlaylist:
		pHydrogenApp->getPlaylistEditor()->savePlaylistAs();
		break;
	case Shortcuts::Action::PlaylistAddScript:
		pHydrogenApp->getPlaylistEditor()->loadScript();
		break;
	case Shortcuts::Action::PlaylistEditScript:
		pHydrogenApp->getPlaylistEditor()->editScript();
		break;
	case Shortcuts::Action::PlaylistRemoveScript:
		pHydrogenApp->getPlaylistEditor()->removeScript();
		break;
	case Shortcuts::Action::PlaylistCreateScript:
		pHydrogenApp->getPlaylistEditor()->newScript();
		break;

	default:
		WARNINGLOG( QString( "Action [%1] not properly handled" )
					.arg( static_cast<int>(action) ) );
	}

	if ( pAction != nullptr ) {
		pAccess->handleMidiAction( pAction );
	}
}
