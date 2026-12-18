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

#ifndef H2C_UNDOACTIONS_H
#define H2C_UNDOACTIONS_H

#include <QtGui>
#include <QtWidgets>
#include <QDebug>
#include <QUndoCommand>
#include <QPoint>
#include <cmath>
#include <vector>

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/AutomationPath.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/License.h>
#include <core/Midi/MidiEvent.h>
#include <core/Midi/MidiEventMap.h>
#include <core/Preferences/Preferences.h>

#include <core/CommonStrings.h>
#include "HydrogenApp.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "MainForm.h"
#include "MainToolBar/MainToolBar.h"
#include "MainToolBar/MidiActionTable.h"
#include "MainToolBar/MidiControlDialog.h"
#include "PatternEditor/NotePropertiesRuler.h"
#include "PatternEditor/DrumPatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "Rack/SoundLibrary/SoundLibraryTree.h"
#include "SongEditor/PatternFillDialog.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongEditor/SongEditorPatternList.h"
#include "SongEditor/SongEditorPositionRuler.h"
#include "SampleEditor/SampleEditor.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "Widgets/AutomationPathView.h"
#include "Widgets/EditorDefs.h"

//=====================================================================================================================================
// song editor commands
/** \ingroup docGUI*/
class SE_movePatternListItemAction : public QUndoCommand {
   public:
	SE_movePatternListItemAction( int nSourcePattern, int nTargetPattern )
	{
		setText( QObject::tr( "Move pattern list item ( %1, %2 )" )
					 .arg( nSourcePattern )
					 .arg( nTargetPattern ) );
		__nSourcePattern = nSourcePattern;
		__nTargetPattern = nTargetPattern;
	}
	virtual void undo()
	{
		// qDebug() << "Move Pattern List Item Undo ";
		HydrogenApp* h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()
			->getSongEditorPatternList()
			->movePatternLine( __nTargetPattern, __nSourcePattern );
	}
	virtual void redo()
	{
		// qDebug() << "Move Pattern List Item redo " ;
		HydrogenApp* h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()
			->getSongEditorPatternList()
			->movePatternLine( __nSourcePattern, __nTargetPattern );
	}

   private:
	int __nSourcePattern;
	int __nTargetPattern;
};

/** \ingroup docGUI*/
class SE_deletePatternAction : public QUndoCommand {
   public:
	SE_deletePatternAction(
		int nPatternPosition,
		std::shared_ptr<H2Core::Pattern> pPattern
	)
		: m_nPatternPosition( nPatternPosition ), m_pPattern( pPattern )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sText( pCommonStrings->getActionRemovePattern() );
		if ( pPattern != nullptr ) {
			sText.append( QString( " [%1]" ).arg( pPattern->getName() ) );
		}
		setText( sText );
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPattern(
			std::make_shared<H2Core::Pattern>( m_pPattern ), m_nPatternPosition,
			false
		);
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->removePattern( m_nPatternPosition );
	}

   private:
	int m_nPatternPosition;
	std::shared_ptr<H2Core::Pattern> m_pPattern;
};

/** \ingroup docGUI*/
class SE_modifyPatternPropertiesAction : public QUndoCommand {
   public:
	SE_modifyPatternPropertiesAction(
		const QString& sOldPatternPath,
		const int nOldVersion,
		const QString& oldPatternName,
		const QString& sOldAuthor,
		const QString& oldPatternInfo,
		const H2Core::License& oldLicense,
		const QStringList& oldTags,
		const QString& sNewPatternPath,
		const int nNewVersion,
		const QString& newPatternName,
		const QString sNewAuthor,
		const QString& newPatternInfo,
		const H2Core::License& newLicense,
		const QStringList& newTags,
		int patternNr
	)
	{
		setText( QObject::tr( "Modify pattern properties" ) );
		m_sOldPatternPath = sOldPatternPath;
		m_nOldVersion = nOldVersion;
		__oldPatternName = oldPatternName;
		m_sOldAuthor = sOldAuthor;
		__oldPatternInfo = oldPatternInfo;
		m_oldLicense = oldLicense;
		m_oldTags = oldTags;
		m_sNewPatternPath = sNewPatternPath;
		m_nNewVersion = nNewVersion;
		__newPatternName = newPatternName;
		m_sNewAuthor = sNewAuthor;
		__newPatternInfo = newPatternInfo;
		m_newLicense = newLicense;
		m_newTags = newTags;
		__patternNr = patternNr;
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPatternProperties(
			m_sOldPatternPath, m_nOldVersion, __oldPatternName, m_sOldAuthor,
			__oldPatternInfo, m_oldLicense, m_oldTags, __patternNr
		);
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPatternProperties(
			m_sNewPatternPath, m_nNewVersion, __newPatternName, m_sNewAuthor,
			__newPatternInfo, m_newLicense, m_newTags, __patternNr
		);
	}

   private:
	QString m_sOldPatternPath;
	int m_nOldVersion;
	QString __oldPatternName;
	QString m_sOldAuthor;
	QString __oldPatternInfo;
	H2Core::License m_oldLicense;
	QStringList m_oldTags;

	QString m_sNewPatternPath;
	int m_nNewVersion;
	QString __newPatternName;
	QString m_sNewAuthor;
	QString __newPatternInfo;
	H2Core::License m_newLicense;
	QStringList m_newTags;
	int __patternNr;
};

/** \ingroup docGUI*/
class SE_setVirtualPatternsAction : public QUndoCommand {
   public:
	SE_setVirtualPatternsAction( const QStringList& oldVirtualPatterns,
								 const QStringList& newVirtualPatterns,
								 int nPatternNumber )
	{
		setText( HydrogenApp::get_instance()->getCommonStrings()
					 ->getActionModifyVirtualPatterns() );
		m_oldVirtualPatterns = oldVirtualPatterns;
		m_newVirtualPatterns = newVirtualPatterns;
		m_nPatternNumber = nPatternNumber;
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setVirtualPatterns(
			m_nPatternNumber, m_oldVirtualPatterns );
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setVirtualPatterns(
			m_nPatternNumber, m_newVirtualPatterns );
	}

   private:
	QStringList m_oldVirtualPatterns;
	QStringList m_newVirtualPatterns;
	int m_nPatternNumber;
};

/** \ingroup docGUI*/
class SE_modifySongPropertiesAction : public QUndoCommand {
   public:
	SE_modifySongPropertiesAction(
		const int nOldVersion,
		const QString& sOldName,
		const QString& sOldAuthor,
		const QString& sOldNotes,
		const H2Core::License& oldLicense,
		const QStringList& oldTags,
		const int nNewVersion,
		const QString& sNewName,
		const QString sNewAuthor,
		const QString& sNewNotes,
		const H2Core::License& newLicense,
		const QStringList& newTags
	)
	{
		setText( HydrogenApp::get_instance()->getCommonStrings()
					 ->getActionModifySongProperties() );
		m_nOldVersion = nOldVersion;
		m_sOldName = sOldName;
		m_sOldAuthor = sOldAuthor;
		m_sOldNotes = sOldNotes;
		m_oldLicense = oldLicense;
		m_oldTags = oldTags;
		m_nNewVersion = nNewVersion;
		m_sNewName = sNewName;
		m_sNewAuthor = sNewAuthor;
		m_sNewNotes = sNewNotes;
		m_newLicense = newLicense;
		m_newTags = newTags;
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setSongProperties(
			m_nOldVersion, m_sOldName, m_sOldAuthor,
			m_sOldNotes, m_oldLicense, m_oldTags
		);
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setSongProperties(
			m_nNewVersion, m_sNewName, m_sNewAuthor,
			m_sNewNotes, m_newLicense, m_newTags
		);
	}

   private:
	int m_nOldVersion;
	QString m_sOldName;
	QString m_sOldAuthor;
	QString m_sOldNotes;
	H2Core::License m_oldLicense;
	QStringList m_oldTags;

	int m_nNewVersion;
	QString m_sNewName;
	QString m_sNewAuthor;
	QString m_sNewNotes;
	H2Core::License m_newLicense;
	QStringList m_newTags;
};

/** \ingroup docGUI*/
class SE_insertPatternAction : public QUndoCommand {
   public:
	enum class Type {
		/** Inserts the pattern at the provided position by moving other
		   patterns to bigger numbers. */
		Insert,
		/** Same as Type::Insert but with another message. */
		New,
		/** Same as Type::Insert but with another message. */
		Duplicate,
		/** Replaces the pattern at the provided position. */
		Replace,
	};
	SE_insertPatternAction(
		Type type,
		int nPatternPosition,
		std::shared_ptr<H2Core::Pattern> pNewPattern,
		std::shared_ptr<H2Core::Pattern> pOldPattern
	)
		: m_nPatternPosition( nPatternPosition ),
		  m_pNewPattern( pNewPattern ),
		  m_pOldPattern( pOldPattern ),
		  m_type( type )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sText;
		switch ( type ) {
			case Type::Insert: {
				sText = pCommonStrings->getActionInsertPattern();
				break;
			}
			case Type::New: {
				/** Shown in the undo history. */
				sText = QObject::tr( "Add new pattern" );
				break;
			}
			case Type::Duplicate: {
				sText = pCommonStrings->getActionDuplicatePattern();
				break;
			}
			case Type::Replace: {
				sText = pCommonStrings->getActionReplacePattern();
				break;
			}
			default:
				___DEBUGLOG( QString( "Unknown type [%1]" )
								 .arg( static_cast<int>( type ) ) );
		}

