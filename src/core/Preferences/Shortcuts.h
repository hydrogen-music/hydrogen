/*
 * Hydrogen
 * Copyright(c) 2023-2023 The hydrogen development team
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
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_SHORTCUTS_H
#define H2C_SHORTCUTS_H

#include <QString>
#include <map>
#include <vector>
#include <memory>
#include <variant>

#include <core/Preferences/KeySequence.h>
#include <core/Object.h>

namespace H2Core {

class CommonStrings;
class XMLNode;

class Shortcuts : public H2Core::Object<Shortcuts> {
	H2_OBJECT(Shortcuts)

public:
	/**
	 * Each #Category owns one block of 100 IDs, see categoryOf():
	 *
	 *    0 –  399  unused (the dropped `CommandNoArgs`, `Command1Args`,
	 *               `Command2Args` and `CommandManyArgs`)
	 *  400 –  499  #Category::VirtualKeyboard
	 *  500 –  599  #Category::MainMenu
	 *  600 –  699  #Category::PlaylistEditor
	 *  700 –  799  #Category::PatternEditor
	 *  800 –  899  #Category::SongEditor
	 *  900 –  999  #Category::ComponentEditor
	 * 1000 – 1099  #Category::InstrumentEditor
	 * 1100 – 1199  #Category::MainToolBar
	 * 1200 – 1299  #Category::Mixer
	 * 1300 – 1399  #Category::SoundLibrary
	 * 1400 – 1499  #Category::SampleEditor
	 *
	 * The IDs are stored in the preferences. Removed actions leave a gap
	 * and their IDs must not be reused.
	 */
	enum class Action {
		// Virtual MIDI keyboard
		VK_36_C2				 	= 400,
		VK_37_C_sharp2			 	= 401,
		VK_38_D2				 	= 402,
		VK_39_D_sharp2			 	= 403,
		VK_40_E2				 	= 404,
		VK_41_F2				 	= 405,
		VK_42_F_sharp2			 	= 406,
		VK_43_G2				 	= 407,
		VK_44_G_sharp2			 	= 408,
		VK_45_A2				 	= 409,
		VK_46_A_sharp2			 	= 410,
		VK_47_B2				 	= 411,
		VK_48_C3				 	= 412,
		VK_49_C_sharp3			 	= 413,
		VK_50_D3				 	= 414,
		VK_51_D_sharp3			 	= 415,
		VK_52_E3				 	= 416,
		VK_53_F3				 	= 417,
		VK_54_F_sharp3			 	= 418,
		VK_55_G3				 	= 419,
		VK_56_G_sharp3			 	= 420,
		VK_57_A3				 	= 421,
		VK_58_A_sharp3			 	= 422,
		VK_59_B3				 	= 423,

		// MainForm actions
		NewSong					 	= 500,
		OpenSong				 	= 501,
		EditSongProperties		 	= 502,
		OpenDemoSong			 	= 503,
		SaveSong				 	= 504,
		SaveAsSong				 	= 505,
		OpenPattern				 	= 506,
		ExportPattern			 	= 507,
		ExportSong				 	= 508,
		ExportProject			 	= 509,
		ExportMIDI				 	= 510,
		ImportMIDI				 	= 557,
		ExportLilyPond			 	= 511,
		Quit					 	= 512,

		Undo					 	= 513,
		Redo					 	= 514,
		ShowUndoHistory			 	= 515,

		NewDrumkit				 	= 516,
		OpenDrumkit				 	= 517,
		EditDrumkitProperties	 	= 518,
		SaveDrumkitToSoundLibrary	= 519,
		ExportDrumkit			 	= 521,
		ImportDrumkit			 	= 522,
		ImportOnlineDrumkit		 	= 523,

		AddInstrument			 	= 524,
		ClearAllInstruments		 	= 525,
		AddComponent			 	= 526,

		ShowPlaylist			 	= 527,
		ShowDirector			 	= 528,
		ShowMixer				 	= 529,
		ShowRack		 	= 530,
		ShowAutomation			 	= 531,
		ShowPlaybackTrack		 	= 532,
		ShowFullscreen			 	= 533,

		ShowPreferencesDialog	 	= 536,

		ShowAudioEngineInfo		= 537,
		ShowFilesystemInfo		 	= 538,
		LogLevelNone			 	= 539,
		LogLevelError			 	= 540,
		LogLevelWarning			= 541,
		LogLevelInfo			 	= 542,
		LogLevelDebug			 	= 543,
		OpenLogFile				= 544,
		DebugPrintObjects		 	= 545,

		OpenManual				 	= 546,
		ShowAbout				 	= 547,
		ShowReportBug			 	= 548,
		ShowDonate				 	= 549,

		NewPattern				 	= 550,
		EditPatternProperties	 	= 551,
		SavePattern				 	= 552,
		DuplicatePattern		 	= 553,
		ImportOnlinePattern		 	= 554,
		SaveAsDrumkit			 	= 555,
		ShowMidiControlDialog	 	= 556,

		// Playlist editor
		PlaylistAddSong			 	= 600,
		PlaylistAddCurrentSong	 	= 601,
		PlaylistRemoveSong		 	= 602,
		NewPlaylist				 	= 603,
		OpenPlaylist			 	= 604,
		SavePlaylist			 	= 605,
		SaveAsPlaylist			 	= 606,

		PlaylistAddScript	 	 	= 607,
		PlaylistEditScript		 	= 608,
		PlaylistRemoveScript	 	= 609,
		PlaylistCreateScript	 	= 610,
		PlaylistNextSong = 611,
		PlaylistPrevSong = 612,
		PlaylistSong = 613,

		// Pattern editor
		AlignNotesToGrid		 	= 700,
		RandomizeNoteVelocity	 	= 701,
		// Pattern editor sidebars, acting on the selected row
		ClearNotesInRow			 	= 702,
		FillNotesInRowAll		 	= 703,
		FillNotesInRowEvery2nd	 	= 704,
		FillNotesInRowEvery3rd	 	= 705,
		FillNotesInRowEvery4th	 	= 706,
		FillNotesInRowEvery6th	 	= 707,
		FillNotesInRowEvery8th	 	= 708,
		FillNotesInRowEvery12th	 	= 709,
		FillNotesInRowEvery16th	 	= 710,
		SelectNotesInRow		 	= 711,
		CutNotesInRowAllPatterns = 712,
		CopyNotesInRowAllPatterns = 713,
		PasteNotesInRowAllPatterns = 714,
		ClearNotesInRowAllPatterns = 715,
		DuplicateInstrument		 	= 716,
		RenameInstrument		 	= 717,
		DeleteInstrument		 	= 718,
		SelectNextInstrumentRow	 	= 719,
		SelectPreviousInstrumentRow = 720,
		SelectNextPitch			 	= 721,
		SelectPreviousPitch		 	= 722,
		SelectInstrument = 723,
		// Tool bar of the pattern editor
		PatternEditorEditModeToggle = 724,
		ShowDrumPatternEditor = 725,
		ShowPianoRollEditor = 726,
		HearNewNotesToggle = 727,
		QuantizeEventsToggle = 728,
		GridResolutionIncrease = 729,
		GridResolutionDecrease = 730,
		NotePropertySelectNext = 731,
		NotePropertySelectPrevious = 732,
		PatternEditorZoomIn = 733,
		PatternEditorZoomOut = 734,
		PatternSizeNumeratorIncrease = 735,
		PatternSizeNumeratorDecrease = 736,
		PatternSizeDenominatorIncrease = 737,
		PatternSizeDenominatorDecrease = 738,

		// Song editor pattern list, acting on the selected pattern
		FillClearPatternRowCells = 800,
		SelectPatternRowCells	 	= 801,
		ReplacePattern			 	= 802,
		DeletePattern			 	= 803,
		RenamePattern			 	= 804,
		ToggleVirtualPattern	 	= 805,
		SelectNextPatternRow	 	= 806,
		SelectPreviousPatternRow = 807,
		/** Also offered in the pattern editor. */
		PlayPauseToggleAtCursor = 808,
		TimelineToggle = 809,
		JumpToBar = 810,
		SelectNextPattern = 811,
		SelectOnlyNextPattern = 812,
		SelectAndPlayPattern = 813,
		TimelineDeleteMarker = 814,
		TimelineDeleteTag = 815,
		TimelineAddMarker = 816,
		TimelineAddTag = 817,
		ToggleGridCell = 818,
		// Playback track of the song editor
		PlaybackTrackVolumeIncrease = 819,
		PlaybackTrackVolumeDecrease = 820,
		PlaybackTrackLoad = 821,
		PlaybackTrackDelete = 822,
		PlaybackTrackEdit = 823,
		PlaybackTrackMuteToggle = 824,
		// Buttons of the song editor panel
		TimelineEditTag = 825,
		TimelineEditTempoMarker = 826,
		ClearPatternSequence = 827,
		SelectedPatternMode = 828,
		StackedPatternMode = 829,
		PatternEditorLockedToggle = 830,
		SongEditorZoomIn = 831,
		SongEditorZoomOut = 832,

		// Component editor, acting on the current component
		SelectNextComponent		 	= 900,
		SelectPreviousComponent	 	= 901,
		SelectNextLayer			 	= 902,
		SelectPreviousLayer		 	= 903,
		ToggleComponentLayers	 	= 904,
		RenameComponent			 	= 905,
		DuplicateComponent		 	= 906,
		DeleteComponent			 	= 907,
		ComponentMuteToggle		 	= 908,
		ComponentSoloToggle		 	= 909,
		ComponentGainIncrease	 	= 910,
		ComponentGainDecrease	 	= 911,
		CycleSampleSelection	 	= 912,
		AddLayer				 	= 913,
		ReplaceLayer			 	= 914,
		DuplicateLayer			 	= 915,
		DeleteLayer				 	= 916,
		EditLayer				 	= 917,
		LayerMuteToggle			 	= 918,
		LayerSoloToggle			 	= 919,
		LayerGainIncrease		 	= 920,
		LayerGainDecrease		 	= 921,
		LayerPitchCoarseIncrease 	= 922,
		LayerPitchCoarseDecrease 	= 923,
		LayerPitchFineIncrease	 	= 924,
		LayerPitchFineDecrease	 	= 925,
		LayerPitch = 926,
		LayerGain = 927,
		InstrumentPitchCoarseIncrease = 1000,
		InstrumentPitchCoarseDecrease = 1001,
		InstrumentPitchFineIncrease = 1002,
		InstrumentPitchFineDecrease = 1003,
		InstrumentRandomPitchIncrease = 1004,
		InstrumentRandomPitchDecrease = 1005,
		InstrumentFilterToggle = 1006,
		InstrumentFilterCutoffIncrease = 1007,
		InstrumentFilterCutoffDecrease = 1008,
		InstrumentFilterResonanceIncrease = 1009,
		InstrumentFilterResonanceDecrease = 1010,
		InstrumentAttackIncrease = 1011,
		InstrumentAttackDecrease = 1012,
		InstrumentDecayIncrease = 1013,
		InstrumentDecayDecrease = 1014,
		InstrumentSustainIncrease = 1015,
		InstrumentSustainDecrease = 1016,
		InstrumentReleaseIncrease = 1017,
		InstrumentReleaseDecrease = 1018,
		InstrumentGainIncrease = 1019,
		InstrumentGainDecrease = 1020,
		InstrumentMuteGroupIncrease = 1021,
		InstrumentMuteGroupDecrease = 1022,
		InstrumentStopNoteToggle = 1023,
		InstrumentApplyVelocityToggle = 1024,
		InstrumentMidiOutChannelIncrease = 1025,
		InstrumentMidiOutChannelDecrease = 1026,
		InstrumentMidiOutNoteIncrease = 1027,
		InstrumentMidiOutNoteDecrease = 1028,
		InstrumentHihatGroupIncrease = 1029,
		InstrumentHihatGroupDecrease = 1030,
		InstrumentHihatMinRangeIncrease = 1031,
		InstrumentHihatMinRangeDecrease = 1032,
		InstrumentHihatMaxRangeIncrease = 1033,
		InstrumentHihatMaxRangeDecrease = 1034,
		StripFilterCutoff = 1035,

		// Main toolbar, also actions of the transport without a widget
		Panic = 1100,
		Play = 1101,
		Pause = 1102,
		Stop = 1103,
		PlayPauseToggle = 1104,
		PlayStopToggle = 1105,
		RecordReady = 1106,
		RecordStrobe = 1107,
		RecordStrobeToggle = 1108,
		RecordExit = 1109,
		JumpToStart = 1110,
		JumpBarForward = 1111,
		JumpBarBackward = 1112,
		BPMIncreaseCoarse = 1113,
		BPMDecreaseCoarse = 1114,
		BPMIncreaseFine = 1115,
		BPMDecreaseFine = 1116,
		BeatCounter = 1117,
		TapTempo = 1118,
		MetronomeToggle = 1119,
		JackTransportToggle = 1120,
		JackTimebaseToggle = 1121,
		SongModeToggle = 1122,
		LoopModeToggle = 1123,
		CountIn = 1124,
		CountInPauseToggle = 1125,
		CountInStopToggle = 1126,
		EditorInputModeSelect = 1127,
		EditorInputModeDraw = 1128,
		PatternMode = 1129,
		SongMode = 1130,
		RubberBandBatchModeToggle = 1131,
		IpcConnectionToggle = 1132,
		BeatCounterBeatLengthIncrease = 1133,
		BeatCounterBeatLengthDecrease = 1134,
		BeatCounterTotalBeatsIncrease = 1135,
		BeatCounterTotalBeatsDecrease = 1136,
		BPM = 1137,

		// Mixer
		MasterMute = 1200,
		MasterUnmute = 1201,
		MasterMuteToggle = 1202,
		MasterVolumeIncrease = 1203,
		MasterVolumeDecrease = 1204,
		MasterVolume = 1205,
		StripVolumeIncrease = 1206,
		StripVolumeDecrease = 1207,
		StripMuteToggle = 1208,
		StripSoloToggle = 1209,
		StripVolume = 1210,
		StripPan = 1211,
		// Strip of the selected instrument
		InstrumentMuteToggle = 1212,
		InstrumentSoloToggle = 1213,
		InstrumentVolumeIncrease = 1214,
		InstrumentVolumeDecrease = 1215,
		InstrumentPanIncrease = 1216,
		InstrumentPanDecrease = 1217,
		InstrumentPlaySample = 1218,
		StopAllSamples = 1219,
		// Master strip and buttons
		HumanizeVelocityIncrease = 1220,
		HumanizeVelocityDecrease = 1221,
		HumanizeTimeIncrease = 1222,
		HumanizeTimeDecrease = 1223,
		SwingIncrease = 1224,
		SwingDecrease = 1225,
		ShowInstrumentPeaksToggle = 1226,
		ShowMixerSettings = 1227,

		// Sound library
		LoadNextDrumkit = 1300,
		LoadPrevDrumkit = 1301,
		DrumkitTreeSelectAbove = 1302,
		DrumkitTreeSelectBelow = 1303,
		PatternTreeSelectAbove = 1304,
		PatternTreeSelectBelow = 1305,
		SongTreeSelectAbove = 1306,
		SongTreeSelectBelow = 1307,
		LibraryItemExpand = 1308,
		LibraryItemCollapse = 1309,
		RescanSoundLibrary = 1310,
		FocusSoundLibrarySearch = 1311,
		// Context menu entries of the sound library
		DrumkitLoad = 1312,
		DrumkitProperties = 1313,
		DrumkitDuplicate = 1314,
		DrumkitDelete = 1315,
		DrumkitExport = 1316,
		LibraryInstrumentAdd = 1317,
		LibraryPatternAdd = 1318,
		LibraryPatternProperties = 1319,
		LibraryPatternDuplicate = 1320,
		LibraryPatternDelete = 1321,
		LibrarySongLoad = 1322,
		LibrarySongProperties = 1323,
		LibrarySongDuplicate = 1324,
		LibrarySongDelete = 1325,
		LibrarySongOnlineImport = 1326,
		LibraryFolderAdd = 1327,
		LibraryFolderRemove = 1328,

		// Sample Editor
		SampleStartMarkerLeft = 1400,
		SampleStartMarkerRight = 1401,
		SampleLoopMarkerLeft = 1402,
		SampleLoopMarkerRight = 1403,
		SampleEndMarkerLeft = 1404,
		SampleEndMarkerRight = 1405,
		SampleLoopCountIncrease = 1406,
		SampleLoopCountDecrease = 1407,
		SampleLoopModeNext = 1408,
		SampleLoopModePrevious = 1409,
		SampleLengthIncrease = 1410,
		SampleLengthDecrease = 1411,
		SamplePitchCoarseIncrease = 1412,
		SamplePitchCoarseDecrease = 1413,
		SamplePitchFineIncrease = 1414,
		SamplePitchFineDecrease = 1415,
		SampleCrispnessIncrease = 1416,
		SampleCrispnessDecrease = 1417,
		SampleEnvelopeTypeToggle = 1418,
		SampleApply = 1419,
		SamplePlay = 1420,
		SamplePlayOriginal = 1421,

		/** null element indicating that no action was set*/
		Null					 	= -1
	};

	/** Scope the shortcut is applicable to*/
	enum class Category {
		None = -1,
		/** Shortcuts associated with the virtual keyboard */
		VirtualKeyboard = 4,
		MainMenu = 5,
		PlaylistEditor = 6,
		PatternEditor = 7,
		SongEditor = 8,
		ComponentEditor = 9,
		InstrumentEditor = 10,
		MainToolBar = 11,
		Mixer = 12,
		SoundLibrary = 13,
		SampleEditor = 14,
		/** Not intended to be assigned to a shortcut but used for
			filtering instead.*/
		All = 100
	};
	/** A value the user is asked for before an #Action runs, see
	 * ActionInfo::arguments. */
	enum class Argument {
		Bpm,
		/** Column of the song editor grid. */
		Column,
		/** Index of a pattern in the pattern list. */
		Pattern,
		/** Index of a song in the playlist. */
		PlaylistSong,
		/** Index of an instrument in the drumkit. */
		Instrument,
		/** Index of a component of the instrument asked for before. */
		Component,
		/** Index of a layer of the component asked for before. */
		Layer,
		Volume,
		Pan,
		FilterCutoff,
		Pitch,
		Gain,
		TagText
	};

	/** Translated label of @a category. */
	static QString categoryToQString( const Category& category,
									  const CommonStrings& commonStrings );

	/** The category owning the block of IDs @a action is in. */
	static constexpr Category categoryOf( const Action& action ) {
		const int nAction = static_cast<int>( action );
		if ( nAction < 0 ) {
			return Category::None;
		}
		switch ( nAction / 100 ) {
		case 4:
			return Category::VirtualKeyboard;
		case 5:
			return Category::MainMenu;
		case 6:
			return Category::PlaylistEditor;
		case 7:
			return Category::PatternEditor;
		case 8:
			return Category::SongEditor;
		case 9:
			return Category::ComponentEditor;
		case 10:
			return Category::InstrumentEditor;
		case 11:
			return Category::MainToolBar;
		case 12:
			return Category::Mixer;
		case 13:
			return Category::SoundLibrary;
		case 14:
			return Category::SampleEditor;
		default:
			return Category::None;
		}
	}

	/**
	 * Text shown for an #Action in Preferences > Shortcuts and as title
	 * of the dialogs asking for its arguments.
	 *
	 * It refers to translatable strings instead of holding a translated
	 * one: the actions are set up in the core before any translator is
	 * installed, and most descriptions reuse #CommonStrings, which only
	 * the GUI holds an instance of.
	 */
	class Description {
	   public:
		using Getter = const QString& ( CommonStrings::* )() const;

		enum class Direction { Increase, Decrease };

		/** A text of the "Shortcuts" context, marked with
		 * QT_TRANSLATE_NOOP. */
		struct Legacy {
			const char* sText;
			QString resolve( const CommonStrings& commonStrings ) const;
		};
		struct Common {
			Getter getter;
			QString resolve( const CommonStrings& commonStrings ) const;
		};
		/** "<prefix>: <entry>", for menu entries ambiguous on their own,
		 * e.g. "Pattern: New". */
		struct Composed {
			Getter prefix;
			Getter getter;
			QString resolve( const CommonStrings& commonStrings ) const;
		};
		/** "<text> (+)" or "<text> (−)", for increase/decrease pairs
		 * reusing an existing "Set …" string. With a @a prefix
		 * "<prefix>: <text> (+)", for pairs of the same property differing
		 * in step size, e.g. "Coarse: Set layer pitch (+)". */
		struct Stepped {
			Getter getter;
			Direction direction;
			Getter prefix = nullptr;
			QString resolve( const CommonStrings& commonStrings ) const;
		};

		/** Resolves to the empty string. */
		Description() = default;
		Description( const Legacy& legacy ) : m_kind( legacy ) {}
		Description( const Common& common ) : m_kind( common ) {}
		Description( const Composed& composed ) : m_kind( composed ) {}
		Description( const Stepped& stepped ) : m_kind( stepped ) {}

		/** The translated text. Empty if a part is missing. */
		QString resolve( const CommonStrings& commonStrings ) const;

	   private:
		std::variant<Legacy, Common, Composed, Stepped> m_kind{
			Legacy{ nullptr } };
	};

	/** Some context for an #Action */
	struct ActionInfo {
		/** Owns the ID block of the action (categoryOf()) and decides how
		 * it is executed. */
		Category homeCategory;
		/** GUI elements the action is listed under as well. They neither
		 * contain #homeCategory, #Category::None nor #Category::All and
		 * change nothing about what the action does. */
		std::vector<Category> extraCategories;
		Description description;
		/** Values the user is asked for, in this order, before the action
		 * runs. Empty for most actions. */
		std::vector<Argument> arguments;

		bool hasCategory( const Category& category ) const;
	};

	/** Labels of all categories of @a info, the home first, separated by
	 * ", ". Empty for an unknown action. */
	static QString categoriesToQString( const ActionInfo& info,
										const CommonStrings& commonStrings );
	
	Shortcuts();
	Shortcuts( const std::shared_ptr<Shortcuts> pOther );
	~Shortcuts();

	void saveTo( XMLNode& node ) const;
	static std::shared_ptr<Shortcuts> loadFrom( const XMLNode& node, bool bSilent = false );

	/**
	 * Creates the default key bindings as fallback when upgrading
	 * from older versions or starting Hydrogen the first time.
	 *
	 * The Undo/Redo defaults are platform-dependent - Qt resolves
	 * them via QKeySequence::keyBindings(), which requires a
	 * QGuiApplication - and are therefore injected by the GUI after
	 * its bootstrap. This keeps the function headless-safe.
	 */
	void createDefaultShortcuts( const KeySequence& undo,
								 const KeySequence& redo );

	std::vector<Action> getActions( const KeySequence& keySequence ) const;
	/**
	 * Removes mapping between @a keySequence and @a action in
	 * #m_actionsMap.
	 */
	void deleteShortcut( const KeySequence& keySequence, const Action& action );
	void insertShortcut( const KeySequence& keySequence, const Action& action );
	/** Variants composing the sequence from modifier(s) and a key. */
	void insertShortcut( Qt::Key key, const Action& action );
	void insertShortcut( Qt::KeyboardModifier modifier, Qt::Key key,
						 const Action& action );
	void insertShortcut( Qt::KeyboardModifier modifier1,
						 Qt::KeyboardModifier modifier2, Qt::Key key,
						 const Action& action );
	void insertShortcut( Qt::KeyboardModifier modifier1,
						 Qt::KeyboardModifier modifier2,
						 Qt::KeyboardModifier modifier3, Qt::Key key,
						 const Action& action );
	ActionInfo getActionInfo( const Action& action ) const;
	/** Translated description of @a action. Empty for unknown ones. */
	QString describe( const Action& action,
					  const CommonStrings& commonStrings ) const;

	/**
	 * Returns the first (or primary) key sequence mapped to an @a
	 * action.
	 *
	 * It is possible to map several shortcuts to a single action but,
	 * however, it is not possible to display more than one as hint in
	 * the generated GUI menus. Only the first one is used for this
	 * purpose.
	 */
	KeySequence getKeySequence( const Action& action ) const;

	/**
	 * Returns all key sequences mapped to an @a action.
	 */
	std::vector<KeySequence> getKeySequences( const Action& action ) const;

	const std::map<Action, ActionInfo>& getActionInfoMap() const;

	bool requiresDefaults() const;
	
	QString toQString( const QString& sPrefix = "", bool bShort = true ) const override;

