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

#include "GuiShortcutsComponentEditorTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/Preferences/Theme.h>

#include "HydrogenApp.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/ComponentEditor/ComponentView.h"
#include "Skin.h"

#include <QTest>
#include <QUndoStack>

#include <functional>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

ComponentEditor* editor()
{
	auto pEditor = helper()->getHydrogenApp()->getComponentEditor();
	CPPUNIT_ASSERT( pEditor != nullptr );
	return pEditor;
}

ComponentView* view( int nComponent )
{
	const auto& views = editor()->getComponentViews();
	CPPUNIT_ASSERT( nComponent >= 0 &&
					nComponent < static_cast<int>( views.size() ) );
	return views[ nComponent ];
}

int viewCount()
{
	return static_cast<int>( editor()->getComponentViews().size() );
}

std::shared_ptr<Instrument> instrument( int nInstrument )
{
	auto pInstrument =
		helper()->getSong()->getDrumkit()->getInstruments()->get( nInstrument );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument;
}

void selectInstrument( int nInstrument )
{
	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		nInstrument, Event::Trigger::Default
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		nInstrument, HydrogenApp::pEngine()->getSelectedInstrumentNumber()
	);
}

/** Replaces instrument @a nInstrument by a copy changed by @a change. This
 * is what the editing actions of the component editor do. */
void replaceInstrument(
	int nInstrument,
	const std::function<void( std::shared_ptr<Instrument> )>& change
)
{
	auto pOld = instrument( nInstrument );
	auto pNew = std::make_shared<Instrument>( pOld );
	change( pNew );
	CPPUNIT_ASSERT(
		HydrogenApp::pEngine()->getCoreActionController()->replaceInstrument(
			pNew, pOld
		)
	);
	helper()->waitForEvents();
}

/** Instrument 0 with @a nComponents copies of its component, which has
 * several layers. */
void selectInstrumentWithComponents( int nComponents )
{
	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		const auto pFirst = pInstrument->getComponents()->at( 0 );
		for ( int ii = 1; ii < nComponents; ++ii ) {
			auto pCopy = std::make_shared<InstrumentComponent>( pFirst );
			pCopy->setName( QString( "Component %1" ).arg( ii ) );
			pInstrument->addComponent( pCopy );
		}
	} );
	selectInstrument( 0 );
	CPPUNIT_ASSERT_EQUAL( nComponents, viewCount() );
	CPPUNIT_ASSERT( view( 0 )->getComponent()->getLayers().size() >= 3 );
}

void checkCurrent( int nComponent )
{
	CPPUNIT_ASSERT_EQUAL( nComponent, editor()->getCurrentComponent() );
	CPPUNIT_ASSERT( editor()->getCurrentView() == view( nComponent ) );
	for ( int ii = 0; ii < viewCount(); ++ii ) {
		CPPUNIT_ASSERT_EQUAL( ii == nComponent, view( ii )->getIsCurrent() );
	}
}

void collapseAll()
{
	for ( int ii = 0; ii < viewCount(); ++ii ) {
		view( ii )->collapse();
	}
}
}  // namespace

void GuiShortcutsComponentEditorTest::setUp()
{
	GuiTestFixture::setUp();
	selectInstrument( 0 );
}

