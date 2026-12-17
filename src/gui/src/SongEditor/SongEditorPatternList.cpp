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

#include "SongEditorPatternList.h"

#include <assert.h>
#include <map>

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/EventQueue.h>
#include <core/Hydrogen.h>
#include <core/License.h>
#include <core/Preferences/Preferences.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>

#include "PatternFillDialog.h"
#include "SongEditorPanel.h"
#include "VirtualPatternDialog.h"
#include <core/CommonStrings.h>
#include "../Compatibility/DropEvent.h"
#include "../Compatibility/MouseEvent.h"
#include "../HydrogenApp.h"
#include "../DialogProvider.h"
#include "../MainForm.h"
#include "../ShortcutHandler.h"
#include "../PatternEditor/PatternEditorPanel.h"
#include "../PatternPropertiesDialog.h"
#include "../Skin.h"
#include "../Widgets/FileDialog.h"
#include "../Widgets/InlineEdit.h"
#include "../UndoActions.h"

using namespace H2Core;

struct PatternDisplayInfo {
	bool bActive;
	bool bNext;
	QString sPatternName;
};

SongEditorPatternList::SongEditorPatternList( QWidget* parent )
	: QWidget( parent ),
	  m_pBackgroundPixmap( nullptr ),
	  m_bBackgroundInvalid( true ),
	  m_nRowHovered( -1 ),
	  m_nRowClicked( 0 ),
	  m_dragStartPoint( QPointF() ),
	  m_dragStartTimeStamp( 0 ),
	  m_nLastDragRow( -1 )
{
	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	const auto pPref = HydrogenApp::pPreferences();

	m_nGridHeight = pPref->getSongEditorGridHeight();
	setAttribute( Qt::WA_OpaquePaintEvent );

	setAcceptDrops( true );
	setMouseTracking( true );

	m_pPatternBeingEdited = nullptr;

	m_pInlineEdit = new InlineEdit( this );
	m_pInlineEdit->hide();
	m_pInlineEdit->setTextMargins(
		SongEditorPatternList::nMargin - 3, 0, 0, 0
	);
	connect(
		m_pInlineEdit, SIGNAL( editRejected() ), this,
		SLOT( inlineEditingRejected() )
	);
	connect(
		m_pInlineEdit, SIGNAL( editAccepted() ), this,
		SLOT( inlineEditingAccepted() )
	);

	this->resize( SongEditorPatternList::nWidth, m_nInitialHeight );

	m_playingPattern_on_Pixmap.load(
		Skin::getImagePath() + "/songEditor/playingPattern_on.png"
	);
	m_playingPattern_off_Pixmap.load(
		Skin::getImagePath() + "/songEditor/playingPattern_off.png"
	);
	m_playingPattern_empty_Pixmap.load(
		Skin::getImagePath() + "/songEditor/playingPattern_empty.png"
	);

	auto pShortcutHandler = HydrogenApp::get_instance()->getShortcutHandler();
	// The entries act on the row the popup was opened on.
	auto addRowAction = [&]( const QString& sText, auto function ) {
		auto pAction = m_pPatternPopup->addAction( sText );
		connect( pAction, &QAction::triggered, this, [=]() {
			( this->*function )( m_nRowClicked );
		} );
		return pAction;
	};
	auto bind = [&]( QAction* pAction, Shortcuts::Action action ) {
		pShortcutHandler->bind(
			pAction, action, ShortcutHandler::Scope::ContextMenu
		);
	};

	m_pPatternPopup = new QMenu( this );
	bind(
		addRowAction(
			pCommonStrings->getActionFillClearCells(),
			&SongEditorPatternList::patternPopup_fill
		),
		Shortcuts::Action::FillClearPatternRowCells
	);
	auto pSelectAction =
		m_pPatternPopup->addAction( pCommonStrings->getActionSelectCells() );
	bind( pSelectAction, Shortcuts::Action::SelectPatternRowCells );
	connect( pSelectAction, &QAction::triggered, this, [=]() {
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditor()
			->selectAllCellsInRow( m_nRowClicked );
	} );

	m_pPatternPopup->addSection( pCommonStrings->getPattern() );
	auto pNewAction =
		m_pPatternPopup->addAction( pCommonStrings->getMenuActionNew() );
	connect( pNewAction, &QAction::triggered, this, [=]() {
		SongEditorPanel::addNewPattern();
	} );
	addRowAction(
		pCommonStrings->getMenuActionDuplicate(),
		&SongEditorPatternList::patternPopup_duplicate
	);
	m_pPatternPopup->addAction(
		pCommonStrings->getMenuActionAdd(),
		HydrogenApp::get_instance()->getMainForm(),
		SLOT( action_pattern_open() )
	);
	m_pPatternPopup->addSeparator();
	bind(
		addRowAction(
			pCommonStrings->getReplaceLabel(),
			&SongEditorPatternList::patternPopup_replace
		),
		Shortcuts::Action::ReplacePattern
	);
	bind(
		addRowAction(
			pCommonStrings->getMenuActionDelete(),
			&SongEditorPatternList::patternPopup_delete
		),
		Shortcuts::Action::DeletePattern
	);
	m_pPatternPopup->addSeparator();
	addRowAction(
		pCommonStrings->getMenuActionSave(),
		&SongEditorPatternList::patternPopup_save
	);
	addRowAction(
		pCommonStrings->getMenuActionSaveAs(),
		&SongEditorPatternList::patternPopup_saveAs
	);
	m_pPatternPopup->addSeparator();
	bind(
		addRowAction(
			pCommonStrings->getMenuActionRename(),
			&SongEditorPatternList::inlineEditPatternName
		),
		Shortcuts::Action::RenamePattern
	);
	addRowAction(
		pCommonStrings->getMenuActionProperties(),
		&SongEditorPatternList::patternPopup_properties
	);
	bind(
		addRowAction(
			tr( "Virtual Pattern" ),
			&SongEditorPatternList::patternPopup_virtualPattern
		),
		Shortcuts::Action::ToggleVirtualPattern
	);

	m_pPatternPopup->setObjectName( "PatternListPopup" );

	QScrollArea* pScrollArea =
		dynamic_cast<QScrollArea*>( parentWidget()->parentWidget() );
	assert( pScrollArea );
	m_pDragScroller = new DragScroller( pScrollArea );

	qreal pixelRatio = devicePixelRatio();
	m_pBackgroundPixmap = new QPixmap(
		SongEditorPatternList::nWidth * pixelRatio, height() * pixelRatio
	);
	m_pBackgroundPixmap->setDevicePixelRatio( pixelRatio );
}

