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

#ifndef H2C_GUI_SHORTCUT_HANDLER_TEST_H
#define H2C_GUI_SHORTCUT_HANDLER_TEST_H

#include "GuiTestFixture.h"

/** ShortcutHandler beyond the key path covered by the GuiShortcuts* suites:
 * key sequences of bound QActions and dispatch with given arguments
 * (proposal 0007, Phase 0a). */
class GuiShortcutHandlerTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutHandlerTest );
	CPPUNIT_TEST( testBindSetsKeySequence );
	CPPUNIT_TEST( testBindFollowsShortcutChanges );
	CPPUNIT_TEST( testBindForgetsDeletedActions );
	CPPUNIT_TEST( testBindContextMenuAction );
	CPPUNIT_TEST( testMainMenuFollowsShortcutChanges );
	CPPUNIT_TEST( testPlaylistMenuFollowsShortcutChanges );
	CPPUNIT_TEST( testExecuteShortcutWithArgs );
	CPPUNIT_TEST( testExecuteShortcutWithMissingArgs );
	CPPUNIT_TEST( testRackShowsTabOfShortcut );
	CPPUNIT_TEST( testMixerShowsForShortcut );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testBindSetsKeySequence();
	void testBindFollowsShortcutChanges();
	void testBindForgetsDeletedActions();
	void testBindContextMenuAction();
	void testMainMenuFollowsShortcutChanges();
	void testPlaylistMenuFollowsShortcutChanges();
	void testExecuteShortcutWithArgs();
	void testExecuteShortcutWithMissingArgs();
	/** Shortcuts of the instrument editor, the component editor and the
	 * sound library show the rack and bring their tab to the front. Library
	 * actions about one kind of artifact show its inner tab. */
	void testRackShowsTabOfShortcut();
	/** Shortcuts of the Mixer show it. Actions merely listed under the
	 * Mixer do not. */
	void testMixerShowsForShortcut();
};

#endif	// H2C_GUI_SHORTCUT_HANDLER_TEST_H