		if ( pOldPattern != nullptr ) {
			sText.append( QString( "[%1] ->" ).arg( pOldPattern->getName() ) );
		}
		if ( pNewPattern != nullptr ) {
			sText.append( QString( " [%1]" ).arg( pNewPattern->getName() ) );
		}
		setText( sText );
	}
	~SE_insertPatternAction() {}
	virtual void undo()
	{
		if ( m_type == Type::Replace ) {
			HydrogenApp::pEngine()->getCoreActionController()->setPattern(
				std::make_shared<H2Core::Pattern>( m_pOldPattern ),
				m_nPatternPosition, m_type == Type::Replace
			);
		}
		else {
			HydrogenApp::pEngine()->getCoreActionController()->removePattern( m_nPatternPosition );
		}
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPattern(
			std::make_shared<H2Core::Pattern>( m_pNewPattern ),
			m_nPatternPosition, m_type == Type::Replace
		);
	}

   private:
	std::shared_ptr<H2Core::Pattern> m_pNewPattern;
	std::shared_ptr<H2Core::Pattern> m_pOldPattern;
	int m_nPatternPosition;
	Type m_type;
};

class SE_addOrRemovePatternCellAction : public QUndoCommand {
   public:
	SE_addOrRemovePatternCellAction(
		const H2Core::GridPoint& gridPoint,
		Editor::Action action,
		Editor::ActionModifier modifier
	)
		: m_gridPoint( gridPoint ), m_action( action ), m_modifier( modifier )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		if ( ( action == Editor::Action::Toggle ) ||
			 ( action == Editor::Action::Add ) ) {
			setText( pCommonStrings->getActionTogglePatternCells() );
		}
		else if ( action == Editor::Action::Delete ) {
			setText( pCommonStrings->getActionDeletePatternCells() );
		}
		else {
			setText( QString( "Performing [%1] on pattern cell [%2]" )
						 .arg( Editor::actionToQString( action ) )
						 .arg( gridPoint.toQString() ) );
		}
	}
	virtual void redo()
	{
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditor()
			->addOrRemovePatternCellAction( m_gridPoint, m_action, m_modifier );
	}
	virtual void undo()
	{
		// The side effect of the modifier is only triggered once.
		m_modifier = Editor::ActionModifier::None;
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditor()
			->addOrRemovePatternCellAction(
				m_gridPoint, Editor::undoAction( m_action ), m_modifier
			);
	}

   private:
	H2Core::GridPoint m_gridPoint;
	Editor::Action m_action;
	Editor::ActionModifier m_modifier;
};

// ~song editor commands
//=====================================================================================================================================
// time line commands

/** \ingroup docGUI*/
class SE_editTimelineAction : public QUndoCommand {
   public:
	SE_editTimelineAction(
		int nOldColumn,
		int nNewColumn,
		float fOldBpm,
		float fNewBpm,
		bool bTempoMarkerPresent
	)
	{
		setText( HydrogenApp::get_instance()
					 ->getCommonStrings()
					 ->getActionEditTempoMarker() );
		m_nOldColumn = nOldColumn;
		m_nNewColumn = nNewColumn;
		m_fOldBpm = fOldBpm;
		m_fNewBpm = fNewBpm;
		m_bTempoMarkerPresent = bTempoMarkerPresent;
	}
	virtual void undo()
	{
		if ( m_bTempoMarkerPresent ) {
			if ( m_nOldColumn != m_nNewColumn ) {
				HydrogenApp::pEngine()->getCoreActionController()->deleteTempoMarker( m_nNewColumn );
			}
			HydrogenApp::pEngine()->getCoreActionController()->addTempoMarker(
				m_nOldColumn, m_fOldBpm
			);
		}
		else {
			HydrogenApp::pEngine()->getCoreActionController()->deleteTempoMarker( m_nNewColumn );
		}
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditorPositionRuler()
			->updateEditor();
	}

	virtual void redo()
	{
		if ( m_nOldColumn != m_nNewColumn ) {
			HydrogenApp::pEngine()->getCoreActionController()->deleteTempoMarker( m_nOldColumn );
		}
		HydrogenApp::pEngine()->getCoreActionController()->addTempoMarker( m_nNewColumn, m_fNewBpm );
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditorPositionRuler()
			->updateEditor();
	}

   private:
	int m_nOldColumn;
	int m_nNewColumn;
	float m_fOldBpm;
	float m_fNewBpm;
	bool m_bTempoMarkerPresent;
};

/** \ingroup docGUI*/
class SE_deleteTimelineAction : public QUndoCommand {
   public:
	SE_deleteTimelineAction( int nColumn, float fBpm )
	{
		setText( QObject::tr( "Delete tempo marker" ) );
		m_nColumn = nColumn;
		m_fBpm = fBpm;
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->addTempoMarker( m_nColumn, m_fBpm );
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditorPositionRuler()
			->updateEditor();
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->deleteTempoMarker( m_nColumn );
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->getSongEditorPositionRuler()
			->updateEditor();
	}

   private:
	int m_nColumn;
	float m_fBpm;
};

/** \ingroup docGUI*/
class SE_editTagAction : public QUndoCommand {
   public:
	SE_editTagAction(
		const QString& sText,
		const QString& sOldText,
		int nPosition
	)
	{
		setText( QObject::tr( "Edit timeline tag" ) );
		m_sText = sText;
		m_sOldText = sOldText;
		m_nPosition = nPosition;
	}
	virtual void undo()
	{
		if ( !m_sOldText.isEmpty() ) {
			HydrogenApp::pEngine()->getCoreActionController()->addTag( m_nPosition, m_sOldText );
		}
		else {
			HydrogenApp::pEngine()->getCoreActionController()->deleteTag( m_nPosition );
		}
	}

	virtual void redo()
	{
		if ( !m_sText.isEmpty() ) {
			HydrogenApp::pEngine()->getCoreActionController()->addTag( m_nPosition, m_sText );
		}
		else {
			HydrogenApp::pEngine()->getCoreActionController()->deleteTag( m_nPosition );
		}
	}

   private:
	QString m_sText;
	QString m_sOldText;
	int m_nPosition;
};

/** \ingroup docGUI*/
class SE_tempoChangeAction : public QUndoCommand {
   public:
	SE_tempoChangeAction( float fNewBpm, float fOldBpm )
	{
		setText( HydrogenApp::get_instance()
					 ->getCommonStrings()
					 ->getTempoChangeAction() );
		m_fNewBpm = fNewBpm;
		m_fOldBpm = fOldBpm;
	}
	virtual void undo() { HydrogenApp::pEngine()->getCoreActionController()->setBpm( m_fOldBpm ); }

	virtual void redo() { HydrogenApp::pEngine()->getCoreActionController()->setBpm( m_fNewBpm ); }

   private:
	float m_fNewBpm;
	float m_fOldBpm;
};

/** \ingroup docGUI
 * Switches between pattern and song mode. The mode is stored in the song. */
class SE_setSongModeAction : public QUndoCommand {
   public:
	explicit SE_setSongModeAction( H2Core::Song::Mode newMode )
		: m_newMode( newMode )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		setText(
			newMode == H2Core::Song::Mode::Song
				? pCommonStrings->getSongMode()
				: pCommonStrings->getPatternMode()
		);
	}
	virtual void undo() { activate( m_newMode != H2Core::Song::Mode::Song ); }
	virtual void redo() { activate( m_newMode == H2Core::Song::Mode::Song ); }

   private:
	static void activate( bool bSongMode )
	{
		HydrogenApp::pEngine()->getCoreActionController()->activateSongMode(
			bSongMode
		);
	}

	H2Core::Song::Mode m_newMode;
};

/** Enables or disables looping of the song. */
class SE_setLoopModeAction : public QUndoCommand {
   public:
	/** @a sText is the status message of the toolbar button. */
	SE_setLoopModeAction( bool bActivate, const QString& sText )
		: m_bActivate( bActivate )
	{
		setText( sText );
	}
	virtual void undo() { activate( !m_bActivate ); }
	virtual void redo() { activate( m_bActivate ); }

   private:
	static void activate( bool bActivate )
	{
		HydrogenApp::pEngine()->getCoreActionController()->activateLoopMode(
			bActivate
		);
	}

	bool m_bActivate;
};

/** Activates or deactivates the Timeline. */
class SE_activateTimelineAction : public QUndoCommand {
   public:
	/** @a sText is the status message of the Timeline button. */
	SE_activateTimelineAction( bool bActivate, const QString& sText )
		: m_bActivate( bActivate )
	{
		setText( sText );
	}
	virtual void undo() { activate( !m_bActivate ); }
	virtual void redo() { activate( m_bActivate ); }