SongEditorPatternList::~SongEditorPatternList()
{
	if ( m_pBackgroundPixmap ) {
		delete m_pBackgroundPixmap;
	}
	delete m_pDragScroller;
}

void SongEditorPatternList::inlineEditPatternName( int nRow )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pPatternList = pSong->getPatternList();

	if ( nRow < 0 || nRow >= (int) pPatternList->size() ) {
		return;
	}
	m_pPatternBeingEdited = pPatternList->get( nRow );
	m_pInlineEdit->startEditing(
		QRect(
			1, nRow * m_nGridHeight + 1, SongEditorPatternList::nWidth - 2,
			m_nGridHeight - 1
		),
		m_pPatternBeingEdited->getName()
	);
}

void SongEditorPatternList::inlineEditingAccepted()
{
	if ( m_pPatternBeingEdited == nullptr ) {
		// input was already rejected by the user.
		return;
	}

	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pPatternList = pSong->getPatternList();

	/*
	 * Make sure that the entered pattern name is unique.
	 * If it is not, use an unused pattern name.
	 */

	QString patternName = pPatternList->findUnusedPatternName(
		m_pInlineEdit->text(), pPatternList->index( m_pPatternBeingEdited )
	);

	SE_modifyPatternPropertiesAction* action =
		new SE_modifyPatternPropertiesAction(
			m_pPatternBeingEdited->getPath(),
			m_pPatternBeingEdited->getVersion(),
			m_pPatternBeingEdited->getName(),
			m_pPatternBeingEdited->getAuthor(),
			m_pPatternBeingEdited->getInfo(),
			m_pPatternBeingEdited->getLicense(),
			m_pPatternBeingEdited->getTags(),
			m_pPatternBeingEdited->getPath(),
			m_pPatternBeingEdited->getVersion(), patternName,
			m_pPatternBeingEdited->getAuthor(),
			m_pPatternBeingEdited->getInfo(),
			m_pPatternBeingEdited->getLicense(),
			m_pPatternBeingEdited->getTags(),
			pPatternList->index( m_pPatternBeingEdited )
		);
	HydrogenApp::get_instance()->pushUndoCommand( action );

	m_pPatternBeingEdited = nullptr;
	m_pInlineEdit->hide();
}

