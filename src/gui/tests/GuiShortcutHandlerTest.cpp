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

#include <core/Basics/Song.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>

#include "HydrogenApp.h"
#include "MainForm.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "ShortcutHandler.h"

#include <QAction>
#include <QList>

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
	ShortcutArgs args;
	args.sArg1 = "142.5";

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
