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
#include "GuiShortcutHandlerTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>

#include "HydrogenApp.h"
#include "MainForm.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/InstrumentEditor.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "ShortcutHandler.h"

#include <QAction>
#include <QList>
#include <QUndoStack>

#include <cmath>
#include <memory>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
// Keys no default shortcut uses.
const QKeySequence firstKey( "Ctrl+Alt+Shift+F7" );
const QKeySequence secondKey( "Ctrl+Alt+Shift+F8" );

ShortcutHandler* handler()
{
	auto pHandler =
		GuiTestHelper::get_instance()->getHydrogenApp()->getShortcutHandler();
	CPPUNIT_ASSERT( pHandler != nullptr );
	return pHandler;
}

/** Makes @a keySequence the only key of @a action. */
void rebind( Action action, const QKeySequence& keySequence )
{
	auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	for ( const auto& sequence : pShortcuts->getKeySequences( action ) ) {
		if ( !sequence.isEmpty() ) {
			pShortcuts->deleteShortcut( sequence, action );
		}
	}
	GuiTestHelper::get_instance()->bindShortcut( action, keySequence );
}

int actionsWithKey( QWidget* pWidget, const QKeySequence& keySequence )
{
	int nCount = 0;
	for ( const auto& pAction : pWidget->findChildren<QAction*>() ) {
		if ( pAction->shortcut() == keySequence ) {
			++nCount;
		}
	}
	return nCount;
}

void checkMenuFollowsShortcutChanges( QWidget* pWidget, Action action )
{
	rebind( action, firstKey );
	CPPUNIT_ASSERT_EQUAL( 1, actionsWithKey( pWidget, firstKey ) );
	CPPUNIT_ASSERT_EQUAL( 0, actionsWithKey( pWidget, secondKey ) );

	rebind( action, secondKey );
	CPPUNIT_ASSERT_EQUAL( 0, actionsWithKey( pWidget, firstKey ) );
	CPPUNIT_ASSERT_EQUAL( 1, actionsWithKey( pWidget, secondKey ) );
}
}  // namespace