   private:
	static void activate( bool bActivate )
	{
		HydrogenApp::pEngine()->getCoreActionController()->activateTimeline(
			bActivate
		);
		HydrogenApp::pEngine()->setSongModified( true );
	}

	bool m_bActivate;
};

/** Selected or stacked pattern mode, as its buttons in the song editor
 * set it. */
class SE_setPatternModeAction : public QUndoCommand {
   public:
	SE_setPatternModeAction(
		H2Core::Song::PatternMode oldMode,
		H2Core::Song::PatternMode newMode
	)
		: m_oldMode( oldMode ), m_newMode( newMode )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		setText(
			newMode == H2Core::Song::PatternMode::Stacked
				? pCommonStrings->getStackedPatternMode()
				: pCommonStrings->getSelectedPatternMode()
		);
	}
	virtual void undo() { HydrogenApp::pEngine()->setPatternMode( m_oldMode ); }
	virtual void redo() { HydrogenApp::pEngine()->setPatternMode( m_newMode ); }

   private:
	H2Core::Song::PatternMode m_oldMode;
	H2Core::Song::PatternMode m_newMode;
};

/** Locks or unlocks the pattern editor in song mode. */
class SE_setPatternEditorLockedAction : public QUndoCommand {
   public:
	SE_setPatternEditorLockedAction( bool bLocked ) : m_bLocked( bLocked )
	{
		setText( HydrogenApp::get_instance()
					 ->getCommonStrings()
					 ->getActionTogglePatternEditorLock() );
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->setIsPatternEditorLocked( !m_bLocked );
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->setIsPatternEditorLocked( m_bLocked );
	}

   private:
	bool m_bLocked;
};

// ~time line commands
//=====================================================================================================================================
// pattern editor commands

/** \ingroup docGUI*/
/** Selects an entry of the grid resolution combo box of the pattern
 * editor. */
class SE_setGridResolutionAction : public QUndoCommand {
   public:
	SE_setGridResolutionAction(
		int nOldIndex,
		int nNewIndex,
		const QString& sText
	)
		: m_nOldIndex( nOldIndex ), m_nNewIndex( nNewIndex )
	{
		setText( sText );
	}
	virtual void undo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->setGridResolutionIndex( m_nOldIndex );
	}
	virtual void redo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->setGridResolutionIndex( m_nNewIndex );
	}

   private:
	int m_nOldIndex;
	int m_nNewIndex;
};

class SE_addOrRemoveNoteAction : public QUndoCommand {
   public:
	SE_addOrRemoveNoteAction(
		int nColumn,
		H2Core::Instrument::Id id,
		const H2Core::Instrument::Type& sType,
		int nPatternNumber,
		int nOldLength,
		float fOldVelocity,
		float fOldPan,
		float fOldLeadLag,
		H2Core::Note::Key oldKey,
		H2Core::Note::Octave oldOctave,
		float fOldProbability,
		Editor::Action action,
		bool bIsNoteOff,
		bool bIsMappedToDrumkit,
		Editor::ActionModifier modifier = Editor::ActionModifier::None
	)
	{
		if ( action == Editor::Action::Delete ) {
			setText( QString( "%1 [column: %2, id: %3, type: %4, pattern: %5]" )
						 .arg( QObject::tr( "Delete note" ) )
						 .arg( nColumn )
						 .arg( static_cast<int>( id ) )
						 .arg( sType )
						 .arg( nPatternNumber ) );
		}
		else {
			setText( QString( "%1 [column: %2, id: %3, type: %4, pattern: %5]" )
						 .arg( QObject::tr( "Add note" ) )
						 .arg( nColumn )
						 .arg( static_cast<int>( id ) )
						 .arg( sType )
						 .arg( nPatternNumber ) );
		}
		m_nColumn = nColumn;
		m_id = id;
		m_sType = sType;
		m_nPatternNumber = nPatternNumber;
		m_nOldLength = nOldLength;
		m_fOldVelocity = fOldVelocity;
		m_fOldPan = fOldPan;
		m_fOldLeadLag = fOldLeadLag;
		m_oldKey = oldKey;
		m_oldOctave = oldOctave;
		m_fOldProbability = fOldProbability;
		m_action = action;
		m_bIsNoteOff = bIsNoteOff;
		m_bIsMappedToDrumkit = bIsMappedToDrumkit;
		m_modifier = modifier;
	}
	virtual void undo()
	{
		PatternEditor::addOrRemoveNoteAction(
			m_nColumn, m_id, m_sType, m_nPatternNumber, m_nOldLength,
			m_fOldVelocity, m_fOldPan, m_fOldLeadLag, m_oldKey, m_oldOctave,
			m_fOldProbability, Editor::undoAction( m_action ), m_bIsNoteOff,
			m_bIsMappedToDrumkit, m_modifier
		);
	}
	virtual void redo()
	{
		PatternEditor::addOrRemoveNoteAction(
			m_nColumn, m_id, m_sType, m_nPatternNumber, m_nOldLength,
			m_fOldVelocity, m_fOldPan, m_fOldLeadLag, m_oldKey, m_oldOctave,
			m_fOldProbability, m_action, m_bIsNoteOff, m_bIsMappedToDrumkit,
			m_modifier
		);
		// Only on the first redo the corresponding action is triggered.
		m_modifier = Editor::ActionModifier::None;
	}

   private:
	int m_nColumn;
	H2Core::Instrument::Id m_id;
	H2Core::Instrument::Type m_sType;
	int m_nPatternNumber;
	int m_nOldLength;
	float m_fOldVelocity;
	float m_fOldPan;
	float m_fOldLeadLag;
	H2Core::Note::Key m_oldKey;
	H2Core::Note::Octave m_oldOctave;
	float m_fOldProbability;
	Editor::Action m_action;
	bool m_bIsNoteOff;
	bool m_bIsMappedToDrumkit;
	Editor::ActionModifier m_modifier;
};

// Deselect some notes and overwrite them
/** \ingroup docGUI*/
class SE_patternSizeChangedAction : public QUndoCommand {
   public:
	SE_patternSizeChangedAction(
		int nNewLength,
		int nOldLength,
		double fNewDenominator,
		double fOldDenominator,
		int nSelectedPatternNumber
	)
	{
		setText( QObject::tr( "Altering the length of the current pattern" ) );
		m_nNewLength = nNewLength;
		m_nOldLength = nOldLength;
		m_fNewDenominator = fNewDenominator;
		m_fOldDenominator = fOldDenominator;
		m_nSelectedPatternNumber = nSelectedPatternNumber;
	}

	virtual void undo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->patternSizeChangedAction(
				m_nOldLength, m_fOldDenominator, m_nSelectedPatternNumber
			);
	}

	virtual void redo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->patternSizeChangedAction(
				m_nNewLength, m_fNewDenominator, m_nSelectedPatternNumber
			);
	}

   private:
	int m_nNewLength;
	int m_nOldLength;
	double m_fNewDenominator;
	double m_fOldDenominator;
	int m_nSelectedPatternNumber;
};

// Deselect some notes and overwrite them
/** \ingroup docGUI*/
class SE_deselectAndOverwriteNotesAction : public QUndoCommand {
   public:
	SE_deselectAndOverwriteNotesAction(
		const std::vector<std::shared_ptr<H2Core::Note> >& selected,
		const std::vector<std::shared_ptr<H2Core::Note> >& overwritten
	)
	{
		setText( QObject::tr( "Overwrite %1 notes" ).arg( overwritten.size() )
		);
		for ( auto ppNote : selected ) {
			if ( ppNote != nullptr ) {
				m_selected.push_back( std::make_shared<H2Core::Note>( ppNote )
				);
			}
		}
		for ( auto ppNote : overwritten ) {
			if ( ppNote != nullptr ) {
				m_overwritten.push_back( std::make_shared<H2Core::Note>( ppNote
				) );
			}
		}
	}

	~SE_deselectAndOverwriteNotesAction() {}

	virtual void undo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->getDrumPatternEditor()
			->undoDeselectAndOverwriteNotes( m_selected, m_overwritten );
	}

	virtual void redo()
	{
		HydrogenApp::get_instance()
			->getPatternEditorPanel()
			->getDrumPatternEditor()
			->deselectAndOverwriteNotes( m_selected, m_overwritten );
	}

   private:
	std::vector<std::shared_ptr<H2Core::Note> > m_selected;
	std::vector<std::shared_ptr<H2Core::Note> > m_overwritten;
};

