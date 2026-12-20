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

#ifndef H2C_SCRIPTED_DIALOG_PROVIDER_H
#define H2C_SCRIPTED_DIALOG_PROVIDER_H

#include <deque>
#include <functional>
#include <optional>

#include <QStringList>
#include <QTimer>

#include "DialogProvider.h"

/** Answers modal dialogs with values queued by the test (ADR 0041).
 *
 * Dialogs must arrive in the order they were expected. A dialog without a
 * matching expectation is answered with Cancel (or Rejected) and recorded
 * as a failure. A watchdog closes any modal dialog that bypassed the
 * DialogProvider and records it as a failure as well, so a call site not
 * migrated yet fails the test instead of blocking it forever.
 *
 * Failures are not thrown where they occur, since exceptions must not cross
 * Qt's event handling. GuiTestHelper checks them after each key press and
 * GuiTestFixture at the end of each test. */
class ScriptedDialogProvider : public DialogProvider {
   public:
	ScriptedDialogProvider();
	~ScriptedDialogProvider() override;

	/** Expects a message box with @a icon, shown either by one of the
	 * static functions or as a QMessageBox instance, and answers it with
	 * @a answer. */
	void expectMessageBox(
		QMessageBox::Icon icon,
		QMessageBox::StandardButton answer
	);

	/** Expects a dialog of type @a T and lets @a handler answer it. The
	 * handler may configure the dialog (e.g. select a file) and returns the
	 * value its exec() would have returned. */
	template <typename T>
	void expectDialog( std::function<int( T* )> handler );

	/** Failures recorded since the last call. */
	QStringList takeFailures();
	/** Number of expectations not met yet. */
	int getPendingExpectations() const;
	/** Drops all expectations and failures. */
	void reset();

   protected:
	QMessageBox::StandardButton showMessageBox(
		QMessageBox::Icon icon,
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons,
		QMessageBox::StandardButton defaultButton
	) override;
	int execDialog( QDialog* pDialog ) override;

   private:
	struct Expectation {
		/** Describes the expected dialog in failure messages. */
		QString sDescription;
		/** Set for message boxes. */
		std::optional<QMessageBox::Icon> icon;
		QMessageBox::StandardButton answer;
		/** Set for other dialogs. Returns nothing if the dialog has the
		 * wrong type. */
		std::function<std::optional<int>( QDialog* )> handler;
	};

	void addFailure( const QString& sFailure );
	void checkForUnexpectedModalWidget();

	std::deque<Expectation> m_expectations;
	QStringList m_failures;
	QTimer m_watchdog;
	/** The dialog passed to a handler right now. Handlers may show it, so
	 * the watchdog must not take it for one bypassing the provider. */
	QDialog* m_pHandledDialog = nullptr;
};

template <typename T>
void ScriptedDialogProvider::expectDialog( std::function<int( T* )> handler )
{
	Expectation expectation;
	expectation.sDescription =
		QString( "dialog of type [%1]" ).arg( T::staticMetaObject.className() );
	expectation.answer = QMessageBox::NoButton;
	expectation.handler = [handler]( QDialog* pDialog ) -> std::optional<int> {
		auto pTyped = qobject_cast<T*>( pDialog );
		if ( pTyped == nullptr ) {
			return std::nullopt;
		}
		return handler( pTyped );
	};
	m_expectations.push_back( std::move( expectation ) );
}

#endif	// H2C_SCRIPTED_DIALOG_PROVIDER_H
