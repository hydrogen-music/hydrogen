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

#include "ScriptedDialogProvider.h"

#include <QApplication>
#include <QDialog>
#include <QScopeGuard>

namespace {
QString iconToQString( QMessageBox::Icon icon )
{
	switch ( icon ) {
		case QMessageBox::Question:
			return "Question";
		case QMessageBox::Information:
			return "Information";
		case QMessageBox::Warning:
			return "Warning";
		case QMessageBox::Critical:
			return "Critical";
		case QMessageBox::NoIcon:
			return "NoIcon";
	}
	return QString( "Unknown [%1]" ).arg( static_cast<int>( icon ) );
}

/** What an unexpected message box is answered with: the most harmless
 * button it offers. */
QMessageBox::StandardButton cancelButton( QMessageBox::StandardButtons buttons )
{
	for ( const auto button :
		  { QMessageBox::Cancel, QMessageBox::No, QMessageBox::Abort,
			QMessageBox::Close, QMessageBox::Ok } ) {
		if ( buttons.testFlag( button ) ) {
			return button;
		}
	}
	return QMessageBox::NoButton;
}

QString describeWidget( QWidget* pWidget )
{
	QString sDescription = QString( "[%1] titled [%2]" )
							   .arg( pWidget->metaObject()->className() )
							   .arg( pWidget->windowTitle() );
	if ( auto pMessageBox = qobject_cast<QMessageBox*>( pWidget ) ) {
		sDescription += QString( " with text [%1]" ).arg( pMessageBox->text() );
	}
	return sDescription;
}
}  // namespace

ScriptedDialogProvider::ScriptedDialogProvider()
{
	// Modal dialogs run a nested event loop, which keeps firing this timer.
	m_watchdog.setInterval( 50 );
	QObject::connect( &m_watchdog, &QTimer::timeout, [this]() {
		checkForUnexpectedModalWidget();
	} );
	m_watchdog.start();
}

ScriptedDialogProvider::~ScriptedDialogProvider()
{
	m_watchdog.stop();
}

void ScriptedDialogProvider::expectMessageBox(
	QMessageBox::Icon icon,
	QMessageBox::StandardButton answer
)
{
	Expectation expectation;
	expectation.sDescription =
		QString( "message box with icon [%1]" ).arg( iconToQString( icon ) );
	expectation.icon = icon;
	expectation.answer = answer;
	m_expectations.push_back( std::move( expectation ) );
}

QStringList ScriptedDialogProvider::takeFailures()
{
	QStringList failures;
	failures.swap( m_failures );
	return failures;
}

int ScriptedDialogProvider::getPendingExpectations() const
{
	return static_cast<int>( m_expectations.size() );
}

void ScriptedDialogProvider::reset()
{
	m_expectations.clear();
	m_failures.clear();
}

void ScriptedDialogProvider::addFailure( const QString& sFailure )
{
	m_failures << sFailure;
}

QMessageBox::StandardButton ScriptedDialogProvider::showMessageBox(
	QMessageBox::Icon icon,
	QWidget*,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton
)
{
	const QString sShown = QString(
							   "message box with icon [%1] titled [%2] "
							   "with text [%3]"
	)
							   .arg( iconToQString( icon ) )
							   .arg( sTitle )
							   .arg( sText );

	if ( m_expectations.empty() ) {
		addFailure( "Unexpected " + sShown );
		return cancelButton( buttons );
	}

	const auto expectation = m_expectations.front();
	m_expectations.pop_front();
	if ( !expectation.icon.has_value() || *expectation.icon != icon ) {
		addFailure( QString( "Expected %1 but got %2" )
						.arg( expectation.sDescription )
						.arg( sShown ) );
		return cancelButton( buttons );
	}
	if ( !buttons.testFlag( expectation.answer ) ) {
		addFailure( QString( "Answer [%1] is not a button of %2" )
						.arg( static_cast<int>( expectation.answer ) )
						.arg( sShown ) );
		return cancelButton( buttons );
	}
	return expectation.answer;
}

int ScriptedDialogProvider::execDialog( QDialog* pDialog )
{
	const QString sShown = describeWidget( pDialog );

	if ( m_expectations.empty() ) {
		addFailure( "Unexpected dialog " + sShown );
		return QDialog::Rejected;
	}

	const auto expectation = m_expectations.front();
	m_expectations.pop_front();

	if ( expectation.icon.has_value() ) {
		auto pMessageBox = qobject_cast<QMessageBox*>( pDialog );
		if ( pMessageBox == nullptr ||
			 pMessageBox->icon() != *expectation.icon ) {
			addFailure( QString( "Expected %1 but got dialog %2" )
							.arg( expectation.sDescription )
							.arg( sShown ) );
			return QDialog::Rejected;
		}
		// QMessageBox::exec() returns the standard button that was clicked.
		return static_cast<int>( expectation.answer );
	}

	// Restored also when a failing assertion in the handler throws.
	const auto restore = qScopeGuard(
		[this, pPrevious = m_pHandledDialog]() { m_pHandledDialog = pPrevious; }
	);
	m_pHandledDialog = pDialog;
	const auto result = expectation.handler( pDialog );
	if ( !result.has_value() ) {
		addFailure( QString( "Expected %1 but got dialog %2" )
						.arg( expectation.sDescription )
						.arg( sShown ) );
		return QDialog::Rejected;
	}
	return *result;
}

void ScriptedDialogProvider::checkForUnexpectedModalWidget()
{
	// This provider never shows a dialog itself, so any modal widget
	// but the one handed to a handler bypassed it.
	auto pWidget = QApplication::activeModalWidget();
	if ( pWidget == nullptr || pWidget == m_pHandledDialog ) {
		return;
	}
	addFailure(
		"Modal dialog bypassing the DialogProvider " + describeWidget( pWidget )
	);
	if ( auto pDialog = qobject_cast<QDialog*>( pWidget ) ) {
		pDialog->reject();
	}
	else {
		pWidget->close();
	}
}
