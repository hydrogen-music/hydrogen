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
 * along with this program. If not, see https://www.gnu.org/licenses/
 *
 */

#include "GuiShortcutsMainMenuTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Version.h>
#include <core/config.h>

#include "AboutDialog.h"
#include "AudioEngineInfoForm.h"
#include "AudioFileBrowser/AudioFileBrowser.h"
#include "Director.h"
#include "DrumkitPropertiesDialog.h"
#include "ExportMidiDialog.h"
#include "ExportSongDialog.h"
#include "FilesystemInfoForm.h"
#include "HydrogenApp.h"
#include "ImportMidiDialog.h"
#include "MainForm.h"
#include "Mixer/Mixer.h"
#include "OnlineImportDialog/OnlineImportDialog.h"
#include "PatternPropertiesDialog.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "PreferencesDialog/PreferencesDialog.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/DrumkitOpenDialog.h"
#include "ScriptedDialogProvider.h"
#include "SongPropertiesDialog.h"
#include "UrlCatcher.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QTreeWidget>
#include <QUndoStack>
#include <QUndoView>

#include <iostream>
#include <sstream>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<Song> song()
{
	return helper()->getSong();
}

ScriptedDialogProvider* dialogs()
{
	return helper()->getDialogs();
}

int instrumentCount()
{
	return song()->getDrumkit()->getInstruments()->size();
}

/** The samples of the test song are missing. Saving asks whether to keep
 * them. */
void expectKeepMissingSamples()
{
	helper()->expectButton( QMessageBox::AcceptRole );
}

/** Expects the dialog asking to save unsaved changes. */
void expectUnsavedChanges( QMessageBox::StandardButton answer )
{
	dialogs()->expectMessageBox( QMessageBox::Question, answer );
}

void checkUnchanged( std::shared_ptr<Song> pBefore, const QString& sWhat )
{
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, sWhat
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
}

/** Some test song state, which can not be saved by accident. */
void modifySong()
{
	HydrogenApp::pEngine()->getCoreActionController()->setBpm( 133 );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( song()->getIsModified() );
}

QUndoView* undoView()
{
	for ( auto* pWidget : QApplication::topLevelWidgets() ) {
		auto pView = qobject_cast<QUndoView*>( pWidget );
		if ( pView != nullptr && pView->stack() == helper()->getUndoStack() ) {
			return pView;
		}
	}
	return nullptr;
}

void appendMidiByte( QByteArray& bytes, int nValue )
{
	bytes.append( static_cast<char>( nValue ) );
}

void appendMidiVarLen( QByteArray& bytes, int nValue )
{
	int nBuffer[ 4 ];
	int nCount = 0;
	nBuffer[ nCount++ ] = nValue & 0x7f;
	while ( ( nValue >>= 7 ) > 0 ) {
		nBuffer[ nCount++ ] = ( nValue & 0x7f ) | 0x80;
	}
	for ( int i = nCount - 1; i >= 0; --i ) {
		appendMidiByte( bytes, nBuffer[ i ] );
	}
}

/** A 2-bar SMF with one kick hit per bar on channel 10. */
QByteArray makeImportTestMidi()
{
	QByteArray track;
	appendMidiVarLen( track, 0 );
	appendMidiByte( track, 0xff );
	appendMidiByte( track, 0x58 );
	appendMidiByte( track, 4 );
	appendMidiByte( track, 4 );
	appendMidiByte( track, 2 );
	appendMidiByte( track, 24 );
	appendMidiByte( track, 8 );

	int nLast = 0;
	for ( int i = 0; i < 2; ++i ) {
		const int nTick = i * 1920;
		appendMidiVarLen( track, nTick - nLast );
		appendMidiByte( track, 0x99 );
		appendMidiByte( track, 36 );
		appendMidiByte( track, 100 );
		nLast = nTick;
		appendMidiVarLen( track, 120 );
		appendMidiByte( track, 0x89 );
		appendMidiByte( track, 36 );
		appendMidiByte( track, 0 );
		nLast += 120;
	}
	appendMidiVarLen( track, 0 );
	appendMidiByte( track, 0xff );
	appendMidiByte( track, 0x2f );
	appendMidiByte( track, 0 );

	QByteArray midi( "MThd", 4 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 6 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 0 );
	appendMidiByte( midi, 1 );
	appendMidiByte( midi, 1 );
	appendMidiByte( midi, 0xe0 );  // 480 PPQ
	midi.append( "MTrk", 4 );
	appendMidiByte( midi, ( track.size() >> 24 ) & 0xff );
	appendMidiByte( midi, ( track.size() >> 16 ) & 0xff );
	appendMidiByte( midi, ( track.size() >> 8 ) & 0xff );
	appendMidiByte( midi, track.size() & 0xff );
	return midi.append( track );
}
}  // namespace

