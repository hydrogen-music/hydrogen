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

#include "GuiShortcutsPlaylistEditorTest.h"

#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>

#include "HydrogenApp.h"
#include "PlaylistEditor/PlaylistEditor.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTableWidget>
#include <QUndoStack>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<CoreActionController> controller()
{
	return HydrogenApp::pEngine()->getCoreActionController();
}

PlaylistEditor* editor()
{
	return helper()->getHydrogenApp()->getPlaylistEditor();
}

std::shared_ptr<Playlist> playlist()
{
	return helper()->getHydrogen()->getPlaylist();
}

QUndoStack* undoStack()
{
	auto pStack = editor()->findChild<QUndoStack*>();
	CPPUNIT_ASSERT( pStack != nullptr );
	return pStack;
}

/** The fixture hides it again. */
void showEditor()
{
	if ( !editor()->isVisible() ) {
		helper()->getHydrogenApp()->showPlaylistEditor();
		helper()->waitForEvents();
	}
}

/** Presses the key of @a action in the playlist editor. */
void trigger( Action action )
{
	showEditor();
	helper()->trigger( action, editor() );
}

QString dataDir()
{
	return QFileInfo( helper()->getTestSongPath() ).absolutePath();
}

QStringList createSongs( int nNumber )
{
	QStringList paths;
	for ( int ii = 0; ii < nNumber; ++ii ) {
		const QString sPath =
			QString( "%1/playlist-%2.h2song" ).arg( dataDir() ).arg( ii );
		CPPUNIT_ASSERT( GuiTestHelper::copyTestSong( sPath ) );
		paths << sPath;
	}
	return paths;
}

/** Adds entries without going through the undo stack. */
QStringList setUpEntries( int nNumber )
{
	const auto paths = createSongs( nNumber );
	for ( const auto& sPath : paths ) {
		CPPUNIT_ASSERT(
			controller()->addToPlaylist(
				std::make_shared<PlaylistEntry>( sPath )
			)
		);
	}
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( nNumber, playlist()->size() );
	return paths;
}

void selectRow( int nRow )
{
	showEditor();
	auto pTable = editor()->findChild<QTableWidget*>();
	CPPUNIT_ASSERT( pTable != nullptr );
	if ( nRow < 0 ) {
		pTable->setCurrentItem( nullptr );
	}
	else {
		pTable->setCurrentCell( nRow, 0 );
	}
	CPPUNIT_ASSERT_EQUAL( nRow, pTable->currentRow() );
}

/** Undo, like for songs, does not restore the modified flag. It is left
 * out. */
QByteArray snapshot()
{
	QByteArray buffer;
	for ( const auto& line : playlist()->toXmlBuffer().split( '\n' ) ) {
		if ( !line.contains( "<ipc-isModified>" ) ) {
			buffer += line + '\n';
		}
	}
	return buffer;
}

void assertPlaylist( const QByteArray& expected, const QString& sWhat )
{
	CPPUNIT_ASSERT_MESSAGE(
		QString( "playlist differs %1:\n%2\nexpected:\n%3" )
			.arg( sWhat )
			.arg( QString( snapshot() ) )
			.arg( QString( expected ) )
			.toStdString(),
		snapshot() == expected
	);
}

/** Checks that the last action added one step to the undo stack of the
 * playlist editor, which goes back to @a before and forth to the current
 * state. */
void checkLastStepUndoable( int nStepsBefore, const QByteArray& before )
{
	CPPUNIT_ASSERT_EQUAL( nStepsBefore + 1, undoStack()->count() );
	const auto after = snapshot();
	undoStack()->undo();
	helper()->waitForEvents();
	assertPlaylist( before, "after undo" );
	undoStack()->redo();
	helper()->waitForEvents();
	assertPlaylist( after, "after redo" );
}

void checkUnchanged( const QByteArray& before, const QString& sWhat )
{
	assertPlaylist( before, sWhat );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
}

void expectUnsavedChanges( QMessageBox::StandardButton answer )
{
	helper()->getDialogs()->expectMessageBox( QMessageBox::Question, answer );
}