void SongEditorPatternList::inlineEditingRejected()
{
	m_pPatternBeingEdited = nullptr;
	m_pInlineEdit->hide();
}

void SongEditorPatternList::patternPopup_virtualPattern( int nRow )
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "no song" );
		return;
	}
	auto pPatternList = pSong->getPatternList();
	if ( pPatternList == nullptr ) {
		ERRORLOG( "no pattern list" );
		return;
	}

	auto pPatternClicked = pPatternList->get( nRow );
	if ( pPatternClicked == nullptr ) {
		return;
	}

	VirtualPatternDialog* pDialog = new VirtualPatternDialog( this );
	QListWidget* pPatternListWidget = pDialog->patternList;
	pPatternListWidget->setSortingEnabled( 1 );

	std::map<QString, std::shared_ptr<Pattern>> patternNameMap;

	for ( const auto& pPattern : *pPatternList ) {
		QString sPatternName = pPattern->getName();

		if ( sPatternName == pPatternClicked->getName() ) {
			// Current pattern. A virtual pattern must not contain itself.
			continue;
		}

		patternNameMap[sPatternName] = pPattern;

		QListWidgetItem* pNewItem =
			new QListWidgetItem( sPatternName, pPatternListWidget );
		pPatternListWidget->insertItem( 0, pNewItem );

		if ( pPatternClicked->getVirtualPatterns()->find( pPattern ) !=
			 pPatternClicked->getVirtualPatterns()->end() ) {
			// pattern is already contained in virtual pattern.
			pNewItem->setSelected( true );
		}
	}

	if ( DialogProvider::exec( pDialog ) == QDialog::Accepted ) {
		// The whole new set is collected first and applied as a single
		// command — it crosses to the authoritative engine (which
		// recomputes its flattened virtual patterns and refreshes the
		// playing patterns) and lands on the mirror in the dual-apply.
		QStringList newVirtualPatterns;
		for ( int ii = 0; ii < pPatternListWidget->count(); ++ii ) {
			QListWidgetItem* pListItem = pPatternListWidget->item( ii );
			if ( pListItem != nullptr && pListItem->isSelected() ) {
				if ( patternNameMap.find( pListItem->text() ) !=
					 patternNameMap.end() ) {
					newVirtualPatterns << pListItem->text();
				}
				else {
					ERRORLOG( QString(
								  "Selected pattern [%1] could not be retrieved"
					)
								  .arg( pListItem->text() ) );
				}
			}
		}

		QStringList oldVirtualPatterns;
		for ( const auto& ppVirtual :
			  *pPatternClicked->getVirtualPatterns() ) {
			oldVirtualPatterns << ppVirtual->getName();
		}

		HydrogenApp::get_instance()->pushUndoCommand(
			new SE_setVirtualPatternsAction(
				oldVirtualPatterns, newVirtualPatterns, nRow )
		);
	}

	delete pDialog;
}

