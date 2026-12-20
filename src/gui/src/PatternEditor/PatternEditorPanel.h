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


#ifndef H2C_PATTERN_EDITOR_PANEL_H
#define H2C_PATTERN_EDITOR_PANEL_H

#include <memory>
#include <utility>
#include <vector>

#include <core/Basics/Instrument.h>
#include <core/Basics/Note.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>
#include <core/AudioEngine/AudioEngine.h>

#include "PatternEditor.h"
#include "../EventListener.h"
#include "../Widgets/EditorDefs.h"
#include "../Widgets/LCDCombo.h"
#include "../Widgets/WidgetWithScalableFont.h"

namespace H2Core {
	class GridPoint;
}

class Button;
class ClickableLabel;
class DrumPatternEditor;
class Fader;
class LCDSpinBox;
class MidiLearnableToolButton;
class NotePropertiesRuler;
class PatternEditorRuler;
class PatternEditorSidebar;
class PianoRollEditor;

/** Properties of a single row in #DrumPatternEditor.
 *
 * It is used to correlate an instrument ID and instrument type with a row in
 * the editor. Since either of them can be absent, this struct helps to all
 * widgets in the pattern editor part to decided which #H2Core::Note to render
 * based on the currently selected row of #DrumPatternEditor.
 *
 * In addition, it also carries state parameters for the actual row in
 * #DrumPatternEditor. */
struct DrumPatternRow {
	explicit DrumPatternRow() noexcept;
	explicit DrumPatternRow(
		H2Core::Instrument::Id id,
		const H2Core::Instrument::Type& sType,
		bool bAlternate,
		bool bMappedToDrumkit,
		bool bPlaysBackAudio
	) noexcept;

	bool contains( std::shared_ptr<H2Core::Note> pNote ) const;

	/** Associated #H2Core::Instrument::m_id in the current #H2Core::Drumkit.
	 *
	 * If set to #Instrument::EmptyId, the row does not correspond to any. This
	 * happens in case #H2Core::Note were created with a different
	 * #H2Core::Drumkit using an instrument type not present in the current one.
	 * The note can not be played back with the current kit but can be
	 * copy/pasted etc. like a regular one.
	 *
	 * Single source of truth for the current instrument ID is
	 * #H2Core::Hydrogen::m_nSelectedInstrumentNumber.
	 * #PatternEditorPanel::m_nSelectedRowDB in combination with
	 * #PatternEditorPanel::m_db serves only as a copy. (This is done as the
	 * current instrument is important to the core itself when rendering
	 * incoming MIDI notes.)
	 *
	 * Null element: #Instrument::EmptyId */
	H2Core::Instrument::Id id;
	/** Associated #H2Core::Instrument::Type.
	 *
	 * If set to an empty string, the row does not correspond to any. This
	 * happens in case #H2Core::Note were created for an #H2Core::Instrument not
	 * associated with a type yet, e.g. an import of a custom legacy (pre 2.0)
	 * kit.
	 *
	 * Single source of truth for the current instrument type is
	 * #PatternEditorPanel::m_nSelectedRowDB in combination with
	 * #PatternEditorPanel::m_db.
	 *
	 * Null element: "" (empty string) */
	H2Core::Instrument::Type sType;

	/** Odd number rows will be painted in an alternate color to make the
	 * visually distinct. */
	bool bAlternate;

	/** Whether the row is associated with an instrument of the current
	 * drumkit. If note won't be played back. */
	bool bMappedToDrumkit;

	/** Whether the row is associated with an instrument currently rendering
	 * sounds (not muted, not shadowed by soloing another instrment). The notes
	 * contained, however, could be muted regardless of this variable due to
	 * e.g. mute group settings of the corresponding instrument. */
	bool bPlaysBackAudio;

	QString toQString( const QString& sPrefix = "", bool bShort = true ) const;
};

namespace H2Core {
class Note;
class Pattern;
}  // namespace H2Core

/** Central widget bundling all individual parts of the pattern editor, serving
 * as the single source of truth for their most important properties, and
 * provided a number of buttons in a panel. */
