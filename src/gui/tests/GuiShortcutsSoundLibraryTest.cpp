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


#include "GuiShortcutsSoundLibraryTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>

#include "DrumkitPropertiesDialog.h"
#include "HydrogenApp.h"
#include "OnlineImportDialog/OnlineImportDialog.h"
#include "PatternPropertiesDialog.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/DrumkitOpenDialog.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "Rack/SoundLibrary/SoundLibraryTree.h"
#include "ScriptedDialogProvider.h"
#include "SongPropertiesDialog.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

#include <functional>

using namespace H2Core;
using Action = Shortcuts::Action;
using Type = SoundLibraryInfo::Type;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

SoundLibraryPanel* library()
{
	return helper()->getHydrogenApp()->getRack()->getSoundLibraryPanel();
}

SoundLibraryTree* tree( Type type )
{
	for ( auto ppTree : library()->findChildren<SoundLibraryTree*>() ) {
		if ( ppTree->getType() == type ) {
			return ppTree;
		}
	}
	CPPUNIT_FAIL( "tree not found" );
	return nullptr;
}

/** An empty tree (e.g. one not filled yet) fails the test instead of
 * handing out a null item the caller would dereference. */
QTreeWidgetItem* topItem( QTreeWidget* pTree, int nIndex )
{
	auto pItem = pTree->topLevelItem( nIndex );
	if ( pItem == nullptr ) {
		CPPUNIT_FAIL(
			QString( "no top-level item %1 in a tree of %2" )
				.arg( nIndex )
				.arg( pTree->topLevelItemCount() )
				.toStdString()
		);
	}
	return pItem;
}

/** The trees are filled from the background initial scan of the
 * SoundLibraryDatabase, which the first tests of the suite can still
 * outrun (under Wine it takes tens of seconds). */
void waitForSoundLibrary()
{
	const auto pDatabase = helper()->getHydrogen()->getSoundLibraryDatabase();
	helper()->waitUntil(
		[pDatabase]() { return ! pDatabase->isInitialScanRunning(); },
		"initial sound library scan did not finish", 120000 );
	// The scan announces its results through the core EventQueue, which
	// the GUI drains on a timer. Pump it so the trees are rebuilt before
	// the first assertion.
	helper()->waitForEvents();
}

QLineEdit* searchField()
{
	auto pField = library()->findChild<QLineEdit*>( "SoundLibrarySearchField" );
	CPPUNIT_ASSERT( pField != nullptr );
	return pField;
}

/** Hides the rack and shows another tab of the library. */
void hideLibrary( Type shownType )
{
	helper()->getHydrogenApp()->showRack( false );
	library()->showTab( shownType );
	helper()->waitForEvents();
}

void checkShown( Type type )
{
	auto pRack = helper()->getHydrogenApp()->getRack();
	CPPUNIT_ASSERT( pRack->isVisible() );
	CPPUNIT_ASSERT( pRack->currentWidget() == library() );
	CPPUNIT_ASSERT( library()->getCurrentTree()->getType() == type );
}

QString textOf( QTreeWidgetItem* pItem )
{
	return pItem == nullptr ? QString( "null" ) : pItem->text( 0 );
}

void checkCurrent(
	SoundLibraryTree* pTree,
	QTreeWidgetItem* pExpected,
	const QString& sWhat
)
{
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		sWhat.toStdString(), textOf( pExpected ).toStdString(),
		textOf( pTree->currentItem() ).toStdString()
	);
	CPPUNIT_ASSERT_MESSAGE(
		sWhat.toStdString(), pTree->currentItem() == pExpected
	);
}

/** First item registered as @a type, with its parents expanded. */
QTreeWidgetItem* firstOfType( SoundLibraryTree* pTree, Type type )
{
	QTreeWidgetItemIterator it( pTree );
	while ( *it != nullptr ) {
		const auto entry = pTree->getRegistry().find( *it );
		if ( entry != pTree->getRegistry().end() && entry->second != nullptr &&
			 entry->second->getType() == type ) {
			for ( auto pParent = ( *it )->parent(); pParent != nullptr;
				  pParent = pParent->parent() ) {
				pParent->setExpanded( true );
			}
			return *it;
		}
		++it;
	}
	CPPUNIT_FAIL( "no item of type found" );
	return nullptr;
}
/** First item whose info fulfills @a predicate, with its parents
 * expanded. */
