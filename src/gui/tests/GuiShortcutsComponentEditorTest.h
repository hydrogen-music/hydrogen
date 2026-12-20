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

#ifndef H2C_GUI_SHORTCUTS_COMPONENT_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_COMPONENT_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Current component of #ComponentEditor and navigation through components
 * and layers. */
class GuiShortcutsComponentEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsComponentEditorTest );
	CPPUNIT_TEST( testFirstComponentIsCurrent );
	CPPUNIT_TEST( testSelectNextAndPreviousComponent );
	CPPUNIT_TEST( testClickMakesComponentCurrent );
	CPPUNIT_TEST( testSelectNextAndPreviousLayer );
	CPPUNIT_TEST( testCurrentComponentKeptWhileEditing );
	CPPUNIT_TEST( testCurrentComponentReset );
	CPPUNIT_TEST( testInstrumentWithoutComponents );
	CPPUNIT_TEST( testToggleComponentLayers );
	CPPUNIT_TEST( testRenameComponent );
	CPPUNIT_TEST( testDuplicateAndDeleteComponent );
	CPPUNIT_TEST( testDeleteLastComponent );
	CPPUNIT_TEST( testMuteAndSolo );
	CPPUNIT_TEST( testComponentGain );
	CPPUNIT_TEST( testCycleSampleSelection );
	CPPUNIT_TEST( testAddAndReplaceLayer );
	CPPUNIT_TEST( testDuplicateAndDeleteLayer );
	CPPUNIT_TEST( testEditLayer );
	CPPUNIT_TEST( testLayerMuteAndSolo );
	CPPUNIT_TEST( testLayerGain );
	CPPUNIT_TEST( testLayerPitch );
	CPPUNIT_TEST( testLayerPitchAndGainOfLayer );
	CPPUNIT_TEST( testLayerActionsWithoutLayer );
	CPPUNIT_TEST_SUITE_END();

   public:
	void setUp() override;

	/** Only the view of the current component is highlighted. */
	void testFirstComponentIsCurrent();
	/** Moves the current component, expands its view, keeps the other
	 * views as they are and stops at the first and last component. */
	void testSelectNextAndPreviousComponent();
	void testClickMakesComponentCurrent();
	/** Moves the selected layer of the current component only and stops at
	 * the first and last layer. */
	void testSelectNextAndPreviousLayer();
	/** Editing the instrument replaces it. The current component stays. */
	void testCurrentComponentKeptWhileEditing();
	/** Selecting another instrument or removing components starts over at
	 * the first component. */
	void testCurrentComponentReset();
	void testInstrumentWithoutComponents();
	/** Expands and collapses the current view, which is not undoable. The
	 * button shows the description of the action as tooltip. */
	void testToggleComponentLayers();
	void testRenameComponent();
	void testDuplicateAndDeleteComponent();
	/** The last component of an instrument can not be deleted. */
	void testDeleteLastComponent();
	/** Toggling acts on the current component only. One undo step per
	 * press. */
	void testMuteAndSolo();
	/** Steps by the keyboard step of the rotary, clamped to its range.
	 * Consecutive presses are one undo step. */
	void testComponentGain();
	/** Consecutive presses are one undo step. */
	void testCycleSampleSelection();
	/** Both open the file browser. Canceling it changes nothing. */
	void testAddAndReplaceLayer();
	/** The copy is inserted after the selected layer and selected. */
	void testDuplicateAndDeleteLayer();
	void testEditLayer();
	void testLayerMuteAndSolo();
	/** Consecutive presses are one undo step. */
	void testLayerGain();
	/** Coarse steps by semitones, fine by cents, both clamped to the pitch
	 * range. Consecutive presses are one undo step. */
	void testLayerPitch();
	/** Select instrument, component and layer asked for and set the value
	 * through the rotaries, pitch in semitones, gain in the range of its
	 * rotary. Consecutive presses are one undo step. */
	void testLayerPitchAndGainOfLayer();
	/** Except for adding one, the layer actions do nothing in a component
	 * without layers. */
	void testLayerActionsWithoutLayer();
};

#endif	// H2C_GUI_SHORTCUTS_COMPONENT_EDITOR_TEST_H