void SongEditorPatternList::patternPopup_replace( int nRow )
{
	auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	auto pPattern = pSong->getPatternList()->get( nRow );
	if ( pPattern == nullptr ) {
		return;
	}

	QString sPath = pPref->getLastOpenPatternDirectory();
	if ( !Filesystem::dirReadable( sPath, false ) ) {
		sPath = Filesystem::userPatternsDir();
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	FileDialog fd( this );
	fd.setAcceptMode( QFileDialog::AcceptOpen );
	fd.setFileMode( QFileDialog::ExistingFile );
	fd.setNameFilter( Filesystem::sPatternFilter );
	fd.setDirectory( sPath );
	fd.setWindowTitle( QString( pCommonStrings->getActionReplacePattern() )
						   .append( pPattern->getName() ) );

	if ( DialogProvider::exec( &fd ) != QDialog::Accepted ) {
		return;
	}
	pPref->setLastOpenPatternDirectory( fd.directory().absolutePath() );
	const QString sNewPatternPath = fd.selectedFiles().first();
	const auto pNewPattern =
		HydrogenApp::pEngine()->getCoreActionController()->loadPattern( sNewPatternPath );
	if ( pNewPattern == nullptr ) {
		DialogProvider::critical(
			this, "Hydrogen", pCommonStrings->getPatternLoadError()
		);
		return;
	}

	HydrogenApp::get_instance()->pushUndoCommand( new SE_insertPatternAction(
		SE_insertPatternAction::Type::Replace, nRow, pNewPattern,
		pPattern
	) );
}

void SongEditorPatternList::patternPopup_saveAs( int nRow )
{
	HydrogenApp::get_instance()->getMainForm()->action_pattern_save_as( nRow );
}

void SongEditorPatternList::patternPopup_save( int nRow )
{
	HydrogenApp::get_instance()->getMainForm()->action_pattern_save( nRow );
}

void SongEditorPatternList::patternPopup_edit()
{
	HydrogenApp::get_instance()->getPatternEditorPanel()->show();
	HydrogenApp::get_instance()->getPatternEditorPanel()->setFocus();
}

void SongEditorPatternList::patternPopup_properties( int nRow )
{
	HydrogenApp::get_instance()->getMainForm()->action_pattern_properties( nRow );
}

void SongEditorPatternList::patternPopup_delete( int nRow )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	auto pPattern = pSong->getPatternList()->get( nRow );
	if ( pPattern == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	pHydrogenApp->beginUndoMacro(
		QString( "%1 [%2]" )
			.arg( pCommonStrings->getActionRemovePattern() )
			.arg( pPattern->getName() )
	);

	const auto pPatternGroupVector = pSong->getPatternGroupVector();
	for ( int nnColumn = 0; nnColumn < pPatternGroupVector->size();
		  ++nnColumn ) {
		const auto ppPatternList = pPatternGroupVector->at( nnColumn );
		if ( ppPatternList == nullptr ) {
			continue;
		}
		if ( ppPatternList->index( pPattern ) != -1 ) {
			pHydrogenApp->pushUndoCommand( new SE_addOrRemovePatternCellAction(
				GridPoint( nnColumn, nRow ), Editor::Action::Delete,
				Editor::ActionModifier::None
			) );
		}
	}

	pHydrogenApp->pushUndoCommand(
		new SE_deletePatternAction( nRow, pPattern )
	);

	pHydrogenApp->endUndoMacro();
}

void SongEditorPatternList::patternPopup_duplicate( int nRow )
{
	HydrogenApp::get_instance()->getMainForm()->action_pattern_duplicate( nRow );
}

void SongEditorPatternList::patternPopup_fill( int nRow )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getPatternList()->get( nRow ) == nullptr ) {
		return;
	}

	FillRange range;
	PatternFillDialog* dialog = new PatternFillDialog( this, &range );

	// use a PatternFillDialog to get the range and mode data
	if ( DialogProvider::exec( dialog ) == QDialog::Accepted ) {
		auto pHydrogenApp = HydrogenApp::get_instance();
		pHydrogenApp->getSongEditorPanel()->getSongEditor()->clearSelection();

		const auto action =
			range.bInsert ? Editor::Action::Add : Editor::Action::Delete;

		pHydrogenApp->beginUndoMacro( tr( "Fill/remove range of pattern" ) );
		for ( int nnColumn = range.nFrom; nnColumn <= range.nTo; ++nnColumn ) {
			const auto gridPoint = GridPoint( nnColumn, nRow );
			if ( ( action == Editor::Action::Delete &&
				   !pSong->isPatternActive( gridPoint ) ) ||
				 ( action == Editor::Action::Add &&
				   pSong->isPatternActive( gridPoint ) ) ) {
				// We have to ensure to only act on elements which are already
				// present. Else, undo will misbehave.
				continue;
			}

			pHydrogenApp->pushUndoCommand( new SE_addOrRemovePatternCellAction(
				gridPoint, Editor::Action::Toggle,
				Editor::ActionModifier::AddToSelection
			) );
		}
		pHydrogenApp->endUndoMacro();
	}

	delete dialog;
}

void SongEditorPatternList::updateEditor()
{
	m_bBackgroundInvalid = true;
	update();
}

