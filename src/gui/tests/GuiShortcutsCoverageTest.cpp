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

#include "GuiShortcutsCoverageTest.h"

#include <core/Helpers/Xml.h>
#include <core/Object.h>
#include <core/Preferences/Shortcuts.h>
#include <core/config.h>

#include <QDir>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>

using namespace H2Core;

namespace {
QString readFile( const QString& sPath )
{
	QFile file( sPath );
	CPPUNIT_ASSERT_MESSAGE(
		QString( "Unable to read [%1]" ).arg( sPath ).toStdString(),
		file.open( QIODevice::ReadOnly | QIODevice::Text )
	);
	return QString::fromUtf8( file.readAll() );
}

/** Names and values of Shortcuts::Action, without the range markers. */
QMap<QString, int> parseActions()
{
	const QString sHeader = readFile(
		QString( CMAKE_SOURCE_DIR ) + "/src/core/Preferences/Shortcuts.h"
	);
	const int nStart = sHeader.indexOf( "enum class Action {" );
	CPPUNIT_ASSERT( nStart != -1 );
	const int nEnd = sHeader.indexOf( "};", nStart );
	CPPUNIT_ASSERT( nEnd != -1 );

	QMap<QString, int> actions;
	const QRegularExpression entry(
		R"(^\s*(\w+)\s*=\s*(\d+)\s*,)", QRegularExpression::MultilineOption
	);
	auto it = entry.globalMatch( sHeader.mid( nStart, nEnd - nStart ) );
	while ( it.hasNext() ) {
		const auto match = it.next();
		const auto sName = match.captured( 1 );
		if ( sName.startsWith( "First" ) || sName.startsWith( "Last" ) ) {
			continue;
		}
		actions.insert( sName, match.captured( 2 ).toInt() );
	}
	return actions;
}
}  // namespace

void GuiShortcutsCoverageTest::testEveryActionIsCovered()
{
	___INFOLOG( "" );
	const auto actions = parseActions();

	// Not offered on Windows. Still covered, as doing nothing there.
	const QStringList windowsExcluded{
		"PlaylistAddScript", "PlaylistEditScript", "PlaylistRemoveScript",
		"PlaylistCreateScript"
	};
	int nOffered = actions.size();
#ifdef WIN32
	nOffered -= windowsExcluded.size();
#endif

	// The scan must see exactly the actions offered to the user. Only
	// loading fills in the infos.
	XMLDoc doc;
	const auto pShortcuts =
		Shortcuts::loadFrom( doc.set_root( "hydrogen" ), true );
	CPPUNIT_ASSERT( pShortcuts != nullptr );
	const auto& infoMap = pShortcuts->getActionInfoMap();
	CPPUNIT_ASSERT_EQUAL( nOffered, static_cast<int>( infoMap.size() ) );
	for ( auto it = actions.cbegin(); it != actions.cend(); ++it ) {
#ifdef WIN32
		if ( windowsExcluded.contains( it.key() ) ) {
			continue;
		}
#endif
		CPPUNIT_ASSERT_MESSAGE(
			QString( "No info for action [%1]" ).arg( it.key() ).toStdString(),
			infoMap.find( static_cast<Shortcuts::Action>( it.value() ) ) !=
				infoMap.end()
		);
	}

	const QDir testDir( QString( CMAKE_SOURCE_DIR ) + "/src/gui/tests" );
	const auto suites = testDir.entryList(
		QStringList() << "GuiShortcuts*Test.cpp", QDir::Files
	);
	CPPUNIT_ASSERT( suites.size() >= 4 );
	QString sSources;
	for ( const auto& sSuite : suites ) {
		sSources += readFile( testDir.filePath( sSuite ) );
	}

	auto isUsed = [&]( const QString& sName ) {
		return sSources.contains(
			QRegularExpression( QString( R"(Action::%1\b)" ).arg( sName ) )
		);
	};

	// The virtual keyboard suite iterates over all keys from the first to
	// the last one.
	const int nFirstKey = actions.value( "VK_36_C2", -1 );
	const int nLastKey = actions.value( "VK_59_B3", -1 );
	CPPUNIT_ASSERT( nFirstKey != -1 && nLastKey != -1 );
	CPPUNIT_ASSERT( isUsed( "VK_36_C2" ) && isUsed( "VK_59_B3" ) );

	QStringList missing;
	for ( auto it = actions.cbegin(); it != actions.cend(); ++it ) {
		const bool bKey = it.key().startsWith( "VK_" ) &&
						  it.value() >= nFirstKey && it.value() <= nLastKey;
		if ( !bKey && !isUsed( it.key() ) ) {
			missing << it.key();
		}
	}
	CPPUNIT_ASSERT_MESSAGE(
		QString( "Actions not covered by any GuiShortcuts* suite: %1" )
			.arg( missing.join( ", " ) )
			.toStdString(),
		missing.isEmpty()
	);
	___INFOLOG( "passed" );
}
