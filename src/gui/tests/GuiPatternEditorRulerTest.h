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
#ifndef H2C_GUI_PATTERN_EDITOR_RULER_TEST_H
#define H2C_GUI_PATTERN_EDITOR_RULER_TEST_H

#include "GuiTestFixture.h"

/** Checks the geometry of the pattern editor's ruler. */
class GuiPatternEditorRulerTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiPatternEditorRulerTest );
	CPPUNIT_TEST( testRulerCoversLongPatternOfLoadedSong );
	CPPUNIT_TEST( testRulerCreatedForLongSongCoversIt );
	CPPUNIT_TEST_SUITE_END();

   public:
	/** A song whose patterns are longer than the ruler's default length
	 * of 16 quarters widens the ruler as soon as it is loaded, not only
	 * its active range. */
	void testRulerCoversLongPatternOfLoadedSong();
	/** At startup the song is loaded before the editors are created. A
	 * ruler created for a song with long patterns covers them right away. */
	void testRulerCreatedForLongSongCoversIt();
};

#endif	// H2C_GUI_PATTERN_EDITOR_RULER_TEST_H