/** \ingroup docGUI*/
class SE_editNotePropertiesAction : public QUndoCommand {
   public:
	SE_editNotePropertiesAction(
		const PatternEditor::Property& property,
		int nPatternNumber,
		int nColumn,
		H2Core::Instrument::Id id,
		H2Core::Instrument::Id nOldId,
		const H2Core::Instrument::Type& sType,
		const H2Core::Instrument::Type& sOldType,
		float fVelocity,
		float fOldVelocity,
		float fPan,
		float fOldPan,
		float fLeadLag,
		float fOldLeadLag,
		float fProbability,
		float fOldProbability,
		int nLength,
		int nOldLength,
		H2Core::Note::Key key,
		H2Core::Note::Key oldKey,
		H2Core::Note::Octave octave,
		H2Core::Note::Octave oldOctave
	)
		: m_property( property ),
		  m_nPatternNumber( nPatternNumber ),
		  m_nColumn( nColumn ),
		  m_id( id ),
		  m_oldId( nOldId ),
		  m_sType( sType ),
		  m_sOldType( sOldType ),
		  m_fVelocity( fVelocity ),
		  m_fOldVelocity( fOldVelocity ),
		  m_fPan( fPan ),
		  m_fOldPan( fOldPan ),
		  m_fLeadLag( fLeadLag ),
		  m_fOldLeadLag( fOldLeadLag ),
		  m_fProbability( fProbability ),
		  m_fOldProbability( fOldProbability ),
		  m_nLength( nLength ),
		  m_nOldLength( nOldLength ),
		  m_key( key ),
		  m_oldKey( oldKey ),
		  m_octaveKey( octave ),
		  m_oldOctaveKey( oldOctave )
	{
		setText( QObject::tr( "Edit note property %1" )
					 .arg( PatternEditor::propertyToQString( property ) ) );
	}
	virtual void undo()
	{
		PatternEditor::editNotePropertiesAction(
			m_property, m_nPatternNumber, m_nColumn, m_id, m_oldId, m_sType,
			m_sOldType, m_fOldVelocity, m_fOldPan, m_fOldLeadLag,
			m_fOldProbability, m_nOldLength, m_oldKey, m_key, m_oldOctaveKey,
			m_octaveKey
		);
	}
	virtual void redo()
	{
		PatternEditor::editNotePropertiesAction(
			m_property, m_nPatternNumber, m_nColumn, m_oldId, m_id, m_sOldType,
			m_sType, m_fVelocity, m_fPan, m_fLeadLag, m_fProbability, m_nLength,
			m_key, m_oldKey, m_octaveKey, m_oldOctaveKey
		);
	}

   private:
	PatternEditor::Property m_property;
	int m_nPatternNumber;
	int m_nColumn;
	/** Row selected in #DrumPatternEditor the moment the action was
	 * created. */
	H2Core::Instrument::Id m_id;
	H2Core::Instrument::Id m_oldId;
	H2Core::Instrument::Type m_sType;
	H2Core::Instrument::Type m_sOldType;
	float m_fVelocity;
	float m_fOldVelocity;
	float m_fPan;
	float m_fOldPan;
	float m_fLeadLag;
	float m_fOldLeadLag;
	float m_fProbability;
	float m_fOldProbability;
	int m_nLength;
	int m_nOldLength;
	H2Core::Note::Key m_key;
	H2Core::Note::Key m_oldKey;
	H2Core::Note::Octave m_octaveKey;
	H2Core::Note::Octave m_oldOctaveKey;
};

/** \ingroup docGUI*/
class SE_moveInstrumentAction : public QUndoCommand {
   public:
	SE_moveInstrumentAction( int nSourceIndex, int nTargetIndex )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		setText( QString( "%1 [%2] -> [%3]" )
					 .arg( pCommonStrings->getActionMoveInstrument() )
					 .arg( nSourceIndex )
					 .arg( nTargetIndex ) );
		m_nSourceIndex = nSourceIndex;
		m_nTargetIndex = nTargetIndex;
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->moveInstrument(
			m_nTargetIndex, m_nSourceIndex
		);
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->moveInstrument(
			m_nSourceIndex, m_nTargetIndex
		);
	}

   private:
	int m_nSourceIndex;
	int m_nTargetIndex;
};

// ~pattern editor commands

class SE_switchDrumkitAction : public QUndoCommand {
   public:
	/** Switching entire drumkits is a rather clean way to accomplish a
	 * number of different task. To still display the proper text in the
	 * undo history, this enum is used to indicate the intention calling
	 * this undo action. */
	enum class Type {
		/** Actual switching of two fully-fledge kits */
		SwitchDrumkit = 0,
		/** Replace the current kit with an empty one */
		NewDrumkit = 1,
		/** Editing properties of the current song's kit. */
		EditProperties = 2
	};

	SE_switchDrumkitAction(
		std::shared_ptr<H2Core::Drumkit> pNewDrumkit,
		std::shared_ptr<H2Core::Drumkit> pOldDrumkit,
		const Type& type,
		const QString& sComponentName = ""
	)
		: m_pNewDrumkit( pNewDrumkit ), m_pOldDrumkit( pOldDrumkit )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		switch ( type ) {
			case Type::SwitchDrumkit:
				setText( QString( "%1: [%2] -> [%3]" )
							 .arg( pCommonStrings->getActionSwitchDrumkit() )
							 .arg(
								 pOldDrumkit != nullptr ? pOldDrumkit->getName()
														: "nullptr"
							 )
							 .arg(
								 pNewDrumkit != nullptr ? pNewDrumkit->getName()
														: "nullptr"
							 ) );
				break;
			case Type::NewDrumkit:
				setText( pCommonStrings->getActionNewDrumkit() );
				break;
			case Type::EditProperties:
				setText( pCommonStrings->getActionEditDrumkitProperties() );
				break;
		}
	}
	virtual void undo()
	{
		SoundLibraryPanel::switchDrumkit( m_pOldDrumkit, m_pNewDrumkit );
	}
	virtual void redo()
	{
		SoundLibraryPanel::switchDrumkit( m_pNewDrumkit, m_pOldDrumkit );
	}

   private:
	std::shared_ptr<H2Core::Drumkit> m_pNewDrumkit;
	std::shared_ptr<H2Core::Drumkit> m_pOldDrumkit;
};

/** \ingroup docGUI*/
class SE_addInstrumentAction : public QUndoCommand {
   public:
	enum class Type {
		/** Create and add a new instrument */
		AddEmptyInstrument = 0,
		/** Add an instrument from another drumkit. */
		DropInstrument = 1,
		/** Duplicate an instrument already present in the drumkit */
		DuplicateInstrument = 2
	};
	SE_addInstrumentAction(
		std::shared_ptr<H2Core::Instrument> pInstrument,
		int nIndex,
		Type type,
		long nEventId
	)
		: m_pInstrument( pInstrument ),
		  m_nIndex( nIndex ),
		  m_nEventId( nEventId )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		switch ( type ) {
			case Type::AddEmptyInstrument:
				setText( pCommonStrings->getActionAddInstrument() );
				break;
			case Type::DropInstrument:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDropInstrument() )
							 .arg(
								 pInstrument != nullptr ? pInstrument->getName()
														: "nullptr"
							 ) );
			case Type::DuplicateInstrument:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDuplicateInstrument(
							 ) )
							 .arg(
								 pInstrument != nullptr ? pInstrument->getName()
														: "nullptr"
							 ) );
				break;
			default:
				___ERRORLOG( QString( "Unknown type [%1]" )
								 .arg( static_cast<int>( type ) ) );
		}
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->removeInstrument(
			m_pInstrument, m_nEventId
		);
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->addInstrument(
			m_pInstrument, m_nIndex, m_nEventId
		);
	}

   private:
	std::shared_ptr<H2Core::Instrument> m_pInstrument;
	/** `-1` indicates that the instrument will be appended. */
	int m_nIndex;
	long m_nEventId;
};

/** \ingroup docGUI*/
class SE_deleteInstrumentAction : public QUndoCommand {
   public:
	SE_deleteInstrumentAction(
		std::shared_ptr<H2Core::Instrument> pInstrument,
		int nIndex
	)
		: m_pInstrument( pInstrument ), m_nIndex( nIndex )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		setText( QString( "%1 [%2]" )
					 .arg( pCommonStrings->getActionDeleteInstrument() )
					 .arg( pInstrument->getName() ) );
	}
	~SE_deleteInstrumentAction() {}

	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->addInstrument(
			m_pInstrument, m_nIndex, H2Core::Event::nInvalidId
		);
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->removeInstrument(
			m_pInstrument, H2Core::Event::nInvalidId
		);
	}

   private:
	std::shared_ptr<H2Core::Instrument> m_pInstrument;
	int m_nIndex;
};

/** Instruments are self-contained units within a #H2Core::Drumkit. Each
 * #H2Core::Note carries a shared pointer to the #H2Core::Instrument used to
 * render it. Due to the latter we have to be careful when changing members of
 * an instrument, like adding/moving/removing #H2Core::InstrumentComponent or
 * #H2Core::InstrumentLayer. Instead, we just replace the instrument as a whole
 * in the drumkit. This way the one stored in the #H2Core::Note within the queue
 * of #H2Core::AudioEngine and #H2Core::Sampler is still valid. */
