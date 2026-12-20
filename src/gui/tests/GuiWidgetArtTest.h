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
#ifndef H2C_GUI_WIDGET_ART_TEST_H
#define H2C_GUI_WIDGET_ART_TEST_H

#include "GuiTestFixture.h"

/** Checks that the SVG images of faders, rotaries and LEDs fit the
 * geometry their widgets draw them with, since Qt stretches each image to
 * its target rectangle and any mismatch blurs it, and that widgets draw
 * cleanly on high-DPI screens. */
class GuiWidgetArtTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiWidgetArtTest );
	CPPUNIT_TEST( testFaderImagesHaveWidgetSize );
	CPPUNIT_TEST( testFaderKnobStaysInsideWidget );
	CPPUNIT_TEST( testMasterFaderKnobIsCentredOnTrack );
	CPPUNIT_TEST( testRotaryImagesHaveWidgetSize );
	CPPUNIT_TEST( testLedLayersCoverWidget );
	CPPUNIT_TEST( testToolButtonIconsAreSharp );
	CPPUNIT_TEST( testLayerPreviewHeaderHasNoGaps );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testFaderImagesHaveWidgetSize();
	void testFaderKnobStaysInsideWidget();
	/** The track of the master fader lies at x 27-30, between the focus
	 * highlight strips at x 25-27 and 30-32. */
	void testMasterFaderKnobIsCentredOnTrack();
	void testRotaryImagesHaveWidgetSize();
	void testLedLayersCoverWidget();
	/** Tool bar icons are drawn on the 22 px grid of their art when the
	 * button has room for it, and come in 1x and 2x, so high-DPI screens do
	 * not scale them up. */
	void testToolButtonIconsAreSharp();
	/** The header of the layer preview is filled with the colour of missing
	 * layers before the layers are drawn on top. For layers covering the
	 * whole velocity range none of it may show, at 1x and at 2x. */
	void testLayerPreviewHeaderHasNoGaps();
};

#endif	// H2C_GUI_WIDGET_ART_TEST_H