void SongEditorPatternList::movePatternLine(
	int nSourcePattern,
	int nTargetPattern
)
{
	// Reorder + selection + modified + refresh-event all happen engine-side
	// (ADR 0027); the view reacts to PatternChanged.
	HydrogenApp::pEngine()->getCoreActionController()->movePattern(
		nSourcePattern, nTargetPattern );
}

int SongEditorPatternList::yToRow( int nY ) const
{
	return static_cast<int>( std::floor(
		static_cast<float>( nY ) / static_cast<float>( m_nGridHeight )
	) );
}

void SongEditorPatternList::dragEnterEvent( QDragEnterEvent* event )
{
	if ( event->mimeData()->hasFormat( "text/plain" ) ) {
		event->acceptProposedAction();
	}
}

void SongEditorPatternList::dragMoveEvent( QDragMoveEvent* ev )
{
	auto pEv = static_cast<DropEvent*>( static_cast<QDropEvent*>( ev ) );
	const int nCurrentDragRow = yToRow( pEv->position().y() );
	if ( nCurrentDragRow != m_nLastDragRow ) {
		m_nLastDragRow = nCurrentDragRow;
		update();
	}
}

void SongEditorPatternList::dropEvent( QDropEvent* pEvent )
{
	auto pEv = static_cast<DropEvent*>( pEvent );

	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	m_nLastDragRow = -1;

	QString sText = pEvent->mimeData()->text();
	const QMimeData* mimeData = pEvent->mimeData();

	const int nTargetPattern =
		m_nGridHeight > 0 ? yToRow( pEv->position().y() ) : 0;

	if ( sText.startsWith( "Songs:" ) ||
		 sText.startsWith( "move instrument:" ) ||
		 sText.startsWith( HydrogenApp::sMimeDragInstrument ) ) {
		pEvent->acceptProposedAction();
		return;
	}

	if ( sText.startsWith( "move pattern:" ) ) {
		QStringList tokens = sText.split( ":" );
		bool bOK = true;

		int nSourcePattern = tokens[1].toInt( &bOK );
		if ( !bOK ) {
			return;
		}

		if ( nSourcePattern == nTargetPattern ) {
			pEvent->acceptProposedAction();
			return;
		}

		pHydrogenApp->pushUndoCommand(
			new SE_movePatternListItemAction( nSourcePattern, nTargetPattern )
		);

		pEvent->acceptProposedAction();
	}
	else if ( sText.startsWith( "file://" ) && mimeData->hasUrls() ) {
		// Dragging a file from an external file manager
		auto pPatternList = pSong->getPatternList();
		QList<QUrl> urlList = mimeData->urls();

		int successfullyAddedPattern = 0;

		for ( int i = 0; i < urlList.size(); i++ ) {
			QString patternFilePath = urlList.at( i ).toLocalFile();
			if ( patternFilePath.endsWith( ".h2pattern" ) ) {
				auto pPattern = Pattern::load(
					patternFilePath, false,
					HydrogenApp::pHydrogen()->getSoundLibraryDatabase()
				);
				if ( pPattern != nullptr ) {
					auto pNewPattern = pPattern;

					if ( !pPatternList->checkName( pNewPattern->getName() ) ) {
						pNewPattern->setName(
							pPatternList->findUnusedPatternName(
								pNewPattern->getName()
							)
						);
					}

					pHydrogenApp->pushUndoCommand( new SE_insertPatternAction(
						SE_insertPatternAction::Type::Insert,
						nTargetPattern + successfullyAddedPattern, pNewPattern,
						nullptr
					) );

					successfullyAddedPattern++;
				}
				else {
					ERRORLOG( QString( "Error loading pattern %1" )
								  .arg( patternFilePath ) );
				}
			}
		}
	}
	else if ( sText.startsWith( HydrogenApp::sMimeDragPattern ) ) {
		const QStringList tokens = sText.split( HydrogenApp::sMimeSeparator );
		int nInsertPos = nTargetPattern;
		for ( int ii = 1; ii < tokens.size(); ++ii ) {
			auto pNewPattern =
				HydrogenApp::pEngine()->getCoreActionController()->loadPattern( tokens.at( ii ) );
			if ( pNewPattern == nullptr ) {
				ERRORLOG(
					QString( "Unable to obtain new pattern based on [%1]" )
						.arg( tokens.at( ii ) ) );
				continue;
			}

			pHydrogenApp->pushUndoCommand(
				new SE_insertPatternAction(
					SE_insertPatternAction::Type::Insert, nInsertPos,
					pNewPattern, pSong->getPatternList()->get( nInsertPos )
				),
				"SongEditorPatternList::insertPatternAction"
			);
			++nInsertPos;
		}
	}
}