class SE_replaceInstrumentAction : public QUndoCommand {
   public:
	enum class Type {
		/** Replace the instrument with a copy containing an additional
		 * component */
		AddComponent,
		/** Replace the instrument with a copy containing a duplicate of an
		   already existing component. */
		DuplicateComponent,
		/** Replace the instrument with a copy from which one component was
		 * removed. */
		DeleteComponent,
		/** There must be at least one instrument in a drumkit. Instead of
		 * the deleting the last one, it will be replaced by an empty
		 * one. */
		DeleteLastInstrument,
		/** This could definitely be done more efficiently. But compared to
		 * altering other instrument parameters, its name will most probably
		 * only change very rarely. */
		RenameInstrument,
		/** At least one layer of one component was added. */
		AddLayer,
		/** The sample of one layer was replaced with a different one. */
		ReplaceLayer,
		/** An identical copy of the currently selected layer will be appended.
		 */
		DuplicateLayer,
		/** At least one layer of one component was deleted. */
		DeleteLayer,
		/** At least one layer of one component was editing via the
		 * SampleEditor. */
		EditLayer,
		/** The position of a layer was changed using drag'n'drop. */
		MoveLayer,
		/** Load a different sample as playback track. */
		AddPlaybackTrack,
		/** Drop the current playback track. */
		DeletePlaybackTrack,
		/** Change the playback track instrument using the SampleEditor. */
		EditPlaybackTrack
	};

	SE_replaceInstrumentAction(
		std::shared_ptr<H2Core::Instrument> pNew,
		std::shared_ptr<H2Core::Instrument> pOld,
		SE_replaceInstrumentAction::Type type,
		const QString& sName,
		const QString& sOldName = ""
	)
		: m_pNew( pNew ), m_pOld( pOld )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		switch ( type ) {
			case Type::AddComponent:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionAddComponent() )
							 .arg( sName ) );
				break;
			case Type::DuplicateComponent:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDuplicateComponent()
							 )
							 .arg( sName ) );
				break;
			case Type::DeleteComponent:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDeleteComponent() )
							 .arg( sName ) );
				break;
			case Type::DeleteLastInstrument:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDeleteInstrument() )
							 .arg( sName ) );
				break;
			case Type::RenameInstrument:
				setText( QString( "%1 [%2] -> [%3]" )
							 .arg( pCommonStrings->getActionRenameInstrument() )
							 .arg( sOldName )
							 .arg( sName ) );
				break;
			case Type::AddLayer:
				setText(
					QString( "%1 [%2]: [%3]" )
						.arg( pCommonStrings->getActionAddInstrumentLayer() )
						.arg( pNew != nullptr ? pNew->getName() : "nullptr" )
						.arg( sName )
				);
				break;
			case Type::ReplaceLayer:
				setText(
					QString( "%1 [%2]: [%3]" )
						.arg( pCommonStrings->getActionReplaceInstrumentLayer()
						)
						.arg( pNew != nullptr ? pNew->getName() : "nullptr" )
						.arg( sName )
				);
				break;
			case Type::DuplicateLayer:
				setText(
					QString( "%1 [%2]" )
						.arg( pCommonStrings->getActionDuplicateInstrumentLayer(
						) )
						.arg( pNew != nullptr ? pNew->getName() : "nullptr" )
				);
				break;
			case Type::DeleteLayer:
				setText(
					QString( "%1 [%2]: [%3]" )
						.arg( pCommonStrings->getActionDeleteInstrumentLayer() )
						.arg( pNew != nullptr ? pNew->getName() : "nullptr" )
						.arg( sName )
				);
				break;
			case Type::EditLayer:
				setText(
					QString( "%1 [%2]: [%3]" )
						.arg( pCommonStrings->getActionEditInstrumentLayer() )
						.arg( pNew != nullptr ? pNew->getName() : "nullptr" )
						.arg( sName )
				);
				break;
			case Type::MoveLayer:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionMoveInstrumentLayer(
							 ) )
							 .arg( sName ) );
				break;
			case Type::AddPlaybackTrack:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionAddPlaybackTrack() )
							 .arg( sName ) );
				break;
			case Type::DeletePlaybackTrack:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionDeletePlaybackTrack(
							 ) )
							 .arg( sName ) );
				break;
			case Type::EditPlaybackTrack:
				setText( QString( "%1 [%2]" )
							 .arg( pCommonStrings->getActionEditPlaybackTrack()
							 )
							 .arg( sName ) );
				break;
			default:
				___ERRORLOG( QString( "Unknown type [%1]" )
								 .arg( static_cast<int>( type ) ) );
		}
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->replaceInstrument( m_pOld, m_pNew );
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->replaceInstrument( m_pNew, m_pOld );
	}

   private:
	std::shared_ptr<H2Core::Instrument> m_pNew;
	std::shared_ptr<H2Core::Instrument> m_pOld;
};

class SE_renameComponentAction : public QUndoCommand {
   public:
	SE_renameComponentAction(
		const QString& sNewName,
		const QString& sOldName,
		int nInstrumentIdx,
		int nComponentId
	)
		: m_sNewName( sNewName ),
		  m_sOldName( sOldName ),
		  m_nInstrumentIdx( nInstrumentIdx ),
		  m_nComponentId( nComponentId )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		setText( QString( "%1: [%2] -> [%3]" )
					 .arg( pCommonStrings->getActionRenameComponent() )
					 .arg( sOldName )
					 .arg( sNewName ) );
	}
	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->renameComponent(
			m_nInstrumentIdx, m_nComponentId, m_sOldName
		);
	}
	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->renameComponent(
			m_nInstrumentIdx, m_nComponentId, m_sNewName
		);
	}

   private:
	QString m_sNewName;
	QString m_sOldName;
	int m_nInstrumentIdx;
	int m_nComponentId;
};

// ADR 0030 batch 2aa — the automation path view pushes these actions
// as the only write path for automation points: redo() crosses the
// IPC split via the CoreActionController commands (dual-apply on the
// mirror and the authoritative engine). A drag pushes one move action
// per mouse step under a shared undo context, coalescing the whole
// interaction into a single undo step.
/** \ingroup docGUI*/
class SE_automationPathAddPointAction : public QUndoCommand {
   public:
	SE_automationPathAddPointAction( float fX, float fY )
	{
		setText( QObject::tr( "Add point" ) );
		m_fX = fX;
		m_fY = fY;
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->removeAutomationPoint( m_fX );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->addAutomationPoint( m_fX, m_fY );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

   private:
	float m_fX;
	float m_fY;
};

/** \ingroup docGUI*/
class SE_automationPathRemovePointAction : public QUndoCommand {
   public:
	SE_automationPathRemovePointAction( float fX, float fY )
	{
		setText( QObject::tr( "Remove point" ) );
		m_fX = fX;
		m_fY = fY;
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->removeAutomationPoint( m_fX );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->addAutomationPoint( m_fX, m_fY );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

   private:
	float m_fX;
	float m_fY;
};

/** \ingroup docGUI*/
class SE_automationPathMovePointAction : public QUndoCommand {
   public:
	SE_automationPathMovePointAction(
		float fOldX,
		float fOldY,
		float fNewX,
		float fNewY
	)
	{
		setText( QObject::tr( "Move point" ) );
		m_fOldX = fOldX;
		m_fOldY = fOldY;
		m_fNewX = fNewX;
		m_fNewY = fNewY;
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->moveAutomationPoint( m_fOldX, m_fOldY, m_fNewX, m_fNewY );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()
			->getCoreActionController()
			->moveAutomationPoint( m_fNewX, m_fNewY, m_fOldX, m_fOldY );

		auto h2app = HydrogenApp::get_instance();
		h2app->getSongEditorPanel()->getAutomationPathView()->updateView();
	}

   private:
	float m_fOldX;
	float m_fOldY;
	float m_fNewX;
	float m_fNewY;
};

////////////////////////////////////////////////////////////////////////////////
// Playlist related actions.
class SE_addEntryToPlaylistAction : public QUndoCommand {
   public:
	SE_addEntryToPlaylistAction(
		std::shared_ptr<H2Core::PlaylistEntry> pEntry,
		int nIndex = -1
	)
		: m_pEntry( pEntry ), m_nIndex( nIndex )
	{
		setText( QObject::tr( "Add song to playlist" ) );
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->addToPlaylist( m_pEntry, m_nIndex );
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->removeFromPlaylist( m_pEntry, m_nIndex );
	}

   private:
	std::shared_ptr<H2Core::PlaylistEntry> m_pEntry;
	int m_nIndex;
};

class SE_removeEntryFromPlaylistAction : public QUndoCommand {
   public:
	SE_removeEntryFromPlaylistAction(
		std::shared_ptr<H2Core::PlaylistEntry> pEntry,
		int nIndex = -1
	)
		: m_pEntry( pEntry ), m_nIndex( nIndex )
	{
		setText( QObject::tr( "Remove song to playlist" ) );
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->removeFromPlaylist( m_pEntry, m_nIndex );
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->addToPlaylist( m_pEntry, m_nIndex );
	}