void GuiShortcutsComponentEditorTest::testFirstComponentIsCurrent()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	checkCurrent( 0 );
	// The highlight is a frame in the highlight color of the theme.
	const auto sHighlight =
		Skin::toQColor(
			HydrogenApp::pPreferences()->getColorTheme()->m_highlightColor
		)
			.name();
	CPPUNIT_ASSERT( view( 0 )->styleSheet().contains( sHighlight ) );
	CPPUNIT_ASSERT( !view( 1 )->styleSheet().contains( sHighlight ) );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testSelectNextAndPreviousComponent()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	collapseAll();
	view( 0 )->expand();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::SelectNextComponent );
	checkCurrent( 1 );
	CPPUNIT_ASSERT( view( 1 )->getIsExpanded() );
	CPPUNIT_ASSERT( view( 0 )->getIsExpanded() );
	CPPUNIT_ASSERT( !view( 2 )->getIsExpanded() );

	view( 1 )->collapse();
	helper()->trigger( Action::SelectNextComponent );
	helper()->trigger( Action::SelectNextComponent );
	checkCurrent( 2 );
	CPPUNIT_ASSERT( view( 2 )->getIsExpanded() );
	CPPUNIT_ASSERT( !view( 1 )->getIsExpanded() );

	helper()->trigger( Action::SelectPreviousComponent );
	checkCurrent( 1 );
	CPPUNIT_ASSERT( view( 1 )->getIsExpanded() );
	helper()->trigger( Action::SelectPreviousComponent );
	helper()->trigger( Action::SelectPreviousComponent );
	checkCurrent( 0 );

	// Selecting is no change of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after navigating"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testClickMakesComponentCurrent()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	collapseAll();
	checkCurrent( 0 );

	// Anywhere in the view, its children included.
	QTest::mouseClick( view( 2 ), Qt::LeftButton );
	helper()->waitForEvents();
	checkCurrent( 2 );

	auto pChild = view( 1 )->findChild<QWidget*>( "HeaderWidget" );
	CPPUNIT_ASSERT( pChild != nullptr );
	QTest::mouseClick( pChild, Qt::LeftButton, Qt::NoModifier, QPoint( 5, 5 ) );
	helper()->waitForEvents();
	checkCurrent( 1 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testSelectNextAndPreviousLayer()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	const int nLast =
		static_cast<int>( view( 1 )->getComponent()->getLayers().size() ) - 1;
	editor()->setCurrentComponent( 1 );
	view( 0 )->setSelectedLayer( 0 );
	view( 1 )->setSelectedLayer( 0 );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::SelectNextLayer );
	CPPUNIT_ASSERT_EQUAL( 1, view( 1 )->getSelectedLayer() );
	CPPUNIT_ASSERT_EQUAL( 0, view( 0 )->getSelectedLayer() );
	helper()->trigger( Action::SelectNextLayer );
	CPPUNIT_ASSERT_EQUAL( 2, view( 1 )->getSelectedLayer() );
	helper()->trigger( Action::SelectPreviousLayer );
	CPPUNIT_ASSERT_EQUAL( 1, view( 1 )->getSelectedLayer() );
	helper()->trigger( Action::SelectPreviousLayer );
	helper()->trigger( Action::SelectPreviousLayer );
	CPPUNIT_ASSERT_EQUAL( 0, view( 1 )->getSelectedLayer() );

	view( 1 )->setSelectedLayer( nLast );
	helper()->trigger( Action::SelectNextLayer );
	CPPUNIT_ASSERT_EQUAL( nLast, view( 1 )->getSelectedLayer() );
	CPPUNIT_ASSERT_EQUAL( 0, view( 0 )->getSelectedLayer() );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after navigating"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testCurrentComponentKeptWhileEditing()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	editor()->setCurrentComponent( 2 );
	checkCurrent( 2 );

	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->getComponents()->at( 2 )->setName( "Renamed" );
	} );
	checkCurrent( 2 );

	// Adding a component keeps it as well.
	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->addComponent( std::make_shared<InstrumentComponent>(
			pInstrument->getComponents()->at( 0 )
		) );
	} );
	CPPUNIT_ASSERT_EQUAL( 4, viewCount() );
	checkCurrent( 2 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testCurrentComponentReset()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	editor()->setCurrentComponent( 2 );

	selectInstrument( 1 );
	CPPUNIT_ASSERT_EQUAL( 1, viewCount() );
	checkCurrent( 0 );
	selectInstrument( 0 );
	checkCurrent( 0 );

	editor()->setCurrentComponent( 1 );
	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->removeComponent( 1 );
	} );
	CPPUNIT_ASSERT_EQUAL( 2, viewCount() );
	checkCurrent( 0 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testInstrumentWithoutComponents()
{
	___INFOLOG( "" );
	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->addComponent( std::make_shared<InstrumentComponent>() );
		pInstrument->removeComponent( 0 );
	} );
	selectInstrument( 0 );
	CPPUNIT_ASSERT_EQUAL( 1, viewCount() );
	CPPUNIT_ASSERT( view( 0 )->getComponent()->getLayers().empty() );

	// A component without layers.
	const int nSelectedLayer = view( 0 )->getSelectedLayer();
	for ( const auto action :
		  { Action::SelectNextLayer, Action::SelectPreviousLayer,
			Action::SelectNextComponent, Action::SelectPreviousComponent } ) {
		helper()->trigger( action );
	}
	CPPUNIT_ASSERT_EQUAL( nSelectedLayer, view( 0 )->getSelectedLayer() );
	checkCurrent( 0 );

	// No component at all.
	replaceInstrument( 0, [&]( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->removeComponent( 0 );
	} );
	CPPUNIT_ASSERT_EQUAL( 0, viewCount() );
	for ( const auto action :
		  { Action::SelectNextLayer, Action::SelectPreviousLayer,
			Action::SelectNextComponent, Action::SelectPreviousComponent } ) {
		helper()->trigger( action );
	}
	CPPUNIT_ASSERT_EQUAL( -1, editor()->getCurrentComponent() );
	CPPUNIT_ASSERT( editor()->getCurrentView() == nullptr );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}
