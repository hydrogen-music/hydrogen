/*
 * Hydrogen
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
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#include "PluginUiModelTest.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Event.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Midi/MidiInstrumentMap.h>
#include <core/Preferences/Preferences.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>

#include <plugin/HydrogenPlugin.h>
#include <plugin/ui/PluginUiEngineSink.h>
#include <plugin/ui/PluginUiLandingModel.h>
#include <plugin/ui/PluginUiMappingModel.h>
#include <plugin/ui/PluginUiMixerModel.h>
#include <core/CommonStrings.h>

#include <algorithm>
#include <optional>

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QTranslator>

#include "TestHelper.h"

using namespace H2Core;

void PluginUiModelTest::testLandingLoadCommands()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	// A model without a plugin refuses every command instead of crashing.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.loadSong(
		H2TEST_FILE( "functional/test_adsr.h2song" ) ) );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );

	// Song: load + install — a new song object replaces the empty one and
	// setSong loads the installed kit's samples (ASSERT_SONG; the fixture's
	// broken absolute drumkitPath forces the name-based kit lookup through
	// the data folders).
	auto pSongBefore = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSongBefore != nullptr );
	CPPUNIT_ASSERT( model.loadSong(
		H2TEST_FILE( "functional/test_adsr.h2song" ) ) );
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	CPPUNIT_ASSERT( pSong->getAllNotes().size() > 0 );
	CPPUNIT_ASSERT( pSong != pSongBefore );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Song );
	ASSERT_SONG( pSong );

	// An unloadable path leaves the current song untouched.
	CPPUNIT_ASSERT( ! model.loadSong( "/nonexistent/nope.h2song" ) );
	CPPUNIT_ASSERT( pHydrogen->getSong() == pSong );

	// Clearing the song installs an empty one
	CPPUNIT_ASSERT( model.clearSong() );
	CPPUNIT_ASSERT( pHydrogen->getSong() != nullptr );
	CPPUNIT_ASSERT( pHydrogen->getSong() != pSong );
	CPPUNIT_ASSERT( pHydrogen->getSong()->getAllNotes().size() == 0 );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Song );

	// Drumkit: load + install into the current song.
	CPPUNIT_ASSERT( model.loadDrumkit(
		TestHelper::get_instance()->getDataDir() + "/drumkits/GMRockKit" ) );
	auto pDrumkit = pHydrogen->getSong()->getDrumkit();
	CPPUNIT_ASSERT( pDrumkit != nullptr );
	CPPUNIT_ASSERT( pDrumkit->getName() == "GMRockKit" );

	// An unloadable path leaves the current kit untouched.
	CPPUNIT_ASSERT( ! model.loadDrumkit( "/nonexistent/nope" ) );
	CPPUNIT_ASSERT( pHydrogen->getSong()->getDrumkit() == pDrumkit );

	// Pattern: load + install it. Note that this also replaces the current song
	// with a new and empty one.
	CPPUNIT_ASSERT( model.loadPattern(
		H2TEST_FILE( "pattern/pattern.h2pattern" ) ) );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );
	auto pNewSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != pNewSong );
	CPPUNIT_ASSERT( pNewSong != nullptr );
	auto pPatternList = pNewSong->getPatternList();
	CPPUNIT_ASSERT( pPatternList != nullptr );
	CPPUNIT_ASSERT( pPatternList->size() > 0 );
	CPPUNIT_ASSERT( pPatternList->get( 0 ) != nullptr );
	CPPUNIT_ASSERT( pPatternList->get( 0 )->getName() == "pat" );
	CPPUNIT_ASSERT( pHydrogen->getPatternMode() == Song::PatternMode::Selected );

	// A second load replacing the song as well.
	CPPUNIT_ASSERT( model.loadPattern(
		H2TEST_FILE( "pattern/empty.h2pattern" ) ) );
	auto pNewSong2 = pHydrogen->getSong();
	CPPUNIT_ASSERT( pNewSong2 != pNewSong );
	CPPUNIT_ASSERT( pNewSong2 != nullptr );
	auto pPatternList2 = pNewSong2->getPatternList();
	CPPUNIT_ASSERT( pPatternList2 != nullptr );
	CPPUNIT_ASSERT( pPatternList2->size() > 0 );
	CPPUNIT_ASSERT( pPatternList2->get( 0 ) != nullptr );
	CPPUNIT_ASSERT( pPatternList2->get( 0 )->getName() == "Pattern" );

	// An unloadable path leaves the pattern and song untouched.
	CPPUNIT_ASSERT( ! model.loadPattern( "/nonexistent/nope.h2pattern" ) );
	CPPUNIT_ASSERT( pNewSong2 == pHydrogen->getSong() );

	// Editor button: forwards to the plugin's editor seam. No process
	// spawn in the unit test — the always-on session (UI-3) serves the
	// endpoint already.
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/false ) );
	CPPUNIT_ASSERT( ! plugin.getEditorEndpoint().isEmpty() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingActionStatus()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	// A fresh model has no failure to report.
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );

	// A model without a plugin refuses every command — each records
	// which action failed.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.loadSong( "/nonexistent/nope.h2song" ) );
	CPPUNIT_ASSERT( orphanModel.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadSong );
	CPPUNIT_ASSERT( ! orphanModel.loadPattern(
						"/nonexistent/nope.h2pattern" ) );
	CPPUNIT_ASSERT( orphanModel.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadPattern );
	CPPUNIT_ASSERT( ! orphanModel.loadDrumkit( "/nonexistent/nope" ) );
	CPPUNIT_ASSERT( orphanModel.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadDrumkit );
	CPPUNIT_ASSERT( ! orphanModel.openEditor( /*bLaunchProcess=*/false ) );
	CPPUNIT_ASSERT( orphanModel.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::OpenEditor );

	// Successful commands clear the line.
	CPPUNIT_ASSERT( model.loadSong(
		H2TEST_FILE( "functional/test_adsr.h2song" ) ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );

	// A failing load records its action...
	CPPUNIT_ASSERT( ! model.loadSong( "/nonexistent/nope.h2song" ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadSong );

	// ...and the next successful command clears it again.
	CPPUNIT_ASSERT( model.loadDrumkit(
		TestHelper::get_instance()->getDataDir() + "/drumkits/GMRockKit" ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );
	CPPUNIT_ASSERT( ! model.loadDrumkit( "/nonexistent/nope" ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadDrumkit );

	CPPUNIT_ASSERT( model.loadPattern(
		H2TEST_FILE( "pattern/pattern.h2pattern" ) ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );
	CPPUNIT_ASSERT( ! model.loadPattern( "/nonexistent/nope.h2pattern" ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::LoadPattern );

	// Clearing the song is not status-worthy: it resets the line (its
	// rare internal failures stay log-only; the info section shows
	// the unchanged song).
	CPPUNIT_ASSERT( model.clearSong() );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingDialogDirectories()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	auto pPreferences = plugin.getHydrogen()->getPreferences();
	CPPUNIT_ASSERT( pPreferences != nullptr );

	// Preferences are process-wide: pin both members so loads issued
	// by earlier tests can't leak into the assertions below.
	pPreferences->setLastOpenSongDirectory( Filesystem::userPatternsDir() );
	pPreferences->setLastOpenPatternDirectory( Filesystem::userSongsDir() );

	// A song load moves exactly the song member — to the picked
	// file's folder.
	CPPUNIT_ASSERT( model.loadSong(
		H2TEST_FILE( "functional/test_adsr.h2song" ) ) );
	CPPUNIT_ASSERT( pPreferences->getLastOpenSongDirectory() ==
		QFileInfo( H2TEST_FILE( "functional/test_adsr.h2song" ) )
			.absolutePath() );
	CPPUNIT_ASSERT( pPreferences->getLastOpenPatternDirectory() ==
		Filesystem::userSongsDir() );

	// The OK intent counts even when the load fails: the user picked
	// this folder, so the next dialog opens there.
	CPPUNIT_ASSERT( ! model.loadSong( "/nonexistent/nope.h2song" ) );
	CPPUNIT_ASSERT( pPreferences->getLastOpenSongDirectory() ==
		QFileInfo( "/nonexistent/nope.h2song" ).absolutePath() );

	// Pattern loads are symmetric and touch only the pattern member.
	CPPUNIT_ASSERT( model.loadPattern(
		H2TEST_FILE( "pattern/pattern.h2pattern" ) ) );
	CPPUNIT_ASSERT( pPreferences->getLastOpenPatternDirectory() ==
		QFileInfo( H2TEST_FILE( "pattern/pattern.h2pattern" ) )
			.absolutePath() );
	CPPUNIT_ASSERT( pPreferences->getLastOpenSongDirectory() ==
		QFileInfo( "/nonexistent/nope.h2song" ).absolutePath() );

	CPPUNIT_ASSERT( ! model.loadPattern( "/nonexistent/nope.h2pattern" ) );
	CPPUNIT_ASSERT( pPreferences->getLastOpenPatternDirectory() ==
		QFileInfo( "/nonexistent/nope.h2pattern" ).absolutePath() );

	// The default-path accessors: a readable remembered folder wins,
	// an unreadable one falls back to the user dir.
	pPreferences->setLastOpenSongDirectory( Filesystem::userPatternsDir() );
	CPPUNIT_ASSERT( model.songDialogDefaultPath() ==
		Filesystem::userPatternsDir() );
	pPreferences->setLastOpenSongDirectory( "/nonexistent/dir" );
	CPPUNIT_ASSERT( model.songDialogDefaultPath() ==
		Filesystem::userSongsDir() );

	pPreferences->setLastOpenPatternDirectory( Filesystem::userSongsDir() );
	CPPUNIT_ASSERT( model.patternDialogDefaultPath() ==
		Filesystem::userSongsDir() );
	pPreferences->setLastOpenPatternDirectory( "/nonexistent/dir" );
	CPPUNIT_ASSERT( model.patternDialogDefaultPath() ==
		Filesystem::userPatternsDir() );

	// The editor browser's default path: the current executable's
	// folder when that is a readable directory (an override next to
	// a custom build), else the home directory. The automatic
	// resolution depends on the build tree (PATH fallback vs. an
	// executable next to the test binary), so pin the contract, not a
	// specific folder.
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	const QFileInfo defaultEditorInfo( model.editorExecutable() );
	CPPUNIT_ASSERT( ! model.editorExecutable().isEmpty() );
	if ( defaultEditorInfo.isAbsolute() &&
		 Filesystem::dirReadable( defaultEditorInfo.absolutePath(),
								  /*bSilent=*/true ) ) {
		CPPUNIT_ASSERT( model.editorDialogDefaultPath() ==
			defaultEditorInfo.absolutePath() );
	} else {
		CPPUNIT_ASSERT( model.editorDialogDefaultPath() ==
			QDir::homePath() );
	}
	// An override pointing into a readable folder opens there...
	const QString sExistingDir = QFileInfo(
		H2TEST_FILE( "pattern/pattern.h2pattern" ) ).absolutePath();
	CPPUNIT_ASSERT( model.setEditorExecutable(
		sExistingDir + "/fake-editor" ) );
	CPPUNIT_ASSERT( model.editorDialogDefaultPath() == sExistingDir );
	// ...and one pointing nowhere falls back to home.
	CPPUNIT_ASSERT( model.setEditorExecutable( "/nonexistent/hydrogen" ) );
	CPPUNIT_ASSERT( model.editorDialogDefaultPath() == QDir::homePath() );
	// The preference is process-wide: restore the automatic
	// resolution for the tests that follow.
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );

	// Without a plugin the accessors answer the stock user dirs.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( orphanModel.songDialogDefaultPath() ==
		Filesystem::userSongsDir() );
	CPPUNIT_ASSERT( orphanModel.patternDialogDefaultPath() ==
		Filesystem::userPatternsDir() );
	CPPUNIT_ASSERT( orphanModel.editorDialogDefaultPath() ==
		QDir::homePath() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingDrumkitListing()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	// A model without a plugin reports an empty listing instead of
	// crashing.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( orphanModel.drumkits().empty() );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );

	// The database populates asynchronously at startup; the picker
	// only shows stable results once the initial scan finished.
	pHydrogen->getSoundLibraryDatabase()->waitForInitialScan();

	const auto kits = model.drumkits();
	CPPUNIT_ASSERT( ! kits.empty() );

	// Sorted by name, case-insensitive.
	for ( std::size_t ii = 1; ii < kits.size(); ++ii ) {
		CPPUNIT_ASSERT( kits[ ii - 1 ].sName.compare(
			kits[ ii ].sName, Qt::CaseInsensitive ) <= 0 );
	}

	// The repo's GMRockKit is listed with its drumkit.xml metadata;
	// the info is plain text (HTML tags stripped for the tooltip).
	const auto it = std::find_if(
		kits.begin(), kits.end(),
		[]( const PluginUiLandingModel::DrumkitSummary& kit ) {
			return kit.sName == "GMRockKit";
		} );
	CPPUNIT_ASSERT( it != kits.end() );
	CPPUNIT_ASSERT( it->sAuthor == "Glen MacArthur / Sebastian Moors" );
	CPPUNIT_ASSERT( it->sLicense == "GPL" );
	CPPUNIT_ASSERT( it->nVersion == 0 );
	// The database keys kits by their canonical drumkit.xml path.
	CPPUNIT_ASSERT( it->sPath.endsWith( "drumkits/GMRockKit/drumkit.xml" ) );
	CPPUNIT_ASSERT( it->sInfo.contains(
		"A Sampled 5pc Pearl DX Series Drumkit." ) );
	CPPUNIT_ASSERT( ! it->sInfo.contains( "<" ) );

	// Paths are unique — they are the picker's selection key.
	for ( std::size_t ii = 0; ii < kits.size(); ++ii ) {
		for ( std::size_t jj = ii + 1; jj < kits.size(); ++jj ) {
			CPPUNIT_ASSERT( kits[ ii ].sPath != kits[ jj ].sPath );
		}
	}

	// Selecting a row loads the kit: a summary's path installs the kit
	// it describes.
	CPPUNIT_ASSERT( model.loadDrumkit( it->sPath ) );
	auto pDrumkit = pHydrogen->getSong()->getDrumkit();
	CPPUNIT_ASSERT( pDrumkit != nullptr );
	CPPUNIT_ASSERT( pDrumkit->getName() == "GMRockKit" );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingEditorExecutable()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	// A model without a plugin has no executable and refuses the
	// override.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( orphanModel.editorExecutable().isEmpty() );
	CPPUNIT_ASSERT(
		! orphanModel.setEditorExecutable( "/nonexistent/hydrogen" ) );

	// Default: the resolved binary — never empty (the PATH fallback
	// names the bare executable). Clear whatever override the ambient
	// user config carries first, so this is the automatic resolution.
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	const QString sDefault = model.editorExecutable();
	CPPUNIT_ASSERT( ! sDefault.isEmpty() );

	// An explicit override wins; clearing it restores the default.
	CPPUNIT_ASSERT( model.setEditorExecutable( "/nonexistent/hydrogen" ) );
	CPPUNIT_ASSERT( model.editorExecutable() == "/nonexistent/hydrogen" );
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	CPPUNIT_ASSERT( model.editorExecutable() == sDefault );

	// The override is what launches: opening without spawning still
	// serves the endpoint (the test acts as the editor itself).
	CPPUNIT_ASSERT( model.setEditorExecutable( "/nonexistent/hydrogen" ) );
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/false ) );
	CPPUNIT_ASSERT( ! plugin.getEditorEndpoint().isEmpty() );

	// A nonsense binary must fail the launch synchronously — surfacing
	// the failure (status line) instead of silently never starting —
	// and leave the editor closed so a corrected binary can retry.
	plugin.closeEditor();
	CPPUNIT_ASSERT( ! model.openEditor( /*bLaunchProcess=*/true ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::OpenEditor );
	CPPUNIT_ASSERT( ! plugin.isEditorOpen() );
	// Recovery: a later open without spawning succeeds and clears the
	// failure.
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/false ) );
	CPPUNIT_ASSERT( model.lastFailedAction() ==
					PluginUiLandingModel::FailedAction::None );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingEditorExecutablePersistence()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	PluginUiLandingModel model( &plugin );
	auto pPreferences = plugin.getHydrogen()->getPreferences();
	CPPUNIT_ASSERT( pPreferences != nullptr );

	// The override is a preference, not session state: it lands in the
	// instance's Preferences (base layer, ADR 0022) and survives a config
	// save/load cycle.
	CPPUNIT_ASSERT( model.setEditorExecutable( "/opt/hydrogen-editor" ) );
	CPPUNIT_ASSERT( pPreferences->getPluginEditorBinary() ==
					"/opt/hydrogen-editor" );

	const QString sCopyPath =
		Filesystem::tmpDir().append( "pluginEditorBinary.conf" );
	CPPUNIT_ASSERT( pPreferences->saveCopyAs( sCopyPath, true ) );
	auto pLoaded = Preferences::load( sCopyPath, true, nullptr );
	CPPUNIT_ASSERT( pLoaded != nullptr );
	CPPUNIT_ASSERT( pLoaded->getPluginEditorBinary() ==
					"/opt/hydrogen-editor" );
	Filesystem::rm( sCopyPath, false, true );

	// Clearing the override persists as well (automatic resolution again).
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	CPPUNIT_ASSERT( pPreferences->getPluginEditorBinary().isEmpty() );

	___INFOLOG( "passed" );
}

namespace {
/** Line count of the marker file the fake editor appends to — one
 * line per editor run observed. */
int markerLineCount( const QString& sPath )
{
	QFile file( sPath );
	if ( ! file.exists() ) {
		return 0;
	}
	if ( ! file.open( QIODevice::ReadOnly | QIODevice::Text ) ) {
		return -1;
	}
	int nLines = 0;
	while ( ! file.atEnd() ) {
		if ( ! file.readLine().trimmed().isEmpty() ) {
			++nLines;
		}
	}
	return nLines;
}

/** Bounded wait until the marker file holds at least @a nExpected
 * lines. Deliberately without any Qt event pumping: the condition
 * under test is exactly a host that never runs an event loop. */
bool waitForMarkerLines( const QString& sPath, int nExpected, int nTimeoutMs )
{
	for ( int nElapsed = 0; nElapsed < nTimeoutMs; nElapsed += 10 ) {
		if ( markerLineCount( sPath ) >= nExpected ) {
			return true;
		}
		QThread::msleep( 10 );
	}
	return markerLineCount( sPath ) >= nExpected;
}

/** A launchable stand-in editor: appends one line to @a sMarker per
 * run and exits at once — the exact shape of an editor the user
 * closed (or that exited before showing a window). Returns the
 * script's path. */
QString makeFakeEditor( const QString& sDir, const QString& sMarker )
{
#if defined( _WIN32 )
	// A batch file counts as executable for QFileInfo on Windows, and
	// CreateProcess runs it through cmd.exe.
	const QString sScript = QDir( sDir ).filePath( "fake-editor.bat" );
	QFile file( sScript );
	CPPUNIT_ASSERT( file.open( QIODevice::WriteOnly | QIODevice::Text ) );
	CPPUNIT_ASSERT( file.write(
		( "@echo x>>\"" + QDir::toNativeSeparators( sMarker ) + "\"\r\n" )
			.toUtf8() ) > 0 );
	file.close();
#else
	const QString sScript = QDir( sDir ).filePath( "fake-editor" );
	QFile file( sScript );
	CPPUNIT_ASSERT( file.open( QIODevice::WriteOnly | QIODevice::Text ) );
	CPPUNIT_ASSERT( file.write(
		( "#!/bin/sh\nprintf 'x\\n' >> \"" + sMarker + "\"\n" ).toUtf8() )
		> 0 );
	file.close();
	QFile::setPermissions( sScript, QFile::permissions( sScript ) |
								  QFileDevice::ExeOwner | QFileDevice::ExeUser );
#endif
	return sScript;
}

/** A stand-in editor that crashes: appends one line to @a sMarker per
 * run, then dies the way QProcess reports as CrashExit — by signal on
 * Unix, with an NTSTATUS-range exit code on Windows (Qt's Windows
 * backend maps exit codes in [0x80000000, 0xD0000000) onto
 * CrashExit; -1073741819 is 0xC0000005, STATUS_ACCESS_VIOLATION).
 * Returns the script's path. */
QString makeCrashingEditor( const QString& sDir, const QString& sMarker )
{
#if defined( _WIN32 )
	const QString sScript = QDir( sDir ).filePath( "crashing-editor.bat" );
	QFile file( sScript );
	CPPUNIT_ASSERT( file.open( QIODevice::WriteOnly | QIODevice::Text ) );
	CPPUNIT_ASSERT( file.write(
		( "@echo x>>\"" + QDir::toNativeSeparators( sMarker )
		  + "\"\r\n@exit -1073741819\r\n" ).toUtf8() ) > 0 );
	file.close();
#else
	const QString sScript = QDir( sDir ).filePath( "crashing-editor" );
	QFile file( sScript );
	CPPUNIT_ASSERT( file.open( QIODevice::WriteOnly | QIODevice::Text ) );
	CPPUNIT_ASSERT( file.write(
		( "#!/bin/sh\nprintf 'x\\n' >> \"" + sMarker + "\"\nkill -9 $$\n" )
			.toUtf8() ) > 0 );
	file.close();
	QFile::setPermissions( sScript, QFile::permissions( sScript ) |
								  QFileDevice::ExeOwner | QFileDevice::ExeUser );
#endif
	return sScript;
}
} // namespace

void PluginUiModelTest::testLandingEditorReopenAfterProcessExit()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	QTemporaryDir tmp;
	CPPUNIT_ASSERT( tmp.isValid() );
	const QString sMarker = QDir( tmp.path() ).filePath( "editor-runs" );
	const QString sScript = makeFakeEditor( tmp.path(), sMarker );

	// First open: the stand-in runs once (the marker gains its first
	// line) — the launch itself works without an event loop, the
	// fork/exec in QProcess::start() is synchronous.
	CPPUNIT_ASSERT( model.setEditorExecutable( sScript ) );
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/true ) );
	CPPUNIT_ASSERT( waitForMarkerLines( sMarker, 1, 2000 ) );

	// The stand-in has exited by now. A plugin host never runs a Qt
	// event loop, so QProcess's exit signals never dispatch on their
	// own — polling must notice the ended process.
	QThread::msleep( 300 );
	CPPUNIT_ASSERT( ! plugin.isEditorProcessRunning() );
	CPPUNIT_ASSERT( ! plugin.isEditorOpen() );

	// The reported bug: after the editor process ended, a retry —
	// with any binary, PATH form or absolute path — must actually
	// spawn again instead of silently reporting success.
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/true ) );
	CPPUNIT_ASSERT( waitForMarkerLines( sMarker, 2, 2000 ) );

	// Leave the override clean for the tests that follow.
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	plugin.closeEditor();

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingEditorCrashRespawnViaPoll()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	QTemporaryDir tmp;
	CPPUNIT_ASSERT( tmp.isValid() );
	const QString sMarker = QDir( tmp.path() ).filePath( "editor-crashes" );
	const QString sScript = makeCrashingEditor( tmp.path(), sMarker );

	// The user opens the editor; the stand-in records its run and
	// dies by signal — a crash, not a clean close.
	CPPUNIT_ASSERT( model.setEditorExecutable( sScript ) );
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/true ) );
	CPPUNIT_ASSERT( waitForMarkerLines( sMarker, 1, 2000 ) );

	// The idle path (LV2 ui:idleInterface / CLAP timer-support) has
	// no event loop either: it reconciles by polling, one crash per
	// tick. ADR 0016 bounds the auto-respawn — one user launch plus
	// three respawns leaves four recorded runs.
	for ( int ii = 0; ii < 250 && markerLineCount( sMarker ) < 4; ++ii ) {
		plugin.isEditorProcessRunning();
		QThread::msleep( 20 );
	}
	CPPUNIT_ASSERT_EQUAL( 4, markerLineCount( sMarker ) );

	// The bound held: no fifth run, the editor is reported closed,
	// and no process is left behind.
	QThread::msleep( 200 );
	plugin.isEditorProcessRunning();
	CPPUNIT_ASSERT_EQUAL( 4, markerLineCount( sMarker ) );
	CPPUNIT_ASSERT( ! plugin.isEditorOpen() );
	CPPUNIT_ASSERT( ! plugin.isEditorProcessRunning() );

	// ADR 0016's recovery: the user's next open gets a fresh respawn
	// budget — a persistently crashing editor does not brick the
	// plugin.
	CPPUNIT_ASSERT( model.openEditor( /*bLaunchProcess=*/true ) );
	CPPUNIT_ASSERT( waitForMarkerLines( sMarker, 5, 2000 ) );

	// Leave the override clean for the tests that follow.
	CPPUNIT_ASSERT( model.setEditorExecutable( "" ) );
	plugin.closeEditor();

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingEmbedSamplesPreference()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	PluginUiLandingModel model( &plugin );
	auto pPreferences = plugin.getHydrogen()->getPreferences();
	CPPUNIT_ASSERT( pPreferences != nullptr );

	// The checkbox is a preference, not session state: the model serves
	// the instance's base-layer value and the toggle writes it — the
	// same seam the CLAP/LV2 state saves read.
	CPPUNIT_ASSERT( model.setPluginStateEmbedSamples( false ) );
	CPPUNIT_ASSERT( ! model.pluginStateEmbedSamples() );
	CPPUNIT_ASSERT( pPreferences->getPluginStateEmbedSamples() == false );
	CPPUNIT_ASSERT( model.setPluginStateEmbedSamples( true ) );
	CPPUNIT_ASSERT( model.pluginStateEmbedSamples() );
	CPPUNIT_ASSERT( pPreferences->getPluginStateEmbedSamples() == true );

	// A model without a plugin has nothing to toggle; its read serves
	// the default behavior.
	PluginUiLandingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.setPluginStateEmbedSamples( false ) );
	CPPUNIT_ASSERT( orphanModel.pluginStateEmbedSamples() );

	// The value survives a config save/load cycle — the regular config
	// files carry it, not just the plugin state.
	CPPUNIT_ASSERT( model.setPluginStateEmbedSamples( false ) );
	const QString sCopyPath =
		Filesystem::tmpDir().append( "pluginStateEmbedSamples.conf" );
	CPPUNIT_ASSERT( pPreferences->saveCopyAs( sCopyPath, true ) );
	auto pLoaded = Preferences::load( sCopyPath, true, nullptr );
	CPPUNIT_ASSERT( pLoaded != nullptr );
	CPPUNIT_ASSERT( pLoaded->getPluginStateEmbedSamples() == false );
	Filesystem::rm( sCopyPath, false, true );

	// A config from before the row existed: the constructor default
	// applies — old configs keep embedding.
	auto pLegacy = Preferences::load(
		H2TEST_FILE( "preferences/legacy-1.2.conf" ), true, nullptr );
	CPPUNIT_ASSERT( pLegacy != nullptr );
	CPPUNIT_ASSERT( pLegacy->getPluginStateEmbedSamples() == true );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingSongLabel()
{
	___INFOLOG( "" );

	const QString sHome = "/home/user";
	const auto label = [&]( const QString& sName, const QString& sPath ) {
		return PluginUiLandingModel::songLabel( sName, sPath, sHome );
	};
	// The label shows the path with the platform's own separators.
	const auto native = []( const QString& sLabel ) {
		return QDir::toNativeSeparators( sLabel ).toStdString();
	};

	// Below the home folder, which is abbreviated by a tilde.
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (~/beat.h2song)" ),
		label( "Beat", "/home/user/beat.h2song" ).toStdString() );
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (~/music/beat.h2song)" ),
		label( "Beat", "/home/user/music/beat.h2song" ).toStdString() );
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (~/music/songs/beat.h2song)" ),
		label( "Beat", "/home/user/music/songs/beat.h2song" ).toStdString() );
	// Deeper folders keep the two closest to the file.
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (~/.../2026/live/beat.h2song)" ),
		label( "Beat", "/home/user/music/hydrogen/2026/live/beat.h2song" )
			.toStdString() );
	// A folder that merely starts like the home folder is not below it.
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (/home/user2/beat.h2song)" ),
		label( "Beat", "/home/user2/beat.h2song" ).toStdString() );
	// Outside the home folder the root folder is kept.
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (/mnt/.../b/c/beat.h2song)" ),
		label( "Beat", "/mnt/data/a/b/c/beat.h2song" ).toStdString() );
	CPPUNIT_ASSERT_EQUAL(
		native( "Beat (/beat.h2song)" ),
		label( "Beat", "/beat.h2song" ).toStdString() );

	// A song never saved has no path: its name alone.
	CPPUNIT_ASSERT_EQUAL(
		QString( "Beat" ).toStdString(), label( "Beat", "" ).toStdString() );
	// Without a name the path stands alone.
	CPPUNIT_ASSERT_EQUAL(
		native( "~/beat.h2song" ),
		label( "", "/home/user/beat.h2song" ).toStdString() );
	// No song: empty, which the view shows as a dash.
	CPPUNIT_ASSERT( label( "", "" ).isEmpty() );

