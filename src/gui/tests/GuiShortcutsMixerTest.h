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

#ifndef H2C_GUI_SHORTCUTS_MIXER_TEST_H
#define H2C_GUI_SHORTCUTS_MIXER_TEST_H

#include "GuiTestFixture.h"

/** Shortcuts of the category `Mixer` (proposal 0007, Phase 13).
 *
 * Actions on the strip of the selected instrument run through its widgets
 * and show the mixer first. */
class GuiShortcutsMixerTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsMixerTest );
	CPPUNIT_TEST( testMuteToggle );
	CPPUNIT_TEST( testSoloToggle );
	CPPUNIT_TEST( testMuteAndSoloClicksAreNotMerged );
	CPPUNIT_TEST( testSidebarMuteAndSoloAreUndoable );
	CPPUNIT_TEST( testVolumeSteps );
	CPPUNIT_TEST( testPanSteps );
	CPPUNIT_TEST( testPlayAndStopSample );
	CPPUNIT_TEST( testWithoutSelectedInstrument );
	CPPUNIT_TEST( testStaleStripsAreNotUsed );
	CPPUNIT_TEST( testHomeAndEndKeys );
	CPPUNIT_TEST( testMasterMute );
	CPPUNIT_TEST( testMasterVolumeSteps );
	CPPUNIT_TEST( testMasterVolume );
	CPPUNIT_TEST( testHumanizeAndSwingSteps );
	CPPUNIT_TEST( testShowInstrumentPeaksToggle );
	CPPUNIT_TEST( testShowMixerSettings );
	CPPUNIT_TEST( testStripMuteAndSoloToggle );
	CPPUNIT_TEST( testStripVolumeSteps );
	CPPUNIT_TEST( testStripVolumeAndPan );
	CPPUNIT_TEST_SUITE_END();

   public:
	/** Each toggle is an undo step of its own. */
	void testMuteToggle();
	void testSoloToggle();
	/** Clicks on the buttons of a strip are not merged into one undo step
	 * either. */
	void testMuteAndSoloClicksAreNotMerged();
	/** The buttons of the pattern editor sidebar act like the ones of the
	 * mixer. */
	void testSidebarMuteAndSoloAreUndoable();
	/** Steps of the fader. Successive presses are merged into one undo
	 * step. */
	void testVolumeSteps();
	void testPanSteps();
	/** Previews do not add undo steps. */
	void testPlayAndStopSample();
	/** Without a selected instrument of the kit, the actions do nothing. */
	void testWithoutSelectedInstrument();
	/** Strips not updated for the current kit are not returned. */
	void testStaleStripsAreNotUsed();
	/** Home and End set faders and rotaries to their maximum and minimum. */
	void testHomeAndEndKeys();
	/** Each change of the master mute is an undo step of its own. Muting a
	 * muted master adds none. */
	void testMasterMute();
	/** Steps of the master fader, merged into one undo step and within its
	 * range. */
	void testMasterVolumeSteps();
	/** Sets the master fader to the value asked for. */
	void testMasterVolume();
	/** Steps of the rotaries of the master strip. */
	void testHumanizeAndSwingSteps();
	/** An application setting: no undo step. */
	void testShowInstrumentPeaksToggle();
	void testShowMixerSettings();
	/** The strip actions select their instrument and act like the actions
	 * for the selected instrument. */
	void testStripMuteAndSoloToggle();
	void testStripVolumeSteps();
	/** MIDI values asked for are mapped to the range of the widgets. */
	void testStripVolumeAndPan();
};

#endif	// H2C_GUI_SHORTCUTS_MIXER_TEST_H