void SongEditorPatternList::leaveEvent( QEvent* ev )
{
	UNUSED( ev );
	m_nRowHovered = -1;
	updateEditor();
}

void SongEditorPatternList::mouseDoubleClickEvent( QMouseEvent* ev )
{
	auto pEv = static_cast<MouseEvent*>( ev );

	const int nRow = yToRow( pEv->position().y() );
	inlineEditPatternName( nRow );
}

void SongEditorPatternList::mouseMoveEvent( QMouseEvent* event )
{
	auto pEv = static_cast<MouseEvent*>( event );
	//
	// Update the highlighting of the hovered row.
	const int nRowHovered = yToRow( pEv->position().y() );
	if ( nRowHovered != m_nRowHovered ) {
		m_nRowHovered = nRowHovered;
		updateEditor();
	}

	if ( !( event->buttons() & Qt::LeftButton ) ) {
		return;
	}
	if ( ( pEv->position() - m_dragStartPoint ).manhattanLength() <=
			 QApplication::startDragDistance() &&
		 ( pEv->timestamp() - m_dragStartTimeStamp ) <=
			 QApplication::startDragTime() ) {
		// Not ready yet.
		return;
	}

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	auto pPatternList = pSong->getPatternList();
	const int nDragStartRow = yToRow( m_dragStartPoint.y() );
	if ( nDragStartRow >= (int) pPatternList->size() ) {
		return;
	}
	auto pPattern = pPatternList->get( nDragStartRow );
	QString sName = "<unknown>";
	if ( pPattern ) {
		sName = pPattern->getName();
	}
	QString sText =
		QString( "move pattern:%1:%2" ).arg( nDragStartRow ).arg( sName );

	QDrag* pDrag = new QDrag( this );
	QMimeData* pMimeData = new QMimeData;

	pMimeData->setText( sText );
	pDrag->setMimeData( pMimeData );
	// drag->setPixmap(iconPixmap);

	m_pDragScroller->startDrag();
	pDrag->exec( Qt::CopyAction | Qt::MoveAction );
	m_pDragScroller->endDrag();

	QWidget::mouseMoveEvent( event );
}

/// Single click, select the next pattern
void SongEditorPatternList::mousePressEvent( QMouseEvent* ev )
{
	auto pEv = static_cast<MouseEvent*>( ev );

	m_dragStartPoint = pEv->position();
	m_dragStartTimeStamp = pEv->timestamp();

	// -1 to compensate for the 1 pixel offset to align shadows and
	// -grid lines.
	const int nRow = yToRow( pEv->position().y() - 1 );

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	auto pPatternList = pSong->getPatternList();

	if ( nRow < 0 || nRow >= (int) pPatternList->size() ) {
		ERRORLOG( QString( "Row [%1] out of bound" ).arg( nRow ) );
		return;
	}

	if ( ( ev->button() == Qt::MiddleButton ||
		   ( ev->modifiers() == Qt::ControlModifier &&
			 ev->button() == Qt::RightButton ) ||
		   ( ev->modifiers() == Qt::ControlModifier &&
			 ev->button() == Qt::LeftButton ) ||
		   pEv->position().x() < 15 ) &&
		 pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
		toggleNextPattern( nRow );
	}
	else {
		selectPattern( nRow );

		if ( ev->button() == Qt::RightButton ) {
			m_nRowClicked = nRow;
			m_pPatternPopup->popup( pEv->globalPosition().toPoint() );
		}
	}

	updateEditor();
}

void SongEditorPatternList::selectPattern( int nRow )
{
	HydrogenApp::pEngine()->getCoreActionController()->selectPattern( nRow );

	// Notify the user why nothing just happened by highlighting the pattern
	// locked button in the SongEditorPanel.
	auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->isPatternEditorLocked() &&
		 pHydrogen->getAudioEngine()->getState() ==
			 AudioEngine::State::Playing ) {
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->highlightPatternEditorLocked();
	}
}