void GuiShortcutHandlerTest::testBindSetsKeySequence()
{
	___INFOLOG( "" );
	rebind( Action::ShowMixer, firstKey );

	QAction action( nullptr );
	handler()->bind( &action, Action::ShowMixer );

	CPPUNIT_ASSERT( action.shortcut() == firstKey );
	CPPUNIT_ASSERT( action.shortcutContext() == Qt::WindowShortcut );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testBindFollowsShortcutChanges()
{
	___INFOLOG( "" );
	rebind( Action::ShowMixer, firstKey );
	QAction action( nullptr );
	handler()->bind( &action, Action::ShowMixer );

	rebind( Action::ShowMixer, secondKey );
	CPPUNIT_ASSERT( action.shortcut() == secondKey );

	auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	pShortcuts->deleteShortcut(
		ShortcutHandler::fromQKeySequence( secondKey ), Action::ShowMixer
	);
	helper()->applyShortcutChanges();
	CPPUNIT_ASSERT( action.shortcut().isEmpty() );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testBindForgetsDeletedActions()
{
	___INFOLOG( "" );
	rebind( Action::ShowMixer, firstKey );
	auto pAction = std::make_unique<QAction>( nullptr );
	handler()->bind( pAction.get(), Action::ShowMixer );
	pAction.reset();

	// Must not touch the deleted action.
	rebind( Action::ShowMixer, secondKey );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testBindContextMenuAction()
{
	___INFOLOG( "" );
	rebind( Action::ShowMixer, firstKey );

	QAction action( nullptr );
	handler()->bind(
		&action, Action::ShowMixer, ShortcutHandler::Scope::ContextMenu
	);

	CPPUNIT_ASSERT( action.shortcut() == firstKey );
	// Only shown in the popup. ShortcutHandler fires it, not Qt.
	CPPUNIT_ASSERT( action.shortcutContext() == Qt::WidgetShortcut );
	CPPUNIT_ASSERT( action.isShortcutVisibleInContextMenu() );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testMainMenuFollowsShortcutChanges()
{
	___INFOLOG( "" );
	checkMenuFollowsShortcutChanges( helper()->getMainForm(), Action::ShowMixer );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testPlaylistMenuFollowsShortcutChanges()
{
	___INFOLOG( "" );
	checkMenuFollowsShortcutChanges(
		helper()->getHydrogenApp()->getPlaylistEditor(), Action::NewPlaylist
	);
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testExecuteShortcutWithArgs()
{
	___INFOLOG( "" );
	const ShortcutArgs args{ { Shortcuts::Argument::Bpm, "142.5" } };

	// No InputCaptureDialog is opened: the fixture fails on unexpected ones.
	handler()->executeShortcut( Action::BPM, args );

	helper()->waitUntil(
		[]() {
			return std::abs( helper()->getSong()->getBpm() - 142.5 ) < 0.001;
		},
		"tempo was not set"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testExecuteShortcutWithMissingArgs()
{
	___INFOLOG( "" );
	using Argument = Shortcuts::Argument;
	auto pInstruments = helper()->getSong()->getDrumkit()->getInstruments();
	auto pFirst = pInstruments->get( 0 );
	auto pSecond = pInstruments->get( 1 );
	CPPUNIT_ASSERT( pFirst != nullptr && pSecond != nullptr );
	const float fFirstVolume = pFirst->getVolume();
	const float fSecondVolume = pSecond->getVolume();

	// Without the instrument, the action must not fall back to the first
	// one.
	handler()->executeShortcut(
		Action::StripVolume, ShortcutArgs{ { Argument::Volume, "0" } }
	);

	// Strip actions are handled in order. Once the second one is done, the
	// first one was handled as well.
	handler()->executeShortcut(
		Action::StripVolume,
		ShortcutArgs{ { Argument::Instrument, "1" }, { Argument::Volume, "0" } }
	);
	helper()->waitUntil(
		[=]() { return pSecond->getVolume() != fSecondVolume; },
		"volume of the second instrument was not set"
	);
	CPPUNIT_ASSERT_EQUAL( fFirstVolume, pFirst->getVolume() );
	___INFOLOG( "passed" );
}

void GuiShortcutHandlerTest::testRackShowsTabOfShortcut()
{
	___INFOLOG( "" );
	auto pHydrogenApp = helper()->getHydrogenApp();
	auto pRack = pHydrogenApp->getRack();
	CPPUNIT_ASSERT( pRack != nullptr );
	const bool bRackWasVisible = pRack->isVisible();
	const int nRackTab = pRack->currentIndex();
	auto pUndoStack = helper()->getUndoStack();

	const std::vector<std::pair<Action, QWidget*>> cases{
		{ Action::InstrumentFilterToggle, pRack->getInstrumentEditor() },
		{ Action::SelectNextComponent, pRack->getComponentEditor() },
		{ Action::LoadNextDrumkit, pRack->getSoundLibraryPanel() },
	};
	for ( const auto& [action, pTab] : cases ) {
		pHydrogenApp->showRack( false );
		// Any other tab.
		pRack->setCurrentIndex(
			( pRack->indexOf( pTab ) + 1 ) % pRack->count()
		);
		CPPUNIT_ASSERT( pRack->currentWidget() != pTab );
		const int nUndoSteps = pUndoStack->count();

		helper()->trigger( action );
		CPPUNIT_ASSERT_MESSAGE(
			QString( "[%1] did not show the rack" )
				.arg( static_cast<int>( action ) )
				.toStdString(),
			pRack->isVisible()
		);
		CPPUNIT_ASSERT_MESSAGE(
			QString( "[%1] did not show its tab" )
				.arg( static_cast<int>( action ) )
				.toStdString(),
			pRack->currentWidget() == pTab
		);

		if ( action != Action::SelectNextComponent ) {
			helper()->waitUntil(
				[=]() { return pUndoStack->count() == nUndoSteps + 1; },
				"action was not done"
			);
		}
	}

	pRack->setCurrentIndex( nRackTab );
	pHydrogenApp->showRack( bRackWasVisible );
	___INFOLOG( "passed" );
}
