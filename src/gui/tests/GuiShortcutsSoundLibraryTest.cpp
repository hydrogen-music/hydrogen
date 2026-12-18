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

#include <core/CommonStrings.h>
#include <core/Preferences/Shortcuts.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>

#include "HydrogenApp.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/DrumkitOpenDialog.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "Rack/SoundLibrary/SoundLibraryTree.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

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
}  // namespace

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
		auto pTop = pTree->topLevelItem( 0 );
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
		auto pLast = pTree->topLevelItem( pTree->topLevelItemCount() - 1 );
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
	auto pLast = pTree->topLevelItem( pTree->topLevelItemCount() - 1 );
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
	auto pFolder = pTree->topLevelItem( 0 );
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
	auto pFolder = pPatternTree->topLevelItem( 0 );
	auto pSongFolder = pSongTree->topLevelItem( 0 );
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
		pTree->setCurrentItem( pTree->topLevelItem( 0 ) );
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
	auto pTop = pTree->topLevelItem( 0 );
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
	auto pPatternTop = pPatternTree->topLevelItem( 0 );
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
