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

#include "ShortcutsTest.h"

#include <algorithm>
#include <memory>
#include <set>
#include <vector>

#include <QCoreApplication>
#include <QSet>
#include <QStringList>
#include <QTranslator>

#include "utils/ShortcutsSource.h"

#include <core/CommonStrings.h>
#include <core/Helpers/Xml.h>
#include <core/Preferences/KeySequence.h>
#include <core/Preferences/Shortcuts.h>

using namespace H2Core;

namespace {
using Action = Shortcuts::Action;
using Category = Shortcuts::Category;
using Description = Shortcuts::Description;

/** All categories an action can belong to. */
/** The category owning each block of 100 IDs, indexed by block. The first
 * four blocks belonged to the dropped `Command*` categories and stay
 * unused. */
const std::vector<Category> actionCategories{
	Category::None,			   Category::None,
	Category::None,			   Category::None,
	Category::VirtualKeyboard, Category::MainMenu,
	Category::PlaylistEditor,  Category::PatternEditor,
	Category::SongEditor,	   Category::ComponentEditor,
	Category::InstrumentEditor, Category::MainToolBar,
	Category::Mixer,		   Category::SoundLibrary,
	Category::SampleEditor
};

/** Marks every string of the "Shortcuts" context as translated. */
class ShortcutsTranslator : public QTranslator {
   public:
	static QString mark( const QString& sSource )
	{
		return QString( "<%1>" ).arg( sSource );
	}

	QString translate(
		const char* sContext,
		const char* sSourceText,
		const char* /*sDisambiguation*/ = nullptr,
		int /*n*/ = -1
	) const override
	{
		if ( QString( sContext ) == "Shortcuts" ) {
			return mark( QString( sSourceText ) );
		}
		return QString();
	}

	bool isEmpty() const override { return false; }
};

/** Installs a #ShortcutsTranslator for its lifetime. */
class ScopedTranslator {
   public:
	ScopedTranslator()
	{
		CPPUNIT_ASSERT( QCoreApplication::installTranslator( &m_translator ) );
	}
	~ScopedTranslator() { QCoreApplication::removeTranslator( &m_translator ); }

   private:
	ShortcutsTranslator m_translator;
};

/** Shortcuts knowing all actions. Only loading fills in the infos. */
std::shared_ptr<Shortcuts> createShortcuts()
{
	XMLDoc doc;
	auto pShortcuts = Shortcuts::loadFrom( doc.set_root( "hydrogen" ), true );
	CPPUNIT_ASSERT( pShortcuts != nullptr );
	CPPUNIT_ASSERT( !pShortcuts->getActionInfoMap().empty() );
	return pShortcuts;
}

std::shared_ptr<Shortcuts> createDefaults()
{
	auto pShortcuts = createShortcuts();
	pShortcuts->createDefaultShortcuts(
		KeySequence::fromPortableText( "Ctrl+Z" ),
		KeySequence::fromPortableText( "Ctrl+Shift+Z" )
	);
	return pShortcuts;
}

std::shared_ptr<Shortcuts> roundTrip( std::shared_ptr<Shortcuts> pShortcuts )
{
	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	pShortcuts->saveTo( root );
	auto pReloaded = Shortcuts::loadFrom( root, true );
	CPPUNIT_ASSERT( pReloaded != nullptr );
	return pReloaded;
}

void assertSameBindings(
	std::shared_ptr<Shortcuts> pExpected,
	std::shared_ptr<Shortcuts> pActual
)
{
	for ( const auto& [action, info] : pExpected->getActionInfoMap() ) {
		const auto expected = pExpected->getKeySequences( action );
		const auto actual = pActual->getKeySequences( action );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			QString( "Number of bindings of action [%1]" )
				.arg( static_cast<int>( action ) )
				.toStdString(),
			expected.size(), actual.size()
		);
		for ( size_t ii = 0; ii < expected.size(); ++ii ) {
			CPPUNIT_ASSERT_MESSAGE(
				QString( "Binding [%1] of action [%2]" )
					.arg( expected[ii].toPortableText() )
					.arg( static_cast<int>( action ) )
					.toStdString(),
				expected[ii] == actual[ii]
			);
		}
	}
}
}  // namespace

static bool containsAction( const std::vector<Shortcuts::Action>& actions,
							Shortcuts::Action action ) {
	return std::find( actions.begin(), actions.end(), action ) != actions.end();
}

