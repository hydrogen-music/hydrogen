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

#include "DialogProvider.h"

#include <QDialog>

std::unique_ptr<DialogProvider> DialogProvider::m_pProvider = nullptr;

void DialogProvider::setProvider( std::unique_ptr<DialogProvider> pProvider )
{
	m_pProvider = std::move( pProvider );
}

DialogProvider* DialogProvider::getProvider()
{
	if ( m_pProvider == nullptr ) {
		m_pProvider = std::make_unique<QtDialogProvider>();
	}
	return m_pProvider.get();
}

QMessageBox::StandardButton DialogProvider::question(
	QWidget* pParent,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton
)
{
	return getProvider()->showMessageBox(
		QMessageBox::Question, pParent, sTitle, sText, buttons, defaultButton
	);
}

QMessageBox::StandardButton DialogProvider::information(
	QWidget* pParent,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton
)
{
	return getProvider()->showMessageBox(
		QMessageBox::Information, pParent, sTitle, sText, buttons, defaultButton
	);
}

QMessageBox::StandardButton DialogProvider::warning(
	QWidget* pParent,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton
)
{
	return getProvider()->showMessageBox(
		QMessageBox::Warning, pParent, sTitle, sText, buttons, defaultButton
	);
}

QMessageBox::StandardButton DialogProvider::critical(
	QWidget* pParent,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton
)
{
	return getProvider()->showMessageBox(
		QMessageBox::Critical, pParent, sTitle, sText, buttons, defaultButton
	);
}

int DialogProvider::exec( QDialog* pDialog )
{
	assert( pDialog != nullptr );
	return getProvider()->execDialog( pDialog );
}

QMessageBox::StandardButton QtDialogProvider::showMessageBox(
	QMessageBox::Icon icon,
	QWidget* pParent,
	const QString& sTitle,
	const QString& sText,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton
)
{
	switch ( icon ) {
		case QMessageBox::Question:
			return QMessageBox::question(
				pParent, sTitle, sText, buttons, defaultButton
			);
		case QMessageBox::Warning:
			return QMessageBox::warning(
				pParent, sTitle, sText, buttons, defaultButton
			);
		case QMessageBox::Critical:
			return QMessageBox::critical(
				pParent, sTitle, sText, buttons, defaultButton
			);
		case QMessageBox::Information:
		case QMessageBox::NoIcon:
		default:
			return QMessageBox::information(
				pParent, sTitle, sText, buttons, defaultButton
			);
	}
}

int QtDialogProvider::execDialog( QDialog* pDialog )
{
	return pDialog->exec();
}
