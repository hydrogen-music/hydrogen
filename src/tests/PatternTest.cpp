/*
 * Hydrogen
 * Copyright(c) 2002-2008 by Alex >Comix< Cominu [comix@users.sourceforge.net]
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
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#include "PatternTest.h"

#include "TestHelper.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>

using namespace H2Core;

void PatternTest::testCustomLegacyImport()
{
	___INFOLOG( "" );
	auto pDB = pTestHydrogen()->getSoundLibraryDatabase();

	// Try to import the legcay pattern without loading the kit into the DB
	// first.
	auto pPattern = Pattern::load(
		H2TEST_FILE( "pattern/legacyImport.h2pattern" ), false,
		pTestHydrogen()->getSoundLibraryDatabase()
	);
	CPPUNIT_ASSERT( pPattern != nullptr );
	CPPUNIT_ASSERT( pPattern->getAllTypes().size() == 0 );

	// Now we load our custom kit into the db and try again
	auto pSampleKit = pDB->getDrumkit(
		H2TEST_FILE( "drumkits/sampleKit/drumkit.xml" ), false
	);
	CPPUNIT_ASSERT( pSampleKit != nullptr );
	CPPUNIT_ASSERT( pSampleKit->toDrumkitMap()->getAllTypes().size() > 0 );

	auto pPatternReload = Pattern::load(
		H2TEST_FILE( "pattern/legacyImport.h2pattern" ), false,
		pTestHydrogen()->getSoundLibraryDatabase()
	);
	CPPUNIT_ASSERT( pPatternReload != nullptr );
	CPPUNIT_ASSERT( pPatternReload->getAllTypes().size() > 0 );

	___INFOLOG( "passed" );
}

void PatternTest::testPatternPathStorage()
{
	___INFOLOG( "" );

	const QString sPath = H2TEST_FILE( "pattern/pattern.h2pattern" );
	const QString sPathNonExisting( "/non/existing/one" );

	auto pSong = Song::getEmptySong( pTestHydrogen() );
	CPPUNIT_ASSERT( pSong != nullptr );
	CPPUNIT_ASSERT( pSong->getPatternList()->size() == 10 );
	pSong->getPatternList()->get( 5 )->setPath( sPathNonExisting );

	auto pPattern = Pattern::load(
		sPath, false, pTestHydrogen()->getSoundLibraryDatabase()
	);
	CPPUNIT_ASSERT( pPattern != nullptr );
	CPPUNIT_ASSERT( !pPattern->getPath().isEmpty() );
	pSong->getPatternList()->add( pPattern, false );

	const QString sTmpPath =
		Filesystem::tmpFilePath( "test-pattern-path-storage-XXXX.h2song" );

	CPPUNIT_ASSERT( pSong->save( sTmpPath, true, false ) );

	auto pSongReload = Song::load( sTmpPath, false, pTestHydrogen() );
	CPPUNIT_ASSERT( pSongReload != nullptr );
	CPPUNIT_ASSERT( pSongReload->getPatternList()->size() == 11 );

	QStringList expectedPaths;
	expectedPaths << ""
				  << ""
				  << ""
				  << ""
				  << "" << sPathNonExisting << ""
				  << ""
				  << ""
				  << "" << sPath;
	CPPUNIT_ASSERT(
		expectedPaths.size() == pSongReload->getPatternList()->size()
	);
	QStringList actualPaths;
	for ( const auto& ppPattern : *pSongReload->getPatternList() ) {
		CPPUNIT_ASSERT( ppPattern != nullptr );
		actualPaths << ppPattern->getPath();
	}
	___INFOLOG( QString( "expected: [%1]\nactual: [%2]" )
					.arg( expectedPaths.join( ", " ) )
					.arg( actualPaths.join( ", " ) ) );
	for ( int ii = 0; ii < expectedPaths.size(); ++ii ) {
		ASSERT_PATH( expectedPaths[ii], actualPaths[ii] );
	}

	CPPUNIT_ASSERT( Filesystem::rm( sTmpPath ) );

	___INFOLOG( "passed" );
}

void PatternTest::testPurgeInstrument()
{
	___INFOLOG( "" );
	auto pInstrument = std::make_shared<Instrument>();
	auto pNote = std::make_shared<Note>( pInstrument, 1, 1.0, 0.f, 1 );

	auto pPattern = std::make_shared<Pattern>();
	pPattern->insertNote( pNote );
	CPPUNIT_ASSERT(
		pPattern->findNote(
			1, pInstrument->getId(), pInstrument->getType(), Note::KeyMinimum,
			Note::OctaveDefault
		) != nullptr
	);
	auto notes =
		pPattern->findNotes( 1, pInstrument->getId(), pInstrument->getType() );
	CPPUNIT_ASSERT( notes.size() == 1 );
	notes.clear();

	auto pAudioEngine = pTestHydrogen()->getAudioEngine();

	pAudioEngine->lock( RIGHT_HERE );
	pPattern->purgeInstrument( pInstrument );
	pAudioEngine->unlock();

	CPPUNIT_ASSERT(
		pPattern->findNote(
			1, pInstrument->getId(), pInstrument->getType(), Note::KeyMinimum,
			Note::OctaveDefault
		) == nullptr
	);
	notes =
		pPattern->findNotes( 1, pInstrument->getId(), pInstrument->getType() );
	CPPUNIT_ASSERT( notes.size() == 0 );

	___INFOLOG( "passed" );
}

void PatternTest::testFindFreePositions() {
	___INFOLOG( "" );

	auto pPattern = std::make_shared<Pattern>();
	pPattern->setLength( 192 );

	// Notes "in the row" are told apart from others by their velocity.
	const float fTarget = 0.8;
	auto isTarget = [&]( std::shared_ptr<Note> pNote ) {
		return std::abs( pNote->getVelocity() - fTarget ) < 1e-6;
	};
	pPattern->insertNote( std::make_shared<Note>( nullptr, 0, fTarget ) );
	pPattern->insertNote( std::make_shared<Note>( nullptr, 48, fTarget ) );
	// A note of another row does not occupy its position.
	pPattern->insertNote( std::make_shared<Note>( nullptr, 96, 0.5 ) );
	// Notes past the end of the pattern are not accessible.
	pPattern->insertNote( std::make_shared<Note>( nullptr, 200, fTarget ) );

	CPPUNIT_ASSERT( pPattern->findFreePositions( 48, isTarget ) ==
					std::vector<int>( { 96, 144 } ) );
	// Steps not dividing the length end before it.
	CPPUNIT_ASSERT( pPattern->findFreePositions( 50, isTarget ) ==
					std::vector<int>( { 50, 100, 150 } ) );
	// A position is occupied only by a note exactly on it.
	CPPUNIT_ASSERT( pPattern->findFreePositions( 47, isTarget ).front() == 47 );

	CPPUNIT_ASSERT( pPattern->findFreePositions( 0, isTarget ).empty() );
	CPPUNIT_ASSERT( pPattern->findFreePositions( -48, isTarget ).empty() );

	___INFOLOG( "passed" );
}