/** \ingroup docGUI*/
class PatternEditorPanel : public QWidget,
						   protected WidgetWithScalableFont<8, 10, 12>,
						   public EventListener,
						   public H2Core::Object<PatternEditorPanel> {
	H2_OBJECT( PatternEditorPanel )
	Q_OBJECT

   public:
	static constexpr int nButtonHeight = 26;
	static constexpr int nButtonWidth = 32;
	static constexpr int nToolBarBorder = 1;
	static constexpr int nToolBarHeight = 28;
	static constexpr int nToolBarMargin = 2;
	static constexpr int nToolBarScaling = 134;
	static constexpr int nToolBarSpacing = 3;

	static constexpr float fInvalidValue = -999;

	enum class DragType { None, Length, Property };
	static QString DragTypeToQString( DragType dragType );

	explicit PatternEditorPanel( QWidget* parent );
	~PatternEditorPanel();

	DrumPatternEditor* getDrumPatternEditor() { return m_pDrumPatternEditor; }
	NotePropertiesRuler* getVelocityEditor() { return m_pNoteVelocityEditor; }
	NotePropertiesRuler* getPanEditor() { return m_pNotePanEditor; }
	NotePropertiesRuler* getLeadLagEditor() { return m_pNoteLeadLagEditor; }
	NotePropertiesRuler* getKeyOctaveEditor() { return m_pNoteKeyOctaveEditor; }
	NotePropertiesRuler* getProbabilityEditor()
	{
		return m_pNoteProbabilityEditor;
	}
	PatternEditorSidebar* getSidebar() { return m_pSidebar; }
	PianoRollEditor* getPianoRollEditor() { return m_pPianoRollEditor; }
	PatternEditorRuler* getPatternEditorRuler()
	{
		return m_pPatternEditorRuler;
	}
	const QScrollArea* getDrumPatternEditorScrollArea() const
	{
		return m_pEditorScrollView;
	}
	const QScrollArea* getPianoRollEditorScrollArea() const
	{
		return m_pPianoRollScrollView;
	}
	const QScrollArea* getNoteVelocityScrollArea() const
	{
		return m_pNoteVelocityScrollView;
	}
	const QScrollArea* getNotePanScrollArea() const
	{
		return m_pNotePanScrollView;
	}
	const QScrollArea* getNoteLeadLagScrollArea() const
	{
		return m_pNoteLeadLagScrollView;
	}
	const QScrollArea* getNoteKeyOctaveScrollArea() const
	{
		return m_pNoteKeyOctaveScrollView;
	}
	const QScrollArea* getNoteProbabilityScrollArea() const
	{
		return m_pNoteProbabilityScrollView;
	}
	const QScrollBar* getVerticalScrollBar() const
	{
		return m_pPatternEditorVScrollBar;
	}
	const QScrollBar* getHorizontalScrollBar() const
	{
		return m_pPatternEditorHScrollBar;
	}
	PatternEditor::Property getSelectedNoteProperty() const;

	/** Allow to create other parts of pattern editor _after_ this class is
	 * fully initialized in order used it as the single source of truth. */
	void createEditors();

	void updateDrumkitLabel();

	virtual void resizeEvent( QResizeEvent* ev ) override;

	// Implements EventListener interface
	virtual void drumkitLoadedEvent() override;
	virtual void drumkitIsModifiedEvent() override;
	virtual void instrumentLayerChangedEvent( int ) override;
	virtual void instrumentMuteSoloChangedEvent( int ) override;
	virtual void patternEditorLockedEvent() override;
	virtual void patternChangedEvent() override;
	virtual void patternIsModifiedEvent() override;
	virtual void playingPatternsChangedEvent() override;
	virtual void relocationEvent() override;
	virtual void selectedInstrumentChangedEvent() override;
	virtual void selectedPatternChangedEvent() override;
	virtual void songSizeChangedEvent() override;
	virtual void songModeActivationEvent() override;
	virtual void stackedModeActivationEvent( int ) override;
	virtual void stateChangedEvent( const H2Core::AudioEngine::State& )
		override;
	virtual void updatePreferencesEvent( int ) override;
	virtual void updateSongEvent( int nValue ) override;
	// ~ Implements EventListener interface

	std::shared_ptr<H2Core::Pattern> getPattern() const;
	int getPatternNumber() const;

	const std::vector<DrumPatternRow>& getDB() const;
	/** Prints the content of #m_db as a debug level log message for
	 * debugging purposes. */
	void printDB() const;
	/** Instead of using the exception-based range check of std::vector - a
	 * paradigm not used in the code base - we return null elements for
	 * instrument id and type - an empty row - in case @a nRow does not
	 * exist. */
	const DrumPatternRow getRowDB( int nRow ) const;
	int getSelectedRowDB() const;
	void setSelectedRowDB( int nNewRow );
	/** @return the vertical position of the row in the DB.
	 *
	 * This is especially helpful for order-based instrument operations. */
	int getRowIndexDB( const DrumPatternRow& row );
	/** Retrieves the row number @a pNote is located in. */
	int findRowDB( std::shared_ptr<H2Core::Note> pNote, bool bSilent = false )
		const;
	int getRowNumberDB() const;

	/** Scrolls the viewport of the current editor until the selected row
	 * (containingt the cursor, if shown) is visible. */
	void ensureCursorIsVisible();
	/** The row of the particular editor is maintained by the editor itself
	 * and can be accessed via #PatternEditor::getCursorPosition. */
	int getCursorColumn() const;
	void setCursorColumn( int nCursorColumn, bool bUpdateEditors = true );
	int getCursorIncrement() const;
	void moveCursorLeft( QKeyEvent* pEvent, Editor::Step step );
	void moveCursorRight( QKeyEvent* pEvent, Editor::Step step );

	void updateEditors( Editor::Update update );

	void patternSizeChangedAction( int nLength, double fDenominator,
								   int nSelectedPatternNumber );

	/** Returns either #DrumPatternEditor or #PianoRollEditor, depending on
	 * which of them is currently visible. */
	PatternEditor* getVisibleEditor() const;
	NotePropertiesRuler* getVisiblePropertiesRuler() const;
	/** Get notes to show in pattern editor. This may include "background"
	 * notes that are in currently-playing patterns rather than the current
	 * pattern. */
	std::vector<std::shared_ptr<H2Core::Pattern>> getPatternsToShow() const;

	/** A @a nTargetRow of -1 will append the loaded instrument. */
	void addInstrument(
		const QString& sDrumkitPath,
		const QString& sInstrumentName,
		int nTargetRow
	);

	////////////////////////////////////////////////////////////////////////
	////////// Top-level actions for the overall pattern editor. ///////////

	/** If @a key or @a octave are set to invalid values, all notes on the
	 * position specified using @a nPosition and @a nRow will be
	 * deleted or a move with default key and octave will be added. */
	void addOrRemoveNotes(
		H2Core::GridPoint gridPoint,
		H2Core::Note::Key key = H2Core::Note::Key::Invalid,
		H2Core::Note::Octave octave = H2Core::Note::Octave::Invalid,
		bool bIsNoteOff = false,
		float fPropertyValue = PatternEditorPanel::fInvalidValue,
		PatternEditor::Property property = PatternEditor::Property::None,
		Editor::Action action = Editor::Action::None,
		Editor::ActionModifier modifier = Editor::ActionModifier::None,
		const QString& sUndoContext = ""
	);

	/**
	 * Determines whether to pattern editor should show further
	 * patterns (determined by getPattersToShow()) or just the
	 * currently selected one.
	 */
	static bool isUsingAdditionalPatterns(
		const std::shared_ptr<H2Core::Pattern> pPattern
	);

	/** Remove all notes from the provided @a nRow of the
	 * #DrumPatternEditor.
	 *
	 * Note that removing all notes of rows in the #PianoRollEditor is not
	 * supported.
	 *
	 * @param nRow for which to remove all notes
	 * @param nPattern If set to `-1`, all notes of row @a nRow in the all
	 *   patterns of the current song will be removed.
	 * @param nPitch If a valid value is supplied, only notes matching it
	 *   will be removed.
	 * @param bCut Whether the triggered status message should indicate note
	 *   clearing of cutting. */
	void clearNotesInRow(
		int nRow,
		int nPattern = -1,
		H2Core::Note::Pitch = H2Core::Note::Pitch::Invalid,
		bool bCut = false
	);

	enum class FillNotes {
		All = 1,
		EverySecond = 2,
		EveryThird = 3,
		EveryFourth = 4,
		EverySixth = 6,
		EveryEighth = 8,
		EveryTwelfth = 12,
		EverySixteenth = 16
	};
	static QString FillNotesToQString( const FillNotes& fillNotes );

	/** Add every @a every note to row @a nRow.
	 *
	 * Note that filling notes is only supported for rows of the
	 * #DrumPatternEditor, not the #PianoRollEditor.
	 *
	 * @param nPitch If a valid value is supplied, only notes matching it
	 *   will be removed. */
	void fillNotesInRow(
		int nRow,
		FillNotes every,
		H2Core::Note::Pitch = H2Core::Note::Pitch::Invalid
	);

	/** In case a row is not mapped to a drumkit, this function will adjust
	 * all instrument types of the contained notes. */
	void setTypeInRow( int nRow );

	/** Serialized all notes in @a nRow for all patterns in the current song
	 * and stores the resulting string to the clipboard. */
	void copyNotesFromRowOfAllPatterns(
		int nRow,
		H2Core::Note::Pitch = H2Core::Note::Pitch::Invalid
	);
	/** Same as copyNotesFromRowOfAllPatterns() but also removes all notes
	 * in row @a nRow. */
	void cutNotesFromRowOfAllPatterns(
		int nRow,
		H2Core::Note::Pitch = H2Core::Note::Pitch::Invalid
	);
	/** Reads the serialized note list created by
	 * copyNotesFromRowOfAllPatterns() from clipboard and adds them to row
	 * @a nRow. */
	void pasteNotesToRowOfAllPatterns(
		int nRow,
		H2Core::Note::Pitch = H2Core::Note::Pitch::Invalid
	);

	/** Functions of the popup menus of #PatternEditorSidebar and
	 * #PitchSidebar. Each acts on a single row. */
	enum class RowAction {
		/** In the current pattern. */
		ClearNotes,
		FillAllNotes,
		FillEverySecondNote,
		FillEveryThirdNote,
		FillEveryFourthNote,
		FillEverySixthNote,
		FillEveryEighthNote,
		FillEveryTwelfthNote,
		FillEverySixteenthNote,
		SelectNotes,
		CutNotesAllPatterns,
		CopyNotesAllPatterns,
		PasteNotesAllPatterns,
		ClearNotesAllPatterns,
		DuplicateInstrument,
		/** Opens the inline editor of the instrument name. */
		RenameInstrument,
		DeleteInstrument
	};
	/** Applies @a action to row @a nRow.
	 *
	 * @param pitch In the #PianoRollEditor, the line of the row to act on.
	 *   #H2Core::Note::Pitch::Invalid stands for all lines. The instrument
	 *   actions ignore it. */
	void applyRowAction(
		RowAction action,
		int nRow,
		H2Core::Note::Pitch pitch = H2Core::Note::Pitch::Invalid
	);
	/** Shows the key of the shortcut of @a action in the popup entry
	 * @a pEntry. */
	static void bindRowAction( QAction* pEntry, RowAction action );

	int getResolution() const;
	bool isQuantized() const;
	bool isUsingTriplets() const;

	/** Update #m_db based on #H2Core::Song::m_pDrumkit and #m_pPattern. */
	void updateDB();
	void updateQuantization( QInputEvent* pEvent );

	void updateResolutionCombo();
	/** If set by the user, type labels in the sidebar will only be shown in
	 * case there is a note not associated with the current drumkit in
	 * #m_pPattern. */
	void updateTypeLabelVisibility();

	/** Returns both notex hovered by mouse and keyboard. */
	const std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note>>>>&
	getHoveredNotes() const;
	/** @returns true in case the set of hovered elements did change. */
	bool setHoveredNotesMouse(
		std::vector<std::pair<
			std::shared_ptr<H2Core::Pattern>,
			std::vector<std::shared_ptr<H2Core::Note>>>> hoveredNotes
	);
	/** @returns true in case the set of hovered elements did change. */
	bool setHoveredNotesKeyboard(
		std::vector<std::pair<
			std::shared_ptr<H2Core::Pattern>,
			std::vector<std::shared_ptr<H2Core::Note>>>> hoveredNotes
	);

	/** @returns `true` in case any of the child editors or sidebar has
	 * focus.*/
	bool hasPatternEditorFocus() const;

	/** In case m_pEditButton was pressed, it takes preceedence. Otherwise,
	 * #MainToolBar::getInput() used. */
	Editor::Input getInput() const;

	Editor::Instance getInstance() const;
	void setInstance( Editor::Instance instance );

	/** Act like the widgets of the tool bar. */
	void toggleEditMode();
	void setHearNewNotes( bool bHear );
	void setQuantizeEvents( bool bQuantize );
	/** Moves by @a nSteps entries of the resolution combo box, skipping
	 * separators and stopping at both ends. Successive calls are merged
	 * into one undo step. */
	void stepGridResolution( int nSteps );
	/** Applies entry @a nIndex of the resolution combo box without adding
	 * an undo step. */
	void setGridResolutionIndex( int nIndex );
	/** Moves by @a nSteps entries of the note property combo box, stopping
	 * at both ends. */
	void stepNoteProperty( int nSteps );
	void zoomIn();
	void zoomOut();
	/** Step the spin boxes of the pattern size like the arrow keys do. Like
	 * all changes of the pattern size, successive ones are merged into one
	 * undo step. */
	void stepPatternSizeNumerator( int nSteps );
	void stepPatternSizeDenominator( int nSteps );
	/** Selects the row of instrument @a nInstrument of the kit, like a
	 * click on it in the sidebar. Out of range numbers are clamped. */
	void selectInstrument( int nInstrument );

	DragType getDragType() const;
	void setDragType( DragType dragType );
	std::shared_ptr<H2Core::Note> getTransientDragNote() const;
	void setTransientDragNote( std::shared_ptr<H2Core::Note> pNote );

   public slots:
	void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

   private:
	/** Adds an undo step selecting entry @a nIndex of the resolution combo
	 * box. */
	void changeGridResolution( int nIndex );
	/** Entry of the resolution combo box of the current grid. */
	int gridResolutionIndex() const;

   private slots:
	void propertiesComboChanged( int nSelected );

	void syncToExternalHorizontalScrollbar( int );
	void contentsMoving( int dummy );
	void on_patternEditorVScroll( int );
	void on_patternEditorHScroll( int );

	void patternSizeChanged( double );
	void switchPatternSizeFocus();

   private:
	void updateIcons();
	void updateInput();
	void updateInstance();
	void updatePatternInfo();
	void updatePatternsToShow();
	void updateStyleSheet();

	/** Currently selected pattern cached in frontend for convenience.*/
	std::shared_ptr<H2Core::Pattern> m_pPattern;

	/** All patterns currently playing. They are cached in here or  */
	std::vector<std::shared_ptr<H2Core::Pattern>> m_patternsToShow;

	Editor::Instance m_instance;

	/** Number corresponding to #m_pPattern. */
	int m_nPatternNumber;

	/** Single source of truth for which #H2Core::Note to display (in which
	 * row) for all parts of the pattern editor.*/
	std::vector<DrumPatternRow> m_db;
	/** Currently activate row of #m_db.
	 *
	 * `-1` indicates no row is selected/available. */
	int m_nSelectedRowDB;

	/** Uses the index of a tab in #m_pTabBar as key and the index of the
	 * pattern associated as value.*/
	std::map<int, int> m_tabPatternMap;

	QPixmap m_backgroundPixmap;
	ClickableLabel* m_pDrumkitLabel = nullptr;

	QTabBar* m_pTabBar = nullptr;

	QToolBar* m_pToolBar = nullptr;
	MidiLearnableToolButton* m_pEditButton = nullptr;
	QToolButton* m_pHearNotesButton = nullptr;
	QToolButton* m_pQuantizeButton = nullptr;
	MidiLearnableToolButton* m_pDrumPatternButton = nullptr;
	MidiLearnableToolButton* m_pPianoRollButton = nullptr;

	LCDSpinBox* m_pLCDSpinBoxNumerator = nullptr;
	ClickableLabel* m_pPatternSizeSeparatorLabel = nullptr;
	LCDSpinBox* m_pLCDSpinBoxDenominator = nullptr;
	LCDCombo* m_pResolutionCombo = nullptr;

	// note properties combo
	LCDCombo* m_pPropertiesCombo = nullptr;
	QWidget* m_pPropertiesPanel = nullptr;

	// drum editor
	QScrollArea* m_pEditorScrollView = nullptr;
	DrumPatternEditor* m_pDrumPatternEditor = nullptr;

	// piano roll editor
	QScrollArea* m_pPianoRollScrollView = nullptr;
	PianoRollEditor* m_pPianoRollEditor = nullptr;

	// ruler
	QScrollArea* m_pRulerScrollView = nullptr;
	/** Created after the constructor already called updatePatternInfo(),
	 * which only resizes the ruler once it exists. */
	PatternEditorRuler* m_pPatternEditorRuler = nullptr;

	// instr list
	QScrollArea* m_pSidebarScrollView = nullptr;
	PatternEditorSidebar* m_pSidebar = nullptr;

	// note velocity editor
	QScrollArea* m_pNoteVelocityScrollView = nullptr;
	NotePropertiesRuler* m_pNoteVelocityEditor = nullptr;

	// note pan editor
	QScrollArea* m_pNotePanScrollView = nullptr;
	NotePropertiesRuler* m_pNotePanEditor = nullptr;

	// note leadlag editor
	QScrollArea* m_pNoteLeadLagScrollView = nullptr;
	NotePropertiesRuler* m_pNoteLeadLagEditor = nullptr;

	// note notekey editor
	QScrollArea* m_pNoteKeyOctaveScrollView = nullptr;
	NotePropertiesRuler* m_pNoteKeyOctaveEditor = nullptr;

	// note probability editor
	QScrollArea* m_pNoteProbabilityScrollView = nullptr;
	NotePropertiesRuler* m_pNoteProbabilityEditor = nullptr;

	QScrollBar* m_pPatternEditorHScrollBar = nullptr;
	QScrollBar* m_pPatternEditorVScrollBar = nullptr;
	QWidget* m_pPatternEditorHScrollBarContainer = nullptr;

	Button* m_pZoomInBtn = nullptr;
	Button* m_pZoomOutBtn = nullptr;

	bool m_bEnablePatternResize;

	// Cursor positioning
	int m_nCursorColumn;
	int m_nCursorIncrement;
	/** Indicates whether the mouse pointer entered the widget.*/
	bool m_bEntered;
	// ~ Cursor

	int m_nResolution;
	bool m_bIsUsingTriplets;
	bool m_bQuantized;

	bool m_bPatternSelectedViaTab;

	bool m_bTypeLabelsMustBeVisible;

	void updateHoveredNotes();
	/** Combined version of both #m_hoveredNotesMouse and
	 * #m_hoveredNotesKeyboard. */
	std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note>>>>
		m_hoveredNotes;
	std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note>>>>
		m_hoveredNotesMouse;
	std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note>>>>
		m_hoveredNotesKeyboard;

	/** Specifies whether the user interaction is altering the length
	 * (horizontal) or the currently selected property (vertical) of a
	 * note. */
	DragType m_dragType;

	/** Within the #Editor::Input::Edit the user is both allowed to change
	 * properties of existing notes and to create a new one of custom
	 * length. The latter is stored in this variable to ease rendering it.
	 * It is not yet a part of the current pattern (this is established via
	 * an undo/redo action) and only exists during the drag operation. */
	std::shared_ptr<H2Core::Note> m_pTransientDragNote;

	virtual void dragEnterEvent( QDragEnterEvent* event ) override;
	virtual void dropEvent( QDropEvent* event ) override;
};