   private:
	std::shared_ptr<H2Core::PlaylistEntry> m_pEntry;
	int m_nIndex;
};

class SE_replacePlaylistAction : public QUndoCommand {
   public:
	SE_replacePlaylistAction( std::shared_ptr<H2Core::Playlist> pPlaylist )
		: m_pNewPlaylist( pPlaylist )
	{
		setText( QObject::tr( "Replace playlist" ) );

		m_pOldPlaylist = HydrogenApp::pEngine()->getPlaylist();
	}

	virtual void redo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPlaylist( m_pNewPlaylist );
		HydrogenApp::get_instance()
			->getMainForm()
			->setPreviousAutoSavePlaylistFile( "" );
	}

	virtual void undo()
	{
		HydrogenApp::pEngine()->getCoreActionController()->setPlaylist( m_pOldPlaylist );
		HydrogenApp::get_instance()
			->getMainForm()
			->setPreviousAutoSavePlaylistFile( "" );
	}

   private:
	std::shared_ptr<H2Core::Playlist> m_pNewPlaylist;
	std::shared_ptr<H2Core::Playlist> m_pOldPlaylist;
};

////////////////////////////////////////////////////////////////////////////////

class SE_addOrRemoveMidiEventsAction : public QUndoCommand {
   public:
	SE_addOrRemoveMidiEventsAction(
		int nRow,
		H2Core::MidiEvent::Type eventType,
		H2Core::Midi::Parameter eventParameter,
		std::shared_ptr<H2Core::MidiAction> pMidiAction,
		bool bAdd
	)
		: m_nRow( nRow ),
		  m_eventType( eventType ),
		  m_eventParameter( eventParameter ),
		  m_pMidiAction( pMidiAction ),
		  m_bAdd( bAdd )
	{
		setText( QObject::tr( "Add or remove an entry in the MIDI Action Table"
		) );
	}

	virtual void redo()
	{
		auto pMidiActionTable = HydrogenApp::get_instance()
									->getMainToolBar()
									->getMidiControlDialog()
									->getMidiActionTable();
		if ( m_bAdd ) {
			pMidiActionTable->insertRow(
				m_nRow, m_eventType, m_eventParameter, m_pMidiAction
			);
		}
		else {
			pMidiActionTable->removeRow( m_nRow );
		}
	}
	virtual void undo()
	{
		auto pMidiActionTable = HydrogenApp::get_instance()
									->getMainToolBar()
									->getMidiControlDialog()
									->getMidiActionTable();
		if ( !m_bAdd ) {
			pMidiActionTable->insertRow(
				m_nRow, m_eventType, m_eventParameter, m_pMidiAction
			);
		}
		else {
			pMidiActionTable->removeRow( m_nRow );
		}
	}

   private:
	int m_nRow;
	H2Core::MidiEvent::Type m_eventType;
	H2Core::Midi::Parameter m_eventParameter;
	std::shared_ptr<H2Core::MidiAction> m_pMidiAction;
	bool m_bAdd;
};

class SE_replaceMidiEventsAction : public QUndoCommand {
   public:
	SE_replaceMidiEventsAction(
		int nRow,
		H2Core::MidiEvent::Type newEventType,
		H2Core::MidiEvent::Type oldEventType,
		H2Core::Midi::Parameter newEventParameter,
		H2Core::Midi::Parameter oldEventParameter,
		std::shared_ptr<H2Core::MidiAction> pNewMidiAction,
		std::shared_ptr<H2Core::MidiAction> pOldMidiAction
	)
		: m_nRow( nRow ),
		  m_newEventType( newEventType ),
		  m_oldEventType( oldEventType ),
		  m_newEventParameter( newEventParameter ),
		  m_oldEventParameter( oldEventParameter ),
		  m_pNewMidiAction( pNewMidiAction ),
		  m_pOldMidiAction( pOldMidiAction )
	{
		setText( QObject::tr( "Replace an entry in the MIDI Action Table" ) );
	}

	virtual void redo()
	{
		HydrogenApp::get_instance()
			->getMainToolBar()
			->getMidiControlDialog()
			->getMidiActionTable()
			->replaceRow(
				m_nRow, m_newEventType, m_newEventParameter, m_pNewMidiAction
			);
	}
	virtual void undo()
	{
		HydrogenApp::get_instance()
			->getMainToolBar()
			->getMidiControlDialog()
			->getMidiActionTable()
			->replaceRow(
				m_nRow, m_oldEventType, m_oldEventParameter, m_pOldMidiAction
			);
	}

   private:
	int m_nRow;
	H2Core::MidiEvent::Type m_newEventType;
	H2Core::MidiEvent::Type m_oldEventType;
	H2Core::Midi::Parameter m_newEventParameter;
	H2Core::Midi::Parameter m_oldEventParameter;
	std::shared_ptr<H2Core::MidiAction> m_pNewMidiAction;
	std::shared_ptr<H2Core::MidiAction> m_pOldMidiAction;
};

////////////////////////////////////////////////////////////////////////////////

/** Short-cut action since slider changes are to most frequent loop changes. */
class SE_changeSliderAction : public QUndoCommand {
   public:
	SE_changeSliderAction(
		SampleEditor::Slider slider,
		long long nOldFrame,
		long long nNewFrame
	)
		: m_slider( slider ), m_nNewFrame( nNewFrame ), m_nOldFrame( nOldFrame )
	{
		setText( QString( "%1: [%2]" )
					 .arg( QObject::tr( "Modify slider in sample editor" ) )
					 .arg( SampleEditor::SliderToQString( slider ) ) );
	}

	virtual void redo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		if ( m_slider == SampleEditor::Slider::Start ) {
			pSampleEditor->setLoopStartFrame( m_nNewFrame );
		}
		else if ( m_slider == SampleEditor::Slider::Loop ) {
			pSampleEditor->setLoopLoopFrame( m_nNewFrame );
		}
		else if ( m_slider == SampleEditor::Slider::End ) {
			pSampleEditor->setLoopEndFrame( m_nNewFrame );
		}
	}
	virtual void undo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		if ( m_slider == SampleEditor::Slider::Start ) {
			pSampleEditor->setLoopStartFrame( m_nOldFrame );
		}
		else if ( m_slider == SampleEditor::Slider::Loop ) {
			pSampleEditor->setLoopLoopFrame( m_nOldFrame );
		}
		else if ( m_slider == SampleEditor::Slider::End ) {
			pSampleEditor->setLoopEndFrame( m_nOldFrame );
		}
	}

   private:
	SampleEditor::Slider m_slider;
	long long m_nOldFrame;
	long long m_nNewFrame;
};

/** More general action for all loop-specific stuff apart from frames. */
class SE_changeLoopsAction : public QUndoCommand {
   public:
	SE_changeLoopsAction(
		H2Core::Sample::Loops oldLoops,
		H2Core::Sample::Loops newLoops
	)
		: m_newLoops( newLoops ), m_oldLoops( oldLoops )
	{
		setText( QObject::tr( "Modify loop settings in sample editor" ) );
	}

	virtual void redo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->setLoops( m_newLoops );
	}
	virtual void undo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->setLoops( m_oldLoops );
	}

   private:
	H2Core::Sample::Loops m_oldLoops;
	H2Core::Sample::Loops m_newLoops;
};

class SE_changeRubberbandAction : public QUndoCommand {
   public:
	SE_changeRubberbandAction(
		H2Core::Sample::Rubberband oldRubberband,
		H2Core::Sample::Rubberband newRubberband
	)
		: m_newRubberband( newRubberband ), m_oldRubberband( oldRubberband )
	{
		setText( QObject::tr( "Modify loop settings in sample editor" ) );
	}

	virtual void redo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->setRubberband( m_newRubberband );
	}
	virtual void undo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->setRubberband( m_oldRubberband );
	}

   private:
	H2Core::Sample::Rubberband m_oldRubberband;
	H2Core::Sample::Rubberband m_newRubberband;
};

class SE_editEnvelopePointAction : public QUndoCommand {
   public:
	SE_editEnvelopePointAction(
		H2Core::EnvelopePoint point,
		SampleEditor::EnvelopeType envelopeType,
		Editor::Action action
	)
		: m_point( point ), m_envelopType( envelopeType ), m_action( action )
	{
		setText( QString( "%1: [%2]" )
					 .arg( HydrogenApp::get_instance()
							   ->getCommonStrings()
							   ->getActionEditEnvelopePoint() )
					 .arg( SampleEditor::EnvelopeTypeToQString( envelopeType ) )
		);
	}

	virtual void redo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->editEnvelopePoint( m_point, m_envelopType, m_action );
	}
	virtual void undo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->editEnvelopePoint(
			m_point, m_envelopType, Editor::undoAction( m_action )
		);
	}

   private:
	H2Core::EnvelopePoint m_point;
	SampleEditor::EnvelopeType m_envelopType;
	Editor::Action m_action;
};

