/*
 * Hydrogen
 * Copyright(c) 2002-2020 by the Hydrogen Team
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

#ifndef H2C_EDITOR_BASE_H
#define H2C_EDITOR_BASE_H

#include "EditorDefs.h"
#include "../HydrogenApp.h"
#include "../Selection.h"

#include <core/Basics/GridPoint.h>

#include <memory>

#include <QtGui>
#include <QtWidgets>

namespace H2Core {
	class Pattern;
}

namespace Editor {

/** Base Editor
*
* The Base class is an abstract base class for functionality common to all our
* Editors (#DrumPatternEditor, #PianoRollEditor, #NotePropertiesRuler,
* #SongEditor, #AutomationPathView, #TargetWaveDisplay).
*
* This covers common elements such as
* - Keyboard arrow movement (plus modifiers)
* - Selection via keyboard and mouse
* - Highlighting of selected elements
* - Hovering of elements via keyboard and mouse as well as a shared cursor
*   margins.
* - Mouse and keyboard based moving of selected elements
* - Left-click moving of single elements (selected or not) [select mode]
* - Left-click drawing of elements [draw mode]
* - Left-click editing of elements [edit mode]
* - Right-click popup menu (if applicable)
* - Right-click drawing of elements.
*
* \ingroup docGUI */
template<class Elem>
class Base : public SelectionWidget<Elem>, public QWidget
{
	public:

		Base( QWidget* pParent )
			: QWidget( pParent )
			, m_pPopupMenu( new QMenu( this ) )
			, m_nActiveWidth( width() )
			, m_bCopyNotMove( false )
			, m_nEditorHeight( height() )
			, m_nEditorWidth( width() )
			, m_bEntered( false )
			, m_instance( Instance::None )
			, m_selection( this )
			, m_type( Type::Grid )
			, m_update( Update::Background )
		{
			qreal pixelRatio = devicePixelRatio();
			m_pBackgroundPixmap = new QPixmap( m_nEditorWidth * pixelRatio,
											   m_nEditorHeight * pixelRatio );
			m_pContentPixmap = new QPixmap( m_nEditorWidth * pixelRatio,
											m_nEditorHeight * pixelRatio );
			m_pBackgroundPixmap->setDevicePixelRatio( pixelRatio );
			m_pContentPixmap->setDevicePixelRatio( pixelRatio );
		}
		virtual ~Base() {
			if ( m_pContentPixmap != nullptr ) {
				delete m_pContentPixmap;
			}
			if ( m_pBackgroundPixmap != nullptr ) {
				delete m_pBackgroundPixmap;
			}
		}

		////////////////////////////////////////////////////////////////////////
		// Mandatory interface to implement by the child editor.

