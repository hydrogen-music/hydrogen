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

#ifndef H2C_SHORTCUTS_TEST_H
#define H2C_SHORTCUTS_TEST_H

#include <cppunit/extensions/HelperMacros.h>

/**
 * Pins the headless contract of Shortcuts: default creation is driven
 * by injected Undo/Redo sequences (the GUI resolves them via
 * QKeySequence::keyBindings(), which requires a QGuiApplication),
 * malformed rows are skipped without suppressing the remaining ones,
 * and a configuration without usable shortcuts defers to the
 * defaults instead of silently leaving the user without any.
 */
class ShortcutsTest : public CppUnit::TestFixture {
	CPPUNIT_TEST_SUITE( ShortcutsTest );
	CPPUNIT_TEST( testCreateDefaultShortcutsUsesInjectedSequences );
	CPPUNIT_TEST( testLoadFromSkipsMalformedRows );
	CPPUNIT_TEST( testLoadFromSkipsUnknownActions );
	CPPUNIT_TEST( testLoadFromGarbageOnlyFallsBackToDefaults );
	CPPUNIT_TEST( testLoadFromDefersDefaultsWhenNodeMissing );
	CPPUNIT_TEST( testSaveToLoadFromRoundTrip );
	CPPUNIT_TEST( testEveryActionRoundTrips );
	CPPUNIT_TEST( testDefaultsRoundTrip );
	CPPUNIT_TEST( testDefaultBindingsAreUnique );
	CPPUNIT_TEST( testActionIdsAreUnique );
	CPPUNIT_TEST( testEveryActionHasInfo );
	CPPUNIT_TEST( testCategoriesFollowActionBlocks );
	CPPUNIT_TEST( testDescriptionKinds );
	CPPUNIT_TEST( testLegacyDescriptionsAreTranslated );
	CPPUNIT_TEST( testEveryActionIsDescribed );
	CPPUNIT_TEST( testDescriptionsAreUnique );
	CPPUNIT_TEST( testDescribeUnknownAction );
	CPPUNIT_TEST( testCommandNoArgsMoved );
	CPPUNIT_TEST( testCommandArgsMoved );
	CPPUNIT_TEST( testExtraCategories );
	CPPUNIT_TEST( testCategoryLabels );
	CPPUNIT_TEST( testEditorCategoriesHaveNoDefaults );
	CPPUNIT_TEST( testMainMenuGapActions );
	CPPUNIT_TEST( testPatternEditorActions );
	CPPUNIT_TEST( testPatternEditorRowActions );
	CPPUNIT_TEST( testSongEditorPatternListActions );
	CPPUNIT_TEST( testSongEditorPlaybackTrackActions );
	CPPUNIT_TEST( testSongEditorPanelActions );
	CPPUNIT_TEST( testPatternEditorPanelActions );
	CPPUNIT_TEST( testMixerStripActions );
	CPPUNIT_TEST( testMixerMasterActions );
	CPPUNIT_TEST( testSoundLibraryNavigationActions );
	CPPUNIT_TEST( testSoundLibraryMenuActions );
	CPPUNIT_TEST( testSampleEditorActions );
	CPPUNIT_TEST( testComponentEditorActions );
	CPPUNIT_TEST( testInstrumentEditorActions );
	CPPUNIT_TEST( testMainToolBarActions );
	CPPUNIT_TEST_SUITE_END();

public:
	void testCreateDefaultShortcutsUsesInjectedSequences();
	void testLoadFromSkipsMalformedRows();
	void testLoadFromSkipsUnknownActions();
	void testLoadFromGarbageOnlyFallsBackToDefaults();
	void testLoadFromDefersDefaultsWhenNodeMissing();
	void testSaveToLoadFromRoundTrip();
	void testEveryActionRoundTrips();
	void testDefaultsRoundTrip();
	/** A key sequence triggering several actions by default can not do
	 * what the user expects for all of them. */
	void testDefaultBindingsAreUnique();
	/** Two actions sharing an ID would be stored and dispatched as one. */
	void testActionIdsAreUnique();
	/** Every action can be bound in Preferences > Shortcuts. */
	void testEveryActionHasInfo();
	/** Dispatch relies on the category, which follows from the block of
	 * 100 IDs an action belongs to. */
	void testCategoriesFollowActionBlocks();
	void testDescriptionKinds();
	void testLegacyDescriptionsAreTranslated();
	void testEveryActionIsDescribed();
	/** Catches ambiguous composed descriptions. */
	void testDescriptionsAreUnique();
	void testDescribeUnknownAction();
	/** Phase 10b: every former `CommandNoArgs` action has the home of its
	 * GUI element. */
	void testCommandNoArgsMoved();
	void testCommandArgsMoved();
	void testExtraCategories();
	void testCategoryLabels();
	/** The defaults are meant to be unique throughout Hydrogen and the
	 * plain keys are taken by the virtual keyboard. Editor actions are
	 * bound by the user. */
	void testEditorCategoriesHaveNoDefaults();
	/** Main menu entries which had no action (proposal 0007, Phase 1). */
	void testMainMenuGapActions();
	/** Note grid actions of the pattern editor (proposal 0007, Phase 2). */
	void testPatternEditorActions();
	/** Entries of the popup menus of the pattern editor sidebars. */
	void testPatternEditorRowActions();
	/** Entries of the popup menu of the song editor pattern list and
	 * navigation through its rows. */
	void testSongEditorPatternListActions();
	void testSongEditorPlaybackTrackActions();
	/** Buttons of the song editor panel without argument. */
	void testSongEditorPanelActions();
	/** Tool bar of the pattern editor panel. */
	void testPatternEditorPanelActions();
	/** Strip of the selected instrument in the mixer. */
	void testMixerStripActions();
	/** Master strip and buttons of the mixer. */
	void testMixerMasterActions();
	/** Navigation in the trees of the sound library. */
	void testSoundLibraryNavigationActions();
	/** Entries of the context menus of the sound library. */
	void testSoundLibraryMenuActions();
	void testSampleEditorActions();
	void testComponentEditorActions();
	void testInstrumentEditorActions();
	/** Buttons of the main toolbar and the BeatCounter. */
	void testMainToolBarActions();
};

#endif