class SE_moveEnvelopePointAction : public QUndoCommand {
   public:
	SE_moveEnvelopePointAction(
		H2Core::EnvelopePoint oldPoint,
		H2Core::EnvelopePoint newPoint,
		SampleEditor::EnvelopeType envelopeType
	)
		: m_oldPoint( oldPoint ),
		  m_newPoint( newPoint ),
		  m_envelopType( envelopeType )
	{
		setText(
			QString( "%1: [%2]" )
				.arg( QObject::tr( "Move envelope point in sample editor" ) )
				.arg( SampleEditor::EnvelopeTypeToQString( envelopeType ) )
		);
	}

	virtual void redo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->moveEnvelopePoint(
			m_oldPoint, m_newPoint, m_envelopType
		);
	}
	virtual void undo()
	{
		auto pSampleEditor = HydrogenApp::get_instance()->getSampleEditor();
		if ( pSampleEditor == nullptr ) {
			return;
		}
		pSampleEditor->moveEnvelopePoint(
			m_newPoint, m_oldPoint, m_envelopType
		);
	}

   private:
	H2Core::EnvelopePoint m_oldPoint;
	H2Core::EnvelopePoint m_newPoint;
	SampleEditor::EnvelopeType m_envelopType;
};

class SE_modifyCustomLibraryDirsAction : public QUndoCommand {
   public:
	enum class Action { Add, Remove };
	SE_modifyCustomLibraryDirsAction( const QString& sDirPath, Action action )
		: m_sDirPath( sDirPath ), m_action( action )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sText;
		if ( action == Action::Add ) {
			sText = pCommonStrings->getMenuActionAddDirToSoundLibrary();
		}
		else {
			sText = pCommonStrings->getMenuActionRemoveDirFromSoundLibrary();
		}
		setText( QString( "%1: [%2]" ).arg( sText ).arg( sDirPath ) );
	}

	virtual void redo()
	{
		if ( m_action == Action::Add ) {
			SoundLibraryTree::addDirToLibrary( m_sDirPath );
		}
		else {
			SoundLibraryTree::removeDirFromLibrary( m_sDirPath );
		}
	}
	virtual void undo()
	{
		if ( m_action == Action::Add ) {
			SoundLibraryTree::removeDirFromLibrary( m_sDirPath );
		}
		else {
			SoundLibraryTree::addDirToLibrary( m_sDirPath );
		}
	}

   private:
	QString m_sDirPath;
	Action m_action;
};

////////////////////////////////////////////////////////////////////////////////
// mixer commands

/** Thin undo wrapper for a mixer-strip edit (volume / pan / mute / solo). It
 * routes through the existing #H2Core::CoreActionController strip commands, so
 * the edit becomes undoable (and, in editor mode, IPC-routable) instead of
 * mutating the engine directly. The strip is addressed by its list position
 * (#m_nStrip), matching the CoreActionController strip API.
 *
 * A continuous drag pushes one command per value change; these are coalesced
 * into a single undo step by the caller passing a per-strip-per-property undo
 * context (`mixer:<line>:<property>`) to HydrogenApp::pushUndoCommand(), closed
 * by HydrogenApp::endUndoContext() when the pointer leaves the strip — the same
 * mechanism the editors use (see Widgets/EditorBase.h). No mergeWith() here.
 *
 * \ingroup docGUI */
class SE_setStripPropertyAction : public QUndoCommand {
   public:
	enum class Property { Volume, Pan, Mute, Solo };

	SE_setStripPropertyAction( int nStrip, Property property,
							   float fOldValue, float fNewValue )
		: m_nStrip( nStrip )
		, m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sName;
		switch ( property ) {
			case Property::Volume: sName = pCommonStrings->getActionSetStripVolume(); break;
			case Property::Pan:    sName = pCommonStrings->getActionSetStripPan(); break;
			case Property::Mute:   sName = pCommonStrings->getActionToggleStripMute(); break;
			case Property::Solo:   sName = pCommonStrings->getActionToggleStripSolo(); break;
		}
		setText( QString( "%1 [%2]" ).arg( sName ).arg( nStrip ) );
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::Volume:
				pController->setStripVolume( m_nStrip, fValue, true );
				break;
			case Property::Pan:
				pController->setStripPanSym( m_nStrip, fValue, true );
				break;
			case Property::Mute:
				pController->setStripIsMuted( m_nStrip, fValue != 0.0f, true );
				break;
			case Property::Solo:
				pController->setStripIsSoloed( m_nStrip, fValue != 0.0f, true );
				break;
		}
	}

	int m_nStrip;
	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

/** Thin undo wrapper for a master-strip / song-wide edit (master volume & mute,
 * humanize velocity/time, swing). Like #SE_setStripPropertyAction it routes
 * through #H2Core::CoreActionController so the edit is undoable (and, in editor
 * mode, IPC-routable); a drag coalesces into one undo step via the per-property
 * undo context (`master:<property>`) the caller passes to
 * HydrogenApp::pushUndoCommand(), closed by HydrogenApp::endUndoContext() when
 * the pointer leaves the strip.
 *
 * \ingroup docGUI */
class SE_setMasterPropertyAction : public QUndoCommand {
   public:
	enum class Property { Volume, HumanizeVelocity, HumanizeTime, Swing, Mute };

	SE_setMasterPropertyAction( Property property, float fOldValue,
								float fNewValue )
		: m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sName;
		switch ( property ) {
			case Property::Volume:
				sName = pCommonStrings->getActionSetMasterVolume(); break;
			case Property::HumanizeVelocity:
				sName = pCommonStrings->getActionSetHumanizeVelocity(); break;
			case Property::HumanizeTime:
				sName = pCommonStrings->getActionSetHumanizeTime(); break;
			case Property::Swing:
				sName = pCommonStrings->getActionSetSwing(); break;
			case Property::Mute:
				sName = pCommonStrings->getActionToggleMasterMute(); break;
		}
		setText( sName );
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::Volume:
				pController->setMasterVolume( fValue );
				break;
			case Property::HumanizeVelocity:
				pController->setHumanizeVelocity( fValue );
				break;
			case Property::HumanizeTime:
				pController->setHumanizeTime( fValue );
				break;
			case Property::Swing:
				pController->setSwing( fValue );
				break;
			case Property::Mute:
				pController->setMasterIsMuted( fValue != 0.0f );
				break;
		}
	}

	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

/** Undo wrapper for the playback-track volume fader and mute button
 * (SongEditorPanel). The playback track is a single special instrument, not part
 * of the drumkit instrument list, so it needs no index. Routes through the
 * #H2Core::CoreActionController playback-track setters. A volume drag coalesces
 * into one undo step via the "playbackTrack:volume" undo context, closed by
 * HydrogenApp::endUndoContext() when the pointer leaves the panel.
 *
 * \ingroup docGUI */
class SE_setPlaybackTrackPropertyAction : public QUndoCommand {
   public:
	enum class Property { Volume, Mute };

	SE_setPlaybackTrackPropertyAction( Property property, float fOldValue,
									   float fNewValue )
		: m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		switch ( property ) {
			case Property::Volume:
				setText( pCommonStrings->getActionSetPlaybackTrackVolume() );
				break;
			case Property::Mute:
				setText( pCommonStrings->getActionTogglePlaybackTrackMute() );
				break;
		}
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::Volume:
				pController->setPlaybackTrackVolume( fValue );
				break;
			case Property::Mute:
				pController->setPlaybackTrackMuted( fValue != 0.0f );
				break;
		}
	}

	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

/** Thin undo wrapper for an instrument-parameter edit from the InstrumentEditor
 * rotaries (gain, pitch offset, random pitch, filter cutoff/resonance, ADSR).
 * Routes through the per-parameter #H2Core::CoreActionController setters (which
 * resolve the instrument by index, apply, and emit InstrumentParametersChanged
 * so the editor refreshes), so the edit is undoable and IPC-routable. A drag
 * coalesces into one undo step via the per-instrument-per-property undo context
 * (`instrument:<index>:<property>`) the caller passes to
 * HydrogenApp::pushUndoCommand(), closed by HydrogenApp::endUndoContext() when
 * the pointer leaves the editor.
 *
 * \ingroup docGUI */
class SE_setInstrumentPropertyAction : public QUndoCommand {
   public:
	enum class Property { Gain, PitchOffset, RandomPitch, FilterCutoff,
						  FilterResonance, Attack, Decay, Sustain, Release,
						  FilterActive, MuteGroup, StopNotes, ApplyVelocity,
						  HihatGroup, LowerCc, HigherCc, MidiOutChannel,
						  MidiOutNote };