void SongEditorPatternList::toggleNextPattern( int nRow )
{
	// Marks the pattern to be played once the end of the currently playing
	// patterns is reached.
	HydrogenApp::pEngine()->getCoreActionController()->toggleNextPattern(
		nRow
	);
}

void SongEditorPatternList::paintEvent( QPaintEvent* ev )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pSongEditorPanel = pHydrogenApp->getSongEditorPanel();
	auto pSongEditor = pSongEditorPanel->getSongEditor();
	auto pPref = HydrogenApp::pPreferences();

	QPainter painter( this );
	painter.setRenderHint( QPainter::Antialiasing );

	qreal pixelRatio = devicePixelRatio();
	if ( width() != m_pBackgroundPixmap->width() ||
		 height() != m_pBackgroundPixmap->height() ||
		 pixelRatio != m_pBackgroundPixmap->devicePixelRatio() ||
		 m_bBackgroundInvalid ) {
		createBackground();
	}
	QRectF srcRect(
		pixelRatio * ev->rect().x(), pixelRatio * ev->rect().y(),
		pixelRatio * ev->rect().width(), pixelRatio * ev->rect().height()
	);
	painter.drawPixmap( ev->rect(), *m_pBackgroundPixmap, srcRect );

	// Draw cursor
	if ( pSongEditorPanel->hasSongEditorFocus() &&
		 !pHydrogenApp->hideKeyboardCursor() ) {
		const auto cursorPoint =
			pSongEditor->gridPointToPoint( pSongEditor->getCursorPosition() );

		QPen cursorPen( Skin::toQColor( pPref->getColorTheme()->m_cursorColor ) );
		cursorPen.setWidth( 2 );
		painter.setPen( cursorPen );
		painter.setBrush( Qt::NoBrush );
		painter.drawRoundedRect(
			1, cursorPoint.y() + 2, width() - 3,
			pSongEditor->getGridHeight() - 3, 4, 4
		);
	}

	// Drag highlight
	if ( m_nLastDragRow != -1 ) {
		const int nDragY = m_nGridHeight * m_nLastDragRow + 1;
		painter.setPen( Skin::toQColor( pPref->getColorTheme()->m_highlightColor ) );
		painter.drawLine( 0, nDragY, width(), nDragY );
	}
}

