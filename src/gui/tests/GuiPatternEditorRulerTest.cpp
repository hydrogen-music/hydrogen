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
#include "GuiPatternEditorRulerTest.h"

#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Globals.h>
#include <core/Hydrogen.h>
#include <core/Object.h>

#include "HydrogenApp.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PatternEditor/PatternEditorRuler.h"

using namespace H2Core;

namespace {
const int nLongLength = 24 * nTicksPerQuarter;

/** Loads the test song with all its patterns stretched to #nLongLength. */
void loadLongSong()
{
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	auto pSong = pController->loadSong(
		GuiTestHelper::get_instance()->getTestSongPath() );
	CPPUNIT_ASSERT( pSong != nullptr );
	CPPUNIT_ASSERT( pSong->getPatternList()->size() > 0 );
	for ( const auto& ppPattern : *pSong->getPatternList() ) {
		ppPattern->setLength( nLongLength );
	}
	CPPUNIT_ASSERT( pController->setSong( pSong ) );
	GuiTestHelper::get_instance()->waitForEvents();
}

void checkRulerCoversLongSong( const PatternEditorRuler* pRuler )
{
	const int nExpectedWidth =
		PatternEditor::nMargin + pRuler->getGridWidth() * nLongLength;
	CPPUNIT_ASSERT_EQUAL( nExpectedWidth, pRuler->getWidthActive() );
	CPPUNIT_ASSERT_MESSAGE(
		QString( "ruler %1 px wide, its active range %2 px" )
			.arg( pRuler->width() )
			.arg( pRuler->getWidthActive() )
			.toStdString(),
		pRuler->width() >= pRuler->getWidthActive()
	);
}
}  // namespace

void GuiPatternEditorRulerTest::testRulerCoversLongPatternOfLoadedSong()
{
	___INFOLOG( "" );

	loadLongSong();
	checkRulerCoversLongSong( helper()
								  ->getHydrogenApp()
								  ->getPatternEditorPanel()
								  ->getPatternEditorRuler() );

	___INFOLOG( "passed" );
}

void GuiPatternEditorRulerTest::testRulerCreatedForLongSongCoversIt()
{
	___INFOLOG( "" );

	loadLongSong();
	const PatternEditorRuler ruler( nullptr );
	checkRulerCoversLongSong( &ruler );

	___INFOLOG( "passed" );
}