QTreeWidgetItem* itemWhere(
	SoundLibraryTree* pTree,
	const std::function<bool( const SoundLibraryInfo& )>& predicate
)
{
	QTreeWidgetItemIterator it( pTree );
	while ( *it != nullptr ) {
		const auto entry = pTree->getRegistry().find( *it );
		if ( entry != pTree->getRegistry().end() && entry->second != nullptr &&
			 predicate( *entry->second ) ) {
			for ( auto pParent = ( *it )->parent(); pParent != nullptr;
				  pParent = pParent->parent() ) {
				pParent->setExpanded( true );
			}
			return *it;
		}
		++it;
	}
	return nullptr;
}

std::shared_ptr<Song> song()
{
	return helper()->getHydrogen()->getSong();
}

/** Makes @a pItem current and the only selected item. */
void makeCurrent( SoundLibraryTree* pTree, QTreeWidgetItem* pItem )
{
	pTree->clearSelection();
	pTree->setCurrentItem( pItem );
}
}  // namespace

void GuiShortcutsSoundLibraryTest::setUp()
{
	GuiTestFixture::setUp();
	waitForSoundLibrary();
}

void GuiShortcutsSoundLibraryTest::testTreeSelectAboveAndBelow()
{
	___INFOLOG( "" );
	struct Case {
		Type type;
		Action above;
		Action below;
		Type otherType;
		/** Whether the items below the top-level ones have children. */
		bool bNested;
	};
	const std::vector<Case> cases{
		{ Type::Drumkit, Action::DrumkitTreeSelectAbove,
		  Action::DrumkitTreeSelectBelow, Type::Pattern, true },
		{ Type::Pattern, Action::PatternTreeSelectAbove,
		  Action::PatternTreeSelectBelow, Type::Song, true },
		{ Type::Song, Action::SongTreeSelectAbove,
		  Action::SongTreeSelectBelow, Type::Drumkit, false },
	};
	for ( const auto& [type, above, below, otherType, bNested] : cases ) {
		const auto sType = SoundLibraryInfo::TypeToQString( type );
		auto pTree = tree( type );
		pTree->collapseAll();
		auto pTop = topItem( pTree, 0 );
		CPPUNIT_ASSERT_MESSAGE(
			sType.toStdString(), pTop != nullptr && pTop->childCount() >= 2
		);
		auto pFirst = pTop->child( 0 );
		auto pSecond = pTop->child( 1 );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sType.toStdString(), bNested, pFirst->childCount() > 0
		);
		pTop->setExpanded( true );
		pTree->setCurrentItem( nullptr );
		hideLibrary( otherType );

		helper()->trigger( above );
		checkShown( type );
		checkCurrent( pTree, pTop, sType + ": without a current item" );
		helper()->trigger( above );
		checkCurrent( pTree, pTop, sType + ": above the first item" );

		helper()->trigger( below );
		checkCurrent( pTree, pFirst, sType + ": into the top-level item" );
		// Collapsed children are skipped.
		helper()->trigger( below );
		checkCurrent( pTree, pSecond, sType + ": below a collapsed item" );
		helper()->trigger( above );
		checkCurrent( pTree, pFirst, sType + ": back above" );
		helper()->trigger( above );
		checkCurrent( pTree, pTop, sType + ": back to the parent" );

		if ( bNested ) {
			pFirst->setExpanded( true );
			pTree->setCurrentItem( pFirst );
			helper()->trigger( below );
			checkCurrent(
				pTree, pFirst->child( 0 ), sType + ": into an expanded item"
			);
			helper()->trigger( above );
			checkCurrent( pTree, pFirst, sType + ": back to the item" );
		}

		pTree->collapseAll();
		auto pLast = topItem( pTree, pTree->topLevelItemCount() - 1 );
		pTree->setCurrentItem( pLast );
		helper()->trigger( below );
		checkCurrent( pTree, pLast, sType + ": below the last item" );
	}
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testTreeSelectionLikeClick()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Pattern );
	pTree->collapseAll();
	auto pPattern = firstOfType( pTree, Type::Pattern );
	auto pNext = pTree->itemBelow( pPattern );
	CPPUNIT_ASSERT( pNext != nullptr );
	CPPUNIT_ASSERT(
		pTree->getRegistry().at( pNext )->getType() == Type::Pattern
	);
	auto pOther = pTree->itemBelow( pNext );
	CPPUNIT_ASSERT( pOther != nullptr );
	pTree->setCurrentItem( pPattern );
	pOther->setSelected( true );
	CPPUNIT_ASSERT_EQUAL(
		2, static_cast<int>( pTree->selectedItems().size() )
	);

	helper()->trigger( Action::PatternTreeSelectBelow );
	checkCurrent( pTree, pNext, "below the pattern" );
	const auto selected = pTree->selectedItems();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( selected.size() ) );
	CPPUNIT_ASSERT( selected[0] == pNext );

	// At the end, nothing changes, the selection included.
	pTree->expandAll();
	auto pLast = topItem( pTree, pTree->topLevelItemCount() - 1 );
	while ( pTree->itemBelow( pLast ) != nullptr ) {
		pLast = pTree->itemBelow( pLast );
	}
	CPPUNIT_ASSERT(
		pTree->getRegistry().at( pLast )->getType() == Type::Pattern
	);
	auto pAboveLast = pTree->itemAbove( pLast );
	pTree->setCurrentItem( pLast );
	pAboveLast->setSelected( true );
	helper()->trigger( Action::PatternTreeSelectBelow );
	checkCurrent( pTree, pLast, "below the last pattern" );
	CPPUNIT_ASSERT_EQUAL(
		2, static_cast<int>( pTree->selectedItems().size() )
	);
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testTreeSelectSkipsFilteredItems()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Drumkit );
	library()->showTab( Type::Drumkit );
	pTree->collapseAll();
	auto pFolder = topItem( pTree, 0 );
	CPPUNIT_ASSERT( pFolder->childCount() >= 2 );
	auto pSecond = pFolder->child( 1 );

	// Shows the folder and its second child only.
	searchField()->setText( pSecond->text( 0 ) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pFolder->isHidden() && !pSecond->isHidden() );
	CPPUNIT_ASSERT( pFolder->child( 0 )->isHidden() );
	pFolder->setExpanded( true );
	pTree->setCurrentItem( pFolder );

	helper()->trigger( Action::DrumkitTreeSelectBelow );
	checkCurrent( pTree, pSecond, "below the folder" );
	helper()->trigger( Action::DrumkitTreeSelectAbove );
	checkCurrent( pTree, pFolder, "above the drumkit" );

	searchField()->clear();
	helper()->waitForEvents();
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testExpandAndCollapse()
{
	___INFOLOG( "" );
	auto pPatternTree = tree( Type::Pattern );
	auto pSongTree = tree( Type::Song );
	pPatternTree->collapseAll();
	pSongTree->collapseAll();
	auto pFolder = topItem( pPatternTree, 0 );
	auto pSongFolder = topItem( pSongTree, 0 );
	CPPUNIT_ASSERT( pFolder->childCount() > 0 );
	pPatternTree->setCurrentItem( pFolder );
	pSongTree->setCurrentItem( pSongFolder );
	hideLibrary( Type::Pattern );

	helper()->trigger( Action::LibraryItemExpand );
	checkShown( Type::Pattern );
	CPPUNIT_ASSERT( pFolder->isExpanded() );
	CPPUNIT_ASSERT( !pSongFolder->isExpanded() );
	helper()->trigger( Action::LibraryItemExpand );
	CPPUNIT_ASSERT( pFolder->isExpanded() );

	helper()->trigger( Action::LibraryItemCollapse );
	CPPUNIT_ASSERT( !pFolder->isExpanded() );
	helper()->trigger( Action::LibraryItemCollapse );
	CPPUNIT_ASSERT( !pFolder->isExpanded() );

	// Items without children are left alone.
	auto pPattern = firstOfType( pPatternTree, Type::Pattern );
	pPatternTree->setCurrentItem( pPattern );
	helper()->trigger( Action::LibraryItemExpand );
	CPPUNIT_ASSERT( !pPattern->isExpanded() );
	checkCurrent( pPatternTree, pPattern, "expanding a pattern" );

	// Expanding a drumkit keeps selecting it.
	auto pDrumkitTree = tree( Type::Drumkit );
	library()->showTab( Type::Drumkit );
	pDrumkitTree->collapseAll();
	auto pDrumkit = firstOfType( pDrumkitTree, Type::Drumkit );
	pDrumkitTree->setCurrentItem( pDrumkit );
	helper()->trigger( Action::LibraryItemExpand );
	CPPUNIT_ASSERT( pDrumkit->isExpanded() );
	checkCurrent( pDrumkitTree, pDrumkit, "expanding a drumkit" );
	helper()->trigger( Action::LibraryItemCollapse );
	CPPUNIT_ASSERT( !pDrumkit->isExpanded() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testActionsFocusTree()
{
	___INFOLOG( "" );
	const std::vector<std::pair<Type, Action>> cases{
		{ Type::Drumkit, Action::DrumkitTreeSelectBelow },
		{ Type::Pattern, Action::PatternTreeSelectBelow },
		{ Type::Song, Action::SongTreeSelectBelow },
		{ Type::Pattern, Action::LibraryItemExpand },
		{ Type::Pattern, Action::LibraryItemCollapse },
	};
	for ( const auto& [type, action] : cases ) {
		const auto sAction = QString::number( static_cast<int>( action ) );
		auto pTree = tree( type );
		pTree->collapseAll();
		pTree->setCurrentItem( topItem( pTree, 0 ) );
		library()->showTab( type );
		pTree->clearFocus();
		helper()->getMainForm()->setFocus();
		helper()->waitForEvents();
		CPPUNIT_ASSERT( !pTree->hasFocus() );

		helper()->trigger( action );
		CPPUNIT_ASSERT_MESSAGE(
			QString( "[%1] did not focus the tree" )
				.arg( sAction )
				.toStdString(),
			pTree->hasFocus()
		);
	}
	tree( Type::Pattern )->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testBoundKeysReachActionsInFocusedTree()
{
	___INFOLOG( "" );
	// As bound by a user.
	helper()->bindShortcut(
		Action::DrumkitTreeSelectBelow, QKeySequence( "Shift+W" )
	);
	helper()->bindShortcut(
		Action::LibraryItemExpand, QKeySequence( "Shift+C" )
	);
	helper()->bindShortcut(
		Action::LibraryItemCollapse, QKeySequence( "Shift+V" )
	);

	auto pTree = tree( Type::Drumkit );
	library()->showTab( Type::Drumkit );
	helper()->getHydrogenApp()->showRack( true );
	pTree->collapseAll();
	auto pTop = topItem( pTree, 0 );
	pTop->setExpanded( true );
	CPPUNIT_ASSERT( pTop->childCount() >= 2 );
	auto pFirst = pTop->child( 0 );
	auto pSecond = pTop->child( 1 );
	CPPUNIT_ASSERT( pFirst->childCount() > 0 && pSecond->childCount() > 0 );
	helper()->waitForEvents();

	QTest::mouseClick(
		pTree->viewport(), Qt::LeftButton, Qt::NoModifier,
		pTree->visualItemRect( pFirst ).center()
	);
	helper()->waitForEvents();
	checkCurrent( pTree, pFirst, "clicked" );
	CPPUNIT_ASSERT( pTree->hasFocus() );

	helper()->press( QKeySequence( "Shift+W" ), pTree );
	checkCurrent( pTree, pSecond, "below via a bound key" );

	helper()->press( QKeySequence( "Shift+C" ), pTree );
	CPPUNIT_ASSERT( pSecond->isExpanded() );
	checkCurrent( pTree, pSecond, "expanded via a bound key" );
	helper()->press( QKeySequence( "Shift+V" ), pTree );
	CPPUNIT_ASSERT( !pSecond->isExpanded() );
	checkCurrent( pTree, pSecond, "collapsed via a bound key" );

	// Unbound keys are still handled by the tree.
	helper()->press( QKeySequence( Qt::Key_Up ), pTree );
	checkCurrent( pTree, pFirst, "above via the arrow key" );
	pTree->collapseAll();

	// A folder of patterns collapses alone.
	auto pPatternTree = tree( Type::Pattern );
	library()->showTab( Type::Pattern );
	pPatternTree->collapseAll();
	auto pPatternTop = topItem( pPatternTree, 0 );
	pPatternTop->setExpanded( true );
	CPPUNIT_ASSERT( pPatternTop->childCount() >= 2 );
	auto pFolder = pPatternTop->child( 0 );
	CPPUNIT_ASSERT( pFolder->childCount() > 0 );
	pFolder->setExpanded( true );
	helper()->waitForEvents();
	QTest::mouseClick(
		pPatternTree->viewport(), Qt::LeftButton, Qt::NoModifier,
		pPatternTree->visualItemRect( pFolder ).center()
	);
	helper()->waitForEvents();
	checkCurrent( pPatternTree, pFolder, "clicked folder" );
	helper()->press( QKeySequence( "Shift+V" ), pPatternTree );
	CPPUNIT_ASSERT( !pFolder->isExpanded() );
	CPPUNIT_ASSERT( pPatternTop->isExpanded() );
	CPPUNIT_ASSERT( !pPatternTree->visualItemRect( pPatternTop->child( 1 ) )
						 .isEmpty() );
	helper()->press( QKeySequence( "Shift+C" ), pPatternTree );
	CPPUNIT_ASSERT( pFolder->isExpanded() );
	pPatternTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testOpenDialogTreeKeepsItsKeys()
{
	___INFOLOG( "" );
	helper()->bindShortcut(
		Action::DrumkitTreeSelectBelow, QKeySequence( "Shift+W" )
	);
	DrumkitOpenDialog dialog( nullptr );
	auto pTree = dialog.findChild<SoundLibraryTree*>();
	CPPUNIT_ASSERT( pTree != nullptr );

	// Taken by the keyboard search of the tree.
	QKeyEvent event( QEvent::KeyPress, Qt::Key_W, Qt::ShiftModifier, "W" );
	QApplication::sendEvent( pTree, &event );
	CPPUNIT_ASSERT( event.isAccepted() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testRescan()
{
	___INFOLOG( "" );
	auto pButton =
		library()->findChild<QToolButton*>( "SoundLibraryRescanButton" );
	CPPUNIT_ASSERT( pButton != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		helper()
			->getHydrogenApp()
			->getCommonStrings()
			->getRescanSoundLibrary()
			.toStdString(),
		pButton->toolTip().toStdString()
	);
	QSignalSpy spy( pButton, &QToolButton::clicked );
	hideLibrary( Type::Song );

	helper()->trigger( Action::RescanSoundLibrary );
	checkShown( Type::Song );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( spy.count() ) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testFocusSearch()
{
	___INFOLOG( "" );
	auto pField = searchField();
	pField->setText( "kit" );
	pField->deselect();
	hideLibrary( Type::Pattern );

	helper()->trigger( Action::FocusSoundLibrarySearch );
	checkShown( Type::Pattern );
	helper()->waitUntil(
		[=]() { return pField->hasFocus(); }, "search field has no focus"
	);
	CPPUNIT_ASSERT_EQUAL(
		std::string( "kit" ), pField->selectedText().toStdString()
	);

	// Also while it has focus already.
	pField->deselect();
	helper()->trigger( Action::FocusSoundLibrarySearch );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "kit" ), pField->selectedText().toStdString()
	);
	pField->clear();
	pField->clearFocus();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testMenuEntriesShowKeys()
{
	___INFOLOG( "" );
	const auto pCommonStrings = helper()->getHydrogenApp()->getCommonStrings();
	struct Case {
		Type type;
		Action action;
		QString sEntry;
	};
	const std::vector<Case> cases{
		{ Type::Drumkit, Action::DrumkitLoad,
		  pCommonStrings->getMenuActionLoad() },
		{ Type::Drumkit, Action::LibraryInstrumentAdd,
		  pCommonStrings->getMenuActionAdd() },
		{ Type::Pattern, Action::LibraryPatternDelete,
		  pCommonStrings->getMenuActionDelete() },
		{ Type::Song, Action::LibrarySongOnlineImport,
		  pCommonStrings->getMenuActionOnlineImport() },
		{ Type::Pattern, Action::ImportOnlinePattern,
		  pCommonStrings->getMenuActionOnlineImport() },
		{ Type::Song, Action::LibraryFolderRemove,
		  pCommonStrings->getMenuActionRemoveDirFromSoundLibrary() },
	};
	int nKey = 0;
	for ( const auto& [type, action, sEntry] : cases ) {
		// A key of its own for each action.
		const QKeySequence key( QString( "Ctrl+Shift+F%1" ).arg( ++nKey ) );
		helper()->bindShortcut( action, key );
		helper()->waitForEvents();
		int nEntries = 0;
		for ( auto pMenu : tree( type )->findChildren<QMenu*>() ) {
			for ( auto pAction : pMenu->actions() ) {
				if ( pAction->text() == sEntry && pAction->shortcut() == key ) {
					++nEntries;
				}
			}
		}
		// At least in the menus for writable and read-only items.
		CPPUNIT_ASSERT_MESSAGE(
			QString::number( static_cast<int>( action ) ).toStdString(),
			nEntries >= 2
		);
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testDrumkitLoad()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Drumkit );
	const QString sLoaded = song()->getDrumkit()->getName();
	const auto pBefore = helper()->snapshotSong();

	// Neither a folder nor an instrument has the entry.
	makeCurrent( pTree, topItem( pTree, 0 ) );
	hideLibrary( Type::Pattern );
	helper()->trigger( Action::DrumkitLoad );
	checkShown( Type::Drumkit );
	auto pInstrument = firstOfType( pTree, Type::Instrument );
	makeCurrent( pTree, pInstrument );
	helper()->trigger( Action::DrumkitLoad );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sLoaded.toStdString(), song()->getDrumkit()->getName().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );

	auto pOther = itemWhere( pTree, [&]( const SoundLibraryInfo& info ) {
		return info.getType() == Type::Drumkit && info.getName() != sLoaded;
	} );
	CPPUNIT_ASSERT( pOther != nullptr );
	const QString sOther = pTree->getRegistry().at( pOther )->getName();
	makeCurrent( pTree, pOther );
	helper()->trigger( Action::DrumkitLoad );
	helper()->waitUntil(
		[=]() { return song()->getDrumkit()->getName() == sOther; },
		"drumkit was not loaded"
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testInstrumentAdd()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Drumkit );
	library()->showTab( Type::Drumkit );
	const int nBefore = song()->getDrumkit()->getInstruments()->size();

	// The menu of a drumkit has no Add.
	makeCurrent( pTree, firstOfType( pTree, Type::Drumkit ) );
	helper()->trigger( Action::LibraryInstrumentAdd );
	CPPUNIT_ASSERT_EQUAL(
		nBefore, song()->getDrumkit()->getInstruments()->size()
	);

	auto pFirst = firstOfType( pTree, Type::Instrument );
	auto pSecond = pTree->itemBelow( pFirst );
	CPPUNIT_ASSERT(
		pTree->getRegistry().at( pSecond )->getType() == Type::Instrument
	);
	makeCurrent( pTree, pFirst );
	pSecond->setSelected( true );
	helper()->trigger( Action::LibraryInstrumentAdd );
	helper()->waitUntil(
		[=]() {
			return song()->getDrumkit()->getInstruments()->size() ==
				   nBefore + 2;
		},
		"instruments were not added"
	);
	CPPUNIT_ASSERT( helper()->getUndoStack()->count() > 0 );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testPatternAdd()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Pattern );
	library()->showTab( Type::Pattern );
	const int nBefore = song()->getPatternList()->size();
	const auto pBefore = helper()->snapshotSong();

	makeCurrent( pTree, topItem( pTree, 0 ) );
	helper()->trigger( Action::LibraryPatternAdd );
	CPPUNIT_ASSERT_EQUAL( nBefore, song()->getPatternList()->size() );

	auto pFirst = firstOfType( pTree, Type::Pattern );
	auto pSecond = pTree->itemBelow( pFirst );
	makeCurrent( pTree, pFirst );
	pSecond->setSelected( true );
	helper()->trigger( Action::LibraryPatternAdd );
	helper()->waitUntil(
		[=]() { return song()->getPatternList()->size() == nBefore + 2; },
		"patterns were not added"
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testPropertiesAndDuplicate()
{
	___INFOLOG( "" );
	auto pDrumkitTree = tree( Type::Drumkit );
	makeCurrent( pDrumkitTree, firstOfType( pDrumkitTree, Type::Drumkit ) );
	helper()->expectCanceled<DrumkitPropertiesDialog>();
	helper()->trigger( Action::DrumkitProperties );
	helper()->expectCanceled<DrumkitPropertiesDialog>();
	helper()->trigger( Action::DrumkitDuplicate );

	auto pPatternTree = tree( Type::Pattern );
	auto pPattern = firstOfType( pPatternTree, Type::Pattern );
	makeCurrent( pPatternTree, pPattern );
	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::LibraryPatternProperties );
	helper()->expectCanceled<PatternPropertiesDialog>();
	helper()->trigger( Action::LibraryPatternDuplicate );

	auto pSongTree = tree( Type::Song );
	makeCurrent( pSongTree, firstOfType( pSongTree, Type::Song ) );
	helper()->expectCanceled<SongPropertiesDialog>();
	helper()->trigger( Action::LibrarySongProperties );
	helper()->expectCanceled<SongPropertiesDialog>();
	helper()->trigger( Action::LibrarySongDuplicate );
	helper()->checkDialogs( true );

	// A folder below the top level has no menu.
	auto pFolder = pPattern->parent();
	CPPUNIT_ASSERT( pFolder != nullptr && pFolder->parent() != nullptr );
	makeCurrent( pPatternTree, pFolder );
	helper()->trigger( Action::LibraryPatternProperties );
	helper()->checkDialogs( true );

	// Disabled with several items selected.
	makeCurrent( pPatternTree, pPattern );
	pPatternTree->itemBelow( pPattern )->setSelected( true );
	helper()->trigger( Action::LibraryPatternProperties );
	helper()->trigger( Action::LibraryPatternDuplicate );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	pDrumkitTree->collapseAll();
	pPatternTree->collapseAll();
	pSongTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testDeleteReadOnlyIsNoOp()
{
	___INFOLOG( "" );
	auto pDrumkitTree = tree( Type::Drumkit );
	makeCurrent( pDrumkitTree, firstOfType( pDrumkitTree, Type::Drumkit ) );
	helper()->trigger( Action::DrumkitDelete );
	auto pPatternTree = tree( Type::Pattern );
	makeCurrent( pPatternTree, firstOfType( pPatternTree, Type::Pattern ) );
	helper()->trigger( Action::LibraryPatternDelete );
	auto pSongTree = tree( Type::Song );
	makeCurrent( pSongTree, firstOfType( pSongTree, Type::Song ) );
	helper()->trigger( Action::LibrarySongDelete );
	// No confirmation was asked for.
	helper()->checkDialogs( true );
	pDrumkitTree->collapseAll();
	pPatternTree->collapseAll();
	pSongTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testDeleteUserPattern()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Pattern );
	auto pSystemPattern = firstOfType( pTree, Type::Pattern );
	const QString sSource =
		pTree->getRegistry().at( pSystemPattern )->getPath();
	QDir().mkpath( Filesystem::userPatternsDir() );
	const QString sCopy = Filesystem::userPatternsDir() +
						  "/shortcut-test-delete.h2pattern";
	QFile::remove( sCopy );
	CPPUNIT_ASSERT( QFile::copy( sSource, sCopy ) );
	HydrogenApp::pEngine()->updateSoundLibrary( Type::Pattern );
	QTreeWidgetItem* pItem = nullptr;
	helper()->waitUntil(
		[&]() {
			pItem = itemWhere( pTree, [&]( const SoundLibraryInfo& info ) {
				return QFileInfo( info.getPath() ) == QFileInfo( sCopy );
			} );
			return pItem != nullptr;
		},
		"copied pattern not listed"
	);
	makeCurrent( pTree, pItem );

	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Warning, QMessageBox::Cancel
	);
	helper()->trigger( Action::LibraryPatternDelete );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT( QFile::exists( sCopy ) );

	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Warning, QMessageBox::Ok
	);
	helper()->trigger( Action::LibraryPatternDelete );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT( !QFile::exists( sCopy ) );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testDrumkitExport()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Drumkit );
	makeCurrent( pTree, firstOfType( pTree, Type::Drumkit ) );
	helper()->expectCanceled<QFileDialog>();
	helper()->trigger( Action::DrumkitExport );
	helper()->checkDialogs( true );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testSongLoadAndOnlineImport()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Song );
	auto pItem = firstOfType( pTree, Type::Song );
	const QString sPath = pTree->getRegistry().at( pItem )->getPath();
	CPPUNIT_ASSERT( song()->getPath() != sPath );
	makeCurrent( pTree, pItem );
	hideLibrary( Type::Drumkit );

	helper()->trigger( Action::LibrarySongLoad );
	checkShown( Type::Song );
	helper()->waitUntil(
		[=]() {
			// openFile() canonicalizes the path before loading, so in a
			// cross build the loaded song carries a drive-prefixed
			// spelling of the same file.
			return QFileInfo( song()->getPath() ).absoluteFilePath() ==
				QFileInfo( sPath ).absoluteFilePath();
		}, "song was not loaded"
	);

	helper()->expectCanceled<OnlineImportDialog>();
	helper()->trigger( Action::LibrarySongOnlineImport );
	helper()->checkDialogs( true );
	pTree->collapseAll();
	___INFOLOG( "passed" );
}

void GuiShortcutsSoundLibraryTest::testFolderAddAndRemove()
{
	___INFOLOG( "" );
	auto pTree = tree( Type::Pattern );
	library()->showTab( Type::Pattern );
	// A folder holding a pattern, so it is listed.
	const QString sDir =
		QFileInfo( Filesystem::tmpDir() + "/shortcut-test-folder" )
			.absoluteFilePath();
	QDir( sDir ).removeRecursively();
	CPPUNIT_ASSERT( QDir().mkpath( sDir ) );
	auto pPattern = firstOfType( pTree, Type::Pattern );
	CPPUNIT_ASSERT( QFile::copy(
		pTree->getRegistry().at( pPattern )->getPath(),
		sDir + "/folder.h2pattern"
	) );

	// Does not depend on the current item.
	pTree->setCurrentItem( nullptr );
	helper()->getDialogs()->expectDialog<QFileDialog>(
		[=]( QFileDialog* pDialog ) {
			pDialog->selectFile( sDir );
			return static_cast<int>( QDialog::Accepted );
		}
	);
	helper()->trigger( Action::LibraryFolderAdd );
	helper()->checkDialogs( true );
	auto customDirs = [&]() {
		return HydrogenApp::pPreferences()->getCustomSoundLibraryDirs();
	};
	CPPUNIT_ASSERT( customDirs().contains( sDir ) );
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->count() );

	auto folderItem = [&]() -> QTreeWidgetItem* {
		for ( int ii = 0; ii < pTree->topLevelItemCount(); ++ii ) {
			if ( pTree->topLevelItem( ii )->toolTip( 0 ) == sDir ) {
				return pTree->topLevelItem( ii );
			}
		}
		return nullptr;
	};
	helper()->waitUntil(
		[&]() { return folderItem() != nullptr; }, "folder not listed"
	);

	// Built-in folders cannot be removed.
	auto pSystem = pTree->topLevelItem( 0 ) != folderItem()
					   ? pTree->topLevelItem( 0 )
					   : pTree->topLevelItem( 1 );
	CPPUNIT_ASSERT( pSystem != nullptr && pSystem != folderItem() );
	makeCurrent( pTree, pSystem );
	helper()->trigger( Action::LibraryFolderRemove );
	CPPUNIT_ASSERT( customDirs().contains( sDir ) );

	makeCurrent( pTree, folderItem() );
	helper()->trigger( Action::LibraryFolderRemove );
	CPPUNIT_ASSERT( !customDirs().contains( sDir ) );
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->count() );

	QDir( sDir ).removeRecursively();
	pTree->collapseAll();
	___INFOLOG( "passed" );
}