#ifdef Q_OS_WIN
	// Native Windows paths: backslashes, drive letters, and UNC shares.
	const auto winLabel = []( const QString& sPath ) {
		return PluginUiLandingModel::songLabel(
				   "Beat", sPath, "C:\\Users\\user" )
			.toStdString();
	};
	CPPUNIT_ASSERT_EQUAL(
		std::string( "Beat (~\\music\\beat.h2song)" ),
		winLabel( "C:\\Users\\user\\music\\beat.h2song" ) );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "Beat (D:\\...\\c\\d\\beat.h2song)" ),
		winLabel( "D:\\a\\b\\c\\d\\beat.h2song" ) );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "Beat (\\\\server\\...\\b\\c\\beat.h2song)" ),
		winLabel( "\\\\server\\share\\a\\b\\c\\beat.h2song" ) );
#endif

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testHtmlToPlainText()
{
	___INFOLOG( "" );

	// The reference battery: every expected output below was produced by
	// the QtGui template itself —
	// QTextDocumentFragment::fromHtml( html ).toPlainText() — the exact
	// path the GUI's InfoView tooltip takes with a drumkit's <info>
	// (reference Qt 6.8.2). The plugin UI links QtCore only, so the
	// model reimplements those semantics and this table pins them
	// case-by-case: tags dropped, entities decoded, block boundaries as
	// newlines, whitespace collapsed per white-space mode, tables as
	// gridded cells.
	struct Case {
		const char* szName;
		const char* szHtml;
		const char* szExpected;
	};
	const Case cases[] = {
		{ "gmrockkit-info", "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\" \"http://www.w3.org/TR/REC-html40/strict.dtd\">\n<html><head><meta name=\"qrichtext\" content=\"1\" /><style type=\"text/css\">\np, li { white-space: pre-wrap; }\n</style></head><body style=\" font-family:'Lucida Grande'; font-size:10pt; font-weight:400; font-style:normal;\">\n<p style=\" margin-top:0px; margin-bottom:0px; margin-left:0px; margin-right:0px; -qt-block-indent:0; text-indent:0px;\">A Sampled 5pc Pearl DX Series Drumkit.</p></body></html>", "A Sampled 5pc Pearl DX Series Drumkit." },
		{ "two-paragraphs", "<p>Hello</p><p>World</p>", "Hello\nWorld" },
		{ "br", "a<br>b", "a\nb" },
		{ "br-br", "a<br><br>b", "a\n\nb" },
		{ "p-br-p", "<p>a</p><br><p>b</p>", "a\n\n\nb" },
		{ "entities", "&amp; &lt; &gt; &quot; &nbsp;&#65;&apos;", "& < > \"  A'" },
		{ "nbsp-between", "a&nbsp;b", "a b" },
		{ "head-noise", "<html><head><style>p { color: red }</style><script>var x = 1;</script><title>T</title></head><body><p>text</p></body></html>", "text" },
		{ "comment", "a<!-- hidden -->b", "ab" },
		{ "space-run", "<p>a    b</p>", "a b" },
		{ "blank-lines", "a\n\nb", "a b" },
		{ "padded-block", "<p>  padded  </p>", "padded " },
		{ "inline-tags", "<p><b>bold</b> normal</p>", "bold normal" },
		{ "empty", "", "" },
		{ "plain", "just text", "just text" },
		{ "list", "<ul><li>one</li><li>two</li></ul>", "one\ntwo" },
		{ "bogus-entity", "&bogus; &#x41; &#66;", "&bogus; A B" },
		{ "table", "<table><tr><td>x</td><td>y</td></tr></table>", "\nx\ny\n" },
		{ "upper-tags", "<P>Hello</P>", "Hello" },
		{ "stray-lt", "a < b", "a " },
		{ "unterminated-tag", "a<b", "a" },
		{ "nested-blocks", "<div><p>a</p><p>b</p></div>", "a\nb" },
		{ "newline-in-block", "<p>line1\nline2</p>", "line1 line2" },
		{ "no-close", "text1<p>text2", "text1\ntext2" },
		{ "hr", "a<hr>b", "a\n\nb" },
		{ "heading", "<h1>Title</h1><p>Body</p>", "Title\nBody" },
		{ "pre", "<pre>  keep  spaces  </pre>", "  keep  spaces  " },
		{ "entity-sentence", "1 &lt; 2 &amp;&amp; 3 &gt; 2", "1 < 2 && 3 > 2" },
		{ "trailing-br", "a<br>", "a\n" },
		{ "leading-br", "<br>a", "\na" },
		{ "only-br", "<br>", "\n" },
		{ "only-br-br", "<br><br>", "\n\n" },
		{ "single-p", "<p>a</p>", "a" },
		{ "three-ps", "<p>a</p><p>b</p><p>c</p>", "a\nb\nc" },
		{ "empty-p", "<p></p>", "" },
		{ "p-empty-p", "<p>a</p><p></p><p>b</p>", "a\nb" },
		{ "text-after-pclose", "<p>a</p>b", "a\nb" },
		{ "text-before-popen", "a<p>b</p>", "a\nb" },
		{ "ws-between-blocks", "<p>a</p>   <p>b</p>", "a \nb" },
		{ "ws-both-sides", "<p>  a  </p>  <p>  b  </p>", "a \nb " },
		{ "ws-around-br", "a  <br>  b", "a \nb" },
		{ "doc-leading-ws", "   text", "text" },
		{ "doc-trailing-ws", "text   ", "text " },
		{ "div-p", "<p>a</p><div>b</div>", "a\nb" },
		{ "bare-div", "<div>a</div>", "a" },
		{ "bare-li", "<li>one</li>", "one" },
		{ "bare-h1", "<h1>a</h1>", "a" },
		{ "bare-td", "<td>x</td>", "\nx\n" },
		{ "bare-tr-td", "<tr><td>x</td></tr>", "\nx\n" },
		{ "table-single-cell", "<table><tr><td>x</td></tr></table>", "\nx\n" },
		{ "table-two-rows", "<table><tr><td>x</td><td>y</td></tr><tr><td>z</td></tr></table>", "\nx\ny\nz\n\n" },
		{ "list-then-text", "<ul><li>a</li><li>b</li></ul>after", "a\nb\nafter" },
		{ "text-then-list", "text<ul><li>a</li></ul>", "text\na" },
		{ "unclosed-ps", "<p>a<p>b", "a\nb" },
		{ "self-closing-br", "a<br/>b", "a\nb" },
		{ "attr-gt-in-quotes", "<p title=\"a>b\">text</p>", "text" },
		{ "style-then-text", "<style>x</style>text", "text" },
		{ "script-then-text", "<script>x</script>text", "text" },
		{ "title-then-text", "<title>T</title>text", "text" },
		{ "a-style-b", "a<style>x</style>b", "ab" },
		{ "a-title-b", "a<title>T</title>b", "ab" },
		{ "only-comment", "<!-- only comment -->", "" },
		{ "p-comment-p", "<p>a</p><!-- c --><p>b</p>", "a\nb" },
		{ "entity-upper", "&AMP;&NBSP;", "&&NBSP;" },
		{ "entity-no-semicolon", "a&ltb", "a&ltb" },
		{ "entity-numeric-nl", "&#10;", "" },
		{ "entity-numeric-emoji", "&#x1F600;", "\U0001f600" },
		{ "entity-numeric-overflow", "&#999999999;", "&#999999999;" },
		{ "inline-at-top", "<b>bold</b>", "bold" },
		{ "a-div-b-c", "a<div>b</div>c", "a\nbc" },
		{ "table-3rows-1cell", "<table><tr><td>a</td></tr><tr><td>b</td></tr><tr><td>c</td></tr></table>", "\na\nb\nc\n" },
		{ "table-2rows-2cells", "<table><tr><td>a</td><td>b</td></tr><tr><td>c</td><td>d</td></tr></table>", "\na\nb\nc\nd\n" },
		{ "table-text-after", "<table><tr><td>x</td></tr></table>a", "\nx\na" },
		{ "text-table", "a<table><tr><td>x</td></tr></table>", "a\nx\n" },
		{ "two-tables", "<table><tr><td>x</td></tr></table><table><tr><td>y</td></tr></table>", "\nx\n\ny\n" },
		{ "table-p", "<table><tr><td>x</td></tr></table><p>p</p>", "\nx\n\np" },
		{ "p-table", "<p>q</p><table><tr><td>x</td></tr></table>", "q\nx\n" },
		{ "empty-cell", "<table><tr><td></td><td>y</td></tr></table>", "\n\ny\n" },
		{ "hr-alone", "<hr>", "\n" },
		{ "a-hr", "a<hr>", "a\n" },
		{ "hr-a", "<hr>a", "\n\na" },
		{ "hr-hr", "a<hr><hr>b", "a\n\n\nb" },
		{ "nested-list", "<ul><li>a<ul><li>b</li></ul></li></ul>", "a\nb" },
		{ "li-br", "<li>a<br>b</li>", "a\nb" },
		{ "td-br", "<table><tr><td>x<br>z</td></tr></table>", "\nx\nz\n" },
		{ "bare-tds", "<td>x</td><td>y</td>", "\nx\ny\n" },
		{ "table-in-p", "<p>a<table><tr><td>x</td></tr></table>b</p>", "a\nx\nb" },
		{ "empty-p-then-text", "<p></p>a", "a" },
		{ "text-then-empty-p", "a<p></p>", "a\n" },
		{ "ragged-first-row", "<table><tr><td>a</td></tr><tr><td>b</td><td>c</td></tr></table>", "\na\n\nb\nc\n" },
		{ "td-multi-blocks", "<table><tr><td>a<p>b</p></td></tr></table>", "\na\nb\n" },
		{ "td-trailing-ws", "<table><tr><td>x  </td></tr></table>", "\nx \n" },
		{ "head-then-text", "<head>hidden</head>text", "text" },
		{ "style-attrs", "<style type=\"text/css\">x</style>text", "text" },
		{ "style-upper", "<STYLE>x</STYLE>text", "text" },
		{ "script-src", "<script src=\"x\">y</script>text", "text" },
		{ "ol-list", "<ol><li>a</li><li>b</li></ol>", "a\nb" },
		{ "pre-then-text", "<pre>a</pre>b", "a\nb" },
		{ "text-then-pre", "a<pre>b</pre>", "a\nb" },
		{ "pre-nl", "<pre>a\nb</pre>", "a\nb" },
		{ "pre-br", "<pre>a<br>b</pre>", "a\nb" },
		{ "pre-pre", "<pre>  a  </pre>  <pre>  b  </pre>", "  a   \n  b  " },
		{ "ws-after-last-close", "<p>a</p>  <p>b</p>  ", "a \nb " },
		{ "entity-nl-between", "a&#10;b", "a b" },
		{ "entity-nbsp-ws-run", "a &nbsp; b", "a   b" },
		{ "multiple-nbsp", "a&nbsp;&nbsp;b", "a  b" },
		{ "nbsp-leading", "&nbsp;a", " a" },
		{ "lt-digit", "a <3 b", "a " },
		{ "lt-space-gt", "a < b > c", "a c" },
		{ "dl-dt-dd", "<dl><dt>t</dt><dd>d</dd></dl>", "t\nd" },
		{ "h1-h2", "<h1>a</h1><h2>b</h2>", "a\nb" },
		{ "blockquote", "<blockquote>q</blockquote>", "q" },
		{ "tab-ws", "a\tb", "a b" },
		{ "cr-lf", "a\r\nb", "a b" },
		{ "uppercase-br", "a<BR>b", "a\nb" },
		{ "mixed-case-p", "<P>a</P>", "a" },
		{ "attr-single-quotes", "<p title='a>b'>text</p>", "text" },
		{ "attr-no-quotes", "<p title=a>b>text</p>", "b>text" },
		{ "inline-nested", "<p><b><i>x</i></b> y</p>", "x y" },
		{ "p-br-only", "<p><br></p>", "\n" },
		{ "td-empty-bare", "<td></td>", "\n\n" },
		{ "qrichtext-ws", "<meta name=\"qrichtext\" content=\"1\"><p>a  b</p>", "a  b" },
		{ "qrichtext-nl", "<meta name=\"qrichtext\" content=\"1\">a\nb", "ab" },
		{ "qrichtext-attr-order", "<meta content=\"1\" name=\"qrichtext\"><p>a  b</p>", "a b" },
		{ "qrichtext-br-ws", "<meta name=\"qrichtext\" content=\"1\">a<br> b", "a\n b" },
		{ "qrichtext-entity-nl", "<meta name=\"qrichtext\" content=\"1\">a&#10;b", "ab" },
		{ "caption", "<table><caption>C</caption><tr><td>x</td></tr></table>", "\nC\nx\n" },
		{ "thead-text", "<table><thead>h</thead><tr><td>x</td></tr></table>", "h\nx\n" },
		{ "colspan", "<table><tr><td colspan=\"2\">a</td></tr><tr><td>b</td><td>c</td></tr></table>", "\na\nb\nc\n" },
		{ "rowspan", "<table><tr><td rowspan=\"2\">a</td><td>b</td></tr><tr><td>c</td></tr></table>", "\na\nb\nc\n" },
		{ "startfragment", "x<!--StartFragment-->keep<!--EndFragment-->y", "keep" },
		{ "startfragment-qrichtext-outside", "x<meta name=\"qrichtext\" content=\"1\" /><!--StartFragment-->a\nb<!--EndFragment-->y", "ab" },
		{ "startfragment-qrichtext-inside", "x<!--StartFragment--><meta name=\"qrichtext\" content=\"1\" />a\nb<!--EndFragment-->y", "ab" },
		{ "img", "a<img src=\"x.png\" alt=\"hi\">b", "a\ufffcb" },
	};

	for ( const Case& row : cases ) {
		const QString sExpected = QString::fromUtf8( row.szExpected );
		const QString sGot = PluginUiLandingModel::htmlToPlainText(
			QString::fromUtf8( row.szHtml ) );
		CPPUNIT_ASSERT_MESSAGE(
			QString( "case [%1]: expected [%2], got [%3]" )
				.arg( row.szName )
				.arg( sExpected )
				.arg( sGot )
				.toStdString(),
			sGot == sExpected );
	}

	// A numeric entity for NUL decodes to a NUL character in the output —
	// kept out of the table because an embedded NUL ends any char*
	// literal.
	CPPUNIT_ASSERT( PluginUiLandingModel::htmlToPlainText( "&#0;" ) ==
					QStringLiteral( "\u0000" ) );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testLandingInfoSnapshot()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiLandingModel model( &plugin );

	// A model without a plugin reports the idle defaults instead of
	// crashing — and never any snapshot: there is no pipeline without
	// an engine.
	PluginUiLandingModel orphanModel( nullptr );
	const auto orphanInfo = orphanModel.infoSnapshot();
	CPPUNIT_ASSERT( orphanInfo.mode == Song::Mode::None );
	CPPUNIT_ASSERT( orphanInfo.sSongName.isEmpty() );
	CPPUNIT_ASSERT( orphanInfo.sDrumkitName.isEmpty() );
	CPPUNIT_ASSERT( orphanInfo.nPatternCount == 0 );
	CPPUNIT_ASSERT( orphanInfo.nColumnCount == 0 );
	CPPUNIT_ASSERT( orphanInfo.nCurrentColumn == -1 );
	CPPUNIT_ASSERT( orphanInfo.playingPatterns.empty() );
	CPPUNIT_ASSERT( orphanInfo.sPatternName.isEmpty() );
	CPPUNIT_ASSERT( orphanInfo.nPatternLength == 0 );
	CPPUNIT_ASSERT( orphanInfo.nPatternNoteCount == 0 );
	CPPUNIT_ASSERT( ! orphanModel.pollInfoChanged() );

	// Before the first delivery the cache holds the same idle defaults
	// (the dash rows) — a degraded first publish cycle can never blank
	// the section.
	const auto emptyInfo = model.infoSnapshot();
	CPPUNIT_ASSERT( emptyInfo.mode == Song::Mode::None );
	CPPUNIT_ASSERT( emptyInfo.sSongName.isEmpty() );
	CPPUNIT_ASSERT( emptyInfo.sDrumkitName.isEmpty() );
	CPPUNIT_ASSERT( emptyInfo.nPatternCount == 0 );
	CPPUNIT_ASSERT( emptyInfo.nColumnCount == 0 );
	CPPUNIT_ASSERT( emptyInfo.nCurrentColumn == -1 );
	CPPUNIT_ASSERT( emptyInfo.playingPatterns.empty() );
	CPPUNIT_ASSERT( emptyInfo.sPatternName.isEmpty() );
	CPPUNIT_ASSERT( emptyInfo.nPatternLength == 0 );
	CPPUNIT_ASSERT( emptyInfo.nPatternNoteCount == 0 );
	CPPUNIT_ASSERT( ! model.pollInfoChanged() );

	// The info data is pipeline-fed (ADR 0035 UI-3): the model caches
	// what the publish cycle delivers and never reads the engine
	// itself. The builder's field-for-field truth is covered by
	// EngineEventSinkTest::testInfoSnapshotFanout; here the injected
	// snapshots stand in for the bridge thread.
	EngineInfoSnapshot patternMode;
	patternMode.sSongName = "Empty song";
	patternMode.sDrumkitName = "GMRockKit";
	patternMode.mode = Song::Mode::Pattern;
	patternMode.sPatternName = "Pattern 1";
	patternMode.nPatternLength = 192;
	patternMode.nPatternNoteCount = 12;
	model.acceptInfoSnapshot( patternMode );
	CPPUNIT_ASSERT( model.infoSnapshot() == patternMode );
	// The displayed surface is still the idle defaults: one poll sees
	// the change, the next (nothing moved) does not.
	CPPUNIT_ASSERT( model.pollInfoChanged() );
	CPPUNIT_ASSERT( ! model.pollInfoChanged() );

	EngineInfoSnapshot songMode;
	songMode.sSongName = "Timeline and Time Signatures";
	songMode.sDrumkitName = "GMRockKit";
	songMode.mode = Song::Mode::Song;
	songMode.nPatternCount = 10;
	songMode.nColumnCount = 6;
	songMode.nCurrentColumn = 3;
	songMode.playingPatterns = { "Pattern A", "Pattern B" };
	model.acceptInfoSnapshot( songMode );
	CPPUNIT_ASSERT( model.infoSnapshot() == songMode );
	CPPUNIT_ASSERT( model.pollInfoChanged() );
	CPPUNIT_ASSERT( ! model.pollInfoChanged() );

	// The publish cycle repeats the identical snapshot every ~50 ms
	// while nothing changes — that is not a change.
	model.acceptInfoSnapshot( songMode );
	CPPUNIT_ASSERT( ! model.pollInfoChanged() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingModelRoundTrip()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// A model without a plugin refuses every command instead of crashing.
	PluginUiMappingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.setInputMode(
		MidiInstrumentMap::Input::Custom ) );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );
	auto pPreferences = pHydrogen->getPreferences();
	CPPUNIT_ASSERT( pPreferences != nullptr );

	// Map-wide settings — distinctive from-default values, each applied
	// with one command and read back from the engine's live map.
	CPPUNIT_ASSERT( model.setInputMode( MidiInstrumentMap::Input::Custom ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()->getInput() ==
					MidiInstrumentMap::Input::Custom );
	CPPUNIT_ASSERT( model.setOutputMode(
		MidiInstrumentMap::Output::Constant ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()->getOutput() ==
					MidiInstrumentMap::Output::Constant );
	CPPUNIT_ASSERT( model.setUseGlobalInputChannel( true ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()
					->getUseGlobalInputChannel() );
	CPPUNIT_ASSERT( model.setGlobalInputChannel( Midi::Channel( 3 ) ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()
					->getGlobalInputChannel() == Midi::Channel( 3 ) );
	CPPUNIT_ASSERT( model.setUseGlobalOutputChannel( true ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()
					->getUseGlobalOutputChannel() );
	CPPUNIT_ASSERT( model.setGlobalOutputChannel( Midi::Channel( 7 ) ) );
	CPPUNIT_ASSERT( pPreferences->getMidiInstrumentMap()
					->getGlobalOutputChannel() == Midi::Channel( 7 ) );

	// Per-instrument custom input row — inserted through the model and
	// resolved back through the engine's live map.
	auto pDrumkit = pHydrogen->getSong()->getDrumkit();
	CPPUNIT_ASSERT( pDrumkit != nullptr );
	auto pInstrument = pDrumkit->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	CPPUNIT_ASSERT( model.insertCustomInputMapping(
		pInstrument, Midi::Note( 42 ), Midi::Channel( 3 ) ) );
	auto pLiveMap = pPreferences->getMidiInstrumentMap();
	CPPUNIT_ASSERT( pLiveMap->getCustomInputMappingsType().size() +
					pLiveMap->getCustomInputMappingsId().size() == 1 );
	const auto mapping = pLiveMap->getInputMapping(
		pInstrument, pDrumkit, pHydrogen );
	CPPUNIT_ASSERT( mapping.note == Midi::Note( 42 ) );
	CPPUNIT_ASSERT( mapping.channel == Midi::Channel( 3 ) );

	// Per-instrument output — lives on the instrument itself, keyed by
	// the instrument index within the current kit.
	CPPUNIT_ASSERT( model.setInstrumentMidiOutNote( 0, Midi::Note( 60 ) ) );
	CPPUNIT_ASSERT( model.setInstrumentMidiOutChannel( 0,
													   Midi::Channel( 9 ) ) );
	CPPUNIT_ASSERT( pInstrument->getMidiOutNote() == Midi::Note( 60 ) );
	CPPUNIT_ASSERT( pInstrument->getMidiOutChannel() == Midi::Channel( 9 ) );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingModelInstrumentReads()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// The default engine song carries a kit with instruments.
	CPPUNIT_ASSERT( model.instrumentCount() > 0 );
	auto pInstrument = plugin.getHydrogen()->getSong()->getDrumkit()
		->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	CPPUNIT_ASSERT( model.instrumentName( 0 ) == pInstrument->getName() );
	// Out of range — empty, not garbage.
	CPPUNIT_ASSERT( model.instrumentName( model.instrumentCount() ).isEmpty() );

	// The output note/channel reads follow the commands.
	CPPUNIT_ASSERT( model.setInstrumentMidiOutNote( 0, Midi::Note( 60 ) ) );
	CPPUNIT_ASSERT( model.instrumentMidiOutNote( 0 ) == Midi::Note( 60 ) );
	CPPUNIT_ASSERT( model.setInstrumentMidiOutChannel( 0,
													   Midi::Channel( 9 ) ) );
	CPPUNIT_ASSERT( model.instrumentMidiOutChannel( 0 ) ==
					Midi::Channel( 9 ) );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingModelInputMappingRead()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// Custom mode + a custom row for instrument 0, inserted by index —
	// the read resolves the effective incoming note/channel through
	// the engine's live map. The row's own channel only applies while
	// the global input channel is disengaged.
	CPPUNIT_ASSERT( model.setInputMode( MidiInstrumentMap::Input::Custom ) );
	CPPUNIT_ASSERT( model.instrumentCount() > 0 );
	CPPUNIT_ASSERT( model.setUseGlobalInputChannel( false ) );
	CPPUNIT_ASSERT( model.insertCustomInputMapping(
		0, Midi::Note( 42 ), Midi::Channel( 3 ) ) );

	const auto mapping = model.inputMapping( 0 );
	CPPUNIT_ASSERT( mapping.note == Midi::Note( 42 ) );
	CPPUNIT_ASSERT( mapping.channel == Midi::Channel( 3 ) );

	// The global input channel always wins for inputs: engaged, it
	// overrides the channel of the custom row (the note still applies).
	CPPUNIT_ASSERT( model.setGlobalInputChannel( Midi::Channel( 5 ) ) );
	CPPUNIT_ASSERT( model.setUseGlobalInputChannel( true ) );
	const auto mappingGlobal = model.inputMapping( 0 );
	CPPUNIT_ASSERT( mappingGlobal.note == Midi::Note( 42 ) );
	CPPUNIT_ASSERT( mappingGlobal.channel == Midi::Channel( 5 ) );

	// Out of range — invalid read, refused insert, no garbage.
	CPPUNIT_ASSERT( model.inputMapping( model.instrumentCount() ).isNull() );
	CPPUNIT_ASSERT( ! model.insertCustomInputMapping(
		model.instrumentCount(), Midi::Note( 42 ), Midi::Channel( 3 ) ) );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingMidiConfigNoWriteBack()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// The plugin never persists its runtime config: whatever the model
	// applies, the user config file must stay byte-identical (or stay
	// absent). Snapshot after construction so bootstrap noise cannot
	// mask the pin.
	const QString sConfigPath = Filesystem::userConfigPath();
	QByteArray sConfigBefore;
	bool bConfigExists = false;
	{
		QFile file( sConfigPath );
		if ( file.exists() ) {
			CPPUNIT_ASSERT( file.open( QIODevice::ReadOnly ) );
			sConfigBefore = file.readAll();
			file.close();
			bConfigExists = true;
		}
	}

	// Scalar MIDI control settings: applied to the plugin's engine
	// preferences (ADR 0022 plugin-instance layer). Distinctive values —
	// several differ from the defaults, so adoption cannot pass vacuously.
	CPPUNIT_ASSERT( model.applyMidiControlSettings(
		/*bNoteOffIgnore=*/false, Midi::Channel( 9 ),
		/*bEnableFeedback=*/true, /*bTransportInputHandling=*/false,
		/*bTransportOutputSend=*/true, Midi::Channel( 12 ),
		Preferences::MidiSendNoteOff::OnCustomLengths ) );
	auto pPref = plugin.getHydrogen()->getPreferences();
	CPPUNIT_ASSERT( pPref != nullptr );
	CPPUNIT_ASSERT( pPref->m_bMidiNoteOffIgnore == false );
	CPPUNIT_ASSERT( pPref->m_midiActionChannel == Midi::Channel( 9 ) );
	CPPUNIT_ASSERT( pPref->m_bEnableMidiFeedback == true );
	CPPUNIT_ASSERT( pPref->getMidiTransportInputHandling() == false );
	CPPUNIT_ASSERT( pPref->getMidiTransportOutputSend() == true );
	CPPUNIT_ASSERT( pPref->getMidiFeedbackChannel() == Midi::Channel( 12 ) );
	CPPUNIT_ASSERT( pPref->getMidiSendNoteOff() ==
					Preferences::MidiSendNoteOff::OnCustomLengths );

	// MIDI instrument map: a custom-mode map with one per-instrument row.
	auto pMap = std::make_shared<MidiInstrumentMap>();
	pMap->setInput( MidiInstrumentMap::Input::Custom );
	pMap->setUseGlobalInputChannel( true );
	pMap->setGlobalInputChannel( Midi::Channel( 5 ) );
	auto pInstrument = plugin.getHydrogen()->getSong()->getDrumkit()
		->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	pMap->insertCustomInputMapping( pInstrument, Midi::Note( 42 ),
									Midi::Channel( 5 ) );
	CPPUNIT_ASSERT( model.applyMidiInstrumentMap( pMap ) );

	auto pEngineMap = pPref->getMidiInstrumentMap();
	CPPUNIT_ASSERT( pEngineMap != nullptr );
	CPPUNIT_ASSERT( pEngineMap == pMap );
	CPPUNIT_ASSERT( pEngineMap->getInput() ==
					MidiInstrumentMap::Input::Custom );
	CPPUNIT_ASSERT( pEngineMap->getUseGlobalInputChannel() == true );
	CPPUNIT_ASSERT( pEngineMap->getGlobalInputChannel() ==
					Midi::Channel( 5 ) );
	CPPUNIT_ASSERT( pEngineMap->getCustomInputMappingsType().size() +
					pEngineMap->getCustomInputMappingsId().size() == 1 );

	// No write-back: the user config file is byte-identical (or still
	// absent) after everything the model applied.
	{
		QFile file( sConfigPath );
		if ( bConfigExists ) {
			CPPUNIT_ASSERT( file.exists() );
			CPPUNIT_ASSERT( file.open( QIODevice::ReadOnly ) );
			CPPUNIT_ASSERT( file.readAll() == sConfigBefore );
		}
		else {
			CPPUNIT_ASSERT( ! file.exists() );
		}
	}

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingMidiConfigExposedReadApply()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// Distinctive values on all seven settings, so neither the reads
	// nor the preservation pin below can pass vacuously.
	CPPUNIT_ASSERT( model.applyMidiControlSettings(
		/*bNoteOffIgnore=*/true, Midi::Channel( 3 ),
		/*bEnableFeedback=*/true, /*bTransportInputHandling=*/false,
		/*bTransportOutputSend=*/true, Midi::Channel( 12 ),
		Preferences::MidiSendNoteOff::Never ) );

	// Read side: the exposed widgets populate from the engine.
	CPPUNIT_ASSERT( model.midiNoteOffIgnore() == true );
	CPPUNIT_ASSERT( model.midiActionChannel() == Midi::Channel( 3 ) );
	CPPUNIT_ASSERT( model.midiSendNoteOff() ==
					Preferences::MidiSendNoteOff::Never );

	// Narrow apply: changes the exposed three, preserves the rest.
	CPPUNIT_ASSERT( model.applyExposedMidiControlSettings(
		/*bNoteOffIgnore=*/false, Midi::Channel( 9 ),
		Preferences::MidiSendNoteOff::OnCustomLengths ) );

	auto pPref = plugin.getHydrogen()->getPreferences();
	CPPUNIT_ASSERT( pPref != nullptr );
	CPPUNIT_ASSERT( pPref->m_bMidiNoteOffIgnore == false );
	CPPUNIT_ASSERT( pPref->m_midiActionChannel == Midi::Channel( 9 ) );
	CPPUNIT_ASSERT( pPref->getMidiSendNoteOff() ==
					Preferences::MidiSendNoteOff::OnCustomLengths );
	// The four settings the plugin UI does not expose (feedback,
	// transport) keep their engine values — the preservation pin.
	CPPUNIT_ASSERT( pPref->m_bEnableMidiFeedback == true );
	CPPUNIT_ASSERT( pPref->getMidiTransportInputHandling() == false );
	CPPUNIT_ASSERT( pPref->getMidiTransportOutputSend() == true );
	CPPUNIT_ASSERT( pPref->getMidiFeedbackChannel() == Midi::Channel( 12 ) );

	// The reads follow the narrow apply.
	CPPUNIT_ASSERT( model.midiNoteOffIgnore() == false );
	CPPUNIT_ASSERT( model.midiActionChannel() == Midi::Channel( 9 ) );
	CPPUNIT_ASSERT( model.midiSendNoteOff() ==
					Preferences::MidiSendNoteOff::OnCustomLengths );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingPollChanged()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// A model without a plugin polls the degenerate surface — nothing
	// behind it can move, so never a change.
	PluginUiMappingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.pollMappingChanged() );
	CPPUNIT_ASSERT( ! orphanModel.pollMappingChanged() );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );
	auto pPref = pHydrogen->getPreferences();
	auto pCAC = pHydrogen->getCoreActionController();
	CPPUNIT_ASSERT( pPref != nullptr );
	CPPUNIT_ASSERT( pCAC != nullptr );

	// The first poll primes the fingerprint from the live engine —
	// the one frame request when the tab activates — and an unchanged
	// engine reports no further change.
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// The editor's MIDI config dialog reaches the engine through
	// IpcCoreActionController::setMidiControlSettings, whose
	// engine-side handler calls this same command — the poll must see
	// the exposed triple move.
	CPPUNIT_ASSERT( pCAC->setMidiControlSettings(
		! pPref->m_bMidiNoteOffIgnore, Midi::Channel( 9 ),
		pPref->m_bEnableMidiFeedback,
		pPref->getMidiTransportInputHandling(),
		pPref->getMidiTransportOutputSend(),
		pPref->getMidiFeedbackChannel(),
		Preferences::MidiSendNoteOff::Never ) );
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// Engine state the tab does not display is not a change: the
	// feedback settings are engine-side only (settable via the
	// editor, not exposed in the plugin UI).
	CPPUNIT_ASSERT( pCAC->setMidiControlSettings(
		pPref->m_bMidiNoteOffIgnore, pPref->m_midiActionChannel,
		! pPref->m_bEnableMidiFeedback,
		pPref->getMidiTransportInputHandling(),
		pPref->getMidiTransportOutputSend(),
		pPref->getMidiFeedbackChannel(),
		pPref->getMidiSendNoteOff() ) );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// A map install (the editor's map dialog) moves the map-wide
	// settings — the section headers' widgets.
	CPPUNIT_ASSERT( model.setInputMode(
		MidiInstrumentMap::Input::Custom ) );
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// The global input channel switch — its checkbox and the rows'
	// channel override. The default map is engaged (the pre-2.0
	// behavior), so disengaging is the change.
	CPPUNIT_ASSERT( model.setUseGlobalInputChannel( false ) );
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// A custom input row — the per-instrument input cells. With the
	// global channel disengaged, the row's own note and channel show.
	CPPUNIT_ASSERT( model.insertCustomInputMapping(
		0, Midi::Note( 42 ), Midi::Channel( 3 ) ) );
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	// An in-place instrument edit (output note) is a change too — the
	// kit neither shrinks nor is the map re-installed.
	CPPUNIT_ASSERT( model.setInstrumentMidiOutNote( 0, Midi::Note( 60 ) ) );
	CPPUNIT_ASSERT( model.pollMappingChanged() );
	CPPUNIT_ASSERT( ! model.pollMappingChanged() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testChannelDisplayName()
{
	___INFOLOG( "" );

	// The channel dropdowns' display convention (the GUI's channel
	// spinboxes show the same): -1 reads "All", 0 reads "Off", 1..16
	// read as themselves. The invalid -2 of unmapped rows reads "Off"
	// too — the GUI disables those widgets instead. A bare instance —
	// no engine needed.
	const CommonStrings strings;
	CPPUNIT_ASSERT( strings.getChannelDisplayName(
						Midi::ChannelAll ) == "All" );
	CPPUNIT_ASSERT( strings.getChannelDisplayName(
						Midi::ChannelOff ) == "Off" );
	CPPUNIT_ASSERT( strings.getChannelDisplayName(
						Midi::ChannelInvalid ) == "Off" );
	CPPUNIT_ASSERT( strings.getChannelDisplayName(
						Midi::Channel( 1 ) ) == "1" );
	CPPUNIT_ASSERT( strings.getChannelDisplayName(
						Midi::Channel( 16 ) ) == "16" );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testCreatePitchLabel()
{
	___INFOLOG( "" );

	// English is deterministic here: the suite installs no translator
	// (testTranslatorInstallation deliberately leaves it removed).
	const auto keyLabel = []( Note::Key key ) {
		return CommonStrings::createPitchLabel( key );
	};
	CPPUNIT_ASSERT( keyLabel( Note::Key::C ) == "C" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::Cs ) == "C#" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::D ) == "D" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::Ef ) == "D#" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::E ) == "E" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::F ) == "F" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::Fs ) == "F#" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::G ) == "G" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::Af ) == "G#" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::A ) == "A" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::Bf ) == "A#" );
	CPPUNIT_ASSERT( keyLabel( Note::Key::B ) == "B" );

	// The octave form appends the number, deliberately unclamped (the
	// header's doc: works outside Note::Octave's valid range).
	CPPUNIT_ASSERT( CommonStrings::createPitchLabel( Note::Key::C, 4 )
					== "C4" );
	CPPUNIT_ASSERT( CommonStrings::createPitchLabel( Note::Key::Bf, -1 )
					== "A#-1" );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMixerModelStripsAndMeters()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMixerModel model( &plugin );

	// A model without a plugin refuses every command instead of crashing.
	PluginUiMixerModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.setStripVolume( 0, 0.5f ) );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pDrumkit = pSong->getDrumkit();
	CPPUNIT_ASSERT( pDrumkit != nullptr );
	auto pInstrument = pDrumkit->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	// Strip commands land on the instrument.
	CPPUNIT_ASSERT( model.setStripVolume( 0, 0.42f ) );
	CPPUNIT_ASSERT( pInstrument->getVolume() == 0.42f );
	CPPUNIT_ASSERT( model.setStripPan( 0, -0.25f ) );
	CPPUNIT_ASSERT( pInstrument->getPan() == -0.25f );
	CPPUNIT_ASSERT( model.setStripIsMuted( 0, true ) );
	CPPUNIT_ASSERT( pInstrument->isMuted() );
	CPPUNIT_ASSERT( model.setStripIsSoloed( 0, true ) );
	CPPUNIT_ASSERT( pInstrument->isSoloed() );

	// Master commands land on the song.
	CPPUNIT_ASSERT( model.setMasterVolume( 0.7f ) );
	CPPUNIT_ASSERT( pSong->getVolume() == 0.7f );
	CPPUNIT_ASSERT( model.setMasterIsMuted( true ) );
	CPPUNIT_ASSERT( pSong->getIsMuted() );

	// Meters: no snapshot yet — reads are zeroed, not garbage.
	CPPUNIT_ASSERT( ! model.hasMeterSnapshot() );
	CPPUNIT_ASSERT( model.instrumentPeakL( 0 ) == 0.0f );
	CPPUNIT_ASSERT( model.masterPeakL() == 0.0f );

	// A snapshot accepted through the sink seam is what the reads serve.
	EngineTelemetrySnapshot snapshot;
	snapshot.masterPeakL = 0.7f;
	snapshot.masterPeakR = 0.8f;
	snapshot.instPeakCount = 2;
	snapshot.peakL[ 0 ] = 0.1f;
	snapshot.peakR[ 0 ] = 0.2f;
	snapshot.peakL[ 1 ] = 0.3f;
	snapshot.peakR[ 1 ] = 0.4f;
	model.acceptMeterSnapshot( snapshot );

	CPPUNIT_ASSERT( model.hasMeterSnapshot() );
	CPPUNIT_ASSERT( model.masterPeakL() == 0.7f );
	CPPUNIT_ASSERT( model.masterPeakR() == 0.8f );
	CPPUNIT_ASSERT( model.instrumentPeakL( 0 ) == 0.1f );
	CPPUNIT_ASSERT( model.instrumentPeakR( 0 ) == 0.2f );
	CPPUNIT_ASSERT( model.instrumentPeakL( 1 ) == 0.3f );
	CPPUNIT_ASSERT( model.instrumentPeakR( 1 ) == 0.4f );
	// Beyond the snapshot's instrument count — zeroed, not out-of-bounds.
	CPPUNIT_ASSERT( model.instrumentPeakL( 2 ) == 0.0f );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMixerMeterPoll()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMixerModel model( &plugin );

	// No snapshot yet: the displayed meters default to silence —
	// nothing to request a frame for.
	CPPUNIT_ASSERT( ! model.pollMetersChanged() );

	// The first snapshot (even an all-silent one) reshapes the strips:
	// the instrument count is part of the displayed surface.
	EngineTelemetrySnapshot first;
	first.instPeakCount = 2;
	model.acceptMeterSnapshot( first );
	CPPUNIT_ASSERT( model.pollMetersChanged() );
	CPPUNIT_ASSERT( ! model.pollMetersChanged() );

	// A meter move is a change; the identical snapshot repeated by the
	// next publish cycle is not.
	EngineTelemetrySnapshot moved = first;
	moved.peakL[ 1 ] = 0.5f;
	model.acceptMeterSnapshot( moved );
	CPPUNIT_ASSERT( model.pollMetersChanged() );
	model.acceptMeterSnapshot( moved );
	CPPUNIT_ASSERT( ! model.pollMetersChanged() );

	// Non-meter fields (transport position, tempo, process time) do
	// not re-render the mixer.
	EngineTelemetrySnapshot transport = moved;
	transport.frame = 12345;
	transport.bpm = 150.0;
	model.acceptMeterSnapshot( transport );
	CPPUNIT_ASSERT( ! model.pollMetersChanged() );

	// A kit change (instrument count) is a change even when all peaks
	// are silent.
	EngineTelemetrySnapshot resized = moved;
	resized.instPeakCount = 4;
	model.acceptMeterSnapshot( resized );
	CPPUNIT_ASSERT( model.pollMetersChanged() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testEngineSinkAdapter()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;

	// The window's ownership shape: the plugin (whose session outlives
	// the UI) is destroyed first, then the sink, then the models it
	// forwards into — so an assertion failure can never leave a
	// registered sink pointing at dead models. The optionals are
	// declared before the plugin to get that destruction order while
	// still constructing the models with the plugin pointer.
	std::optional<PluginUiLandingModel> landingModel;
	std::optional<PluginUiMixerModel> mixerModel;
	std::optional<PluginUiEngineSink> sink;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	landingModel.emplace( &plugin );
	mixerModel.emplace( &plugin );
	sink.emplace( *landingModel, *mixerModel );

	// Direct forwarding (the bridge thread's calls): meter snapshots
	// land in the mixer model, info snapshots in the landing model.
	EngineTelemetrySnapshot meters;
	meters.masterPeakL = 0.5f;
	meters.masterPeakR = 0.6f;
	meters.instPeakCount = 2;
	meters.peakL[ 0 ] = 0.25f;
	meters.peakR[ 0 ] = 0.3f;
	meters.peakL[ 1 ] = 0.75f;
	meters.peakR[ 1 ] = 0.8f;
	sink->onMeterSnapshot( meters );
	CPPUNIT_ASSERT( mixerModel->hasMeterSnapshot() );
	CPPUNIT_ASSERT( mixerModel->masterPeakL() == 0.5f );
	CPPUNIT_ASSERT( mixerModel->instrumentPeakL( 1 ) == 0.75f );

	EngineInfoSnapshot info;
	info.sSongName = "Direct";
	info.mode = Song::Mode::Pattern;
	sink->onInfoSnapshot( info );
	CPPUNIT_ASSERT( landingModel->infoSnapshot() == info );

	// Events are not the adapter's channel (pull-rendered UI): a
	// forwarded event must not disturb either cache.
	sink->onEvent( Event::Type::Metronome, 7, 0 );
	CPPUNIT_ASSERT( landingModel->infoSnapshot() == info );
	CPPUNIT_ASSERT( mixerModel->masterPeakL() == 0.5f );

	// End-to-end over the real pipeline: registered on the plugin, the
	// session's publish cycle feeds the models the engine's actual
	// state (the startup song: pattern mode, the default kit).
	plugin.setEventSink( &*sink );
	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	CPPUNIT_ASSERT( TestHelper::pumpUntil( [&]() {
		return landingModel->infoSnapshot().mode == Song::Mode::Pattern &&
			landingModel->infoSnapshot().sSongName == pSong->getName();
	} ) );
	CPPUNIT_ASSERT( TestHelper::pumpUntil(
		[&]() { return mixerModel->hasMeterSnapshot(); } ) );

	// The poll sees the pipeline's data as a change (the displayed
	// surface still holds the injected "Direct" snapshot).
	CPPUNIT_ASSERT( landingModel->pollInfoChanged() );
	CPPUNIT_ASSERT( mixerModel->pollMetersChanged() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMixerModelStripReads()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMixerModel model( &plugin );

	// The host context: two buses (ADR 0019).
	CPPUNIT_ASSERT( model.busCount() == 2 );

	// The default engine song carries a kit with instruments.
	CPPUNIT_ASSERT( model.stripCount() > 0 );
	auto pInstrument = plugin.getHydrogen()->getSong()->getDrumkit()
		->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	CPPUNIT_ASSERT( model.stripName( 0 ) == pInstrument->getName() );
	// Out of range — empty, not garbage.
	CPPUNIT_ASSERT( model.stripName( model.stripCount() ).isEmpty() );

	// The strip reads follow the commands.
	CPPUNIT_ASSERT( model.setStripVolume( 0, 0.42f ) );
	CPPUNIT_ASSERT( model.stripVolume( 0 ) == 0.42f );
	CPPUNIT_ASSERT( model.setStripPan( 0, -0.25f ) );
	CPPUNIT_ASSERT( model.stripPan( 0 ) == -0.25f );
	CPPUNIT_ASSERT( model.setStripIsMuted( 0, true ) );
	CPPUNIT_ASSERT( model.stripIsMuted( 0 ) );
	CPPUNIT_ASSERT( model.setStripIsSoloed( 0, true ) );
	CPPUNIT_ASSERT( model.stripIsSoloed( 0 ) );

	// The master reads follow the commands.
	CPPUNIT_ASSERT( model.setMasterVolume( 0.7f ) );
	CPPUNIT_ASSERT( model.masterVolume() == 0.7f );
	CPPUNIT_ASSERT( model.setMasterIsMuted( true ) );
	CPPUNIT_ASSERT( model.masterIsMuted() );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testMappingModelBusCommands()
{
	___INFOLOG( "" );

	const unsigned nSampleRate = 44100;
	const unsigned nBlock = 512;
	HydrogenPlugin plugin( nSampleRate, nBlock, 2 );
	plugin.activate( nSampleRate, nBlock );
	PluginUiMappingModel model( &plugin );

	// A model without a plugin refuses every command instead of crashing.
	PluginUiMappingModel orphanModel( nullptr );
	CPPUNIT_ASSERT( ! orphanModel.setInstrumentOutputBus( 0, 2 ) );
	CPPUNIT_ASSERT( orphanModel.busCount() == 0 );
	CPPUNIT_ASSERT(
		orphanModel.effectiveOutputBus( 0, 4 ) ==
		Instrument::nNoOutputBusMapping
	);

	// The host context: two buses (ADR 0019).
	CPPUNIT_ASSERT( model.busCount() == 2 );

	auto pHydrogen = plugin.getHydrogen();
	CPPUNIT_ASSERT( pHydrogen != nullptr );
	auto pDrumkit = pHydrogen->getSong()->getDrumkit();
	CPPUNIT_ASSERT( pDrumkit != nullptr );
	auto pInstrument = pDrumkit->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	// Implicit default: no custom mapping stored, the effective bus is
	// the kit position (ADR 0019 1-to-1).
	CPPUNIT_ASSERT(
		pInstrument->getOutputBus() == Instrument::nDefaultOutputBusMapping
	);
	CPPUNIT_ASSERT( model.effectiveOutputBus( 0, 4 ) == 0 );

	// Explicit custom mapping lands on the engine's instrument.
	CPPUNIT_ASSERT( model.setInstrumentOutputBus( 0, 2 ) );
	CPPUNIT_ASSERT( pInstrument->getOutputBus() == 2 );
	CPPUNIT_ASSERT( model.effectiveOutputBus( 0, 4 ) == 2 );

	// Beyond the host's bus count: no individual bus (master only).
	CPPUNIT_ASSERT(
		model.effectiveOutputBus( 0, 2 ) == Instrument::nNoOutputBusMapping
	);

	// Reset to the implicit 1-to-1 default.
	CPPUNIT_ASSERT(
		model.setInstrumentOutputBus( 0, Instrument::nDefaultOutputBusMapping )
	);
	CPPUNIT_ASSERT(
		pInstrument->getOutputBus() == Instrument::nDefaultOutputBusMapping
	);
	CPPUNIT_ASSERT( model.effectiveOutputBus( 0, 4 ) == 0 );

	___INFOLOG( "passed" );
}

void PluginUiModelTest::testTranslatorInstallation()
{
	___INFOLOG( "" );

	// A language with a shipped catalog is forced — the suite's system
	// data folder is redirected to the repo's data/, so hydrogen_cs.qm is
	// there — keeping the test independent of the host machine's locale
	// (the CI drumkit-path lesson: no environment-dependent greens).
	const QStringList languages = QStringList() << "cs";

	CPPUNIT_ASSERT( HydrogenPlugin::installTranslator( languages ) );
	// Idempotent: a second call neither reports failure nor disturbs the
	// installed state.
	CPPUNIT_ASSERT( HydrogenPlugin::installTranslator( languages ) );

	QTranslator* pTranslator = HydrogenPlugin::translator();
	CPPUNIT_ASSERT( pTranslator != nullptr );
	// A loaded catalog is non-empty.
	CPPUNIT_ASSERT( ! pTranslator->isEmpty() );

	// QCoreApplication offers no "is installed" query; removeTranslator's
	// bool return is the only probe — true proves the wiring actually
	// installed this exact translator on the application instance.
	QCoreApplication* pApp = QCoreApplication::instance();
	CPPUNIT_ASSERT( pApp != nullptr );
	CPPUNIT_ASSERT( pApp->removeTranslator( pTranslator ) );

	// Deliberately left removed: the catalogs carry CommonStrings
	// translations (the plugin UI reads the same strings), so an
	// installed Czech catalog would translate them for every test
	// running later and make their assertions order-dependent. The
	// wiring reinstalls the translator on its next call (the
	// remove-probe above is self-healing).

	___INFOLOG( "passed" );
}