void SongEditorPatternList::createBackground()
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pColorTheme = pPref->getColorTheme();
	auto pHydrogen = HydrogenApp::pHydrogen();
	m_bBackgroundInvalid = false;

	QFont boldTextFont(
		pPref->getFontTheme()->m_sLevel2FontFamily,
		getPointSize( pPref->getFontTheme()->m_fontSize )
	);
	boldTextFont.setBold( true );

	// Do not redraw anything if Export is active.
	// https://github.com/hydrogen-music/hydrogen/issues/857
	if ( pHydrogen->getIsExportSessionActive() ) {
		return;
	}

	const auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "no song set" );
		return;
	}

	const auto pPatternList = pSong->getPatternList();
	int nPatterns = pPatternList->size();
	int nSelectedPattern = pHydrogen->getSelectedPatternNumber();

	int newHeight = m_nGridHeight * nPatterns;

	if ( SongEditorPatternList::nWidth != m_pBackgroundPixmap->width() ||
		 newHeight != m_pBackgroundPixmap->height() ||
		 m_pBackgroundPixmap->devicePixelRatio() != devicePixelRatio() ) {
		if ( newHeight == 0 ) {
			newHeight = 1;	// the pixmap should not be empty
		}
		delete m_pBackgroundPixmap;
		qreal pixelRatio = devicePixelRatio();
		m_pBackgroundPixmap = new QPixmap(
			SongEditorPatternList::nWidth * pixelRatio, newHeight * pixelRatio
		);	// initialize the pixmap
		m_pBackgroundPixmap->setDevicePixelRatio( pixelRatio );
		this->resize( SongEditorPatternList::nWidth, newHeight );
	}

	const QColor backgroundColorDefault =
		Skin::toQColor( pColorTheme->m_songEditor_backgroundColor ).darker( 120 );
	const QColor backgroundColorSelected =
		Skin::toQColor( pColorTheme->m_songEditor_selectedRowColor ).darker( 114 );
	const QColor backgroundColorAlternate =
		Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker( 132 );
	const QColor backgroundColorVirtual = Skin::toQColor( pColorTheme->m_songEditor_virtualRowColor );

    const QColor borderColor = Skin::toQColor( pColorTheme->m_windowColor );
    const QColor borderColorSelected = Skin::toQColor( pColorTheme->m_highlightColor );

	QPainter p( m_pBackgroundPixmap );

	p.setFont( boldTextFont );
	p.setPen( borderColor );

	// since we only draw the upper border, the element after the selected color
	// will have its top border colored in selection color as well.
	bool bSelectedBorder = false;
	for ( int ii = 0; ii < nPatterns; ii++ ) {
		int y = m_nGridHeight * ii;

		QColor backgroundColor;
		if ( ii == nSelectedPattern ) {
			backgroundColor = backgroundColorSelected;
			bSelectedBorder = true;
		}
		else {
			const auto pPattern = pPatternList->get( ii );
			if ( pPattern != nullptr && pPattern->isVirtual() ) {
				backgroundColor = backgroundColorVirtual;
			}
			else if ( ( ii % 2 ) == 0 ) {
				backgroundColor = backgroundColorDefault;
			}
			else {
				backgroundColor = backgroundColorAlternate;
			}
		}
		if ( ii == m_nRowHovered ) {
			backgroundColor = backgroundColor.lighter( 110 );
		}
		p.fillRect( QRect( 0, y, width(), m_nGridHeight ), backgroundColor );

		// Borders

        // Also true in the element below the selected one
        p.setPen( bSelectedBorder ? borderColorSelected : borderColor );
        p.drawLine( 0, y, width(), y );

		p.setPen( ii == nSelectedPattern ? borderColorSelected : borderColor );
        p.drawLine( 0, y, 0, y + m_nGridHeight );
		p.drawLine( width() - 1, y, width() - 1, y + m_nGridHeight );

		if ( ii != nSelectedPattern && bSelectedBorder ) {
            bSelectedBorder = false;
		}
	}

	std::unique_ptr<PatternDisplayInfo[]> PatternArray{
		new PatternDisplayInfo[nPatterns]
	};

	auto pAudioEngine = pHydrogen->getAudioEngine();
	pAudioEngine->lock( RIGHT_HERE );
	auto pPlayingPatterns = pAudioEngine->getPlayingPatterns();

	// assemble the data..
	for ( int i = 0; i < nPatterns; i++ ) {
		auto pPattern = pSong->getPatternList()->get( i );
		if ( pPattern == nullptr ) {
			continue;
		}

		if ( pPlayingPatterns->index( pPattern ) != -1 ) {
			PatternArray[i].bActive = true;
		}
		else {
			PatternArray[i].bActive = false;
		}

		if ( pAudioEngine->getNextPatterns()->index( pPattern ) != -1 ) {
			PatternArray[i].bNext = true;
		}
		else {
			PatternArray[i].bNext = false;
		}

		QString sText( pPattern->getName() );
		if ( pPattern->getIsModified() ) {
			sText.append( "*" );
		}
		PatternArray[i].sPatternName = sText;
	}
	pAudioEngine->unlock();

	/// paint the foreground (pattern name etc.)
	for ( int i = 0; i < nPatterns; i++ ) {
		if ( i == nSelectedPattern ) {
			p.setPen( Skin::toQColor( pColorTheme->m_songEditor_selectedRowTextColor ) );
		}
		else {
			p.setPen( Skin::toQColor( pColorTheme->m_songEditor_textColor ) );
		}

		int text_y = i * m_nGridHeight;

		p.drawText(
			SongEditorPatternList::nMargin, text_y - 1,
			SongEditorPatternList::nWidth - SongEditorPatternList::nMargin,
			m_nGridHeight + 2, Qt::AlignVCenter, PatternArray[i].sPatternName
		);

		Skin::Stacked mode = Skin::Stacked::None;
		if ( PatternArray[i].bNext && PatternArray[i].bActive ) {
			mode = Skin::Stacked::OffNext;
		}
		else if ( PatternArray[i].bNext ) {
			mode = Skin::Stacked::OnNext;
		}
		else if ( PatternArray[i].bActive ) {
			mode = Skin::Stacked::On;
		}
		else if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			mode = Skin::Stacked::Off;
		}

		if ( mode != Skin::Stacked::None ) {
			Skin::drawStackedIndicator( &p, 5, text_y + 4, mode );
		}
	}
}
