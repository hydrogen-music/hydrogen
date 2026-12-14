/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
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
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_SHORTCUTS_SOURCE_H
#define H2C_SHORTCUTS_SOURCE_H

#include <core/config.h>

#include <QFile>
#include <QMultiMap>
#include <QRegularExpression>
#include <QString>

/**
 * Names and values of all enumerators of Shortcuts::Action, read from
 * its header, without the block markers (First…, Last…) and without
 * #Null.
 *
 * C++ can not enumerate an enum. Reading the source is the only way to
 * notice an action without an ActionInfo or two actions sharing an ID.
 * Keyed by value, so duplicates are kept. Empty if the header could not
 * be read.
 */
inline QMultiMap<int, QString> parseShortcutActions()
{
	QFile file(
		QString( CMAKE_SOURCE_DIR ) + "/src/core/Preferences/Shortcuts.h"
	);
	if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) ) {
		return {};
	}
	const QString sHeader = QString::fromUtf8( file.readAll() );

	const int nStart = sHeader.indexOf( "enum class Action {" );
	if ( nStart == -1 ) {
		return {};
	}
	const int nEnd = sHeader.indexOf( "};", nStart );
	if ( nEnd == -1 ) {
		return {};
	}

	QMultiMap<int, QString> actions;
	const QRegularExpression entry(
		R"(^\s*(\w+)\s*=\s*(-?\d+)\s*,?\s*(//.*)?$)",
		QRegularExpression::MultilineOption
	);
	auto it = entry.globalMatch( sHeader.mid( nStart, nEnd - nStart ) );
	while ( it.hasNext() ) {
		const auto match = it.next();
		const auto sName = match.captured( 1 );
		if ( sName.startsWith( "First" ) || sName.startsWith( "Last" ) ||
			 sName == "Null" ) {
			continue;
		}
		actions.insert( match.captured( 2 ).toInt(), sName );
	}
	return actions;
}

#endif
