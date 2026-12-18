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

#include "GuiShortcutsMainMenuGapsTest.h"

#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>

#include "DrumkitPropertiesDialog.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "MainToolBar/MainToolBar.h"
#include "MainToolBar/MidiControlDialog.h"
#include "OnlineImportDialog/OnlineImportDialog.h"
#include "PatternPropertiesDialog.h"
#include "ScriptedDialogProvider.h"
#include "ShortcutHandler.h"

#include <QAction>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QUndoStack>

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

int patternCount()
{
	return song()->getPatternList()->size();
}

std::shared_ptr<Pattern> selectedPattern()
{
	const int nSelected = helper()->getHydrogen()->getSelectedPatternNumber();
	CPPUNIT_ASSERT( nSelected >= 0 );
	return song()->getPatternList()->get( nSelected );
}

void checkUnchanged( std::shared_ptr<Song> pBefore, const QString& sWhat )
{
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, sWhat
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
}

/** Expects a pattern properties dialog, optionally renames the pattern in
 * it, and confirms it with its OK button, which validates the input. */
void expectPatternProperties( const QString& sNewName = QString() )
{
	helper()->getDialogs()->expectDialog<PatternPropertiesDialog>(
		[sNewName]( PatternPropertiesDialog* pDialog ) {
			if ( !sNewName.isEmpty() ) {
				auto pName = pDialog->findChild<QLineEdit*>( "PatternNameTxt" );
				if ( pName == nullptr ) {
					return static_cast<int>( QDialog::Rejected );
				}
				pName->setText( sNewName );
			}
			QMetaObject::invokeMethod(
				pDialog, "on_okBtn_clicked", Qt::DirectConnection
			);
			return pDialog->result();
		}
	);
}

/** Makes @a keySequence the only key of @a action. A menu entry shows only
 * one key. */
void rebind( Action action, const QKeySequence& keySequence )
{
	auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	for ( const auto& sequence : pShortcuts->getKeySequences( action ) ) {
		if ( !sequence.isEmpty() ) {
			pShortcuts->deleteShortcut( sequence, action );
		}
	}
	helper()->bindShortcut( action, keySequence );
}

/** Main menu entries holding @a keySequence. */
QList<QAction*> menuEntriesWithKey( const QKeySequence& keySequence )
{
	QList<QAction*> entries;
	for ( auto* pAction : helper()->getMainForm()->findChildren<QAction*>() ) {
		// Entries of context menus, like the ones of the sound library,
		// show the key as well.
		if ( qobject_cast<QMenu*>( pAction->parent() ) != nullptr &&
			 pAction->shortcutContext() != Qt::WidgetShortcut &&
			 pAction->shortcuts().contains( keySequence ) ) {
			entries << pAction;
		}
	}
	return entries;
}
}  // namespace

