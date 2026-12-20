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

#ifndef H2C_GUI_DIALOG_PROVIDER_TEST_H
#define H2C_GUI_DIALOG_PROVIDER_TEST_H

#include "GuiTestFixture.h"

/** Checks ScriptedDialogProvider, which every GUI test relies on to answer
 * dialogs and to catch unexpected ones. */
class GuiDialogProviderTest : public GuiTestFixture {
	CPPUNIT_TEST_SUITE( GuiDialogProviderTest );
	CPPUNIT_TEST( testExpectedMessageBoxIsAnswered );
	CPPUNIT_TEST( testMessageBoxInstanceMatchesExpectation );
	CPPUNIT_TEST( testUnexpectedMessageBoxIsRecorded );
	CPPUNIT_TEST( testWrongMessageBoxIconIsRecorded );
	CPPUNIT_TEST( testAnswerNotOfferedIsRecorded );
	CPPUNIT_TEST( testExpectedDialogIsHandled );
	CPPUNIT_TEST( testWrongDialogTypeIsRecorded );
	CPPUNIT_TEST( testDialogsMustArriveInOrder );
	CPPUNIT_TEST( testWatchdogClosesBypassingDialog );
	CPPUNIT_TEST( testHandlerMayShowDialog );
	CPPUNIT_TEST_SUITE_END();

   public:
	void testExpectedMessageBoxIsAnswered();
	void testMessageBoxInstanceMatchesExpectation();
	void testUnexpectedMessageBoxIsRecorded();
	void testWrongMessageBoxIconIsRecorded();
	void testAnswerNotOfferedIsRecorded();
	void testExpectedDialogIsHandled();
	void testWrongDialogTypeIsRecorded();
	void testDialogsMustArriveInOrder();
	void testWatchdogClosesBypassingDialog();
	void testHandlerMayShowDialog();
};

#endif	// H2C_GUI_DIALOG_PROVIDER_TEST_H
