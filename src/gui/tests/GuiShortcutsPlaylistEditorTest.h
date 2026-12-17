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

#ifndef H2C_GUI_SHORTCUTS_PLAYLIST_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_PLAYLIST_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the category `PlaylistEditor` (proposal 0007, Phase T).
 *
 * The keys are pressed in the playlist editor window. Its modifications go
 * onto its own undo stack, separate from the one of the song. */
class GuiShortcutsPlaylistEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsPlaylistEditorTest );
	CPPUNIT_TEST( testAddSong );
	CPPUNIT_TEST( testAddCurrentSong );
	CPPUNIT_TEST( testRemoveSong );
	CPPUNIT_TEST( testNewPlaylist );
	CPPUNIT_TEST( testNewPlaylistCanBeCanceled );
	CPPUNIT_TEST( testOpenPlaylist );
	CPPUNIT_TEST( testSavePlaylist );
	CPPUNIT_TEST( testSaveAsPlaylist );
	CPPUNIT_TEST( testScripts );
	CPPUNIT_TEST( testActionsWithoutSelection );
	CPPUNIT_TEST( testNextAndPreviousSong );
	CPPUNIT_TEST( testPlaylistSong );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testAddSong();
	void testAddCurrentSong();
	void testRemoveSong();
	void testNewPlaylist();
	void testNewPlaylistCanBeCanceled();
	void testOpenPlaylist();
	void testSavePlaylist();
	void testSaveAsPlaylist();
	/** Add, create, edit and remove a script. Without effect on Windows. */
	void testScripts();
	/** Actions working on the selected entry. */
	void testActionsWithoutSelection();
	/** Load the row of the song like a double click on it, without the
	 * editor being shown. They stop at the first and the last song.
	 * Replacing the song: no undo step. */
	void testNextAndPreviousSong();
	/** The active song is not loaded again. */
	void testPlaylistSong();
};

#endif	// H2C_GUI_SHORTCUTS_PLAYLIST_EDITOR_TEST_H
