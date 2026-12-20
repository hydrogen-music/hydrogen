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

#include "GuiDialogProviderTest.h"

#include <core/Object.h>

#include "DialogProvider.h"
#include "ScriptedDialogProvider.h"

#include <QInputDialog>
#include <QMessageBox>
#include <QTest>

namespace {
ScriptedDialogProvider* dialogs()
{
	return GuiTestHelper::get_instance()->getDialogs();
}

/** Takes the recorded failures, so the fixture does not report the ones a
 * test provoked on purpose. */
QStringList takeFailures()
{
	return dialogs()->takeFailures();
}
}  // namespace

void GuiDialogProviderTest::testExpectedMessageBoxIsAnswered()
{
	___INFOLOG( "" );

	dialogs()->expectMessageBox( QMessageBox::Question, QMessageBox::Yes );
	dialogs()->expectMessageBox( QMessageBox::Warning, QMessageBox::Ok );

	CPPUNIT_ASSERT(
		DialogProvider::question( nullptr, "title", "text" ) == QMessageBox::Yes
	);
	CPPUNIT_ASSERT(
		DialogProvider::warning( nullptr, "title", "text" ) == QMessageBox::Ok
	);

	CPPUNIT_ASSERT( takeFailures().isEmpty() );
	CPPUNIT_ASSERT_EQUAL( 0, dialogs()->getPendingExpectations() );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testMessageBoxInstanceMatchesExpectation()
{
	___INFOLOG( "" );

	dialogs()->expectMessageBox( QMessageBox::Warning, QMessageBox::Discard );

	QMessageBox messageBox;
	messageBox.setIcon( QMessageBox::Warning );
	messageBox.setStandardButtons(
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel
	);
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( QMessageBox::Discard ),
		DialogProvider::exec( &messageBox )
	);
	CPPUNIT_ASSERT( takeFailures().isEmpty() );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testUnexpectedMessageBoxIsRecorded()
{
	___INFOLOG( "" );

	// Answered with the most harmless button.
	CPPUNIT_ASSERT(
		DialogProvider::question(
			nullptr, "title", "text",
			QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel
		) == QMessageBox::Cancel
	);
	const auto failures = takeFailures();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( failures.size() ) );
	CPPUNIT_ASSERT( failures[0].contains( "Unexpected" ) );
	CPPUNIT_ASSERT( failures[0].contains( "text" ) );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testWrongMessageBoxIconIsRecorded()
{
	___INFOLOG( "" );

	dialogs()->expectMessageBox( QMessageBox::Critical, QMessageBox::Ok );
	CPPUNIT_ASSERT(
		DialogProvider::information( nullptr, "title", "text" ) ==
		QMessageBox::Ok
	);
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( takeFailures().size() ) );
	CPPUNIT_ASSERT_EQUAL( 0, dialogs()->getPendingExpectations() );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testAnswerNotOfferedIsRecorded()
{
	___INFOLOG( "" );

	dialogs()->expectMessageBox( QMessageBox::Question, QMessageBox::Save );
	CPPUNIT_ASSERT(
		DialogProvider::question( nullptr, "title", "text" ) == QMessageBox::No
	);
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( takeFailures().size() ) );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testExpectedDialogIsHandled()
{
	___INFOLOG( "" );

	dialogs()->expectDialog<QInputDialog>( []( QInputDialog* pDialog ) {
		pDialog->setTextValue( "answer" );
		return static_cast<int>( QDialog::Accepted );
	} );

	QInputDialog dialog;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( QDialog::Accepted ), DialogProvider::exec( &dialog )
	);
	CPPUNIT_ASSERT( dialog.textValue() == "answer" );
	CPPUNIT_ASSERT( takeFailures().isEmpty() );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testWrongDialogTypeIsRecorded()
{
	___INFOLOG( "" );

	dialogs()->expectDialog<QInputDialog>( []( QInputDialog* ) {
		return static_cast<int>( QDialog::Accepted );
	} );

	QMessageBox messageBox;
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( QDialog::Rejected ),
		DialogProvider::exec( &messageBox )
	);
	const auto failures = takeFailures();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( failures.size() ) );
	CPPUNIT_ASSERT( failures[0].contains( "QInputDialog" ) );
	CPPUNIT_ASSERT( failures[0].contains( "QMessageBox" ) );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testDialogsMustArriveInOrder()
{
	___INFOLOG( "" );

	dialogs()->expectMessageBox( QMessageBox::Warning, QMessageBox::Ok );
	dialogs()->expectMessageBox( QMessageBox::Question, QMessageBox::Yes );

	DialogProvider::question( nullptr, "title", "text" );
	DialogProvider::warning( nullptr, "title", "text" );

	CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( takeFailures().size() ) );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testWatchdogClosesBypassingDialog()
{
	___INFOLOG( "" );

	// Calls Qt directly, like a call site not migrated yet. Without the
	// watchdog this would block the test run.
	QMessageBox messageBox;
	messageBox.setText( "bypassing" );
	messageBox.exec();

	const auto failures = takeFailures();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( failures.size() ) );
	CPPUNIT_ASSERT( failures[0].contains( "bypassing the DialogProvider" ) );
	CPPUNIT_ASSERT( failures[0].contains( "bypassing" ) );

	___INFOLOG( "passed" );
}

void GuiDialogProviderTest::testHandlerMayShowDialog()
{
	___INFOLOG( "" );

	// A handler may show the modal dialog it was given, e.g. to drive it
	// with mouse events, for longer than the watchdog interval.
	bool bVisible = false;
	dialogs()->expectDialog<QDialog>( [&]( QDialog* pDialog ) {
		pDialog->show();
		QTest::qWait( 200 );
		bVisible = pDialog->isVisible();
		pDialog->hide();
		return static_cast<int>( QDialog::Accepted );
	} );

	QDialog dialog;
	dialog.setModal( true );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( QDialog::Accepted ), DialogProvider::exec( &dialog )
	);
	CPPUNIT_ASSERT( bVisible );
	CPPUNIT_ASSERT( takeFailures().isEmpty() );

	// Afterwards, the dialog is no exception anymore.
	dialog.show();
	QTest::qWait( 200 );
	CPPUNIT_ASSERT( !dialog.isVisible() );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( takeFailures().size() ) );

	___INFOLOG( "passed" );
}