QString savePlaylistFile( const QString& sName, const QStringList& songs )
{
	auto pPlaylist = std::make_shared<Playlist>();
	for ( const auto& sSong : songs ) {
		CPPUNIT_ASSERT(
			pPlaylist->add( std::make_shared<PlaylistEntry>( sSong ) )
		);
	}
	const QString sPath = dataDir() + "/" + sName;
	CPPUNIT_ASSERT( pPlaylist->saveAs( sPath, HydrogenApp::pPreferences() ) );
	return sPath;
}

int entriesInFile( const QString& sPath )
{
	const auto pPlaylist = Playlist::load( sPath, HydrogenApp::pPreferences() );
	CPPUNIT_ASSERT( pPlaylist != nullptr );
	return pPlaylist->size();
}
}  // namespace

void GuiShortcutsPlaylistEditorTest::testAddSong()
{
	___INFOLOG( "" );
	const auto paths = createSongs( 1 );
	const auto before = snapshot();

	helper()->expectFile( paths[0] );
	trigger( Action::PlaylistAddSong );

	CPPUNIT_ASSERT_EQUAL( 1, playlist()->size() );
	CPPUNIT_ASSERT_EQUAL(
		paths[0].toStdString(),
		playlist()->get( 0 )->getSongPath().toStdString()
	);
	checkLastStepUndoable( 0, before );

	helper()->expectCanceled<QFileDialog>();
	trigger( Action::PlaylistAddSong );
	CPPUNIT_ASSERT_EQUAL( 1, playlist()->size() );
	CPPUNIT_ASSERT_EQUAL( 1, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testAddCurrentSong()
{
	___INFOLOG( "" );
	const auto before = snapshot();

	trigger( Action::PlaylistAddCurrentSong );

	CPPUNIT_ASSERT_EQUAL( 1, playlist()->size() );
	CPPUNIT_ASSERT_EQUAL(
		helper()->getSong()->getPath().toStdString(),
		playlist()->get( 0 )->getSongPath().toStdString()
	);
	checkLastStepUndoable( 0, before );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testRemoveSong()
{
	___INFOLOG( "" );
	const auto paths = setUpEntries( 2 );
	const auto before = snapshot();

	selectRow( 1 );
	trigger( Action::PlaylistRemoveSong );

	CPPUNIT_ASSERT_EQUAL( 1, playlist()->size() );
	CPPUNIT_ASSERT_EQUAL(
		paths[0].toStdString(),
		playlist()->get( 0 )->getSongPath().toStdString()
	);
	checkLastStepUndoable( 0, before );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testNewPlaylist()
{
	___INFOLOG( "" );
	setUpEntries( 2 );
	CPPUNIT_ASSERT( playlist()->getIsModified() );
	const auto before = snapshot();

	// Discards the changes.
	expectUnsavedChanges( QMessageBox::No );
	trigger( Action::NewPlaylist );

	CPPUNIT_ASSERT_EQUAL( 0, playlist()->size() );
	CPPUNIT_ASSERT_EQUAL(
		Filesystem::emptyPath( Filesystem::Artifact::Playlist ).toStdString(),
		playlist()->getPath().toStdString()
	);
	checkLastStepUndoable( 0, before );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testNewPlaylistCanBeCanceled()
{
	___INFOLOG( "" );
	setUpEntries( 2 );
	const auto before = snapshot();

	expectUnsavedChanges( QMessageBox::Cancel );
	trigger( Action::NewPlaylist );

	checkUnchanged( before, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testOpenPlaylist()
{
	___INFOLOG( "" );
	const auto sPath = savePlaylistFile( "open.h2playlist", createSongs( 2 ) );
	const auto before = snapshot();

	helper()->expectFile( sPath );
	trigger( Action::OpenPlaylist );

	CPPUNIT_ASSERT_EQUAL(
		sPath.toStdString(), playlist()->getPath().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 2, playlist()->size() );
	checkLastStepUndoable( 0, before );

	helper()->expectCanceled<QFileDialog>();
	trigger( Action::OpenPlaylist );
	CPPUNIT_ASSERT_EQUAL(
		sPath.toStdString(), playlist()->getPath().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 1, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testSavePlaylist()
{
	___INFOLOG( "" );
	const auto songs = createSongs( 2 );

	// The empty playlist has no file yet. One has to be chosen first.
	CPPUNIT_ASSERT(
		controller()->addToPlaylist(
			std::make_shared<PlaylistEntry>( songs[0] )
		)
	);
	helper()->expectCanceled<QFileDialog>();
	trigger( Action::SavePlaylist );
	CPPUNIT_ASSERT_EQUAL(
		Filesystem::emptyPath( Filesystem::Artifact::Playlist ).toStdString(),
		playlist()->getPath().toStdString()
	);

	const auto sPath = savePlaylistFile( "save.h2playlist", { songs[0] } );
	CPPUNIT_ASSERT(
		controller()->setPlaylist( controller()->loadPlaylist( sPath ) )
	);
	CPPUNIT_ASSERT(
		controller()->addToPlaylist(
			std::make_shared<PlaylistEntry>( songs[1] )
		)
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT( playlist()->getIsModified() );

	trigger( Action::SavePlaylist );

	CPPUNIT_ASSERT( !playlist()->getIsModified() );
	CPPUNIT_ASSERT_EQUAL( 2, entriesInFile( sPath ) );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testSaveAsPlaylist()
{
	___INFOLOG( "" );
	setUpEntries( 1 );
	const QString sPath = dataDir() + "/save-as.h2playlist";
	QFile::remove( sPath );

	helper()->expectCanceled<QFileDialog>();
	trigger( Action::SaveAsPlaylist );
	CPPUNIT_ASSERT( !QFileInfo::exists( sPath ) );

	helper()->expectFile( sPath );
	trigger( Action::SaveAsPlaylist );

	CPPUNIT_ASSERT_EQUAL(
		sPath.toStdString(), playlist()->getPath().toStdString()
	);
	CPPUNIT_ASSERT( !playlist()->getIsModified() );
	CPPUNIT_ASSERT_EQUAL( 1, entriesInFile( sPath ) );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testScripts()
{
	___INFOLOG( "" );
	setUpEntries( 1 );
	selectRow( 0 );

#ifdef WIN32
	// Scripts are not supported on Windows.
	const auto before = snapshot();
	for ( const auto action :
		  { Action::PlaylistAddScript, Action::PlaylistCreateScript,
			Action::PlaylistEditScript, Action::PlaylistRemoveScript } ) {
		trigger( action );
	}
	checkUnchanged( before, "after pressing" );
#else
	// Script paths must not contain whitespace.
	const QString sDir = QDir::tempPath();
	CPPUNIT_ASSERT( !sDir.contains( " " ) );

	// Stands in for the default editor and tells which file it was asked
	// to open.
	const QString sMarker = sDir + "/editor-was-called-with";
	const QString sEditor = sDir + "/editor.sh";
	{
		QFile editorFile( sEditor );
		CPPUNIT_ASSERT( editorFile.open( QIODevice::WriteOnly ) );
		editorFile.write( QString( "#!/bin/sh\nprintf '%s' \"$1\" > %1\n" )
							  .arg( sMarker )
							  .toUtf8() );
		editorFile.close();
		editorFile.setPermissions(
			QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
		);
	}
	// Restored by the fixture.
	HydrogenApp::pPreferences()->setDefaultEditor( sEditor );

	auto editorWasCalledWith = [&]( const QString& sPath ) {
		helper()->waitUntil(
			[&]() {
				QFile marker( sMarker );
				return marker.open( QIODevice::ReadOnly ) &&
					   QString( marker.readAll() ) == sPath;
			},
			QString( "editor was not called with [%1]" ).arg( sPath )
		);
		QFile::remove( sMarker );
	};
	QFile::remove( sMarker );

	const QString sScript = sDir + "/existing.sh";
	{
		QFile scriptFile( sScript );
		CPPUNIT_ASSERT( scriptFile.open( QIODevice::WriteOnly ) );
		scriptFile.write( "#!/bin/sh\n" );
	}

	auto scriptPath = []() {
		return playlist()->get( 0 )->getScriptPath().toStdString();
	};

	// Add
	auto before = snapshot();
	helper()->expectFile( sScript );
	trigger( Action::PlaylistAddScript );
	CPPUNIT_ASSERT_EQUAL( sScript.toStdString(), scriptPath() );
	checkLastStepUndoable( 0, before );

	// Edit, which does not change the playlist.
	before = snapshot();
	trigger( Action::PlaylistEditScript );
	editorWasCalledWith( sScript );
	assertPlaylist( before, "after editing" );
	CPPUNIT_ASSERT_EQUAL( 1, undoStack()->count() );

	// Remove
	trigger( Action::PlaylistRemoveScript );
	CPPUNIT_ASSERT_EQUAL( std::string(), scriptPath() );
	checkLastStepUndoable( 1, before );

	// Editing without a script does not call the editor.
	before = snapshot();
	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Information, QMessageBox::Ok
	);
	trigger( Action::PlaylistEditScript );
	assertPlaylist( before, "after editing without script" );
	CPPUNIT_ASSERT( !QFileInfo::exists( sMarker ) );

	// Create
	const QString sNewScript = sDir + "/new.sh";
	QFile::remove( sNewScript );
	helper()->expectFile( sNewScript );
	// About the file being made executable.
	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Warning, QMessageBox::Ok
	);
	trigger( Action::PlaylistCreateScript );
	editorWasCalledWith( sNewScript );
	CPPUNIT_ASSERT( QFileInfo( sNewScript ).isExecutable() );
	CPPUNIT_ASSERT_EQUAL( sNewScript.toStdString(), scriptPath() );
	checkLastStepUndoable( 2, before );
#endif
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testActionsWithoutSelection()
{
	___INFOLOG( "" );
	setUpEntries( 2 );
	selectRow( -1 );
	const auto before = snapshot();

	for ( const auto action :
		  { Action::PlaylistRemoveSong, Action::PlaylistAddScript,
			Action::PlaylistCreateScript, Action::PlaylistEditScript,
			Action::PlaylistRemoveScript } ) {
		trigger( action );
	}

	checkUnchanged( before, "after pressing" );
	___INFOLOG( "passed" );
}

namespace {
void waitForSong( const QString& sPath )
{
	helper()->waitUntil(
		[=]() { return helper()->getSong()->getPath() == sPath; },
		QString( "song [%1] was not loaded" ).arg( sPath )
	);
}

/** The song @a nIndex is active and its row is the current one of the
 * table, as after a double click on it. */
void checkActive( int nIndex, const QString& sPath )
{
	waitForSong( sPath );
	CPPUNIT_ASSERT_EQUAL( nIndex, playlist()->getActiveSongNumber() );
	auto pTable = editor()->findChild<QTableWidget*>( "m_pPlaylistTable" );
	CPPUNIT_ASSERT( pTable != nullptr );
	CPPUNIT_ASSERT_EQUAL( nIndex, pTable->currentRow() );
}
}  // namespace

void GuiShortcutsPlaylistEditorTest::testNextAndPreviousSong()
{
	___INFOLOG( "" );
	const auto paths = setUpEntries( 2 );

	helper()->trigger( Action::PlaylistNextSong );
	checkActive( 0, paths[0] );
	helper()->trigger( Action::PlaylistNextSong );
	checkActive( 1, paths[1] );

	// Stays at the last song.
	helper()->trigger( Action::PlaylistNextSong );
	helper()->waitForEvents();
	checkActive( 1, paths[1] );

	helper()->trigger( Action::PlaylistPrevSong );
	checkActive( 0, paths[0] );
	helper()->trigger( Action::PlaylistPrevSong );
	helper()->waitForEvents();
	checkActive( 0, paths[0] );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPlaylistEditorTest::testPlaylistSong()
{
	___INFOLOG( "" );
	const auto paths = setUpEntries( 2 );

	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::PlaylistSong );
	checkActive( 1, paths[1] );

	const auto pSong = helper()->getSong();
	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::PlaylistSong );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( helper()->getSong() == pSong );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}