		/** Performs (some) @a action on all elements determined by @a ev. */
		virtual void handleElements( QInputEvent* ev, Editor::Action action ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void deleteElements( std::vector<Elem> ) {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** @name Conversion between screen position, grid position, and element
		 * position. How a grid position/point is defined, is up to the
		 * particular implementation of editor.
		 @{ */

		/**
		 * The NotePropertiesRuler also allows to interact with hovered note not
		 * part of the current row (its actual elements). When determining which
		 * elements are hovered in there, it is key to exclude the previously
		 * hovered ones using @a bIncludeHovered. Else we end up rendering
		 * elements already deleted.*/
		virtual std::vector<Elem> getElementsAtPoint(
			const QPoint& point,
			Editor::InputSource inputSource,
			int nCursorMargin,
			bool bIncludeHovered,
			std::shared_ptr<H2Core::Pattern> pPattern = nullptr
		) override
		{
			___ERRORLOG( "To be implemented by parent" );
			return std::vector<Elem>();
		}
		/** Retrieve the position a particular element is located at. */
		virtual QPoint elementToPoint( Elem elem ) const {
			___ERRORLOG( "To be implemented by parent" );
			return QPoint();
		}
		/** Converts a pixel-based event point into a point on the editor's
		 * grid. If @a bHonorQuantization is set to false, the current
		 * quantization is disregarded and the resulting grid point will be
		 * determined on the smallest resolution possible. */
		virtual H2Core::GridPoint pointToGridPoint( const QPoint& point,
													bool bHonorQuantization ) const {
			___ERRORLOG( "To be implemented by parent" );
			return H2Core::GridPoint( -1, -1 );
		}
		/** Converts a point on the editor's grid into a pixel-based point. */
		virtual QPoint gridPointToPoint( const H2Core::GridPoint& gridPoint ) const {
			___ERRORLOG( "To be implemented by parent" );
			return QPoint();
		}
		//! Quantise the selection move offset to the sequence grid
		virtual H2Core::GridPoint movingGridOffset() const {
			___ERRORLOG( "To be implemented by parent" );
			return H2Core::GridPoint( -1, -1 );
		}
		/** @} */

		/** Serialize and copy all currently selected elements. */
		virtual void copy() {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Deserialize and add all copied elements. */
		virtual void paste() {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** Select all elements accessible in the editor. */
		virtual void selectAll() {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** Scroll the keyboard cursor into view. */
		virtual void ensureCursorIsVisible() {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Since the cursor might be shared amongst various components of the
		 * editor, we do not store it in here. */
 		virtual H2Core::GridPoint getCursorPosition() const {
			___ERRORLOG( "To be implemented by parent" );
			return H2Core::GridPoint( -1, -1 );
		}
		virtual void moveCursorDown( QKeyEvent* ev, Editor::Step step ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void moveCursorLeft( QKeyEvent* ev, Editor::Step step ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void moveCursorRight( QKeyEvent* ev, Editor::Step step ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void moveCursorUp( QKeyEvent* ev, Editor::Step step ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Move the keyboard cursor to a particular element. */
		virtual void setCursorTo( Elem ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Move the keyboard cursor to a point specified by mouse pointer. */
		virtual void setCursorTo( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** @returns true in case the set of hovered elements did change. */
		virtual bool updateKeyboardHoveredElements() {
			___ERRORLOG( "To be implemented by parent" );
			return false;
		}
		/** @returns true in case the set of hovered elements did change. */
		virtual bool updateMouseHoveredElements( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
			return false;
		}

		virtual Editor::Input getInput() const override {
			___ERRORLOG( "To be implemented by parent" );
			return Editor::Input::Select;
		}

		/** Ensure the selection lassos of the other components of the editors
		 * within the same group match the one of this instance. */
		virtual bool syncLasso() {
			___ERRORLOG( "To be implemented by parent" );
			return false;
		}

		virtual void mouseDrawStart( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void mouseDrawUpdate( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		virtual void mouseDrawEnd() {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** Only have to be implemented in case the editor supports editing of
		 * elements. */
		virtual void mouseEditStart( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Only have to be implemented in case the editor supports editing of
		 * elements. */
		virtual void mouseEditUpdate( QMouseEvent* ev ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Only have to be implemented in case the editor supports editing of
		 * elements. */
		virtual void mouseEditEnd() {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** In contrast to Selection::updateWidget() this method indicates a
		 * state change in the overall editor and triggers an update of all its
		 * visible components, e.g. including its ruler and sidebar. */
		virtual void updateVisibleComponents( Editor::Update update ) {
			___ERRORLOG( "To be implemented by parent" );
		}
		/** Updates all widgets dependent on this one. */
		virtual void updateAllComponents( Editor::Update update ) {
			___ERRORLOG( "To be implemented by parent" );
		}

		/** Adjusts #m_nActiveWidth and #m_nEditorWidth to the current
		 * state of the editor.
		 *
		 * @returns true in case the width of the widget did change. */
		virtual bool updateWidth() {
			___ERRORLOG( "To be implemented by parent" );
			return false;
		}

		/** Updates #m_pBackgroundPixmap. */
		virtual void createBackground() {
			___ERRORLOG( "To be implemented by parent" );
		}

		////////////////////////////////////////////////////////////////////////

		//! Clear the pattern editor selection
		void clearSelection() {
			m_selection.clearSelection();
		}

		void cut() {
			copy();
			deleteSelection();
		}

		void deleteSelection() {
			// Delete selected elements.
			std::vector<Elem> elementsToDelete;
			for ( const auto& eelem : m_selection ) {
				elementsToDelete.push_back( eelem );
			}
			deleteElements( elementsToDelete );
		}

		virtual void endMouseGesture() override {
			unsetCursor();
		}

#ifdef H2CORE_HAVE_QT6
		virtual void enterEvent( QEnterEvent* ev ) override {
#else
		virtual void enterEvent( QEvent* ev ) override {
#endif
			UNUSED( ev );
			m_bEntered = true;

			// Update focus, hovered elements, and selection color.
			updateVisibleComponents( Update::Content );
		}

		virtual void leaveEvent( QEvent* ev ) override {
			UNUSED( ev );
			m_bEntered = false;

			auto update = Editor::Update::Transient;

			if ( updateMouseHoveredElements( nullptr ) ||
				 ! m_selection.isEmpty() ) {
				update = Editor::Update::Content;
			}

			// Ending the enclosing undo context. This is key to enable the
			// Undo/Redo buttons in the main menu again and it feels like a good
			// rule of thumb to consider an action done whenever the user moves
			// mouse or cursor away from the widget.
			HydrogenApp::get_instance()->endUndoContext();

			// Update focus, hovered elements, and selection color.
			updateVisibleComponents( update );
		}

		virtual void focusInEvent( QFocusEvent* ev ) override {
			UNUSED( ev );
			if ( ev->reason() == Qt::TabFocusReason ||
				 ev->reason() == Qt::BacktabFocusReason ) {
				handleKeyboardCursor( true );
			}

			// Update hovered elements, cursor, background color, selection
			// color...
			updateAllComponents( Update::Background );
		}

		virtual void focusOutEvent( QFocusEvent *ev ) override {
			UNUSED( ev );
			// Update hovered elements, cursor, background color, selection
			// color...
			updateAllComponents( Update::Background );
		}

 		virtual int getCursorMargin( QInputEvent* pEvent ) const override {
			return Editor::nDefaultCursorMargin;
		}

 		void handleKeyboardCursor( bool bVisible ) {
			auto pHydrogenApp = HydrogenApp::get_instance();
			const bool bOldCursorHidden = pHydrogenApp->hideKeyboardCursor();

			pHydrogenApp->setHideKeyboardCursor( ! bVisible );

			// Only update on state changes
			if ( bOldCursorHidden != pHydrogenApp->hideKeyboardCursor() ) {
				updateKeyboardHoveredElements();
				auto update = Editor::Update::Transient;
				if ( bVisible ) {
					m_selection.updateKeyboardCursorPosition();
					ensureCursorIsVisible();

					if ( m_selection.isLasso() ) {
						// Since the event was used to alter the element
						// selection, we need to repainting all elements
						// (including whether or not they are selected).
						update = Editor::Update::Content;
					}
				}
				updateAllComponents( update );
			}
		}
 		virtual void keyPressEvent( QKeyEvent* ev ) override {

			auto pHydrogenApp = HydrogenApp::get_instance();
			const bool bOldCursorHidden = pHydrogenApp->hideKeyboardCursor();

			// Checks whether the elements at point are part of the current
			// selection. If not, the latter is cleared and elements at
			// point/cursor will be selected instead.
			auto selectElementsAtPoint = [&]() {
				const auto elementsUnderPoint = getElementsAtPoint(
					gridPointToPoint( getCursorPosition() ),
					Editor::InputSource::Keyboard, 0, true
				);
				if ( elementsUnderPoint.size() == 0 ) {
					return false;
				}

				bool bElementsSelected = false;
				if ( !m_selection.isEmpty() ) {
					for ( const auto& ppElement : elementsUnderPoint ) {
						if ( m_selection.isSelected( ppElement ) ) {
							bElementsSelected = true;
							break;
						}
					}
				}

				if ( !bElementsSelected ) {
					m_selection.clearSelection();
					for ( const auto& ppElement : elementsUnderPoint ) {
						m_selection.addToSelection( ppElement );
					}
					return true;
				}

				return false;
			};

			bool bUnhideCursor = ev->key() != Qt::Key_Delete;

			auto pCleanedEvent = new QKeyEvent(
				QEvent::KeyPress, ev->key(), Qt::NoModifier, ev->text() );

			const bool bIsSelectionKey = m_selection.keyPressEvent( ev );
			updateModifiers( ev );

			if ( bIsSelectionKey ) {
				// Key was claimed by Selection
			}
			else if ( ev->matches( QKeySequence::MoveToNextLine ) ||
					  ev->matches( QKeySequence::SelectNextLine ) ) {
				moveCursorDown( ev, Editor::Step::Character );
			}
			else if ( ev->key() == Qt::Key_Down &&
					  ev->modifiers() & Qt::AltModifier ) {
				moveCursorDown( ev, Editor::Step::Tiny );
			}
			else if ( ev->matches( QKeySequence::MoveToEndOfBlock ) ||
					  ev->matches( QKeySequence::SelectEndOfBlock ) ) {
				moveCursorDown( ev, Editor::Step::Word );
			}
			else if ( ev->matches( QKeySequence::MoveToNextPage ) ||
					  ev->matches( QKeySequence::SelectNextPage ) ) {
				moveCursorDown( ev, Editor::Step::Page );
			}
			else if ( ev->matches( QKeySequence::MoveToEndOfDocument ) ||
					  ev->matches( QKeySequence::SelectEndOfDocument ) ) {
				moveCursorDown( ev, Editor::Step::Document );
			}
			else if ( ev->matches( QKeySequence::MoveToPreviousLine ) ||
					  ev->matches( QKeySequence::SelectPreviousLine ) ) {
				moveCursorUp( ev, Editor::Step::Character );
			}
			else if ( ev->key() == Qt::Key_Up &&
					  ev->modifiers() & Qt::AltModifier ) {
				moveCursorUp( ev, Editor::Step::Tiny );
			}
			else if ( ev->matches( QKeySequence::MoveToStartOfBlock ) ||
					  ev->matches( QKeySequence::SelectStartOfBlock ) ) {
				moveCursorUp( ev, Editor::Step::Word );
			}
			else if ( ev->matches( QKeySequence::MoveToPreviousPage ) ||
					  ev->matches( QKeySequence::SelectPreviousPage ) ) {
				moveCursorUp( ev, Editor::Step::Page );
			}
			else if ( ev->matches( QKeySequence::MoveToStartOfDocument ) ||
					  ev->matches( QKeySequence::SelectStartOfDocument ) ) {
				moveCursorUp( ev, Editor::Step::Document );
			}
			else if ( ev->matches( QKeySequence::MoveToNextChar ) ||
					  ev->matches( QKeySequence::SelectNextChar ) ||
					  ( ev->modifiers() & Qt::AltModifier && (
						  pCleanedEvent->matches( QKeySequence::MoveToNextChar ) ||
						  pCleanedEvent->matches( QKeySequence::SelectNextChar ) ) ) ) {
				// ->
				moveCursorRight( ev, Editor::Step::Character );
			}
			else if ( ev->matches( QKeySequence::MoveToNextWord ) ||
					  ev->matches( QKeySequence::SelectNextWord ) ) {
				// -->
				moveCursorRight( ev, Editor::Step::Word );
			}
			else if ( ev->matches( QKeySequence::MoveToEndOfLine ) ||
					  ev->matches( QKeySequence::SelectEndOfLine ) ) {
				// -->|
				moveCursorRight( ev, Editor::Step::Document );
			}
			else if ( ev->matches( QKeySequence::MoveToPreviousChar ) ||
					  ev->matches( QKeySequence::SelectPreviousChar ) ||
					  ( ev->modifiers() & Qt::AltModifier && (
						  pCleanedEvent->matches( QKeySequence::MoveToPreviousChar ) ||
						  pCleanedEvent->matches( QKeySequence::SelectPreviousChar ) ) ) ) {
				// <-
				moveCursorLeft( ev, Editor::Step::Character );
			}
			else if ( ev->matches( QKeySequence::MoveToPreviousWord ) ||
					  ev->matches( QKeySequence::SelectPreviousWord ) ) {
				// <--
				moveCursorLeft( ev, Editor::Step::Word );
			}
			else if ( ev->matches( QKeySequence::MoveToStartOfLine ) ||
					  ev->matches( QKeySequence::SelectStartOfLine ) ) {
				// |<--
				moveCursorLeft( ev, Editor::Step::Document );
			}
			else if ( ev->matches( QKeySequence::SelectAll ) ) {
				// Key: Ctrl + A: Select all
				bUnhideCursor = false;
				selectAll();
			}
			else if ( ev->matches( QKeySequence::Deselect ) ) {
				// Key: Shift + Ctrl + A: clear selection
				bUnhideCursor = false;
				m_selection.clearSelection();
			}
			else if ( ev->matches( QKeySequence::Copy ) ) {
				bUnhideCursor = false;
				const bool bTransientSelection = selectElementsAtPoint();

				copy();

				if ( bTransientSelection ) {
					m_selection.clearSelection();
				}
			}
			else if ( ev->matches( QKeySequence::Paste ) ) {
				bUnhideCursor = false;
				paste();
			}
			else if ( ev->matches( QKeySequence::Cut ) ) {
				bUnhideCursor = false;
				const bool bTransientSelection = selectElementsAtPoint();

				cut();

				if ( bTransientSelection ) {
					m_selection.clearSelection();
				}
			}
			else if ( ev->key() == Qt::Key_Enter ||
					  ev->key() == Qt::Key_Return ) {
				// Key: Enter / Return: add or remove elements at current
				// position
				m_selection.clearSelection();
				handleElements( ev, Editor::Action::Toggle );

				// Ensure the note will not be rendered as hovered by mouse
				// anymore.
				updateMouseHoveredElements( nullptr );
			}
			else if ( ev->key() == Qt::Key_Delete ) {
				// Key: Delete / Backspace: delete selected elements or those
				// under keyboard cursor
				if ( m_selection.begin() != m_selection.end() ) {
					deleteSelection();
				}
				else {
					handleElements( ev, Editor::Action::Delete );
				}

				// Ensure the note will not be rendered as hovered by mouse
				// anymore.
				updateMouseHoveredElements( nullptr );
			}
			else {
				ev->ignore();
				return;
			}

			updateKeyboardHoveredElements();

			if ( bUnhideCursor ) {
				handleKeyboardCursor( bUnhideCursor );
			}

			// Update and synchronize lasso(s)
			m_selection.updateKeyboardCursorPosition();
			syncLasso();

			updateVisibleComponents( Editor::Update::Transient );
		}

		virtual void mouseDrawStartEvent( QMouseEvent *ev ) override {
			setCursor( Qt::CrossCursor );
			mouseDrawStart( ev );
		}

		virtual void mouseDrawUpdateEvent( QMouseEvent *ev ) override {
			mouseDrawUpdate( ev );
		}

		virtual void mouseDrawEndEvent( QMouseEvent *ev ) override {
			unsetCursor();
			mouseDrawEnd();
		}

		virtual void mouseEditStartEvent( QMouseEvent *ev ) override {
			setCursor( Qt::CrossCursor );
			mouseEditStart( ev );
		}

		virtual void mouseEditUpdateEvent( QMouseEvent *ev ) override {
			mouseEditUpdate( ev );
		}

		virtual void mouseEditEndEvent( QMouseEvent *ev ) override {
			unsetCursor();
			mouseEditEnd();
		}

 		virtual void mousePressEvent( QMouseEvent *ev ) override {
			auto pEv = static_cast<MouseEvent*>( ev );
			m_currentMousePosition = pEv->position().toPoint();

			updateModifiers( ev );

			m_elementsToSelectForPopup.clear();
			m_elementsHoveredForPopup.clear();
			m_elementsHoveredOnDragStart.clear();
			m_elementsToSelect.clear();

			if ( ( ( ev->buttons() == Qt::LeftButton &&
					 getInput() != Editor::Input::Draw ) ||
				   ev->buttons() == Qt::RightButton ) &&
				 ! ( ev->modifiers() & Qt::ControlModifier ) ) {
				// When interacting with element(s) not already in a selection,
				// we will discard the current selection and add those elements
				// under point to a transient one.
				const auto elementsUnderPoint = getElementsAtPoint(
					pEv->position().toPoint(), Editor::InputSource::Mouse,
					getCursorMargin( ev ), true
				);

				bool bSelectionHovered = false;
				for ( const auto& ppElement : elementsUnderPoint ) {
					if ( m_selection.isSelected( ppElement ) ) {
						bSelectionHovered = true;
						break;
					}
				}

				// We honor the current selection.
				if ( bSelectionHovered ) {
					for ( const auto& ppElement : elementsUnderPoint ) {
						if ( m_selection.isSelected( ppElement ) ) {
							m_elementsHoveredOnDragStart.push_back( ppElement );
						}
					}
				}
				else {
					m_elementsToSelect = elementsUnderPoint;
					m_elementsHoveredOnDragStart = elementsUnderPoint;
				}

				if ( ev->button() == Qt::RightButton ) {
					m_elementsToSelectForPopup = m_elementsToSelect;
					m_elementsHoveredForPopup = m_elementsHoveredOnDragStart;
				}

				// Property drawing in the ruler must not select elements.
				if ( ev->button() == Qt::RightButton ) {
					m_elementsToSelect.clear();
				}
			}

			// propagate event to selection. This could very well cancel a
			// lasso created via keyboard events.
			m_selection.mousePressEvent( ev );

			// Hide cursor in case this behavior was selected in the
			// Preferences.
			handleKeyboardCursor( false );
		}

 		virtual void mouseMoveEvent( QMouseEvent *ev ) override {
			auto pEv = static_cast<MouseEvent*>( ev );
			m_currentMousePosition = pEv->position().toPoint();

			bool bUpdate = false;
			auto update = Editor::Update::Transient;

			if ( m_elementsToSelect.size() > 0 ) {
				if ( ev->buttons() == Qt::LeftButton ||
					 ev->buttons() == Qt::RightButton ) {
					m_selection.clearSelection();
					for ( const auto& ppElement : m_elementsToSelect ) {
						m_selection.addToSelection( ppElement );
					}
					update = Editor::Update::Content;
					bUpdate = true;
				}
				else {
					m_elementsToSelect.clear();
				}
			}

			updateModifiers( ev );

			// Check which elements are hovered.
			bUpdate = updateMouseHoveredElements( ev ) || bUpdate;

			if ( ev->buttons() != Qt::NoButton ) {
				m_selection.mouseMoveEvent( ev );
				if ( m_selection.isMoving() ) {
					bUpdate = true;
				}
			}

			if ( ev->buttons() != Qt::NoButton && ! m_selection.isMoving() &&
				 syncLasso() ) {
				bUpdate = true;
			}

			if ( bUpdate ) {
				updateVisibleComponents( update );
			}
		}
 		virtual void mouseReleaseEvent( QMouseEvent *ev ) override {
			// In case we just cancelled a lasso, we have to tell the other
			// editors in the same group.
			const bool oldState = m_selection.getSelectionState();

			unsetCursor();

			// Don't call updateModifiers( ev ) in here because we want to apply
			// the state of the modifiers used during the last update/rendering.
			// Else the user might position a element carefully and it jumps to
			// different place because she released the Alt modifier slightly
			// earlier than the mouse button.

			m_selection.mouseReleaseEvent( ev );

			m_elementsHoveredOnDragStart.clear();

			if ( ev->button() == Qt::LeftButton && m_elementsToSelect.size() > 0 ) {
				// We used a transient selection of element(s) at a single
				// position.
				m_selection.clearSelection();
				m_elementsToSelect.clear();
				updateVisibleComponents( Update::Content );
			}

			if ( oldState != m_selection.getSelectionState() ) {
				syncLasso();
				updateVisibleComponents( Editor::Update::Transient );
			}
		}

 		virtual void mouseClickEvent( QMouseEvent *ev ) override {
			auto pEv = static_cast<MouseEvent*>( ev );

			updateModifiers( ev );

			auto update = Editor::Update::Transient;

			// main button action
			if ( ev->button() == Qt::LeftButton ) {
				// When adding new note, we move the cursor the point of
				// creation since we select the corresponding row as well.
				const auto elementsUnderPoint = getElementsAtPoint(
					pEv->position().toPoint(), Editor::InputSource::Mouse,
					getCursorMargin( ev ), true
				);
				if ( elementsUnderPoint.size() == 0 ) {
					setCursorTo( ev );
				}

				// Check whether an existing element or an empty grid cell was
				// clicked.
				handleElements( ev, Editor::Action::Toggle );

				if ( ! m_selection.isEmpty() ) {
					m_selection.clearSelection();
					update = Editor::Update::Content;
				}
				updateMouseHoveredElements( ev );
			}
			else if ( ev->button() == Qt::RightButton ) {
				if ( m_elementsHoveredForPopup.size() > 0 ) {
					setCursorTo( m_elementsHoveredForPopup[ 0 ] );
				}
				else {
					setCursorTo( ev );
				}
				showPopupMenu( ev );
			}

			// Since we move the cursor, we also have the check whether is
			// hovers an element at the new position.
			updateKeyboardHoveredElements();

			// New cursor position, selection and hovered notes update.
			updateVisibleComponents( update );
		}

		void popupMenuAboutToHide() {
			if ( m_elementsToSelectForPopup.size() > 0 ) {
				m_selection.clearSelection();
				updateVisibleComponents( Update::Content );
			}
		}

 		/** When right-click opening a popup menu, ensure the clicked element is
 		 * selected. Note however that this is just temporary while the popup is
 		 * shown. Selection for the popup actions themselves is done by
 		 * popupSetup(). */
		void popupMenuAboutToShow() {
			if ( m_elementsToSelectForPopup.size() > 0 ) {
				m_selection.clearSelection();

				for ( const auto& ppElement : m_elementsToSelectForPopup ) {
					m_selection.addToSelection( ppElement );
				}
				updateVisibleComponents( Update::Content );
			}
		}

		void popupSetup() {
			if ( m_elementsToSelectForPopup.size() > 0 ) {
				m_selection.clearSelection();

				for ( const auto& ppElement : m_elementsToSelectForPopup ) {
					m_selection.addToSelection( ppElement );
				}
			}
		}

		/** Prepares an action of the popup to be triggered by a shortcut
		 * instead. It acts on the selection or, if there is none, on the
		 * elements at the keyboard cursor, which are selected only while
		 * doing so (see popupSetup()). Whatever a popup was opened on last
		 * is dropped.
		 *
		 * @return `false` in case there is nothing to act on. */
		bool shortcutSetup() {
			m_elementsToSelectForPopup.clear();
			m_elementsHoveredForPopup.clear();
			// Elements removed since being selected, e.g. by loading
			// another song, must not hide those at the cursor.
			this->validateSelection();
			if ( ! m_selection.isEmpty() ) {
				return true;
			}

			const auto elementsAtCursor = getElementsAtPoint(
				gridPointToPoint( getCursorPosition() ),
				Editor::InputSource::Keyboard, 0, true );
			if ( elementsAtCursor.size() == 0 ) {
				return false;
			}
			m_elementsToSelectForPopup = elementsAtCursor;
			m_elementsHoveredForPopup = elementsAtCursor;
			return true;
		}

		void popupTeardown() {
			if ( m_elementsToSelectForPopup.size() > 0 ) {
				m_elementsToSelectForPopup.clear();
				m_selection.clearSelection();
			}

			// The popup might have caused the mouse cursor to move out of this
			// widget and the latter will loose focus once the popup is torn
			// down. We have to ensure not to display some glitchy elements
			// previously hovered by mouse which are not present anymore (e.g.
			// since they were aligned to a different position).
			//
			// It can also result in the hovered element being deleted.
			const bool bUpdate = updateMouseHoveredElements( nullptr );
			if ( updateKeyboardHoveredElements() || bUpdate ) {
				updateVisibleComponents( Update::Transient );
			}
		}

		void showPopupMenu( QMouseEvent* pEvent ){
			// Enable or disable menu actions that only operate on selected notes.
			for ( auto & action : m_selectionActions ) {
				action->setEnabled( m_elementsHoveredForPopup.size() > 0 );
			}

			auto pEv = static_cast<MouseEvent*>( pEvent );
			m_pPopupMenu->popup( pEv->globalPosition().toPoint() );
		}

		//! Change the mouse cursor during mouse gestures
		virtual void startMouseLasso( QMouseEvent *ev ) override {
			setCursor( Qt::CrossCursor );
		}

		virtual void startMouseMove( QMouseEvent *ev ) override {
			setCursor( Qt::DragMoveCursor );
		}

		virtual void updateEditor( Editor::Update newUpdate ) {
			if ( updateWidth() ) {
				m_update = Update::Background;
			}
			else if ( newUpdate == Update::Transient &&
					  ( m_update != Update::Content &&
						m_update != Update::Background ) ) {
				// Content and background take priority over just transient
				// stuff.
				m_update = Update::Transient;
			}
			else if ( newUpdate == Update::Content &&
					  m_update != Update::Background ) {
				// Background takes priority over content.
				m_update = Update::Content;
			}
			else {
				m_update = Update::Background;
			}

			// redraw
			update();
		}

 		//! Update the status of modifier keys in response to input events.
 		virtual void updateModifiers( QInputEvent *ev ) {
			// Key: Ctrl + drag: copy elements rather than moving
			m_bCopyNotMove = ev->modifiers() & Qt::ControlModifier;

			if ( QKeyEvent* pKeyEvent = dynamic_cast<QKeyEvent*>( ev ) ) {
				// Keyboard events for press and release of modifier keys don't
				// have those keys in the modifiers set, so explicitly update
				// these.
				if ( pKeyEvent->key() == Qt::Key_Control ) {
					m_bCopyNotMove = ev->type() == QEvent::KeyPress;
				}
			}

			if ( m_selection.isMouseGesture() && m_selection.isMoving() ) {
				// If a selection is currently being moved, change the cursor
				// appropriately. Selection will change it back after the move
				// is complete (or abandoned)
				if ( m_bCopyNotMove && cursor().shape() != Qt::DragCopyCursor ) {
					setCursor( QCursor( Qt::DragCopyCursor ) );
				}
				else if ( ! m_bCopyNotMove && cursor().shape() != Qt::DragMoveCursor ) {
					setCursor( QCursor( Qt::DragMoveCursor ) );
				}
			}
		}

		void updatePixmapSize() {
			// Resize pixmap if pixel ratio has changed
			qreal pixelRatio = devicePixelRatio();
			if ( m_pBackgroundPixmap->width() != m_nEditorWidth ||
				 m_pBackgroundPixmap->height() != m_nEditorHeight ||
				 m_pBackgroundPixmap->devicePixelRatio() != pixelRatio ) {
				delete m_pBackgroundPixmap;
				m_pBackgroundPixmap = new QPixmap( m_nEditorWidth * pixelRatio,
												   m_nEditorHeight * pixelRatio );
				m_pBackgroundPixmap->setDevicePixelRatio( pixelRatio );
				delete m_pContentPixmap;
				m_pContentPixmap = new QPixmap( m_nEditorWidth  * pixelRatio,
												m_nEditorHeight * pixelRatio );
				m_pContentPixmap->setDevicePixelRatio( pixelRatio );
			}
		}

		// Update a widget in response to a change in selection while only
		// update the drawn content if necessary.
		void updateWidget( Editor::Update update ) override {
			if ( update != Editor::Update::Transient ) {
				updateEditor( update );
				return;
			}

			if ( m_selection.isMoving() ) {
				const auto currentGridOffset = movingGridOffset();
				// Moving a selection never has to update the content (it's
				// drawn on top of it). Update is only ever needed when the move
				// delta (in grid spaces) changes
				if ( m_previousGridOffset != currentGridOffset ) {
					updateEditor( Editor::Update::Transient );
					m_previousGridOffset = currentGridOffset;
				}
			}
			else if ( m_selection.isLasso() ) {
				// We do not honor the current quantization level of the editor
				// in here because we want its elements to appear selected once
				// the lasso crossed them and not once we reach the next grid
				// point.
				const bool bCellBoundaryCrossed =
					pointToGridPoint( m_previousMousePosition, false ) !=
					pointToGridPoint( m_currentMousePosition, false );
				// Selection must redraw the content when a cell boundary is
				// crossed, as the selected elements are part of the content.
				if ( bCellBoundaryCrossed ) {
					updateVisibleComponents( Editor::Update::Content );
				} else {
					updateEditor( Editor::Update::Transient );
				}
			}
			else {
				// Other reasons: force update
				updateEditor( Editor::Update::Content );
			}
			m_previousMousePosition = m_currentMousePosition;
		}

		QPixmap* m_pBackgroundPixmap;
		QPixmap* m_pContentPixmap;
		QMenu *m_pPopupMenu;
		/** Actions within #m_pPopupMenu requiring selected elements to work
		 * on. */
		QList< QAction * > m_selectionActions;

		/** width of the editor covered by the current pattern. */
		int m_nActiveWidth;
		bool m_bCopyNotMove;
		int m_nEditorHeight;
		int m_nEditorWidth;
		/** Indicates whether the mouse pointer entered the widget.*/
		bool m_bEntered;
		Instance m_instance;
		//! The Selection object.
		Selection<Elem> m_selection;
		Type m_type;
		/** Which parts of the editor to update in the next paint event. */
		Update m_update;

		//! Mouse position caching during selection gestures (used to detect
		//! crossing cell boundaries and allows to avoid redundant redraws).
		QPoint m_previousMousePosition, m_currentMousePosition;
		H2Core::GridPoint m_previousGridOffset;

 		std::vector<Elem> m_elementsHoveredForPopup;

		/** When drag editing element properties using right-click drag in
		 * #DrumPatternEditor and #PianoRollEditor, we display a status message
		 * indicating the value change. But when dragging a selection of
		 * elements or multiple elements at point, it is not obvious which
		 * information to display. We show all values changes of elements at the
		 * initial mouse cursor position. */
		std::vector<Elem> m_elementsHoveredOnDragStart;

		/** When left-click dragging or applying actions using right-click popup
		 * menu on a single element/multiple elements at the same position which
		 * are not currently selected, the selection will be cleared and filled
		 * with those elements. Else we would require the user to lasso-select
		 * each single element before being able to move it.
		 *
		 * But we also have to take care of not establishing a selection
		 * prematurely since a click event on the single element would result in
		 * discarding the selection instead of removing the element. We thus use
		 * this member to cache the elements and only select them in case the
		 * mouse will be moved with left button down or right button is released
		 * without move (click). */
		std::vector<Elem> m_elementsToSelect;

		/** Right-clicking a (hovered) element should make the popup menu act on
		 * this element as well using a transient selection. However, as it is
		 * only transient, we have to take care of clearing it later on. This
		 * "later" is a little difficult. QMenu::aboutToHide() is called
		 * _before_ the action trigger in the menu and thus too early for us to
		 * be used. Clearing the selection on QMenu::triggered clears the
		 * selection _after_ an action was triggered via the menu. But it does
		 * not in case the menu was cancelled - e.g. just right-clicking a
		 * second time. The later was implemented during development and felt
		 * quite weird.
		 *
		 * Instead, we use this member to cache elements which would be part of
		 * the transient selection and both do select them and clear the
		 * selection in all associated action slots/methods. */
		std::vector<Elem> m_elementsToSelectForPopup;
};

} // namespace Base

#endif // H2C_EDITOR_BASE_H