void GuiShortcutsMainMenuGapsTest::testMenuEntriesShowKeys()
{
	___INFOLOG( "" );
	struct Entry {
		Action action;
		QString sMenu;
		QString sEntry;
	};
	// Tests do not run under session management.
	const std::vector<Entry> entries{
		{ Action::NewPattern, "Pa&ttern", "&New" },
		{ Action::OpenPattern, "Pa&ttern", "&Open" },
		{ Action::EditPatternProperties, "Pa&ttern", "&Properties" },
		{ Action::SavePattern, "Pa&ttern", "&Save" },
		{ Action::ExportPattern, "Pa&ttern", "Save &As..." },
		{ Action::DuplicatePattern, "Pa&ttern", "&Duplicate" },
		{ Action::ImportOnlinePattern, "Pa&ttern", "On&line Import" },
		{ Action::SaveDrumkitToSoundLibrary, "Drum&kit", "&Save" },
		{ Action::SaveAsDrumkit, "Drum&kit", "Save &As..." },
		{ Action::ShowMidiControlDialog, "&Options",
		  helper()->getHydrogenApp()->getCommonStrings()->getMidiControl() },
	};

	const QKeySequence key = GuiTestHelper::getTriggerKey();
	for ( const auto& entry : entries ) {
		const auto sWhat = QString( "action [%1]" )
							   .arg( static_cast<int>( entry.action ) )
							   .toStdString();
		rebind( entry.action, key );

		const auto found = menuEntriesWithKey( key );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sWhat, 1, static_cast<int>( found.size() )
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sWhat, entry.sEntry.toStdString(), found[0]->text().toStdString()
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sWhat, entry.sMenu.toStdString(),
			qobject_cast<QMenu*>( found[0]->parent() )->title().toStdString()
		);
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testNewPattern()
{
	___INFOLOG( "" );
	const int nPatterns = patternCount();
	const auto pBefore = helper()->snapshotSong();

	expectPatternProperties();
	helper()->trigger( Action::NewPattern );

	CPPUNIT_ASSERT_EQUAL( nPatterns + 1, patternCount() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testNewPatternCanBeCanceled()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::NewPattern );

	checkUnchanged( pBefore, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testEditPatternProperties()
{
	___INFOLOG( "" );
	const QString sNewName( "renamed by shortcut" );
	CPPUNIT_ASSERT( selectedPattern()->getName() != sNewName );
	const auto pBefore = helper()->snapshotSong();

	expectPatternProperties( sNewName );
	helper()->trigger( Action::EditPatternProperties );

	CPPUNIT_ASSERT_EQUAL(
		sNewName.toStdString(), selectedPattern()->getName().toStdString()
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testSavePattern()
{
	___INFOLOG( "" );
	// A pattern backed by a writable file is saved without asking.
	const QString sPath =
		QFileInfo( helper()->getTestSongPath() ).absolutePath() +
		"/save-pattern.h2pattern";
	QFile::remove( sPath );
	selectedPattern()->setPath( sPath );

	helper()->trigger( Action::SavePattern );

	CPPUNIT_ASSERT( QFileInfo::exists( sPath ) );
	const auto pSaved = Pattern::load(
		sPath, false, helper()->getHydrogen()->getSoundLibraryDatabase()
	);
	CPPUNIT_ASSERT( pSaved != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		selectedPattern()->getName().toStdString(),
		pSaved->getName().toStdString()
	);
	// File output, nothing to undo.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testSavePatternWithoutPathCanBeCanceled()
{
	___INFOLOG( "" );
	// Without a file to write to, the pattern is saved as a new one.
	selectedPattern()->setPath( "" );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::SavePattern );

	checkUnchanged( pBefore, "after canceling" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testDuplicatePattern()
{
	___INFOLOG( "" );
	const int nPatterns = patternCount();
	const int nSelected = helper()->getHydrogen()->getSelectedPatternNumber();
	const QString sName = selectedPattern()->getName();
	const auto pBefore = helper()->snapshotSong();

	expectPatternProperties();
	helper()->trigger( Action::DuplicatePattern );

	CPPUNIT_ASSERT_EQUAL( nPatterns + 1, patternCount() );
	// Inserted right after the original.
	const auto pCopy = song()->getPatternList()->get( nSelected + 1 );
	CPPUNIT_ASSERT( pCopy != nullptr );
	CPPUNIT_ASSERT( pCopy->getName() != sName );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testDialogsCanBeCanceled()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::EditPatternProperties );
	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::DuplicatePattern );
	helper()->expectCanceled<OnlineImportDialog>();
	helper()->trigger( Action::ImportOnlinePattern );
	helper()->expectCanceled<DrumkitPropertiesDialog>();
	helper()->trigger( Action::SaveAsDrumkit );

	checkUnchanged( pBefore, "after canceling dialogs" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainMenuGapsTest::testShowMidiControlDialog()
{
	___INFOLOG( "" );
	auto pDialog =
		helper()->getHydrogenApp()->getMainToolBar()->getMidiControlDialog();
	CPPUNIT_ASSERT( pDialog != nullptr );
	CPPUNIT_ASSERT( !pDialog->isVisible() );

	helper()->trigger( Action::ShowMidiControlDialog );
	CPPUNIT_ASSERT( pDialog->isVisible() );

	// Shows the dialog, like its entry in the Options menu, instead of
	// toggling it.
	helper()->trigger( Action::ShowMidiControlDialog );
	CPPUNIT_ASSERT( pDialog->isVisible() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}