private:

	void createActionInfoMap();
	/** The category follows from the ID of @a action. */
	void insertActionInfo( const Action& action,
						   const Description& description );
	/** @a sLegacy is a text marked with QT_TRANSLATE_NOOP in the
	 * "Shortcuts" context. */
	void insertActionInfo( const Action& action, const char* sLegacy );
	/** Variant for actions asking for @a arguments. */
	void insertActionInfo( const Action& action, const char* sLegacy,
						   const std::vector<Argument>& arguments );
	/** Lists @a action, already inserted, under @a extraCategories as
	 * well. */
	void addExtraCategories( const Action& action,
							 const std::vector<Category>& extraCategories );

	std::map<Action, ActionInfo> m_actionInfoMap;
	std::map<KeySequence, std::vector<Action>> m_actionsMap;

	/**
	 * 
	 */
	bool m_bRequiresDefaults;
};

inline const std::map<Shortcuts::Action, Shortcuts::ActionInfo>& Shortcuts::getActionInfoMap() const {
	return m_actionInfoMap;
}
inline bool Shortcuts::requiresDefaults() const {
	return m_bRequiresDefaults;
}

// The first and last action of each block must stay in it.
static_assert( Shortcuts::categoryOf( Shortcuts::Action::VK_36_C2 ) ==
			   Shortcuts::Category::VirtualKeyboard );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::VK_59_B3 ) ==
			   Shortcuts::Category::VirtualKeyboard );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::NewSong ) ==
			   Shortcuts::Category::MainMenu );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::ShowMidiControlDialog ) ==
			   Shortcuts::Category::MainMenu );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::PlaylistAddSong ) ==
			   Shortcuts::Category::PlaylistEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::PlaylistCreateScript ) ==
			   Shortcuts::Category::PlaylistEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::AlignNotesToGrid ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::RandomizeNoteVelocity ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::ClearNotesInRow ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::DeleteInstrument ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::SelectPreviousInstrumentRow ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::SelectPreviousPitch ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::FillClearPatternRowCells ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::SelectPreviousPatternRow ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::SelectNextComponent ) ==
			   Shortcuts::Category::ComponentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::SelectPreviousLayer ) ==
			   Shortcuts::Category::ComponentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::CycleSampleSelection ) ==
			   Shortcuts::Category::ComponentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::LayerPitchFineDecrease ) ==
			   Shortcuts::Category::ComponentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::InstrumentPitchCoarseIncrease ) ==
			   Shortcuts::Category::InstrumentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::InstrumentHihatMaxRangeDecrease ) ==
			   Shortcuts::Category::InstrumentEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::Panic ) ==
			   Shortcuts::Category::MainToolBar );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::BeatCounterTotalBeatsDecrease ) ==
			   Shortcuts::Category::MainToolBar );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::MasterMute ) ==
			   Shortcuts::Category::Mixer );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::MasterVolumeDecrease ) ==
			   Shortcuts::Category::Mixer );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::LoadNextDrumkit ) ==
			   Shortcuts::Category::SoundLibrary );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::LoadPrevDrumkit ) ==
			   Shortcuts::Category::SoundLibrary );