	SE_setInstrumentPropertyAction( int nInstrument, Property property,
									float fOldValue, float fNewValue )
		: m_nInstrument( nInstrument )
		, m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sName;
		switch ( property ) {
			case Property::Gain: sName = pCommonStrings->getActionSetInstrumentGain(); break;
			case Property::PitchOffset: sName = pCommonStrings->getActionSetInstrumentPitch(); break;
			case Property::RandomPitch: sName = pCommonStrings->getActionSetRandomPitch(); break;
			case Property::FilterCutoff: sName = pCommonStrings->getActionSetFilterCutoff(); break;
			case Property::FilterResonance: sName = pCommonStrings->getActionSetFilterResonance(); break;
			case Property::Attack: sName = pCommonStrings->getActionSetAttack(); break;
			case Property::Decay: sName = pCommonStrings->getActionSetDecay(); break;
			case Property::Sustain: sName = pCommonStrings->getActionSetSustain(); break;
			case Property::Release: sName = pCommonStrings->getActionSetRelease(); break;
			case Property::FilterActive: sName = pCommonStrings->getActionToggleFilter(); break;
			case Property::MuteGroup: sName = pCommonStrings->getActionSetMuteGroup(); break;
			case Property::StopNotes: sName = pCommonStrings->getActionToggleStopNotes(); break;
			case Property::ApplyVelocity: sName = pCommonStrings->getActionToggleApplyVelocity(); break;
			case Property::HihatGroup: sName = pCommonStrings->getActionSetHihatGroup(); break;
			case Property::LowerCc: sName = pCommonStrings->getActionSetHihatMinRange(); break;
			case Property::HigherCc: sName = pCommonStrings->getActionSetHihatMaxRange(); break;
			case Property::MidiOutChannel: sName = pCommonStrings->getActionSetMidiOutChannel(); break;
			case Property::MidiOutNote: sName = pCommonStrings->getActionSetMidiOutNote(); break;
		}
		setText( QString( "%1 [%2]" ).arg( sName ).arg( nInstrument ) );
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::Gain:
				pController->setInstrumentGain( m_nInstrument, fValue ); break;
			case Property::PitchOffset:
				pController->setInstrumentPitch( m_nInstrument, fValue ); break;
			case Property::RandomPitch:
				pController->setInstrumentRandomPitch( m_nInstrument, fValue ); break;
			case Property::FilterCutoff:
				pController->setInstrumentFilterCutoff( m_nInstrument, fValue ); break;
			case Property::FilterResonance:
				pController->setInstrumentFilterResonance( m_nInstrument, fValue ); break;
			case Property::Attack:
				pController->setInstrumentAttack( m_nInstrument, fValue ); break;
			case Property::Decay:
				pController->setInstrumentDecay( m_nInstrument, fValue ); break;
			case Property::Sustain:
				pController->setInstrumentSustain( m_nInstrument, fValue ); break;
			case Property::Release:
				pController->setInstrumentRelease( m_nInstrument, fValue ); break;
			case Property::FilterActive:
				pController->setInstrumentFilterActive( m_nInstrument, fValue != 0.0f ); break;
			case Property::MuteGroup:
				pController->setInstrumentMuteGroup( m_nInstrument, static_cast<int>( fValue ) ); break;
			case Property::StopNotes:
				pController->setInstrumentStopNotes( m_nInstrument, fValue != 0.0f ); break;
			case Property::ApplyVelocity:
				pController->setInstrumentApplyVelocity( m_nInstrument, fValue != 0.0f ); break;
			case Property::HihatGroup:
				pController->setInstrumentHihatGroup( m_nInstrument, static_cast<int>( fValue ) ); break;
			case Property::LowerCc:
				pController->setInstrumentLowerCc( m_nInstrument, static_cast<int>( fValue ) ); break;
			case Property::HigherCc:
				pController->setInstrumentHigherCc( m_nInstrument, static_cast<int>( fValue ) ); break;
			case Property::MidiOutChannel:
				pController->setInstrumentMidiOutChannel(
					m_nInstrument,
					H2Core::Midi::channelFromInt( static_cast<int>( fValue ) ),
					H2Core::Event::nInvalidId
				);
				break;
			case Property::MidiOutNote:
				pController->setInstrumentMidiOutNote(
					m_nInstrument,
					H2Core::Midi::noteFromIntClamp( static_cast<int>( fValue )
					),
					H2Core::Event::nInvalidId
				);
				break;
		}
	}

	int m_nInstrument;
	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

/** Thin undo wrapper for a component-property edit (mute / solo / gain) from the
 * ComponentView. Routes through the per-parameter CoreActionController component
 * setters (resolve by instrument+component index, apply, emit
 * InstrumentParametersChanged, mark the kit modified), so it is undoable and
 * IPC-routable. A drag coalesces via the undo context
 * (`component:<instrument>:<component>:<property>`) the caller passes.
 *
 * \ingroup docGUI */
class SE_setComponentPropertyAction : public QUndoCommand {
   public:
	enum class Property { IsMuted, IsSoloed, Gain, Selection };

	SE_setComponentPropertyAction( int nInstrument, int nComponent,
								   Property property, float fOldValue,
								   float fNewValue )
		: m_nInstrument( nInstrument )
		, m_nComponent( nComponent )
		, m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sName;
		switch ( property ) {
			case Property::IsMuted: sName = pCommonStrings->getActionToggleComponentMute(); break;
			case Property::IsSoloed: sName = pCommonStrings->getActionToggleComponentSolo(); break;
			case Property::Gain: sName = pCommonStrings->getActionSetComponentGain(); break;
			case Property::Selection: sName = pCommonStrings->getActionSetSampleSelection(); break;
		}
		setText( QString( "%1 [%2:%3]" ).arg( sName ).arg( nInstrument )
				 .arg( nComponent ) );
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::IsMuted:
				pController->setComponentIsMuted( m_nInstrument, m_nComponent, fValue != 0.0f ); break;
			case Property::IsSoloed:
				pController->setComponentIsSoloed( m_nInstrument, m_nComponent, fValue != 0.0f ); break;
			case Property::Gain:
				pController->setComponentGain( m_nInstrument, m_nComponent, fValue ); break;
			case Property::Selection:
				pController->setComponentSelection( m_nInstrument, m_nComponent, static_cast<int>( fValue ) ); break;
		}
	}

	int m_nInstrument;
	int m_nComponent;
	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

/** Thin undo wrapper for a layer-property edit (mute / solo / gain / pitch /
 * velocity range) from the ComponentView / LayerPreview. Routes through the
 * per-parameter CoreActionController layer setters; a drag coalesces via the
 * undo context (`layer:<instrument>:<component>:<layer>:<property>`).
 *
 * \ingroup docGUI */
class SE_setLayerPropertyAction : public QUndoCommand {
   public:
	enum class Property { IsMuted, IsSoloed, Gain, PitchOffset, StartVelocity,
						  EndVelocity };

	SE_setLayerPropertyAction( int nInstrument, int nComponent, int nLayer,
							   Property property, float fOldValue,
							   float fNewValue )
		: m_nInstrument( nInstrument )
		, m_nComponent( nComponent )
		, m_nLayer( nLayer )
		, m_property( property )
		, m_fOldValue( fOldValue )
		, m_fNewValue( fNewValue )
	{
		const auto pCommonStrings =
			HydrogenApp::get_instance()->getCommonStrings();
		QString sName;
		switch ( property ) {
			case Property::IsMuted: sName = pCommonStrings->getActionToggleLayerMute(); break;
			case Property::IsSoloed: sName = pCommonStrings->getActionToggleLayerSolo(); break;
			case Property::Gain: sName = pCommonStrings->getActionSetLayerGain(); break;
			case Property::PitchOffset: sName = pCommonStrings->getActionSetLayerPitch(); break;
			case Property::StartVelocity: sName = pCommonStrings->getActionSetLayerVelocityStart(); break;
			case Property::EndVelocity: sName = pCommonStrings->getActionSetLayerVelocityEnd(); break;
		}
		setText( QString( "%1 [%2:%3:%4]" ).arg( sName ).arg( nInstrument )
				 .arg( nComponent ).arg( nLayer ) );
	}

	virtual void redo() override { apply( m_fNewValue ); }
	virtual void undo() override { apply( m_fOldValue ); }

   private:
	void apply( float fValue ) {
		auto pController = HydrogenApp::pEngine()->getCoreActionController();
		if ( pController == nullptr ) {
			return;
		}
		switch ( m_property ) {
			case Property::IsMuted:
				pController->setLayerIsMuted( m_nInstrument, m_nComponent, m_nLayer, fValue != 0.0f ); break;
			case Property::IsSoloed:
				pController->setLayerIsSoloed( m_nInstrument, m_nComponent, m_nLayer, fValue != 0.0f ); break;
			case Property::Gain:
				pController->setLayerGain( m_nInstrument, m_nComponent, m_nLayer, fValue ); break;
			case Property::PitchOffset:
				pController->setLayerPitchOffset( m_nInstrument, m_nComponent, m_nLayer, fValue ); break;
			case Property::StartVelocity:
				pController->setLayerStartVelocity( m_nInstrument, m_nComponent, m_nLayer, fValue ); break;
			case Property::EndVelocity:
				pController->setLayerEndVelocity( m_nInstrument, m_nComponent, m_nLayer, fValue ); break;
		}
	}

	int m_nInstrument;
	int m_nComponent;
	int m_nLayer;
	Property m_property;
	float m_fOldValue;
	float m_fNewValue;
};

#endif	// H2C_UNDOACTIONS_H
