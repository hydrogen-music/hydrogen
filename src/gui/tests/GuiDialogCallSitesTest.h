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

#ifndef H2C_GUI_DIALOG_CALL_SITES_TEST_H
#define H2C_GUI_DIALOG_CALL_SITES_TEST_H

#include <cppunit/extensions/HelperMacros.h>

/** Source scan keeping new modal dialogs on the DialogProvider (ADR 0041).
 *
 * Blocking dialogs shown directly through Qt can not be answered by the GUI
 * tests. The call sites not migrated yet are listed in an allow-list that
 * may only shrink. Needs no GUI, so it does not use GuiTestFixture. */
class GuiDialogCallSitesTest : public CppUnit::TestFixture {
	CPPUNIT_TEST_SUITE( GuiDialogCallSitesTest );
	CPPUNIT_TEST( testDirectDialogCallsMatchAllowList );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testDirectDialogCallsMatchAllowList();
};

#endif	// H2C_GUI_DIALOG_CALL_SITES_TEST_H