static_assert(
	Shortcuts::categoryOf( Shortcuts::Action::LibraryFolderRemove ) ==
	Shortcuts::Category::SoundLibrary );
static_assert(
	Shortcuts::categoryOf( Shortcuts::Action::SampleStartMarkerLeft ) ==
	Shortcuts::Category::SampleEditor );
static_assert(
	Shortcuts::categoryOf( Shortcuts::Action::SamplePlayOriginal ) ==
	Shortcuts::Category::SampleEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::PlaylistNextSong ) ==
			   Shortcuts::Category::PlaylistEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::TimelineToggle ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::PlaylistSong ) ==
			   Shortcuts::Category::PlaylistEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::SelectInstrument ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::ShowMixerSettings ) ==
			   Shortcuts::Category::Mixer );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::PatternSizeDenominatorDecrease ) ==
			   Shortcuts::Category::PatternEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::ToggleGridCell ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::PlaybackTrackMuteToggle ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::SongEditorZoomOut ) ==
			   Shortcuts::Category::SongEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::LayerGain ) ==
			   Shortcuts::Category::ComponentEditor );
static_assert( Shortcuts::categoryOf(
				   Shortcuts::Action::StripFilterCutoff ) ==
			   Shortcuts::Category::InstrumentEditor );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::BPM ) ==
			   Shortcuts::Category::MainToolBar );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::StripPan ) ==
			   Shortcuts::Category::Mixer );
static_assert( Shortcuts::categoryOf( Shortcuts::Action::Null ) ==
			   Shortcuts::Category::None );
};

#endif
