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


#include "ConfigHeaderTest.h"

#include <core/Object.h>
#include <core/Version.h>
#include <core/config.h>

#include <QFile>
#include <QString>

void ConfigHeaderTest::testNoPerCommitValues()
{
	___INFOLOG( "" );

	// config.h is included by almost every source file. A value changing
	// with each commit, like the display version holding the git revision,
	// would make the ccache of the CI miss for all of them.
	QFile file( QString( CMAKE_BINARY_DIR ) + "/src/core/config.h" );
	CPPUNIT_ASSERT( file.open( QIODevice::ReadOnly | QIODevice::Text ) );
	const QString sContent = QString::fromUtf8( file.readAll() );

	const auto sVersion = QString::fromStdString( H2Core::get_version() );
	CPPUNIT_ASSERT( !sVersion.isEmpty() );
	CPPUNIT_ASSERT_MESSAGE(
		sVersion.toStdString(), !sContent.contains( sVersion )
	);
	CPPUNIT_ASSERT( !sContent.contains( "GIT_REVISION" ) );

	___INFOLOG( "passed" );
}