void ShortcutsTest::testCreateDefaultShortcutsUsesInjectedSequences() {
	___INFOLOG( "" );

	// Headless on purpose: the platform-dependent Undo/Redo defaults
	// are resolved by the GUI (QKeySequence::keyBindings() requires a
	// QGuiApplication and would segfault here) and injected as
	// arguments.
	auto pShortcuts = std::make_shared<Shortcuts>();
	pShortcuts->createDefaultShortcuts(
		KeySequence::fromPortableText( "Ctrl+Z" ),
		KeySequence::fromPortableText( "Ctrl+Shift+Z" ) );

	const auto undoActions =
		pShortcuts->getActions( KeySequence::fromPortableText( "Ctrl+Z" ) );
	CPPUNIT_ASSERT( containsAction( undoActions, Shortcuts::Action::Undo ) );

	const auto redoActions = pShortcuts->getActions(
		KeySequence::fromPortableText( "Ctrl+Shift+Z" ) );
	CPPUNIT_ASSERT( containsAction( redoActions, Shortcuts::Action::Redo ) );

	// Locale-independent defaults are created alongside.
	const auto panicActions =
		pShortcuts->getActions( KeySequence::fromPortableText( "F12" ) );
	CPPUNIT_ASSERT( containsAction( panicActions, Shortcuts::Action::Panic ) );

	const auto saveActions =
		pShortcuts->getActions( KeySequence::fromPortableText( "Ctrl+S" ) );
	CPPUNIT_ASSERT(
		containsAction( saveActions, Shortcuts::Action::SaveSong ) );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testLoadFromSkipsMalformedRows() {
	___INFOLOG( "" );

	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	XMLNode shortcutsNode = root.createNode( "shortcuts" );

	XMLNode validNode = shortcutsNode.createNode( "shortcut" );
	validNode.write_string( "keySequence", "Ctrl+Alt+Shift+P" );
	validNode.write_int( "action",
						 static_cast<int>( Shortcuts::Action::Panic ) );

	// Not part of the canonical portable-text format (lowercase
	// modifiers) - must be skipped, not silently reinterpreted.
	XMLNode lowercaseNode = shortcutsNode.createNode( "shortcut" );
	lowercaseNode.write_string( "keySequence", "ctrl+s" );
	lowercaseNode.write_int( "action",
							 static_cast<int>( Shortcuts::Action::Play ) );

	XMLNode emptyNode = shortcutsNode.createNode( "shortcut" );
	emptyNode.write_string( "keySequence", "" );
	emptyNode.write_int( "action",
						 static_cast<int>( Shortcuts::Action::Play ) );

	const auto pShortcuts = Shortcuts::loadFrom( root, true /*bSilent*/ );
	CPPUNIT_ASSERT( pShortcuts != nullptr );

	// The valid row survived ...
	const auto panicActions =
		pShortcuts->getActions( KeySequence::fromPortableText(
			"Ctrl+Alt+Shift+P" ) );
	CPPUNIT_ASSERT( containsAction( panicActions, Shortcuts::Action::Panic ) );

	// ... the malformed ones were skipped without taking the valid
	// one down with them. Unmapped actions report the empty
	// placeholder sequence (the PreferencesDialog renders it as a
	// blank row).
	const auto playSequences =
		pShortcuts->getKeySequences( Shortcuts::Action::Play );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( playSequences.size() ) );
	CPPUNIT_ASSERT( playSequences.front().isEmpty() );

	// At least one usable shortcut was found: no defaults needed.
	CPPUNIT_ASSERT( ! pShortcuts->requiresDefaults() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testLoadFromSkipsUnknownActions() {
	___INFOLOG( "" );

	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	XMLNode shortcutsNode = root.createNode( "shortcuts" );

	XMLNode validNode = shortcutsNode.createNode( "shortcut" );
	validNode.write_string( "keySequence", "Ctrl+Alt+D" );
	validNode.write_int(
		"action", static_cast<int>( Shortcuts::Action::PlaylistRemoveSong ) );

	// Removed actions (SaveDrumkitToSession, InputInstrument,
	// InputDrumkit) are still stored in older configurations. The latter
	// shared Ctrl+Alt+D with PlaylistRemoveSong.
	for ( const int nRemoved : { 520, 534, 535, 4711 } ) {
		XMLNode node = shortcutsNode.createNode( "shortcut" );
		node.write_string( "keySequence", "Ctrl+Alt+D" );
		node.write_int( "action", nRemoved );
	}

	const auto pShortcuts = Shortcuts::loadFrom( root, true /*bSilent*/ );
	CPPUNIT_ASSERT( pShortcuts != nullptr );

	const auto actions =
		pShortcuts->getActions( KeySequence::fromPortableText( "Ctrl+Alt+D" ) );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( actions.size() ) );
	CPPUNIT_ASSERT( actions.front() == Shortcuts::Action::PlaylistRemoveSong );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testLoadFromGarbageOnlyFallsBackToDefaults() {
	___INFOLOG( "" );

	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	XMLNode shortcutsNode = root.createNode( "shortcuts" );

	XMLNode garbageNode = shortcutsNode.createNode( "shortcut" );
	garbageNode.write_string( "keySequence", "ctrl+s" );
	garbageNode.write_int( "action",
						   static_cast<int>( Shortcuts::Action::Play ) );

	const auto pShortcuts = Shortcuts::loadFrom( root, true /*bSilent*/ );
	CPPUNIT_ASSERT( pShortcuts != nullptr );

	// A configuration whose shortcut rows are all unusable is as good
	// as none: it must not silently leave the user without any
	// bindings.
	CPPUNIT_ASSERT( pShortcuts->requiresDefaults() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testLoadFromDefersDefaultsWhenNodeMissing() {
	___INFOLOG( "" );

	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	// No <shortcuts> element at all.

	const auto pShortcuts = Shortcuts::loadFrom( root, true /*bSilent*/ );
	CPPUNIT_ASSERT( pShortcuts != nullptr );

	// Headless callers must never trigger default creation themselves
	// - the Undo/Redo defaults require a QGuiApplication. The GUI
	// seeds them after its bootstrap.
	CPPUNIT_ASSERT( pShortcuts->requiresDefaults() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testSaveToLoadFromRoundTrip() {
	___INFOLOG( "" );

	auto pShortcuts = std::make_shared<Shortcuts>();
	pShortcuts->insertShortcut(
		KeySequence::fromPortableText( "Ctrl+Alt+Shift+P" ),
		Shortcuts::Action::Panic );
	// A modifier-only chord and a multi-chord sequence: both are legal
	// in the owned portable-text format and must survive a round
	// trip.
	pShortcuts->insertShortcut( KeySequence::fromPortableText( "Ctrl+" ),
								Shortcuts::Action::Play );
	pShortcuts->insertShortcut(
		KeySequence::fromPortableText( "Ctrl+X, Ctrl+C" ),
		Shortcuts::Action::Play );
	// Several actions may share one sequence.
	pShortcuts->insertShortcut(
		KeySequence::fromPortableText( "Ctrl+Alt+Shift+P" ),
		Shortcuts::Action::Play );

	XMLDoc doc;
	XMLNode root = doc.set_root( "hydrogen" );
	pShortcuts->saveTo( root );

	const auto pReloaded = Shortcuts::loadFrom( root, true /*bSilent*/ );
	CPPUNIT_ASSERT( pReloaded != nullptr );

	const auto panicSequences =
		pReloaded->getKeySequences( Shortcuts::Action::Panic );
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( panicSequences.size() ) );
	CPPUNIT_ASSERT( panicSequences.front() ==
					KeySequence::fromPortableText( "Ctrl+Alt+Shift+P" ) );

	// m_actionsMap iterates sequences in KeySequence order, so the
	// per-action vectors are deterministic on both sides.
	const auto playSequences =
		pReloaded->getKeySequences( Shortcuts::Action::Play );
	CPPUNIT_ASSERT_EQUAL( 3, static_cast<int>( playSequences.size() ) );
	CPPUNIT_ASSERT( playSequences.at( 0 ) ==
					KeySequence::fromPortableText( "Ctrl+" ) );
	CPPUNIT_ASSERT( playSequences.at( 1 ) ==
					KeySequence::fromPortableText( "Ctrl+X, Ctrl+C" ) );
	CPPUNIT_ASSERT( playSequences.at( 2 ) ==
					KeySequence::fromPortableText( "Ctrl+Alt+Shift+P" ) );

	// Usable shortcuts were found: the reloaded instance must not ask
	// for defaults again.
	CPPUNIT_ASSERT( ! pReloaded->requiresDefaults() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testEveryActionRoundTrips() {
	___INFOLOG( "" );

	auto pShortcuts = createShortcuts();
	// A distinct sequence per action, so a lost or mixed up row is noticed.
	int nIndex = 0;
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		const auto sSequence = QString( "Ctrl+Alt+%1, Ctrl+%2" )
								   .arg( QChar( 'A' + nIndex / 26 ) )
								   .arg( QChar( 'A' + nIndex % 26 ) );
		pShortcuts->insertShortcut(
			KeySequence::fromPortableText( sSequence ), action
		);
		++nIndex;
	}
	CPPUNIT_ASSERT( nIndex < 26 * 26 );

	const auto pReloaded = roundTrip( pShortcuts );
	assertSameBindings( pShortcuts, pReloaded );
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		CPPUNIT_ASSERT_EQUAL(
			1, static_cast<int>( pReloaded->getKeySequences( action ).size() )
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testDefaultsRoundTrip() {
	___INFOLOG( "" );

	const auto pDefaults = createDefaults();
	const auto pReloaded = roundTrip( pDefaults );
	assertSameBindings( pDefaults, pReloaded );
	CPPUNIT_ASSERT( !pReloaded->requiresDefaults() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testDefaultBindingsAreUnique() {
	___INFOLOG( "" );

	const auto pDefaults = createDefaults();
	QStringList duplicates;
	std::vector<KeySequence> checked;
	for ( const auto& [action, info] : pDefaults->getActionInfoMap() ) {
		for ( const auto& sequence : pDefaults->getKeySequences( action ) ) {
			if ( std::find( checked.begin(), checked.end(), sequence ) !=
				 checked.end() ) {
				continue;
			}
			checked.push_back( sequence );
			const auto actions = pDefaults->getActions( sequence );
			if ( actions.size() > 1 ) {
				QStringList names;
				for ( const auto& aaction : actions ) {
					names << QString::number( static_cast<int>( aaction ) );
				}
				duplicates << QString( "[%1]: %2" )
								  .arg( sequence.toPortableText() )
								  .arg( names.join( ", " ) );
			}
		}
	}
	CPPUNIT_ASSERT_MESSAGE(
		QString( "Sequences bound to several actions: %1" )
			.arg( duplicates.join( "; " ) )
			.toStdString(),
		duplicates.isEmpty()
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testActionIdsAreUnique() {
	___INFOLOG( "" );

	const auto actions = parseShortcutActions();
	CPPUNIT_ASSERT( !actions.isEmpty() );

	QStringList duplicates;
	for ( const auto nId : actions.uniqueKeys() ) {
		const auto names = actions.values( nId );
		if ( names.size() > 1 ) {
			duplicates << QString( "[%1]: %2" ).arg( nId ).arg( names.join( ", " ) );
		}
	}
	CPPUNIT_ASSERT_MESSAGE(
		QString( "Actions sharing an ID: %1" )
			.arg( duplicates.join( "; " ) )
			.toStdString(),
		duplicates.isEmpty()
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testEveryActionHasInfo() {
	___INFOLOG( "" );

	const auto actions = parseShortcutActions();
	CPPUNIT_ASSERT( !actions.isEmpty() );

	// Not offered on Windows.
	const QStringList windowsExcluded{
		"PlaylistAddScript", "PlaylistEditScript", "PlaylistRemoveScript",
		"PlaylistCreateScript"
	};

	const auto pShortcuts = createShortcuts();
	const auto& infoMap = pShortcuts->getActionInfoMap();
	int nOffered = 0;
	for ( auto it = actions.cbegin(); it != actions.cend(); ++it ) {
#ifdef WIN32
		if ( windowsExcluded.contains( it.value() ) ) {
			continue;
		}
#endif
		++nOffered;
		CPPUNIT_ASSERT_MESSAGE(
			QString( "No info for action [%1]" ).arg( it.value() ).toStdString(),
			infoMap.find( static_cast<Shortcuts::Action>( it.key() ) ) !=
				infoMap.end()
		);
	}
	// No info for a block marker.
	CPPUNIT_ASSERT_EQUAL( nOffered, static_cast<int>( infoMap.size() ) );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testCategoriesFollowActionBlocks() {
	___INFOLOG( "" );

	const auto pShortcuts = createShortcuts();
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE( sAction, info.homeCategory != Category::None );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Shortcuts::categoryOf( action )
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction,
			info.homeCategory == pShortcuts->getActionInfo( action ).homeCategory
		);

		// The extra categories only list the action elsewhere. They must
		// neither repeat the home nor each other, and filters like None and
		// All are no place to be listed in.
		QSet<int> categories{ static_cast<int>( info.homeCategory ) };
		for ( const auto category : info.extraCategories ) {
			CPPUNIT_ASSERT_MESSAGE(
				sAction, category != Category::None && category != Category::All
			);
			CPPUNIT_ASSERT_MESSAGE(
				sAction, !categories.contains( static_cast<int>( category ) )
			);
			categories.insert( static_cast<int>( category ) );
		}
	}

	// Each category owns exactly one block.
	for ( int ii = 0; ii < static_cast<int>( actionCategories.size() ); ++ii ) {
		CPPUNIT_ASSERT(
			Shortcuts::categoryOf( static_cast<Shortcuts::Action>( ii * 100 + 1 ) ) ==
			actionCategories[ ii ]
		);
		CPPUNIT_ASSERT(
			Shortcuts::categoryOf( static_cast<Shortcuts::Action>( ii * 100 + 98 ) ) ==
			actionCategories[ ii ]
		);
	}
	CPPUNIT_ASSERT(
		Shortcuts::categoryOf( Shortcuts::Action::Null ) == Category::None
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryOf( static_cast<Shortcuts::Action>(
			static_cast<int>( actionCategories.size() ) * 100
		) ) == Category::None
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testDescriptionKinds() {
	___INFOLOG( "" );

	const CommonStrings strings;

	CPPUNIT_ASSERT(
		Description( Description::Common{ &CommonStrings::getPattern } )
			.resolve( strings ) == strings.getPattern()
	);
	CPPUNIT_ASSERT(
		Description( Description::Composed{
						 &CommonStrings::getPattern,
						 &CommonStrings::getMenuActionNew
					 } )
			.resolve( strings ) ==
		strings.getPattern() + ": " + strings.getMenuActionNew()
	);
	CPPUNIT_ASSERT(
		Description( Description::Stepped{
						 &CommonStrings::getPattern,
						 Description::Direction::Increase
					 } )
			.resolve( strings ) == strings.getPattern() + " (+)"
	);
	CPPUNIT_ASSERT(
		Description( Description::Stepped{
						 &CommonStrings::getPattern,
						 Description::Direction::Decrease
					 } )
			.resolve( strings ) ==
		strings.getPattern() + QString( " (" ) + QChar( 0x2212 ) + ")"
	);
	CPPUNIT_ASSERT(
		Description( Description::Legacy{ "Start playback" } )
			.resolve( strings ) == "Start playback"
	);

	// Incomplete descriptions resolve to nothing instead of crashing.
	CPPUNIT_ASSERT( Description().resolve( strings ).isEmpty() );
	CPPUNIT_ASSERT(
		Description( Description::Legacy{ nullptr } ).resolve( strings ).isEmpty()
	);
	CPPUNIT_ASSERT(
		Description( Description::Common{ nullptr } ).resolve( strings ).isEmpty()
	);
	CPPUNIT_ASSERT( Description( Description::Composed{
									 nullptr, &CommonStrings::getMenuActionNew
								 } )
						.resolve( strings )
						.isEmpty() );
	CPPUNIT_ASSERT( Description( Description::Composed{
									 &CommonStrings::getPattern, nullptr
								 } )
						.resolve( strings )
						.isEmpty() );
	CPPUNIT_ASSERT( Description( Description::Stepped{
									 nullptr, Description::Direction::Increase
								 } )
						.resolve( strings )
						.isEmpty() );

	___INFOLOG( "passed" );
}

void ShortcutsTest::testLegacyDescriptionsAreTranslated() {
	___INFOLOG( "" );

	const CommonStrings strings;
	const auto pShortcuts = createShortcuts();
	ScopedTranslator translator;

	CPPUNIT_ASSERT(
		pShortcuts->describe( Shortcuts::Action::Play, strings ) ==
		ShortcutsTranslator::mark( "Start playback" )
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::MainMenu, strings ) ==
		ShortcutsTranslator::mark( "Main Window" )
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testEveryActionIsDescribed() {
	___INFOLOG( "" );

	const CommonStrings strings;
	const auto pShortcuts = createShortcuts();
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		CPPUNIT_ASSERT_MESSAGE(
			QString::number( static_cast<int>( action ) ).toStdString(),
			!pShortcuts->describe( action, strings ).trimmed().isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testDescriptionsAreUnique() {
	___INFOLOG( "" );

	const CommonStrings strings;
	const auto pShortcuts = createShortcuts();
	QMap<QString, QStringList> actionsByDescription;
	for ( const auto& [action, info] : pShortcuts->getActionInfoMap() ) {
		actionsByDescription[ pShortcuts->describe( action, strings ) ]
			<< QString::number( static_cast<int>( action ) );
	}

	QStringList duplicates;
	for ( auto it = actionsByDescription.cbegin();
		  it != actionsByDescription.cend(); ++it ) {
		if ( it.value().size() > 1 ) {
			duplicates << QString( "[%1]: %2" )
							  .arg( it.key() )
							  .arg( it.value().join( ", " ) );
		}
	}
	CPPUNIT_ASSERT_MESSAGE(
		QString( "Actions sharing a description: %1" )
			.arg( duplicates.join( "; " ) )
			.toStdString(),
		duplicates.isEmpty()
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testDescribeUnknownAction() {
	___INFOLOG( "" );

	const CommonStrings strings;
	const auto pShortcuts = createShortcuts();
	for ( const auto action :
		  { Shortcuts::Action::Null, static_cast<Shortcuts::Action>( 1 ),
			static_cast<Shortcuts::Action>( 4711 ) } ) {
		CPPUNIT_ASSERT( pShortcuts->describe( action, strings ).isEmpty() );
		CPPUNIT_ASSERT(
			pShortcuts->getActionInfo( action ).homeCategory == Category::None
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testCommandNoArgsMoved() {
	___INFOLOG( "" );

	struct Expected {
		Action action;
		Category home;
		std::vector<Category> extra;
	};
	std::vector<Expected> expected;
	for ( const auto action :
		  { Action::Panic,
			Action::Play,
			Action::Pause,
			Action::Stop,
			Action::PlayPauseToggle,
			Action::PlayStopToggle,
			Action::RecordReady,
			Action::RecordStrobe,
			Action::RecordStrobeToggle,
			Action::RecordExit,
			Action::JumpToStart,
			Action::JumpBarForward,
			Action::JumpBarBackward,
			Action::BPMIncreaseCoarse,
			Action::BPMDecreaseCoarse,
			Action::BPMIncreaseFine,
			Action::BPMDecreaseFine,
			Action::BeatCounter,
			Action::TapTempo,
			Action::MetronomeToggle,
			Action::JackTransportToggle,
			Action::JackTimebaseToggle,
			Action::SongModeToggle,
			Action::LoopModeToggle,
			Action::CountIn,
			Action::CountInPauseToggle,
			Action::CountInStopToggle,
			Action::EditorInputModeSelect,
			Action::EditorInputModeDraw,
			Action::PatternMode,
			Action::SongMode,
			Action::RubberBandBatchModeToggle,
			Action::IpcConnectionToggle,
			Action::BeatCounterBeatLengthIncrease,
			Action::BeatCounterBeatLengthDecrease,
			Action::BeatCounterTotalBeatsIncrease,
			Action::BeatCounterTotalBeatsDecrease } ) {
		expected.push_back( { action, Category::MainToolBar, {} } );
	}
	for ( const auto action :
		  { Action::MasterMute, Action::MasterUnmute, Action::MasterMuteToggle,
			Action::MasterVolumeIncrease, Action::MasterVolumeDecrease } ) {
		expected.push_back( { action, Category::Mixer, {} } );
	}
	expected.push_back(
		{ Action::PlayPauseToggleAtCursor,
		  Category::SongEditor,
		  { Category::PatternEditor } }
	);
	expected.push_back( { Action::TimelineToggle, Category::SongEditor, {} } );
	for ( const auto action :
		  { Action::PlaylistNextSong, Action::PlaylistPrevSong } ) {
		expected.push_back( { action, Category::PlaylistEditor, {} } );
	}
	for ( const auto action :
		  { Action::LoadNextDrumkit, Action::LoadPrevDrumkit } ) {
		expected.push_back( { action, Category::SoundLibrary, {} } );
	}
	// Offered by the main menu and by buttons or popup menus elsewhere.
	for ( const auto action :
		  { Action::ShowPlaylist, Action::ShowDirector, Action::ShowMixer,
			Action::ShowRack, Action::ShowAutomation, Action::ShowPlaybackTrack,
			Action::ShowPreferencesDialog, Action::ShowMidiControlDialog } ) {
		expected.push_back(
			{ action, Category::MainMenu, { Category::MainToolBar } }
		);
	}
	for ( const auto action :
		  { Action::ImportDrumkit, Action::ImportOnlineDrumkit,
			Action::ImportOnlinePattern } ) {
		expected.push_back(
			{ action, Category::MainMenu, { Category::SoundLibrary } }
		);
	}
	expected.push_back(
		{ Action::NewPattern, Category::MainMenu, { Category::SongEditor } }
	);

	const auto pDefaults = createDefaults();
	for ( const auto& [action, home, extra] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.homeCategory == home );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories == extra );
	}

	// The block of the dropped category holds no action anymore.
	for ( const auto& [action, info] : pDefaults->getActionInfoMap() ) {
		CPPUNIT_ASSERT( static_cast<int>( action ) >= 100 );
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testCommandArgsMoved() {
	___INFOLOG( "" );

	using Argument = Shortcuts::Argument;
	struct Expected {
		Action action;
		Category home;
		std::vector<Category> extra;
		std::vector<Argument> arguments;
	};
	const std::vector<Expected> expected{
		{ Action::BPM, Category::MainToolBar, {}, { Argument::Bpm } },
		{ Action::MasterVolume, Category::Mixer, {}, { Argument::Volume } },
		{ Action::JumpToBar, Category::SongEditor, {}, { Argument::Column } },
		{ Action::SelectNextPattern,
		  Category::SongEditor,
		  {},
		  { Argument::Pattern } },
		{ Action::SelectOnlyNextPattern,
		  Category::SongEditor,
		  {},
		  { Argument::Pattern } },
		{ Action::SelectAndPlayPattern,
		  Category::SongEditor,
		  {},
		  { Argument::Pattern } },
		{ Action::PlaylistSong,
		  Category::PlaylistEditor,
		  {},
		  { Argument::PlaylistSong } },
		{ Action::TimelineDeleteMarker,
		  Category::SongEditor,
		  {},
		  { Argument::Column } },
		{ Action::TimelineDeleteTag,
		  Category::SongEditor,
		  {},
		  { Argument::Column } },
		{ Action::TimelineAddMarker,
		  Category::SongEditor,
		  {},
		  { Argument::Column, Argument::Bpm } },
		{ Action::TimelineAddTag,
		  Category::SongEditor,
		  {},
		  { Argument::Column, Argument::TagText } },
		{ Action::ToggleGridCell,
		  Category::SongEditor,
		  {},
		  { Argument::Column, Argument::Pattern } },
		{ Action::SelectInstrument,
		  Category::PatternEditor,
		  { Category::Mixer },
		  { Argument::Instrument } },
		{ Action::StripVolumeIncrease,
		  Category::Mixer,
		  {},
		  { Argument::Instrument } },
		{ Action::StripVolumeDecrease,
		  Category::Mixer,
		  {},
		  { Argument::Instrument } },
		{ Action::StripMuteToggle,
		  Category::Mixer,
		  {},
		  { Argument::Instrument } },
		{ Action::StripSoloToggle,
		  Category::Mixer,
		  {},
		  { Argument::Instrument } },
		{ Action::StripVolume,
		  Category::Mixer,
		  {},
		  { Argument::Instrument, Argument::Volume } },
		{ Action::StripPan,
		  Category::Mixer,
		  {},
		  { Argument::Instrument, Argument::Pan } },
		{ Action::StripFilterCutoff,
		  Category::InstrumentEditor,
		  { Category::Mixer },
		  { Argument::Instrument, Argument::FilterCutoff } },
		{ Action::LayerPitch,
		  Category::ComponentEditor,
		  {},
		  { Argument::Instrument, Argument::Component, Argument::Layer,
			Argument::Pitch } },
		{ Action::LayerGain,
		  Category::ComponentEditor,
		  {},
		  { Argument::Instrument, Argument::Component, Argument::Layer,
			Argument::Gain } },
	};

	const auto pDefaults = createDefaults();
	std::set<Action> withArguments;
	for ( const auto& [action, home, extra, arguments] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.homeCategory == home );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories == extra );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments == arguments );
		withArguments.insert( action );
	}

	for ( const auto& [action, info] : pDefaults->getActionInfoMap() ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		// The blocks of the dropped categories hold no action anymore.
		CPPUNIT_ASSERT_MESSAGE( sAction, static_cast<int>( action ) >= 400 );
		if ( withArguments.count( action ) == 0 ) {
			CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		}
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testExtraCategories() {
	___INFOLOG( "" );

	const CommonStrings strings;
	const auto pShortcuts = createShortcuts();

	// Shown in the main menu and as button in the song editor.
	const auto info = pShortcuts->getActionInfo( Action::NewPattern );
	CPPUNIT_ASSERT( info.homeCategory == Category::MainMenu );
	CPPUNIT_ASSERT(
		info.extraCategories ==
		std::vector<Category>{ Category::SongEditor }
	);
	CPPUNIT_ASSERT( info.hasCategory( Category::MainMenu ) );
	CPPUNIT_ASSERT( info.hasCategory( Category::SongEditor ) );
	CPPUNIT_ASSERT( !info.hasCategory( Category::PatternEditor ) );
	CPPUNIT_ASSERT( !info.hasCategory( Category::None ) );
	CPPUNIT_ASSERT(
		Shortcuts::categoriesToQString( info, strings ) ==
		Shortcuts::categoryToQString( Category::MainMenu, strings ) + ", " +
			Shortcuts::categoryToQString( Category::SongEditor, strings )
	);

	// Without extra categories, the column shows just the home.
	const auto openInfo = pShortcuts->getActionInfo( Action::OpenSong );
	CPPUNIT_ASSERT( openInfo.extraCategories.empty() );
	CPPUNIT_ASSERT(
		Shortcuts::categoriesToQString( openInfo, strings ) ==
		Shortcuts::categoryToQString( Category::MainMenu, strings )
	);

	// An unknown action is in no category at all.
	const auto unknown =
		pShortcuts->getActionInfo( static_cast<Action>( 99999 ) );
	CPPUNIT_ASSERT( unknown.homeCategory == Category::None );
	CPPUNIT_ASSERT( unknown.extraCategories.empty() );
	CPPUNIT_ASSERT( !unknown.hasCategory( Category::MainMenu ) );
	CPPUNIT_ASSERT(
		Shortcuts::categoriesToQString( unknown, strings ).isEmpty()
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testCategoryLabels() {
	___INFOLOG( "" );

	const CommonStrings strings;
	QSet<QString> labels;
	auto categories = actionCategories;
	categories.push_back( Category::All );
	for ( const auto category : categories ) {
		if ( category == Category::None ) {
			continue;
		}
		const auto sLabel = Shortcuts::categoryToQString( category, strings );
		CPPUNIT_ASSERT_MESSAGE(
			QString::number( static_cast<int>( category ) ).toStdString(),
			!sLabel.isEmpty() && !labels.contains( sLabel )
		);
		labels.insert( sLabel );
	}
	CPPUNIT_ASSERT( Shortcuts::categoryToQString( Category::None, strings ).isEmpty() );

	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::PatternEditor, strings ) ==
		strings.getPatternEditorName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::MainToolBar, strings ) ==
		strings.getMainToolBarName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::Mixer, strings ) ==
		strings.getMixerTab()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::SoundLibrary, strings ) ==
		strings.getSoundLibraryName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::SampleEditor, strings ) ==
		strings.getSampleEditorName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::SongEditor, strings ) ==
		strings.getSongEditorName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::ComponentEditor, strings ) ==
		strings.getComponentEditorName()
	);
	CPPUNIT_ASSERT(
		Shortcuts::categoryToQString( Category::InstrumentEditor, strings ) ==
		strings.getInstrumentEditorName()
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testEditorCategoriesHaveNoDefaults() {
	___INFOLOG( "" );

	// Moved from the dropped `CommandNoArgs` (Phase 10b) along with its
	// default bindings.
	const std::set<Action> movedWithDefaults{ Action::PlayPauseToggleAtCursor };

	const auto pDefaults = createDefaults();
	for ( const auto& [action, info] : pDefaults->getActionInfoMap() ) {
		if ( movedWithDefaults.count( action ) > 0 ) {
			CPPUNIT_ASSERT( !pDefaults->getKeySequence( action ).isEmpty() );
			continue;
		}
		if ( info.homeCategory != Category::PatternEditor &&
			 info.homeCategory != Category::SongEditor &&
			 info.homeCategory != Category::ComponentEditor &&
			 info.homeCategory != Category::InstrumentEditor ) {
			continue;
		}
		CPPUNIT_ASSERT_MESSAGE(
			QString::number( static_cast<int>( action ) ).toStdString(),
			pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testMainMenuGapActions() {
	___INFOLOG( "" );

	const CommonStrings strings;
	auto composed = [&]( const QString& sPrefix, const QString& sEntry ) {
		return QString( "%1: %2" ).arg( sPrefix ).arg( sEntry );
	};
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::NewPattern,
		  composed( strings.getPattern(), strings.getMenuActionNew() ) },
		{ Action::EditPatternProperties,
		  composed( strings.getPattern(), strings.getMenuActionProperties() ) },
		{ Action::SavePattern,
		  composed( strings.getPattern(), strings.getMenuActionSave() ) },
		{ Action::DuplicatePattern, strings.getActionDuplicatePattern() },
		{ Action::ImportOnlinePattern,
		  composed( strings.getPattern(), strings.getMenuActionOnlineImport() ) },
		{ Action::SaveAsDrumkit,
		  composed( strings.getDrumkitLabel(), strings.getMenuActionSaveAs() ) },
		{ Action::ShowMidiControlDialog, strings.getMidiControl() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::MainMenu
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, strings ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testSongEditorPatternListActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::FillClearPatternRowCells, s.getActionFillClearCells() },
		{ Action::SelectPatternRowCells, s.getActionSelectCells() },
		{ Action::ReplacePattern, s.getActionReplacePattern() },
		{ Action::DeletePattern, s.getActionRemovePattern() },
		{ Action::RenamePattern,
		  QString( "%1: %2" )
			  .arg( s.getPattern() )
			  .arg( s.getMenuActionRename() ) },
		{ Action::ToggleVirtualPattern, s.getActionModifyVirtualPatterns() },
		{ Action::SelectNextPatternRow, s.getActionSelectPatternBelow() },
		{ Action::SelectPreviousPatternRow, s.getActionSelectPatternAbove() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::SongEditor
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	// Not to be confused with the MIDI action selecting a pattern by its
	// number.
	CPPUNIT_ASSERT(
		pDefaults->describe( Action::SelectNextPatternRow, s ) !=
		pDefaults->describe( Action::SelectNextPattern, s )
	);

	___INFOLOG( "passed" );
}

void ShortcutsTest::testSongEditorPlaybackTrackActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::PlaybackTrackVolumeIncrease,
		  s.getActionSetPlaybackTrackVolume() + " (+)" },
		{ Action::PlaybackTrackVolumeDecrease,
		  s.getActionSetPlaybackTrackVolume() + " (−)" },
		{ Action::PlaybackTrackLoad, s.getActionAddPlaybackTrack() },
		{ Action::PlaybackTrackDelete, s.getActionDeletePlaybackTrack() },
		{ Action::PlaybackTrackEdit, s.getActionEditPlaybackTrack() },
		{ Action::PlaybackTrackMuteToggle,
		  s.getActionTogglePlaybackTrackMute() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::SongEditor
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testSongEditorPanelActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::TimelineEditTag, s.getActionEditTag() },
		{ Action::TimelineEditTempoMarker, s.getActionEditTempoMarker() },
		{ Action::ClearPatternSequence, s.getActionClearPatternSequence() },
		{ Action::SelectedPatternMode, s.getSelectedPatternMode() },
		{ Action::StackedPatternMode, s.getStackedPatternMode() },
		{ Action::PatternEditorLockedToggle,
		  s.getActionTogglePatternEditorLock() },
		{ Action::SongEditorZoomIn,
		  QString( "%1: %2" )
			  .arg( s.getSongEditorName() )
			  .arg( s.getZoomIn() ) },
		{ Action::SongEditorZoomOut,
		  QString( "%1: %2" )
			  .arg( s.getSongEditorName() )
			  .arg( s.getZoomOut() ) },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::SongEditor
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testPatternEditorPanelActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::PatternEditorEditModeToggle, s.getEditModeButton() },
		{ Action::ShowDrumPatternEditor, s.getShowDrumkitEditorToolTip() },
		{ Action::ShowPianoRollEditor, s.getShowPianoRollEditorToolTip() },
		{ Action::HearNewNotesToggle, s.getHearNewNotes() },
		{ Action::QuantizeEventsToggle, s.getQuantizeEvents() },
		{ Action::GridResolutionIncrease, s.getSelectGridResolution() + sPlus },
		{ Action::GridResolutionDecrease,
		  s.getSelectGridResolution() + sMinus },
		{ Action::NotePropertySelectNext,
		  s.getSelectNoteProperties() + sPlus },
		{ Action::NotePropertySelectPrevious,
		  s.getSelectNoteProperties() + sMinus },
		{ Action::PatternEditorZoomIn,
		  QString( "%1: %2" )
			  .arg( s.getPatternEditorName() )
			  .arg( s.getZoomIn() ) },
		{ Action::PatternEditorZoomOut,
		  QString( "%1: %2" )
			  .arg( s.getPatternEditorName() )
			  .arg( s.getZoomOut() ) },
		{ Action::PatternSizeNumeratorIncrease,
		  s.getPatternSizeNumerator() + sPlus },
		{ Action::PatternSizeNumeratorDecrease,
		  s.getPatternSizeNumerator() + sMinus },
		{ Action::PatternSizeDenominatorIncrease,
		  s.getPatternSizeDenominator() + sPlus },
		{ Action::PatternSizeDenominatorDecrease,
		  s.getPatternSizeDenominator() + sMinus },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::PatternEditor
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testMixerStripActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	struct Expected {
		Action action;
		std::vector<Category> extra;
		QString sDescription;
	};
	const std::vector<Expected> expected{
		{ Action::InstrumentMuteToggle,
		  { Category::PatternEditor },
		  s.getActionToggleStripMute() },
		{ Action::InstrumentSoloToggle,
		  { Category::PatternEditor },
		  s.getActionToggleStripSolo() },
		{ Action::InstrumentVolumeIncrease,
		  {},
		  s.getActionSetStripVolume() + sPlus },
		{ Action::InstrumentVolumeDecrease,
		  {},
		  s.getActionSetStripVolume() + sMinus },
		{ Action::InstrumentPanIncrease, {}, s.getActionSetStripPan() + sPlus },
		{ Action::InstrumentPanDecrease,
		  {},
		  s.getActionSetStripPan() + sMinus },
		{ Action::InstrumentPlaySample, {}, s.getPlaySample() },
		{ Action::StopAllSamples, {}, s.getStopAllSamples() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, extra, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.homeCategory == Category::Mixer );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories == extra );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	// Moving the selection between the strips.
	for ( const auto action :
		  { Action::SelectNextInstrumentRow,
			Action::SelectPreviousInstrumentRow } ) {
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT( info.homeCategory == Category::PatternEditor );
		CPPUNIT_ASSERT(
			info.extraCategories == std::vector<Category>{ Category::Mixer }
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testMixerMasterActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::HumanizeVelocityIncrease,
		  s.getActionSetHumanizeVelocity() + sPlus },
		{ Action::HumanizeVelocityDecrease,
		  s.getActionSetHumanizeVelocity() + sMinus },
		{ Action::HumanizeTimeIncrease, s.getActionSetHumanizeTime() + sPlus },
		{ Action::HumanizeTimeDecrease,
		  s.getActionSetHumanizeTime() + sMinus },
		{ Action::SwingIncrease, s.getActionSetSwing() + sPlus },
		{ Action::SwingDecrease, s.getActionSetSwing() + sMinus },
		{ Action::ShowInstrumentPeaksToggle, s.getShowInstrumentPeaks() },
		{ Action::ShowMixerSettings, s.getMixerSettings() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.homeCategory == Category::Mixer );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories.empty() );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testSoundLibraryNavigationActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	auto composed = []( const QString& sPrefix, const QString& sText ) {
		return QString( "%1: %2" ).arg( sPrefix ).arg( sText );
	};
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::DrumkitTreeSelectAbove,
		  composed( s.getDrumkitsLabel(), s.getActionSelectRowAbove() ) },
		{ Action::DrumkitTreeSelectBelow,
		  composed( s.getDrumkitsLabel(), s.getActionSelectRowBelow() ) },
		{ Action::PatternTreeSelectAbove,
		  composed( s.getPatternsLabel(), s.getActionSelectRowAbove() ) },
		{ Action::PatternTreeSelectBelow,
		  composed( s.getPatternsLabel(), s.getActionSelectRowBelow() ) },
		{ Action::SongTreeSelectAbove,
		  composed( s.getSongsLabel(), s.getActionSelectRowAbove() ) },
		{ Action::SongTreeSelectBelow,
		  composed( s.getSongsLabel(), s.getActionSelectRowBelow() ) },
		{ Action::LibraryItemExpand,
		  composed( s.getSoundLibraryName(), s.getExpandItem() ) },
		{ Action::LibraryItemCollapse,
		  composed( s.getSoundLibraryName(), s.getCollapseItem() ) },
		{ Action::RescanSoundLibrary, s.getRescanSoundLibrary() },
		{ Action::FocusSoundLibrarySearch,
		  composed( s.getSoundLibraryName(), s.getSearchPlaceholder() ) },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::SoundLibrary
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories.empty() );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testSoundLibraryMenuActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	auto composed = []( const QString& sPrefix, const QString& sText ) {
		return QString( "%1: %2" ).arg( sPrefix ).arg( sText );
	};
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::DrumkitLoad,
		  composed( s.getDrumkitsLabel(), s.getMenuActionLoad() ) },
		{ Action::DrumkitProperties,
		  composed( s.getDrumkitsLabel(), s.getMenuActionProperties() ) },
		{ Action::DrumkitDuplicate,
		  composed( s.getDrumkitsLabel(), s.getMenuActionDuplicate() ) },
		{ Action::DrumkitDelete,
		  composed( s.getDrumkitsLabel(), s.getMenuActionDelete() ) },
		{ Action::DrumkitExport,
		  composed( s.getDrumkitsLabel(), s.getMenuActionExport() ) },
		{ Action::LibraryInstrumentAdd,
		  composed( s.getInstrumentButton(), s.getMenuActionAdd() ) },
		{ Action::LibraryPatternAdd,
		  composed( s.getPatternsLabel(), s.getMenuActionAdd() ) },
		{ Action::LibraryPatternProperties,
		  composed( s.getPatternsLabel(), s.getMenuActionProperties() ) },
		{ Action::LibraryPatternDuplicate,
		  composed( s.getPatternsLabel(), s.getMenuActionDuplicate() ) },
		{ Action::LibraryPatternDelete,
		  composed( s.getPatternsLabel(), s.getMenuActionDelete() ) },
		{ Action::LibrarySongLoad,
		  composed( s.getSongsLabel(), s.getMenuActionLoad() ) },
		{ Action::LibrarySongProperties,
		  composed( s.getSongsLabel(), s.getMenuActionProperties() ) },
		{ Action::LibrarySongDuplicate,
		  composed( s.getSongsLabel(), s.getMenuActionDuplicate() ) },
		{ Action::LibrarySongDelete,
		  composed( s.getSongsLabel(), s.getMenuActionDelete() ) },
		{ Action::LibrarySongOnlineImport,
		  composed( s.getSongsLabel(), s.getMenuActionOnlineImport() ) },
		{ Action::LibraryFolderAdd, s.getMenuActionAddDirToSoundLibrary() },
		{ Action::LibraryFolderRemove,
		  s.getMenuActionRemoveDirFromSoundLibrary() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::SoundLibrary
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories.empty() );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testSampleEditorActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	auto composed = []( const QString& sPrefix, const QString& sText ) {
		return QString( "%1: %2" ).arg( sPrefix ).arg( sText );
	};
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::SampleStartMarkerLeft,
		  s.getActionAdjustSampleStartFrame() + sMinus },
		{ Action::SampleStartMarkerRight,
		  s.getActionAdjustSampleStartFrame() + sPlus },
		{ Action::SampleLoopMarkerLeft,
		  s.getActionAdjustSampleLoopFrame() + sMinus },
		{ Action::SampleLoopMarkerRight,
		  s.getActionAdjustSampleLoopFrame() + sPlus },
		{ Action::SampleEndMarkerLeft,
		  s.getActionAdjustSampleEndFrame() + sMinus },
		{ Action::SampleEndMarkerRight,
		  s.getActionAdjustSampleEndFrame() + sPlus },
		{ Action::SampleLoopCountIncrease, s.getActionSetLoopCount() + sPlus },
		{ Action::SampleLoopCountDecrease, s.getActionSetLoopCount() + sMinus },
		{ Action::SampleLoopModeNext, s.getActionSetLoopMode() + sPlus },
		{ Action::SampleLoopModePrevious, s.getActionSetLoopMode() + sMinus },
		{ Action::SampleLengthIncrease, s.getActionSetSampleLength() + sPlus },
		{ Action::SampleLengthDecrease,
		  s.getActionSetSampleLength() + sMinus },
		{ Action::SamplePitchCoarseIncrease,
		  composed( s.getPitchCoarseLabel(), s.getActionSetSamplePitch() ) +
			  sPlus },
		{ Action::SamplePitchCoarseDecrease,
		  composed( s.getPitchCoarseLabel(), s.getActionSetSamplePitch() ) +
			  sMinus },
		{ Action::SamplePitchFineIncrease,
		  composed( s.getPitchFineLabel(), s.getActionSetSamplePitch() ) +
			  sPlus },
		{ Action::SamplePitchFineDecrease,
		  composed( s.getPitchFineLabel(), s.getActionSetSamplePitch() ) +
			  sMinus },
		{ Action::SampleCrispnessIncrease, s.getActionSetCrispness() + sPlus },
		{ Action::SampleCrispnessDecrease,
		  s.getActionSetCrispness() + sMinus },
		{ Action::SampleEnvelopeTypeToggle, s.getActionToggleEnvelopeType() },
		{ Action::SampleApply,
		  composed( s.getSampleEditorName(), s.getApplyButton() ) },
		{ Action::SamplePlay,
		  composed( s.getSampleEditorName(), s.getPlaySample() ) },
		{ Action::SamplePlayOriginal,
		  composed( s.getSampleEditorName(), s.getPlayOriginalSample() ) },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		const auto info = pDefaults->getActionInfo( action );
		CPPUNIT_ASSERT_MESSAGE(
			sAction, info.homeCategory == Category::SampleEditor
		);
		CPPUNIT_ASSERT_MESSAGE( sAction, info.extraCategories.empty() );
		CPPUNIT_ASSERT_MESSAGE( sAction, info.arguments.empty() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}
	___INFOLOG( "passed" );
}

void ShortcutsTest::testComponentEditorActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::SelectNextComponent, s.getActionSelectNextComponent() },
		{ Action::SelectPreviousComponent,
		  s.getActionSelectPreviousComponent() },
		{ Action::SelectNextLayer, s.getActionSelectNextLayer() },
		{ Action::SelectPreviousLayer, s.getActionSelectPreviousLayer() },
		{ Action::ToggleComponentLayers, s.getActionShowHideLayers() },
		{ Action::RenameComponent, s.getActionRenameComponent() },
		{ Action::DuplicateComponent, s.getActionDuplicateComponent() },
		{ Action::DeleteComponent, s.getActionDeleteComponent() },
		{ Action::ComponentMuteToggle, s.getActionToggleComponentMute() },
		{ Action::ComponentSoloToggle, s.getActionToggleComponentSolo() },
		{ Action::ComponentGainIncrease,
		  s.getActionSetComponentGain() + QString( " (+)" ) },
		{ Action::ComponentGainDecrease,
		  s.getActionSetComponentGain() + QString( " (" ) + QChar( 0x2212 ) +
			  QString( ")" ) },
		{ Action::CycleSampleSelection, s.getActionSetSampleSelection() },
		{ Action::AddLayer, s.getActionAddInstrumentLayer() },
		{ Action::ReplaceLayer, s.getActionReplaceInstrumentLayer() },
		{ Action::DuplicateLayer, s.getActionDuplicateInstrumentLayer() },
		{ Action::DeleteLayer, s.getActionDeleteInstrumentLayer() },
		{ Action::EditLayer, s.getActionEditInstrumentLayer() },
		{ Action::LayerMuteToggle, s.getActionToggleLayerMute() },
		{ Action::LayerSoloToggle, s.getActionToggleLayerSolo() },
		{ Action::LayerGainIncrease, s.getActionSetLayerGain() + sPlus },
		{ Action::LayerGainDecrease, s.getActionSetLayerGain() + sMinus },
		{ Action::LayerPitchCoarseIncrease,
		  s.getPitchCoarseLabel() + ": " + s.getActionSetLayerPitch() +
			  sPlus },
		{ Action::LayerPitchCoarseDecrease,
		  s.getPitchCoarseLabel() + ": " + s.getActionSetLayerPitch() +
			  sMinus },
		{ Action::LayerPitchFineIncrease,
		  s.getPitchFineLabel() + ": " + s.getActionSetLayerPitch() + sPlus },
		{ Action::LayerPitchFineDecrease,
		  s.getPitchFineLabel() + ": " + s.getActionSetLayerPitch() +
			  sMinus },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::ComponentEditor
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testInstrumentEditorActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::InstrumentPitchCoarseIncrease,
		  s.getPitchCoarseLabel() + ": " + s.getActionSetInstrumentPitch() +
			  sPlus },
		{ Action::InstrumentPitchCoarseDecrease,
		  s.getPitchCoarseLabel() + ": " + s.getActionSetInstrumentPitch() +
			  sMinus },
		{ Action::InstrumentPitchFineIncrease,
		  s.getPitchFineLabel() + ": " + s.getActionSetInstrumentPitch() +
			  sPlus },
		{ Action::InstrumentPitchFineDecrease,
		  s.getPitchFineLabel() + ": " + s.getActionSetInstrumentPitch() +
			  sMinus },
		{ Action::InstrumentRandomPitchIncrease,
		  s.getActionSetRandomPitch() + sPlus },
		{ Action::InstrumentRandomPitchDecrease,
		  s.getActionSetRandomPitch() + sMinus },
		{ Action::InstrumentFilterToggle,
		  s.getActionToggleFilter() },
		{ Action::InstrumentFilterCutoffIncrease,
		  s.getActionSetFilterCutoff() + sPlus },
		{ Action::InstrumentFilterCutoffDecrease,
		  s.getActionSetFilterCutoff() + sMinus },
		{ Action::InstrumentFilterResonanceIncrease,
		  s.getActionSetFilterResonance() + sPlus },
		{ Action::InstrumentFilterResonanceDecrease,
		  s.getActionSetFilterResonance() + sMinus },
		{ Action::InstrumentAttackIncrease,
		  s.getActionSetAttack() + sPlus },
		{ Action::InstrumentAttackDecrease,
		  s.getActionSetAttack() + sMinus },
		{ Action::InstrumentDecayIncrease,
		  s.getActionSetDecay() + sPlus },
		{ Action::InstrumentDecayDecrease,
		  s.getActionSetDecay() + sMinus },
		{ Action::InstrumentSustainIncrease,
		  s.getActionSetSustain() + sPlus },
		{ Action::InstrumentSustainDecrease,
		  s.getActionSetSustain() + sMinus },
		{ Action::InstrumentReleaseIncrease,
		  s.getActionSetRelease() + sPlus },
		{ Action::InstrumentReleaseDecrease,
		  s.getActionSetRelease() + sMinus },
		{ Action::InstrumentGainIncrease,
		  s.getActionSetInstrumentGain() + sPlus },
		{ Action::InstrumentGainDecrease,
		  s.getActionSetInstrumentGain() + sMinus },
		{ Action::InstrumentMuteGroupIncrease,
		  s.getActionSetMuteGroup() + sPlus },
		{ Action::InstrumentMuteGroupDecrease,
		  s.getActionSetMuteGroup() + sMinus },
		{ Action::InstrumentStopNoteToggle,
		  s.getActionToggleStopNotes() },
		{ Action::InstrumentApplyVelocityToggle,
		  s.getActionToggleApplyVelocity() },
		{ Action::InstrumentMidiOutChannelIncrease,
		  s.getActionSetMidiOutChannel() + sPlus },
		{ Action::InstrumentMidiOutChannelDecrease,
		  s.getActionSetMidiOutChannel() + sMinus },
		{ Action::InstrumentMidiOutNoteIncrease,
		  s.getActionSetMidiOutNote() + sPlus },
		{ Action::InstrumentMidiOutNoteDecrease,
		  s.getActionSetMidiOutNote() + sMinus },
		{ Action::InstrumentHihatGroupIncrease,
		  s.getActionSetHihatGroup() + sPlus },
		{ Action::InstrumentHihatGroupDecrease,
		  s.getActionSetHihatGroup() + sMinus },
		{ Action::InstrumentHihatMinRangeIncrease,
		  s.getActionSetHihatMinRange() + sPlus },
		{ Action::InstrumentHihatMinRangeDecrease,
		  s.getActionSetHihatMinRange() + sMinus },
		{ Action::InstrumentHihatMaxRangeIncrease,
		  s.getActionSetHihatMaxRange() + sPlus },
		{ Action::InstrumentHihatMaxRangeDecrease,
		  s.getActionSetHihatMaxRange() + sMinus },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::InstrumentEditor
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testMainToolBarActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	const QString sPlus( " (+)" );
	const QString sMinus = QString( " (" ) + QChar( 0x2212 ) + QString( ")" );
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::EditorInputModeSelect, s.getSelectModeButton() },
		{ Action::EditorInputModeDraw, s.getDrawModeButton() },
		{ Action::PatternMode, s.getPatternMode() },
		{ Action::SongMode, s.getSongMode() },
		{ Action::RubberBandBatchModeToggle, s.getRubberBandBatchMode() },
		{ Action::IpcConnectionToggle, s.getActionToggleIpcConnection() },
		{ Action::BeatCounterBeatLengthIncrease,
		  s.getActionBeatCounterNoteLength() + sPlus },
		{ Action::BeatCounterBeatLengthDecrease,
		  s.getActionBeatCounterNoteLength() + sMinus },
		{ Action::BeatCounterTotalBeatsIncrease,
		  s.getActionBeatCounterNumberOfTaps() + sPlus },
		{ Action::BeatCounterTotalBeatsDecrease,
		  s.getActionBeatCounterNumberOfTaps() + sMinus },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::MainToolBar
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testPatternEditorRowActions() {
	___INFOLOG( "" );

	const CommonStrings s;
	auto allPatterns = [&]( const QString& sEntry ) {
		return QString( "%1: %2" )
			.arg( s.getActionEditAllPatterns() )
			.arg( sEntry );
	};
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::ClearNotesInRow, s.getActionClearAllNotesInRow() },
		{ Action::FillNotesInRowAll, s.getActionFillAllNotes() },
		{ Action::FillNotesInRowEvery2nd, s.getActionFillEverySecondNote() },
		{ Action::FillNotesInRowEvery3rd, s.getActionFillEveryThirdNote() },
		{ Action::FillNotesInRowEvery4th, s.getActionFillEveryFourthNote() },
		{ Action::FillNotesInRowEvery6th, s.getActionFillEverySixthNote() },
		{ Action::FillNotesInRowEvery8th, s.getActionFillEveryEighthNote() },
		{ Action::FillNotesInRowEvery12th, s.getActionFillEveryTwelfthNote() },
		{ Action::FillNotesInRowEvery16th,
		  s.getActionFillEverySixteenthNote() },
		{ Action::SelectNotesInRow, s.getActionSelectNotes() },
		{ Action::CutNotesInRowAllPatterns,
		  allPatterns( s.getActionCutAllNotes() ) },
		{ Action::CopyNotesInRowAllPatterns,
		  allPatterns( s.getActionCopyNotes() ) },
		{ Action::PasteNotesInRowAllPatterns,
		  allPatterns( s.getActionPasteAllNotes() ) },
		{ Action::ClearNotesInRowAllPatterns,
		  allPatterns( s.getActionClearAllNotes() ) },
		{ Action::DuplicateInstrument, s.getActionDuplicateInstrument() },
		{ Action::RenameInstrument, s.getActionRenameInstrument() },
		{ Action::DeleteInstrument, s.getActionDeleteInstrument() },
		{ Action::SelectNextInstrumentRow, s.getActionSelectRowBelow() },
		{ Action::SelectPreviousInstrumentRow, s.getActionSelectRowAbove() },
		{ Action::SelectNextPitch, s.getActionSelectPitchAbove() },
		{ Action::SelectPreviousPitch, s.getActionSelectPitchBelow() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::PatternEditor
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, s ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}

void ShortcutsTest::testPatternEditorActions() {
	___INFOLOG( "" );

	const CommonStrings strings;
	// The descriptions are the texts of the undo macros as well.
	const std::vector<std::pair<Action, QString>> expected{
		{ Action::AlignNotesToGrid, strings.getActionAlignNotesToGrid() },
		{ Action::RandomizeNoteVelocity, strings.getActionRandomizeVelocity() },
	};

	const auto pDefaults = createDefaults();
	for ( const auto& [action, sDescription] : expected ) {
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getActionInfo( action ).homeCategory ==
						 Category::PatternEditor
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, sDescription.toStdString(),
			pDefaults->describe( action, strings ).toStdString()
		);
		CPPUNIT_ASSERT_MESSAGE(
			sAction, pDefaults->getKeySequence( action ).isEmpty()
		);
	}

	___INFOLOG( "passed" );
}