inline std::shared_ptr<H2Core::Pattern> PatternEditorPanel::getPattern() const
{
	return m_pPattern;
}
inline int PatternEditorPanel::getPatternNumber() const
{
	return m_nPatternNumber;
}
inline std::vector<std::shared_ptr<H2Core::Pattern>>
PatternEditorPanel::getPatternsToShow() const
{
	return m_patternsToShow;
}
inline const std::vector<DrumPatternRow>& PatternEditorPanel::getDB() const
{
	return m_db;
}
inline int PatternEditorPanel::getSelectedRowDB() const
{
	return m_nSelectedRowDB;
}
inline int PatternEditorPanel::getResolution() const
{
	return m_nResolution;
}
inline bool PatternEditorPanel::isQuantized() const
{
	return m_bQuantized;
}
inline bool PatternEditorPanel::isUsingTriplets() const
{
	return m_bIsUsingTriplets;
}
inline const std::vector<std::pair<
	std::shared_ptr<H2Core::Pattern>,
	std::vector<std::shared_ptr<H2Core::Note>>>>&
PatternEditorPanel::getHoveredNotes() const
{
	return m_hoveredNotes;
}
inline Editor::Instance PatternEditorPanel::getInstance() const
{
	return m_instance;
}
inline PatternEditorPanel::DragType PatternEditorPanel::getDragType() const
{
	return m_dragType;
}
inline void PatternEditorPanel::setDragType(
	PatternEditorPanel::DragType dragType
)
{
	m_dragType = dragType;
}
inline std::shared_ptr<H2Core::Note> PatternEditorPanel::getTransientDragNote(
) const
{
	return m_pTransientDragNote;
}
inline void PatternEditorPanel::setTransientDragNote(
	std::shared_ptr<H2Core::Note> pNote
)
{
	m_pTransientDragNote = pNote;
}

#endif
