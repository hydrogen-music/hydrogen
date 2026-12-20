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


#ifndef H2C_GUI_SHORTCUTS_SAMPLE_EDITOR_TEST_H
#define H2C_GUI_SHORTCUTS_SAMPLE_EDITOR_TEST_H

#include "GuiTestFixture.h"

/** Phase 15: shortcuts of the sample editor. Each test runs while the modal
 * editor of the first layer of the first instrument is open. */
class GuiShortcutsSampleEditorTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiShortcutsSampleEditorTest );
	CPPUNIT_TEST( testNoOpWhileClosed );
	CPPUNIT_TEST( testMarkers );
	CPPUNIT_TEST( testMarkersKeepOrder );
	CPPUNIT_TEST( testLoopCount );
	CPPUNIT_TEST( testLoopMode );
	CPPUNIT_TEST( testLength );
	CPPUNIT_TEST( testPitchAndCrispness );
	CPPUNIT_TEST( testRubberBandHidden );
	CPPUNIT_TEST( testCrispnessComboAppliesItsValue );
	CPPUNIT_TEST( testToggleSecondEnvelopePoint );
	CPPUNIT_TEST( testEnvelopeTypeToggle );
	CPPUNIT_TEST( testApply );
	CPPUNIT_TEST( testPlayLocksWidgets );
	CPPUNIT_TEST( testPushedMarkersUpdateSpinBoxes );
	CPPUNIT_TEST( testUndoRestoresPushedMarkers );
	CPPUNIT_TEST( testUndoDragRestoresPushedMarkers );
	CPPUNIT_TEST( testApplyDisabledAfterPreview );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testNoOpWhileClosed();
	/** Each marker moves by 0.1 % of the frames, merged into one undo step,
	 * and stops at both ends. */
	void testMarkers();
	/** Like a drag, start <= loop <= end is kept. */
	void testMarkersKeepOrder();
	void testLoopCount();
	void testLoopMode();
	void testLength();
	/** No-ops while the length is "off". */
	void testPitchAndCrispness();
	/** All Rubber Band actions are no-ops while its section is hidden. */
	void testRubberBandHidden();
	/** Bug: choosing a crispness in its combo changed nothing. */
	void testCrispnessComboAppliesItsValue();
	/** Bug: toggling the second point of an envelope did nothing. */
	void testToggleSecondEnvelopePoint();
	void testEnvelopeTypeToggle();
	/** A no-op while there is nothing to apply. */
	void testApply();
	/** While a preview plays, only the play actions act. */
	void testPlayLocksWidgets();

	// Bugs of the editor found in Phase 15. They are tested here, where the
	// editor is opened anyway.
	/** Bug: the spin box of a marker pushed by another one kept its old
	 * value, and editing it started from there. */
	void testPushedMarkersUpdateSpinBoxes();
	/** Bug: undo restored the moved marker only. */
	void testUndoRestoresPushedMarkers();
	/** Bug: undoing a drag restored the frame pressed at instead of the
	 * markers' positions. */
	void testUndoDragRestoresPushedMarkers();
	/** Bug: stopping a preview enabled Apply without any change. */
	void testApplyDisabledAfterPreview();
};

#endif
