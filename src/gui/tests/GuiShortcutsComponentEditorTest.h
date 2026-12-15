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
};

#endif	// H2C_GUI_SHORTCUTS_COMPONENT_EDITOR_TEST_H