void GuiShortcutsMainMenuTest::testNewSong()
{
	___INFOLOG( "" );
	const QString sOldPath = song()->getPath();
	modifySong();

	// Discards the changes.
	expectUnsavedChanges( QMessageBox::No );
	helper()->trigger( Action::NewSong );

	CPPUNIT_ASSERT( song()->getPath() != sOldPath );
	CPPUNIT_ASSERT( !song()->getIsModified() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testNewSongCanBeCanceled()
{
	___INFOLOG( "" );
	modifySong();
	const auto pBefore = helper()->snapshotSong();
	const QString sOldPath = song()->getPath();

	expectUnsavedChanges( QMessageBox::Cancel );
	helper()->trigger( Action::NewSong );

	CPPUNIT_ASSERT_EQUAL(
		sOldPath.toStdString(), song()->getPath().toStdString()
	);
	checkUnchanged( pBefore, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testOpenSong()
{
	___INFOLOG( "" );
	const QString sPath =
		QFileInfo( helper()->getTestSongPath() ).absolutePath() +
		"/open-song.h2song";
	CPPUNIT_ASSERT( GuiTestHelper::copyTestSong( sPath ) );

	helper()->expectFile( sPath );
	helper()->trigger( Action::OpenSong );

	CPPUNIT_ASSERT_EQUAL(
		sPath.toStdString(), song()->getPath().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testOpenDemoSong()
{
	___INFOLOG( "" );
	const QString sDemo = Filesystem::demosDir() + "/GM_kit_demo1.h2song";
	CPPUNIT_ASSERT( QFileInfo::exists( sDemo ) );

	// Demos are opened as scratch copies, so saving can not overwrite them.
	// No other dialog, like a warning about a read-only song, may show up.
	helper()->expectFile( sDemo );
	helper()->trigger( Action::OpenDemoSong );

	CPPUNIT_ASSERT( song()->getPath().isEmpty() );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "GM kit demo #1" ), song()->getName().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	// A song without a path can not be reopened.
	CPPUNIT_ASSERT(
		!HydrogenApp::pPreferences()->getRecentFiles().contains( "" )
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testSaveSong()
{
	___INFOLOG( "" );
	modifySong();

	// The test song has a path, so no file has to be chosen.
	expectKeepMissingSamples();
	helper()->trigger( Action::SaveSong );

	CPPUNIT_ASSERT( !song()->getIsModified() );
	const auto pSaved =
		HydrogenApp::pEngine()->getCoreActionController()->loadSong(
			helper()->getTestSongPath()
		);
	CPPUNIT_ASSERT( pSaved != nullptr );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 133, pSaved->getBpm(), 1e-4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testDialogsCanBeCanceled()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<SongPropertiesDialog>();
	helper()->trigger( Action::EditSongProperties );
	expectKeepMissingSamples();
	helper()->expectCanceled<SongPropertiesDialog>();
	helper()->trigger( Action::SaveAsSong );
	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::ExportPattern );
	helper()->expectCanceled<ExportSongDialog>();
	helper()->trigger( Action::ExportSong );
	helper()->expectCanceled<QFileDialog>();
	helper()->trigger( Action::ExportProject );
	helper()->expectCanceled<QFileDialog>();
	helper()->trigger( Action::ImportMIDI );
	helper()->expectCanceled<ExportMidiDialog>();
	helper()->trigger( Action::ExportMIDI );
	helper()->expectCanceled<DrumkitOpenDialog>();
	helper()->trigger( Action::OpenDrumkit );
	helper()->expectCanceled<DrumkitPropertiesDialog>();
	helper()->trigger( Action::EditDrumkitProperties );
	helper()->expectCanceled<QFileDialog>();
	helper()->trigger( Action::ExportDrumkit );
	helper()->expectCanceled<QFileDialog>();
	helper()->trigger( Action::ImportDrumkit );
	helper()->expectCanceled<OnlineImportDialog>();
	helper()->trigger( Action::ImportOnlineDrumkit );
	helper()->expectCanceled<PreferencesDialog>();
	helper()->trigger( Action::ShowPreferencesDialog );
	helper()->expectCanceled<AboutDialog>();
	helper()->trigger( Action::ShowAbout );

	checkUnchanged( pBefore, "after canceling dialogs" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testImportMidi()
{
	___INFOLOG( "" );
	const QString sPath = QDir::tempPath() + "/hydrogen_import_test.mid";
	QFile file( sPath );
	CPPUNIT_ASSERT( file.open( QIODevice::WriteOnly ) );
	file.write( makeImportTestMidi() );
	file.close();

	helper()->expectFile( sPath );
	dialogs()->expectDialog<ImportMidiDialog>(
		[]( ImportMidiDialog* pDialog ) {
			pDialog->accept();
			return pDialog->result();
		} );
	helper()->trigger( Action::ImportMIDI );
	QFile::remove( sPath );

	const auto pColumns = song()->getPatternGroupVector();
	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( pColumns->size() ) );
	// Both bars are identical, so they share the same pattern.
	CPPUNIT_ASSERT_EQUAL( 1, song()->getPatternList()->size() );
	CPPUNIT_ASSERT( pColumns->at( 0 )->get( 0 ) ==
					pColumns->at( 1 )->get( 0 ) );
	CPPUNIT_ASSERT_EQUAL(
		1, static_cast<int>(
			   pColumns->at( 0 )->get( 0 )->getNotes()->size() ) );
	CPPUNIT_ASSERT( song()->getPath().isEmpty() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testExportLilyPond()
{
	___INFOLOG( "" );
	const QString sPath =
		QFileInfo( helper()->getTestSongPath() ).absolutePath() + "/export.ly";
	QFile::remove( sPath );

	// Warns about the feature being experimental first.
	dialogs()->expectMessageBox( QMessageBox::Information, QMessageBox::Ok );
	helper()->expectFile( sPath );
	helper()->trigger( Action::ExportLilyPond );

	QFile file( sPath );
	CPPUNIT_ASSERT( file.open( QIODevice::ReadOnly | QIODevice::Text ) );
	const QString sTagline =
		QString( "tagline = \"Generated by Hydrogen %1\"" )
			.arg( QString::fromStdString( H2Core::get_version() ) );
	CPPUNIT_ASSERT( QString::fromUtf8( file.readAll() ).contains( sTagline ) );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testOpenPattern()
{
	___INFOLOG( "" );
	const QString sPattern =
		Filesystem::systemPatternsDir() + "/afro-cuban/afro-cuban-1.h2pattern";
	CPPUNIT_ASSERT( QFileInfo::exists( sPattern ) );
	const int nPatterns = song()->getPatternList()->size();
	const auto pBefore = helper()->snapshotSong();

	helper()->expectFile( sPattern );
	helper()->trigger( Action::OpenPattern );

	CPPUNIT_ASSERT_EQUAL( nPatterns + 1, song()->getPatternList()->size() );
	helper()->checkUndoRedo(
		helper()->getUndoStack()->count(), pBefore, helper()->snapshotSong()
	);
	CPPUNIT_ASSERT( helper()->getUndoStack()->count() > 0 );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testQuitCanBeCanceled()
{
	___INFOLOG( "" );
	// Quitting for real would end the test run. Canceling at the question
	// about unsaved changes keeps everything as it was.
	modifySong();
	expectUnsavedChanges( QMessageBox::Cancel );
	helper()->trigger( Action::Quit );

	CPPUNIT_ASSERT( helper()->getMainForm()->isVisible() );
	CPPUNIT_ASSERT( helper()->getHydrogen()->isFullyOperational() );
	CPPUNIT_ASSERT( song()->getIsModified() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testUndoRedo()
{
	___INFOLOG( "" );
	const int nInstruments = instrumentCount();
	helper()->trigger( Action::AddInstrument );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );

	helper()->trigger( Action::Undo );
	CPPUNIT_ASSERT_EQUAL( nInstruments, instrumentCount() );
	helper()->trigger( Action::Redo );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testShowUndoHistory()
{
	___INFOLOG( "" );
	auto pView = undoView();
	CPPUNIT_ASSERT( pView != nullptr );
	CPPUNIT_ASSERT( !pView->isVisible() );

	helper()->trigger( Action::ShowUndoHistory );
	CPPUNIT_ASSERT( pView->isVisible() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testNewDrumkit()
{
	___INFOLOG( "" );
	for ( const auto action :
		  { Action::NewDrumkit, Action::ClearAllInstruments } ) {
		helper()->resetState();
		const auto pBefore = helper()->snapshotSong();

		dialogs()->expectMessageBox(
			QMessageBox::Information, QMessageBox::Cancel
		);
		helper()->trigger( action );
		checkUnchanged( pBefore, "after canceling" );

		dialogs()->expectMessageBox(
			QMessageBox::Information, QMessageBox::Ok
		);
		helper()->trigger( action );
		CPPUNIT_ASSERT( instrumentCount() < 2 );
		helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testSaveDrumkitToSoundLibraryCanBeCanceled()
{
	___INFOLOG( "" );
	// The kit of the test song comes from the system sound library, which
	// can not be written to, so the dialog for saving it elsewhere opens.
	const QString sPath = song()->getDrumkit()->getPath();
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<DrumkitPropertiesDialog>();
	helper()->trigger( Action::SaveDrumkitToSoundLibrary );

	CPPUNIT_ASSERT_EQUAL(
		sPath.toStdString(), song()->getDrumkit()->getPath().toStdString()
	);
	checkUnchanged( pBefore, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testAddInstrument()
{
	___INFOLOG( "" );
	const int nInstruments = instrumentCount();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::AddInstrument );

	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );
	helper()->checkUndoRedo(
		helper()->getUndoStack()->count(), pBefore, helper()->snapshotSong()
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testAddComponentCanBeCanceled()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<AudioFileBrowser>();
	helper()->trigger( Action::AddComponent );

	checkUnchanged( pBefore, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testWindowToggles()
{
	___INFOLOG( "" );
	auto pHydrogenApp = helper()->getHydrogenApp();
	const std::vector<std::pair<Action, QWidget*>> windows{
		{ Action::ShowPlaylist, pHydrogenApp->getPlaylistEditor() },
		{ Action::ShowDirector, pHydrogenApp->getDirector() },
		{ Action::ShowMixer, pHydrogenApp->getMixer() },
		{ Action::ShowRack, pHydrogenApp->getRack() },
	};
	for ( const auto& [action, pWindow] : windows ) {
		const auto sWhat = QString( "window of action [%1]" )
							   .arg( static_cast<int>( action ) );
		CPPUNIT_ASSERT_MESSAGE(
			( sWhat + " initially visible" ).toStdString(),
			!pWindow->isVisible()
		);
		helper()->trigger( action );
		CPPUNIT_ASSERT_MESSAGE(
			( sWhat + " not shown" ).toStdString(), pWindow->isVisible()
		);
		helper()->trigger( action );
		CPPUNIT_ASSERT_MESSAGE(
			( sWhat + " not hidden" ).toStdString(), !pWindow->isVisible()
		);
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testViewToggles()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();

	const bool bAutomation = pPref->getShowAutomationArea();
	helper()->trigger( Action::ShowAutomation );
	CPPUNIT_ASSERT( pPref->getShowAutomationArea() != bAutomation );
	helper()->trigger( Action::ShowAutomation );
	CPPUNIT_ASSERT( pPref->getShowAutomationArea() == bAutomation );

	const bool bPlaybackTrack = pPref->getShowPlaybackTrack();
	helper()->trigger( Action::ShowPlaybackTrack );
	CPPUNIT_ASSERT( pPref->getShowPlaybackTrack() != bPlaybackTrack );
	helper()->trigger( Action::ShowPlaybackTrack );
	CPPUNIT_ASSERT( pPref->getShowPlaybackTrack() == bPlaybackTrack );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testFullscreenToggle()
{
	___INFOLOG( "" );
	auto pMainForm = helper()->getMainForm();
	CPPUNIT_ASSERT( !pMainForm->isFullScreen() );

	helper()->trigger( Action::ShowFullscreen );
	CPPUNIT_ASSERT( pMainForm->isFullScreen() );
	helper()->trigger( Action::ShowFullscreen );
	CPPUNIT_ASSERT( !pMainForm->isFullScreen() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testInfoWindows()
{
	___INFOLOG( "" );
	auto pAudioEngineInfo =
		helper()->getHydrogenApp()->getAudioEngineInfoForm();
	CPPUNIT_ASSERT( !pAudioEngineInfo->isVisible() );
	helper()->trigger( Action::ShowAudioEngineInfo );
	CPPUNIT_ASSERT( pAudioEngineInfo->isVisible() );

	auto pFilesystemInfo = helper()->findTopLevel<FilesystemInfoForm>();
	CPPUNIT_ASSERT( pFilesystemInfo != nullptr );
	CPPUNIT_ASSERT( !pFilesystemInfo->isVisible() );
	helper()->trigger( Action::ShowFilesystemInfo );
	CPPUNIT_ASSERT( pFilesystemInfo->isVisible() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testLogLevels()
{
	___INFOLOG( "" );
	const std::vector<std::pair<Action, unsigned>> levels{
		{ Action::LogLevelNone, Logger::None },
		{ Action::LogLevelError, Logger::Error },
		{ Action::LogLevelWarning, Logger::Error | Logger::Warning },
		{ Action::LogLevelInfo,
		  Logger::Error | Logger::Warning | Logger::Info },
		{ Action::LogLevelDebug,
		  Logger::Error | Logger::Warning | Logger::Info | Logger::Debug },
	};
	// Restored by the fixture.
	for ( const auto& [action, nMask] : levels ) {
		helper()->trigger( action );
		CPPUNIT_ASSERT_EQUAL( nMask, Logger::bit_mask() );
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testOpenLogFile()
{
	___INFOLOG( "" );
	helper()->trigger( Action::OpenLogFile );

	const auto urls = helper()->getUrls()->takeUrls();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( urls.size() ) );
	CPPUNIT_ASSERT( urls[0].isLocalFile() );
	CPPUNIT_ASSERT_EQUAL(
		Filesystem::logFilePath().toStdString(),
		urls[0].toLocalFile().toStdString()
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testDebugPrintObjects()
{
	___INFOLOG( "" );
	std::ostringstream captured;
	auto pOldBuffer = std::cerr.rdbuf( captured.rdbuf() );
	helper()->trigger( Action::DebugPrintObjects );
	std::cerr.rdbuf( pOldBuffer );

	// The object map or, if not compiled in, a notice about it.
	CPPUNIT_ASSERT( !captured.str().empty() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testOpenManual()
{
	___INFOLOG( "" );
	helper()->trigger( Action::OpenManual );

	const auto urls = helper()->getUrls()->takeUrls();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( urls.size() ) );
	// The installed manual or, without, the online one.
	if ( urls[0].isLocalFile() ) {
		CPPUNIT_ASSERT( QFileInfo::exists( urls[0].toLocalFile() ) );
		CPPUNIT_ASSERT(
			urls[0].toLocalFile().startsWith(
				Filesystem::systemDocumentationDir()
			)
		);
	}
	else {
		CPPUNIT_ASSERT_EQUAL(
			std::string(
				"http://hydrogen-music.org/documentation/manual/manual_en.html"
			),
			urls[0].toString().toStdString()
		);
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testShowReportBug()
{
	___INFOLOG( "" );
	helper()->trigger( Action::ShowReportBug );

	const auto urls = helper()->getUrls()->takeUrls();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( urls.size() ) );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "https://github.com/hydrogen-music/hydrogen/issues" ),
		urls[0].toString().toStdString()
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testShowDonate()
{
	___INFOLOG( "" );
	helper()->expectButton( QMessageBox::RejectRole );
	helper()->trigger( Action::ShowDonate );
	CPPUNIT_ASSERT( helper()->getUrls()->takeUrls().isEmpty() );

	helper()->expectButton( QMessageBox::AcceptRole );
	helper()->trigger( Action::ShowDonate );
	const auto urls = helper()->getUrls()->takeUrls();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( urls.size() ) );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "www.paypal.com" ), urls[0].host().toStdString()
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testPreferencesListsExtraCategories()
{
	___INFOLOG( "" );
	using Category = Shortcuts::Category;
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	const auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();

	PreferencesDialog dialog( nullptr );
	auto pCategories =
		dialog.findChild<QTreeWidget*>( "shortcutCategoryListView" );
	auto pList = dialog.findChild<QTreeWidget*>( "shortcutListView" );
	CPPUNIT_ASSERT( pCategories != nullptr && pList != nullptr );

	QStringList categoryLabels;
	for ( int ii = 0; ii < pCategories->topLevelItemCount(); ++ii ) {
		categoryLabels << pCategories->topLevelItem( ii )->text( 0 );
	}
	// Every category holding an action is offered.
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		auto categories = info.extraCategories;
		categories.push_back( info.homeCategory );
		for ( const auto category : categories ) {
			const QString sLabel =
				Shortcuts::categoryToQString( category, *pCommonStrings );
			CPPUNIT_ASSERT_MESSAGE(
				sLabel.toStdString(), categoryLabels.contains( sLabel )
			);
		}
	}
	QStringList expectedLabels;
	for ( const auto category :
		  { Category::MainMenu, Category::MainToolBar,
			Category::VirtualKeyboard, Category::PlaylistEditor,
			Category::PatternEditor,
			Category::SongEditor, Category::Mixer, Category::ComponentEditor,
			Category::InstrumentEditor, Category::SoundLibrary,
			Category::SampleEditor, Category::All } ) {
		expectedLabels << Shortcuts::categoryToQString(
			category, *pCommonStrings
		);
	}
	CPPUNIT_ASSERT_EQUAL(
		expectedLabels.join( "|" ).toStdString(),
		categoryLabels.join( "|" ).toStdString()
	);

	auto selectCategory = [&]( Category category ) {
		const QString sLabel =
			Shortcuts::categoryToQString( category, *pCommonStrings );
		const auto items =
			pCategories->findItems( sLabel, Qt::MatchExactly, 0 );
		CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( items.size() ) );
		emit pCategories->itemClicked( items[0], 0 );
	};
	auto listed = [&]( Action action ) {
		const QString sDescription =
			pShortcuts->describe( action, *pCommonStrings );
		const QString sColumn = Shortcuts::categoriesToQString(
			pShortcuts->getActionInfo( action ), *pCommonStrings
		);
		for ( const auto* pItem :
			  pList->findItems( sDescription, Qt::MatchExactly, 1 ) ) {
			if ( pItem->text( PreferencesDialog::ShortcutColumnCategory ) ==
				 sColumn ) {
				return true;
			}
		}
		return false;
	};

	const std::vector<std::pair<Action, std::vector<Category>>> expected{
		{ Action::NewPattern, { Category::MainMenu, Category::SongEditor } },
		{ Action::ShowMixer, { Category::MainMenu, Category::MainToolBar } },
		{ Action::ImportDrumkit,
		  { Category::MainMenu, Category::SoundLibrary } },
		{ Action::PlayPauseToggleAtCursor,
		  { Category::SongEditor, Category::PatternEditor } },
		{ Action::MasterMute, { Category::Mixer } },
		{ Action::LoadNextDrumkit, { Category::SoundLibrary } },
		{ Action::SelectInstrument,
		  { Category::PatternEditor, Category::Mixer } },
		{ Action::LayerGain, { Category::ComponentEditor } },
	};
	for ( const auto& [action, categories] : expected ) {
		auto all = categories;
		all.push_back( Category::All );
		for ( const auto category : all ) {
			selectCategory( category );
			CPPUNIT_ASSERT_MESSAGE(
				QString( "[%1] in [%2]" )
					.arg( static_cast<int>( action ) )
					.arg( Shortcuts::categoryToQString(
						category, *pCommonStrings
					) )
					.toStdString(),
				listed( action )
			);
		}
	}
	selectCategory( Category::PatternEditor );
	CPPUNIT_ASSERT( !listed( Action::NewPattern ) );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testPreferencesShortcutOrder()
{
	___INFOLOG( "" );
	using Category = Shortcuts::Category;
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	PreferencesDialog dialog( nullptr );
	auto pCategories =
		dialog.findChild<QTreeWidget*>( "shortcutCategoryListView" );
	auto pList = dialog.findChild<QTreeWidget*>( "shortcutListView" );
	auto pDescriptionFilter =
		dialog.findChild<QLineEdit*>( "shortcutDescriptionFilter" );
	CPPUNIT_ASSERT(
		pCategories != nullptr && pList != nullptr &&
		pDescriptionFilter != nullptr
	);

	auto selectCategory = [&]( Category category ) {
		const QString sLabel =
			Shortcuts::categoryToQString( category, *pCommonStrings );
		const auto items =
			pCategories->findItems( sLabel, Qt::MatchExactly, 0 );
		CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( items.size() ) );
		emit pCategories->itemClicked( items[0], 0 );
	};
	auto checkSortedByCategory = [&]() {
		CPPUNIT_ASSERT( pList->isSortingEnabled() );
		CPPUNIT_ASSERT_EQUAL(
			static_cast<int>( PreferencesDialog::ShortcutColumnCategory ),
			pList->header()->sortIndicatorSection()
		);
		CPPUNIT_ASSERT_EQUAL(
			Qt::AscendingOrder, pList->header()->sortIndicatorOrder()
		);
	};
	auto checkInIdOrder = [&]( Category category ) {
		CPPUNIT_ASSERT( !pList->isSortingEnabled() );
		CPPUNIT_ASSERT( pList->topLevelItemCount() > 1 );
		int nLastId = -1;
		for ( int ii = 0; ii < pList->topLevelItemCount(); ++ii ) {
			auto pItem =
				dynamic_cast<IndexedTreeItem*>( pList->topLevelItem( ii ) );
			CPPUNIT_ASSERT( pItem != nullptr );
			CPPUNIT_ASSERT_MESSAGE(
				QString( "[%1] listed after [%2] in [%3]" )
					.arg( pItem->getId() )
					.arg( nLastId )
					.arg( Shortcuts::categoryToQString(
						category, *pCommonStrings
					) )
					.toStdString(),
				pItem->getId() >= nLastId
			);
			nLastId = pItem->getId();
		}
	};

	// "All" is selected when the dialog opens.
	checkSortedByCategory();

	for ( const auto category :
		  { Category::MainMenu, Category::Mixer, Category::SoundLibrary } ) {
		selectCategory( category );
		checkInIdOrder( category );
	}

	// Filtering keeps the order.
	selectCategory( Category::MainMenu );
	pDescriptionFilter->setText( "e" );
	emit pDescriptionFilter->textEdited( "e" );
	checkInIdOrder( Category::MainMenu );

	selectCategory( Category::All );
	checkSortedByCategory();
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuTest::testPreferencesShowsArgumentCount()
{
	___INFOLOG( "" );
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	const auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	const int nColumn = PreferencesDialog::ShortcutColumnArguments;

	PreferencesDialog dialog( nullptr );
	auto pList = dialog.findChild<QTreeWidget*>( "shortcutListView" );
	CPPUNIT_ASSERT( pList != nullptr );
	CPPUNIT_ASSERT_EQUAL( 4, pList->columnCount() );
	CPPUNIT_ASSERT_EQUAL(
		pCommonStrings->getPreferencesShortcutArguments().toStdString(),
		pList->headerItem()->text( nColumn ).toStdString()
	);
	CPPUNIT_ASSERT_EQUAL(
		pCommonStrings->getPreferencesShortcutArgumentsToolTip().toStdString(),
		pList->headerItem()->toolTip( nColumn ).toStdString()
	);
	// The other columns keep their widths.
	CPPUNIT_ASSERT_EQUAL(
		120, pList->header()->sectionSize(
				 PreferencesDialog::ShortcutColumnShortcut
			 )
	);
	CPPUNIT_ASSERT_EQUAL(
		200, pList->header()->sectionSize(
				 PreferencesDialog::ShortcutColumnDescription
			 )
	);
	CPPUNIT_ASSERT( pList->header()->sectionSize( nColumn ) <= 50 );

	const std::vector<std::pair<Action, int>> expected{
		{ Action::InstrumentVolumeIncrease, 0 },
		{ Action::SelectInstrument, 1 },
		{ Action::StripVolume, 2 },
	};
	for ( const auto& [action, nArguments] : expected ) {
		const auto items = pList->findItems(
			pShortcuts->describe( action, *pCommonStrings ), Qt::MatchExactly,
			PreferencesDialog::ShortcutColumnDescription
		);
		CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( items.size() ) );
		CPPUNIT_ASSERT_EQUAL(
			QString::number( nArguments ).toStdString(),
			items[0]->text( nColumn ).toStdString()
		);
	}
	___INFOLOG( "passed" );
}
