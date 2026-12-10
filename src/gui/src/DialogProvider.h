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

#ifndef H2C_DIALOG_PROVIDER_H
#define H2C_DIALOG_PROVIDER_H

#include <memory>

#include <QMessageBox>
#include <QString>

QT_BEGIN_NAMESPACE
class QDialog;
class QWidget;
QT_END_NAMESPACE

/** Single entry point for modal dialogs (ADR 0041).
 *
 * GUI code shows modal dialogs through the static functions of this class
 * instead of calling QMessageBox's static functions or QDialog::exec()
 * directly. They forward to the current provider: QtDialogProvider in the
 * shipped binary, which forwards to Qt unchanged, and a scripted provider in
 * the in-process GUI tests, which answers with values queued by the test.
 *
 * The provider is process-wide rather than owned by HydrogenApp, because
 * some dialogs are shown before HydrogenApp exists (e.g. song loading
 * errors during the construction of MainForm). */
class DialogProvider {
   public:
	virtual ~DialogProvider() = default;

	/** Replaces the current provider. Passing nullptr restores the
	 * QtDialogProvider. Must only be called from the GUI thread and while no
	 * dialog is shown. */
	static void setProvider( std::unique_ptr<DialogProvider> pProvider );
	/** The current provider. Never nullptr. */
	static DialogProvider* getProvider();

	/** Same signatures and semantics as the QMessageBox functions of the
	 * same name. */
	static QMessageBox::StandardButton question(
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons =
			QMessageBox::StandardButtons( QMessageBox::Yes | QMessageBox::No ),
		QMessageBox::StandardButton defaultButton = QMessageBox::NoButton
	);
	static QMessageBox::StandardButton information(
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons = QMessageBox::Ok,
		QMessageBox::StandardButton defaultButton = QMessageBox::NoButton
	);
	static QMessageBox::StandardButton warning(
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons = QMessageBox::Ok,
		QMessageBox::StandardButton defaultButton = QMessageBox::NoButton
	);
	static QMessageBox::StandardButton critical(
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons = QMessageBox::Ok,
		QMessageBox::StandardButton defaultButton = QMessageBox::NoButton
	);

	/** Runs @a pDialog modally, like QDialog::exec(), and returns its
	 * result. Works for every QDialog, including QMessageBox and
	 * QFileDialog instances. */
	static int exec( QDialog* pDialog );

   protected:
	virtual QMessageBox::StandardButton showMessageBox(
		QMessageBox::Icon icon,
		QWidget* pParent,
		const QString& sTitle,
		const QString& sText,
		QMessageBox::StandardButtons buttons,
		QMessageBox::StandardButton defaultButton
	) = 0;
	virtual int execDialog( QDialog* pDialog ) = 0;

   private:
	static std::unique_ptr<DialogProvider> m_pProvider;
};

/** Shows the dialogs using Qt, unchanged. */
class QtDialogProvider : public DialogProvider {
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
};

#endif	// H2C_DIALOG_PROVIDER_H
