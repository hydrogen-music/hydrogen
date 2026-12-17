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
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/Preferences/Theme.h>

#include "AudioFileBrowser/AudioFileBrowser.h"
#include "HydrogenApp.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/ComponentEditor/ComponentView.h"
#include "SampleEditor/SampleEditor.h"
#include "Skin.h"
#include "Widgets/InlineEdit.h"
#include "Widgets/Rotary.h"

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

std::shared_ptr<InstrumentComponent> component( int nComponent )
{
	auto pComponents = instrument( 0 )->getComponents();
	CPPUNIT_ASSERT( nComponent >= 0 &&
					nComponent < static_cast<int>( pComponents->size() ) );
	return pComponents->at( nComponent );
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

/** Checks that @a nIndex steps are done and the text of the last one
 * starts with @a sText. Undo texts add the edited element. */
void checkUndoStep( int nIndex, const QString& sText )
{
	auto pStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( nIndex, pStack->index() );
	const auto sStep = pStack->text( nIndex - 1 );
	CPPUNIT_ASSERT_MESSAGE(
		sStep.toStdString(), sStep.startsWith( sText )
	);
}

/** Closes the step that consecutive edits of the same property are merged
 * into, as undo and redo do. */
void endUndoContext()
{
	helper()->getHydrogenApp()->endUndoContext();
	helper()->waitForEvents();
}

std::shared_ptr<InstrumentLayer> layer( int nComponent, int nLayer )
{
	auto pLayer = component( nComponent )->getLayer( nLayer );
	CPPUNIT_ASSERT( pLayer != nullptr );
	return pLayer;
}

int layerCount( int nComponent )
{
	return static_cast<int>( component( nComponent )->getLayers().size() );
}

Rotary* rotary( int nComponent, const QString& sName )
{
	// Rotary lacks Q_OBJECT, which findChild<Rotary*> requires.
	auto pRotary = dynamic_cast<Rotary*>(
		view( nComponent )->findChild<QWidget*>( sName ) );
	CPPUNIT_ASSERT_MESSAGE( sName.toStdString(), pRotary != nullptr );
	return pRotary;
}

/** Instrument 0 with two components, the second one being current with its
 * layer @a nLayer selected. */
void selectLayer( int nLayer )
{
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	view( 1 )->setSelectedLayer( nLayer );
	CPPUNIT_ASSERT_EQUAL( nLayer, view( 1 )->getSelectedLayer() );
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

void GuiShortcutsComponentEditorTest::testToggleComponentLayers()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	view( 1 )->expand();
	view( 0 )->expand();

	helper()->trigger( Action::ToggleComponentLayers );
	CPPUNIT_ASSERT( !view( 1 )->getIsExpanded() );
	CPPUNIT_ASSERT( view( 0 )->getIsExpanded() );
	helper()->trigger( Action::ToggleComponentLayers );
	CPPUNIT_ASSERT( view( 1 )->getIsExpanded() );

	auto pButton = view( 1 )->findChild<QPushButton*>( "ShowLayersBtn" );
	CPPUNIT_ASSERT( pButton != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getActionShowHideLayers().toStdString(),
		pButton->toolTip().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testRenameComponent()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	const auto sOldName = component( 1 )->getName();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::RenameComponent );
	auto pEdit = view( 1 )->findChild<InlineEdit*>();
	CPPUNIT_ASSERT( pEdit != nullptr );
	CPPUNIT_ASSERT( pEdit->isVisible() );
	CPPUNIT_ASSERT_EQUAL( sOldName.toStdString(), pEdit->text().toStdString() );
	pEdit->setText( "GuiShortcutsComponentEditorTest" );
	QTest::keyClick( pEdit, Qt::Key_Return );
	helper()->waitForEvents();

	CPPUNIT_ASSERT( !pEdit->isVisible() );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "GuiShortcutsComponentEditorTest" ),
		component( 1 )->getName().toStdString()
	);
	CPPUNIT_ASSERT( component( 0 )->getName() != component( 1 )->getName() );
	checkUndoStep( 1, commonStrings().getActionRenameComponent() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testDuplicateAndDeleteComponent()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 3 );
	editor()->setCurrentComponent( 1 );
	const auto sName = component( 1 )->getName();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::DuplicateComponent );
	CPPUNIT_ASSERT_EQUAL( 4, static_cast<int>(
		instrument( 0 )->getComponents()->size() ) );
	CPPUNIT_ASSERT_EQUAL(
		Filesystem::appendNumberOrIncrement( sName ).toStdString(),
		component( 3 )->getName().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->index() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	const auto pBeforeDelete = helper()->snapshotSong();
	editor()->setCurrentComponent( 1 );
	helper()->trigger( Action::DeleteComponent );
	CPPUNIT_ASSERT_EQUAL( 3, static_cast<int>(
		instrument( 0 )->getComponents()->size() ) );
	CPPUNIT_ASSERT( component( 1 )->getName() != sName );
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->index() );
	helper()->getUndoStack()->undo();
	helper()->waitForEvents();
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBeforeDelete, "after undoing delete"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testDeleteLastComponent()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT_EQUAL( 1, viewCount() );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::DeleteComponent );

	CPPUNIT_ASSERT_EQUAL( 1, viewCount() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after deleting the last one"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testMuteAndSolo()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	CPPUNIT_ASSERT( !component( 1 )->getIsMuted() );
	CPPUNIT_ASSERT( !component( 1 )->getIsSoloed() );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::ComponentMuteToggle );
	CPPUNIT_ASSERT( component( 1 )->getIsMuted() );
	CPPUNIT_ASSERT( !component( 0 )->getIsMuted() );
	checkUndoStep( 1, commonStrings().getActionToggleComponentMute() );

	helper()->trigger( Action::ComponentSoloToggle );
	CPPUNIT_ASSERT( component( 1 )->getIsSoloed() );
	CPPUNIT_ASSERT( !component( 0 )->getIsSoloed() );
	checkUndoStep( 2, commonStrings().getActionToggleComponentSolo() );

	// Again on the same property is another step.
	helper()->trigger( Action::ComponentMuteToggle );
	CPPUNIT_ASSERT( !component( 1 )->getIsMuted() );
	CPPUNIT_ASSERT_EQUAL( 3, helper()->getUndoStack()->index() );

	helper()->checkUndoRedo( 3, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testComponentGain()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	auto pRotary = dynamic_cast<Rotary*>(
		view( 1 )->findChild<QWidget*>( "ComponentGainRotary" ) );
	CPPUNIT_ASSERT( pRotary != nullptr );
	const float fStep = pRotary->getKeyboardStep();
	CPPUNIT_ASSERT( fStep > 0 );
	const float fGain = component( 1 )->getGain();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::ComponentGainIncrease );
	helper()->trigger( Action::ComponentGainIncrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fGain + 2 * fStep, component( 1 )->getGain(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fGain, component( 0 )->getGain(), 1e-6 );
	helper()->trigger( Action::ComponentGainDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fGain + fStep, component( 1 )->getGain(), 1e-4 );
	// Consecutive presses are a single step, closed as undo would do it.
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetComponentGain() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// Another property or component starts a new step.
	helper()->trigger( Action::ComponentGainIncrease );
	helper()->trigger( Action::CycleSampleSelection );
	helper()->trigger( Action::ComponentGainIncrease );
	editor()->setCurrentComponent( 0 );
	helper()->trigger( Action::ComponentGainIncrease );
	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 5, helper()->getUndoStack()->index() );

	// Clamped to the range of the rotary.
	editor()->setCurrentComponent( 1 );
	for ( int ii = 0; ii < 200; ++ii ) {
		helper()->trigger( Action::ComponentGainIncrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		pRotary->getMax(), component( 1 )->getGain(), 1e-4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testCycleSampleSelection()
{
	___INFOLOG( "" );
	using Selection = InstrumentComponent::Selection;
	selectInstrumentWithComponents( 2 );
	editor()->setCurrentComponent( 1 );
	CPPUNIT_ASSERT( component( 1 )->getSelection() == Selection::Velocity );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::CycleSampleSelection );
	CPPUNIT_ASSERT( component( 1 )->getSelection() == Selection::RoundRobin );
	CPPUNIT_ASSERT( component( 0 )->getSelection() == Selection::Velocity );
	helper()->trigger( Action::CycleSampleSelection );
	CPPUNIT_ASSERT( component( 1 )->getSelection() == Selection::Random );
	// Consecutive presses are a single step, closed as undo would do it.
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetSampleSelection() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	helper()->trigger( Action::CycleSampleSelection );
	CPPUNIT_ASSERT( component( 1 )->getSelection() == Selection::Velocity );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testAddAndReplaceLayer()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action : { Action::AddLayer, Action::ReplaceLayer } ) {
		helper()->expectCanceled<AudioFileBrowser>();
		helper()->trigger( action );
		helper()->checkDialogs( true );
	}

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after canceling"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testDuplicateAndDeleteLayer()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	const int nLayers = layerCount( 1 );
	const auto sSample = layer( 1, 1 )->getSample()->getFilePath();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::DuplicateLayer );
	CPPUNIT_ASSERT_EQUAL( nLayers + 1, layerCount( 1 ) );
	CPPUNIT_ASSERT_EQUAL( nLayers, layerCount( 0 ) );
	CPPUNIT_ASSERT_EQUAL( 2, view( 1 )->getSelectedLayer() );
	CPPUNIT_ASSERT_EQUAL(
		sSample.toStdString(),
		layer( 1, 2 )->getSample()->getFilePath().toStdString()
	);
	checkUndoStep( 1, commonStrings().getActionDuplicateInstrumentLayer() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	const auto pBeforeDelete = helper()->snapshotSong();
	view( 1 )->setSelectedLayer( 0 );
	const auto sSecond = layer( 1, 1 )->getSample()->getFilePath();
	helper()->trigger( Action::DeleteLayer );
	CPPUNIT_ASSERT_EQUAL( nLayers, layerCount( 1 ) );
	CPPUNIT_ASSERT_EQUAL(
		sSecond.toStdString(),
		layer( 1, 0 )->getSample()->getFilePath().toStdString()
	);
	checkUndoStep( 2, commonStrings().getActionDeleteInstrumentLayer() );
	helper()->getUndoStack()->undo();
	helper()->waitForEvents();
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBeforeDelete, "after undoing delete"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testEditLayer()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<SampleEditor>();
	helper()->trigger( Action::EditLayer );
	helper()->checkDialogs( true );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after canceling"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testLayerMuteAndSolo()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	CPPUNIT_ASSERT( !layer( 1, 1 )->getIsMuted() );
	CPPUNIT_ASSERT( !layer( 1, 1 )->getIsSoloed() );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::LayerMuteToggle );
	CPPUNIT_ASSERT( layer( 1, 1 )->getIsMuted() );
	CPPUNIT_ASSERT( !layer( 1, 0 )->getIsMuted() );
	CPPUNIT_ASSERT( !layer( 0, 1 )->getIsMuted() );
	checkUndoStep( 1, commonStrings().getActionToggleLayerMute() );

	helper()->trigger( Action::LayerSoloToggle );
	CPPUNIT_ASSERT( layer( 1, 1 )->getIsSoloed() );
	CPPUNIT_ASSERT( !layer( 1, 0 )->getIsSoloed() );
	CPPUNIT_ASSERT( !layer( 0, 1 )->getIsSoloed() );
	checkUndoStep( 2, commonStrings().getActionToggleLayerSolo() );

	// Again on the same property is another step.
	helper()->trigger( Action::LayerMuteToggle );
	CPPUNIT_ASSERT( !layer( 1, 1 )->getIsMuted() );
	CPPUNIT_ASSERT_EQUAL( 3, helper()->getUndoStack()->index() );

	helper()->checkUndoRedo( 3, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testLayerGain()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	auto pRotary = rotary( 1, "LayerGainRotary" );
	const float fStep = pRotary->getKeyboardStep();
	CPPUNIT_ASSERT( fStep > 0 );
	const float fGain = layer( 1, 1 )->getGain();
	const float fOtherGain = layer( 1, 0 )->getGain();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::LayerGainIncrease );
	helper()->trigger( Action::LayerGainIncrease );
	helper()->trigger( Action::LayerGainDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fGain + fStep, layer( 1, 1 )->getGain(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fOtherGain, layer( 1, 0 )->getGain(), 1e-6 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fGain, layer( 0, 1 )->getGain(), 1e-6 );
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetLayerGain() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// Another layer starts a new step.
	helper()->trigger( Action::LayerGainIncrease );
	view( 1 )->setSelectedLayer( 0 );
	helper()->trigger( Action::LayerGainIncrease );
	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 3, helper()->getUndoStack()->index() );

	// Clamped to the range of the rotary.
	for ( int ii = 0; ii < 200; ++ii ) {
		helper()->trigger( Action::LayerGainDecrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		pRotary->getMin(), layer( 1, 0 )->getGain(), 1e-4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testLayerPitch()
{
	___INFOLOG( "" );
	selectLayer( 1 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, layer( 1, 1 )->getPitchOffset(), 1e-6 );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::LayerPitchCoarseIncrease );
	helper()->trigger( Action::LayerPitchCoarseIncrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 2.0, layer( 1, 1 )->getPitchOffset(), 1e-4 );
	helper()->trigger( Action::LayerPitchFineDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		1.99, layer( 1, 1 )->getPitchOffset(), 1e-4 );
	helper()->trigger( Action::LayerPitchCoarseDecrease );
	helper()->trigger( Action::LayerPitchFineIncrease );
	helper()->trigger( Action::LayerPitchFineIncrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		1.01, layer( 1, 1 )->getPitchOffset(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, layer( 1, 0 )->getPitchOffset(), 1e-6 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, layer( 0, 1 )->getPitchOffset(), 1e-6 );

	// Coarse and fine both change the pitch: a single step.
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetLayerPitch() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// Clamped to the pitch range.
	for ( int ii = 0; ii < 100; ++ii ) {
		helper()->trigger( Action::LayerPitchCoarseIncrease );
		helper()->trigger( Action::LayerPitchFineIncrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL( Instrument::fPitchOffsetMaximum,
								  layer( 1, 1 )->getPitchOffset(), 1e-4 );
	for ( int ii = 0; ii < 100; ++ii ) {
		helper()->trigger( Action::LayerPitchCoarseDecrease );
		helper()->trigger( Action::LayerPitchFineDecrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL( Instrument::fPitchOffsetMinimum,
								  layer( 1, 1 )->getPitchOffset(), 1e-4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testLayerPitchAndGainOfLayer()
{
	___INFOLOG( "" );
	selectInstrumentWithComponents( 2 );
	collapseAll();
	selectInstrument( 4 );
	const float fOtherPitch = layer( 0, 2 )->getPitchOffset();
	const float fOtherGain = layer( 1, 0 )->getGain();
	const auto pBefore = helper()->snapshotSong();

	helper()->expectInputs( { "0", "1", "2", "3.5" } );
	helper()->trigger( Action::LayerPitch );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		0, HydrogenApp::pEngine()->getSelectedInstrumentNumber()
	);
	checkCurrent( 1 );
	CPPUNIT_ASSERT( view( 1 )->getIsExpanded() );
	CPPUNIT_ASSERT_EQUAL( 2, view( 1 )->getSelectedLayer() );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 3.5, layer( 1, 2 )->getPitchOffset(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		3.5,
		std::round( rotary( 1, "LayerPitchCoarseRotary" )->getValue() ) +
			rotary( 1, "LayerPitchFineRotary" )->getValue() / 100.0,
		1e-4
	);

	helper()->expectInputs( { "0", "1", "2", "-2.25" } );
	helper()->trigger( Action::LayerPitch );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		-2.25, layer( 1, 2 )->getPitchOffset(), 1e-4
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fOtherPitch, layer( 0, 2 )->getPitchOffset(), 1e-6
	);
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetLayerPitch() );

	helper()->expectInputs( { "0", "1", "2", "2.5" } );
	helper()->trigger( Action::LayerGain );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 2.5, layer( 1, 2 )->getGain(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		2.5, rotary( 1, "LayerGainRotary" )->getValue(), 1e-4
	);
	helper()->expectInputs( { "0", "1", "2", "4" } );
	helper()->trigger( Action::LayerGain );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 4.0, layer( 1, 2 )->getGain(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fOtherGain, layer( 1, 0 )->getGain(), 1e-6 );
	endUndoContext();
	checkUndoStep( 2, commonStrings().getActionSetLayerGain() );
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );

	// The rotary shows the gain of the layer asked for, so the value shown
	// for the previous layer is set as well. A collapsed view is expanded.
	CPPUNIT_ASSERT( std::abs( fOtherGain - 4.0 ) > 1e-4 );
	view( 1 )->collapse();
	helper()->expectInputs( { "0", "1", "0", "4" } );
	helper()->trigger( Action::LayerGain );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( view( 1 )->getIsExpanded() );
	CPPUNIT_ASSERT_EQUAL( 0, view( 1 )->getSelectedLayer() );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 4.0, layer( 1, 0 )->getGain(), 1e-4 );

	// Out of range of the rotaries: the MIDI maximum and beyond the pitch
	// range.
	helper()->expectInputs( { "0", "1", "2", "127" } );
	helper()->trigger( Action::LayerGain );
	helper()->expectInputs( { "0", "1", "2", "-25" } );
	helper()->trigger( Action::LayerPitch );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 4.0, layer( 1, 2 )->getGain(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		-2.25, layer( 1, 2 )->getPitchOffset(), 1e-4
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsComponentEditorTest::testLayerActionsWithoutLayer()
{
	___INFOLOG( "" );
	replaceInstrument( 0, []( std::shared_ptr<Instrument> pInstrument ) {
		pInstrument->addComponent(
			std::make_shared<InstrumentComponent>( "Empty" ) );
	} );
	selectInstrument( 0 );
	CPPUNIT_ASSERT_EQUAL( 2, viewCount() );
	editor()->setCurrentComponent( 1 );
	CPPUNIT_ASSERT_EQUAL( 0, layerCount( 1 ) );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::ReplaceLayer, Action::DuplicateLayer, Action::DeleteLayer,
			Action::EditLayer, Action::LayerMuteToggle,
			Action::LayerSoloToggle, Action::LayerGainIncrease,
			Action::LayerGainDecrease, Action::LayerPitchCoarseIncrease,
			Action::LayerPitchCoarseDecrease, Action::LayerPitchFineIncrease,
			Action::LayerPitchFineDecrease } ) {
		helper()->trigger( action );
		// No dialog is expected.
		helper()->checkDialogs( true );
	}

	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after triggering"
	);

	// Adding a layer still opens the file browser.
	helper()->expectCanceled<AudioFileBrowser>();
	helper()->trigger( Action::AddLayer );
	helper()->checkDialogs( true );
	___INFOLOG( "passed" );
}
