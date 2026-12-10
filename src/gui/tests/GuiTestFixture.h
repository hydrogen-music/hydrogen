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

#ifndef H2C_GUI_TEST_FIXTURE_H
#define H2C_GUI_TEST_FIXTURE_H

#include <cppunit/extensions/HelperMacros.h>

#include "GuiTestHelper.h"

/** Base class of all in-process GUI test suites (ADR 0041). Tests share one
 * GUI per process, so every test starts from the state set up by
 * GuiTestHelper::resetState(). Suites overriding setUp() or tearDown() must
 * call the base class versions. */
class GuiTestFixture : public CppUnit::TestFixture {
   public:
	void setUp() override { GuiTestHelper::get_instance()->resetState(); }

	void tearDown() override
	{
		// Leaves no work queued that could leak into the next test.
		GuiTestHelper::get_instance()->waitForEvents();
		GuiTestHelper::get_instance()->checkDialogs( true );
	}

   protected:
	static GuiTestHelper* helper() { return GuiTestHelper::get_instance(); }
};

#endif	// H2C_GUI_TEST_FIXTURE_H
