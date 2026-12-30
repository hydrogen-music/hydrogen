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
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 */

#include <core/CommonStrings.h>

namespace H2Core {

QString CommonStrings::createPitchLabel( Note::Key key )
{
	// The single source of the note labels: the ruler sidebar's bare
	// names and the octave form below both resolve here, so the catalog
	// carries each pitch text exactly once.
	QString result;
	switch ( key ) {
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note C. It is designed to hold a single
		 *  character. */
		case Note::Key::C:
			result = tr( "C" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note C#. It is designed to hold two
		 *  characters. */
		case Note::Key::Cs:
			result = tr( "C#" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note D. It is designed to hold a single
		 *  character. */
		case Note::Key::D:
			result = tr( "D" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note D#. It is designed to hold two
		 *  characters. */
		case Note::Key::Ef:
			result = tr( "D#" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note E. It is designed to hold a single
		 *  character. */
		case Note::Key::E:
			result = tr( "E" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note F. It is designed to hold a single
		 *  character. */
		case Note::Key::F:
			result = tr( "F" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note F#. It is designed to hold two
		 *  characters. */
		case Note::Key::Fs:
			result = tr( "F#" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note G. It is designed to hold a single
		 *  character. */
		case Note::Key::G:
			result = tr( "G" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note G#. It is designed to hold two
		 *  characters. */
		case Note::Key::Af:
			result = tr( "G#" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note A. It is designed to hold a single
		 *  character. */
		case Note::Key::A:
			result = tr( "A" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note A#. It is designed to hold two
		 *  characters. */
		case Note::Key::Bf:
			result = tr( "A#" );
			break;
		/*: Label used in the sidebar of the pattern editor for a pitch
		 *  corresponding to note B. It is designed to hold a single
		 *  character. */
		case Note::Key::B:
			result = tr( "B" );
			break;
		default:
			result = QString::number( static_cast<int>( key ) );
	}

	return result;
}

QString CommonStrings::createPitchLabel( Note::Key key, int nOctave )
{
	return createPitchLabel( key ).append( QString::number( nOctave ) );
}

CommonStrings::CommonStrings(){
	/*: Text displayed on the button to show the Playback track. Its size
	  is designed to hold a single character.*/
	m_sPlaybackTrackButton = tr( "P" );

	/*: Text displayed on the button for soloing an instrument strip in
	  the mixer. Its size is designed for a single character.*/
	m_sSmallSoloButton = tr( "S" );
	/*: Text displayed on the button for muting an instrument strip in
	  the mixer. Its size is designed for a single character.*/
	m_sSmallMuteButton = tr( "M" );
	/*: Text displayed at the left margin of the pan knob in the mixer
	  marking the left end of the pan scale. Its size is designed to
	  hold a single character.*/
	m_sPanScaleLeft = tr( "L" );
	/*: Text displayed at the right margin of the pan knob in the mixer
	  marking the right end of the pan scale. Its size is designed to
	  hold a single character.*/
	m_sPanScaleRight = tr( "R" );
	/*: Text displayed on the button for muting the master strip as well as
	  other places. */
	m_sBigMuteButton = tr( "Mute" );
	/*: Text displayed at various places referring to the solo buttons.  */
	m_sBigSoloButton = tr( "Solo" );
	/*: Text displayed on the button for bypassing an element. Its
	  size is designed for a three characters.*/
	m_sBypassButton = tr( "BYP" );
	/*: Text displayed on the button for editing an element. Its
	  size is designed for a four characters.*/
	m_sEditButton = tr( "Edit" );
	/*: Text displayed on the button to clear all patterns in the
	  SongEditor. Its size is designed to hold five characters.*/
	m_sClearButton = tr( "Clear" );
	/*: Text displayed on the button to show the Timeline. Its size
	  is designed to hold a single character.*/
	m_sTimelineButton = tr( "T" );
	/*: Text displayed on the button to activate the Timeline. Its size
	  is designed to hold eight characters.*/
	m_sTimelineBigButton = tr( "Timeline" );
	/*: Text displayed on the button to show the instrument peaks. Its size
	  is designed to hold four characters.*/
	m_sPeakButton = tr( "Peak" );
	/*: Text displayed on the button to show the Instrument Editor in the
	  * Instrument Rack. Its size is designed to hold ten characters but is
	  * quite flexible.
	  *
	  * It is also used in table headers corresponding to the instrument's name
	  * or id. */
	m_sInstrumentButton = tr( "Instrument" );

	/*: Text displayed as tooltip on the button which enables lasso-selection
	 *  and element moving using left-click mouse interaction. */
	m_sSelectModeButton = tr( "Select mode" );
	/*: Text displayed as tooltip on the button which enables toggling elements
	 *  or changing their properties (in the note ruler) while left-click
	 *  dragging mouse interaction. */
	m_sDrawModeButton = tr( "Draw mode" );
	/*: Text displayed as tooltip on the button which enables changing element
	 *  properties, like note length in the pattern editor using left-click
	 *  dragging mouse interaction. */
	m_sEditModeButton = tr( "Edit mode" );

	/*: Text displayed below the rotary to adjust the attack of the
	  ADSR in the Instrument Editor. Designed to hold six characters
	  but flexible.*/
	m_sAttackLabel = tr( "Attack" );
	/*: Text displayed below the rotary to adjust the decay of the
	  ADSR in the Instrument Editor. Designed to hold five characters
	  but flexible.*/
	m_sDecayLabel = tr( "Decay" );
	/*: Text displayed below the rotary to adjust the sustain of the
	  ADSR in the Instrument Editor. Designed to hold seven characters
	  but flexible.*/
	m_sSustainLabel = tr( "Sustain" );
	/*: Text displayed below the rotary to adjust the release of the
	  ADSR in the Instrument Editor. Designed to hold seven characters
	  but flexible.*/
	m_sReleaseLabel = tr( "Release" );
	/*: Text displayed below the LCD to set the output MIDI channel in the
	  Instrument Editor (designed to hold seven characters but flexible) as well
	  in the Settings tab of the MidiControlDialog .*/
	m_sMidiOutChannelLabel = tr( "Channel" );
	/*: Text displayed below the LCD to set the output MIDI note
	  in the Instrument Editor. Designed to hold four characters but
	  flexible.*/
	m_sMidiOutNoteLabel = tr( "Note" );
	/*: Text displayed below the LCD to set the output MIDI note in the
	  Instrument Editor in case the corresponding output method is set. Designed
	  to be flexible.*/
	m_sMidiOutNoteOffsetLabel = tr( "Note Offset" );
	/*: Text displayed in the left part of the row of the Instrument Editor
	  concerned with MIDI output parameters (Designed to hold eleven characters
	  but flexible) as well as in the header of the Settings tab of the
	  MidiControlDialog.*/
	m_sMidiOutLabel = tr( "MIDI Output" );
	/*: Text displayed in the header of the Settings tab of the
	  MidiControlDialog.*/
	m_sMidiInputLabel = tr( "MIDI Input" );
	/*: Text displayed in the Instrument Editor in the row of the
	  pitch widget. Designed to hold five characters but flexible.*/
	m_sPitchLabel = tr( "Pitch" );
	/*: Text displayed below the rotary to adjust the deterministic
	  part of the instrument pitch in front of decimal point in the
	  Instrument Editor. Designed to hold six characters but
	  flexible.*/
	m_sPitchCoarseLabel = tr( "Coarse" );
	/*: Text displayed below the rotary to adjust the deterministic
	  part of the instrument pitch after decimal point in the
	  Instrument Editor. Designed to hold four characters but
	  flexible.*/
	m_sPitchFineLabel = tr( "Fine" );
	/*: Text displayed below the rotary to adjust the random part of
	  the instrument pitch in the Instrument Editor, designed to hold six
	  characters but flexible. Also the sample selection algorithm of the
	  same name in the Component Editor.*/
	m_sRandom = tr( "Random" );
	/*: Text displayed below the rotary to adjust the instrument gain
	 in the Instrument Editor. Designed to hold four characters but
	 flexible.*/
	m_sGainLabel = tr( "Gain" );
	/*: Text displayed below the LCD to set the mute group in the
	 Instrument Editor. Designed to hold ten characters but
	 flexible.*/
	m_sMuteGroupLabel = tr( "Mute Group" );
	/*: Text displayed next to the checkbox to activate the auto stop
	 note feature in the Instrument Editor. Designed to hold 14
	 characters but flexible.*/
	m_sIsStopNoteLabel = tr( "Auto-Stop Note" );
	/*: Text displayed next to the checkbox to activate the apply
	 velocity feature in the Instrument Editor. Designed to hold 14
	 characters but flexible.*/
	m_sApplyVelocityLabel = tr( "Apply Velocity" );
	/*: Text displayed below the LCD to set the hihat pressure group
	 in the Instrument Editor. Designed to hold 13 characters but
	 is only moderately flexible.*/
	m_sHihatGroupLabel = tr( "HH Press. Grp" );
	/*: Text displayed below the LCD to set the maximum range of the
	 hihat pressure group in the Instrument Editor. Designed to hold
	 nine characters but flexible.*/
	m_sHihatMaxRangeLabel = tr( "Max Range" );
	/*: Text displayed below the LCD to set the minimum range of the
	 hihat pressure group in the Instrument Editor. Designed to hold
	 nine characters but flexible.*/
	m_sHihatMinRangeLabel = tr( "Min Range" );
	/*: Text displayed below the rotary to adjust the cutoff frequency
	 of the lowpass filter applied to the instrument in the Instrument
	 Editor. Designed to hold six characters but flexible.*/
	m_sCutoffLabel = tr( "Cutoff" );
	/*: Text displayed below the rotary to adjust the resonance frequency
	 of the lowpass filter applied to the instrument in the Instrument
	 Editor. Designed to hold ten characters but flexible.*/
	m_sResonanceLabel = tr( "Resonance" );
	/*: Text displayed below the rotary to adjust the layer gain
	 in the Instrument Editor. Designed to hold six characters but
	 flexible.*/
	m_sLayerGainLabel = tr( "L. Gain" );
	/*: Text displayed below the rotary to adjust the component gain
	 in the Instrument Editor. Designed to hold six characters but
	 flexible.*/
	m_sComponentGainLabel = tr( "C. Gain" );
	/*: Text displayed left of the sample selection LCD combo in the
	 Instrument Editor. Designed to hold eleven characters but not
	 that flexible.*/
	m_sSampleSelectionLabel = tr( "Sample Sel." );
	/*: Text displayed in the Player Control on the button indicating incoming
	  and outgoing MIDI events. Designed to hold four capital characters and
	  slightly flexible.*/
	m_sMidiLabel = tr( "MIDI" );
	/*: Text displayed in the Player Control to indicate the CPU
	 load. Designed to hold three characters but not that flexible.*/
	m_sCpuLabel = tr( "CPU" );
	/*: Text displayed in the Player Control to indicate where the set
	 the tempo of the song. Designed to hold three characters but not
	 that flexible.*/
	m_sBPMLabel = tr( "BPM" );
	/*: Text displayed in the Player Control to indicate the number of
	 hours passed since playback started. Designed to hold three
	 characters but not that flexible.*/
	m_sTimeHoursLabel = tr( "Hrs" );
	/*: Text displayed in the Player Control to indicate the number of
	 minutes passed since playback started. Designed to hold three
	 characters but not that flexible.*/
	m_sTimeMinutesLabel = tr( "Min" );
	/*: Text displayed in the Player Control to indicate the number of
	 seconds passed since playback started. Designed to hold three
	 characters but not that flexible.*/
	m_sTimeSecondsLabel = tr( "Sec" );
	/*: Text displayed in the Player Control to indicate the number of
	 milliseconds passed since playback started. Designed to hold three
	 characters but not that flexible.*/
	m_sTimeMilliSecondsLabel = tr( "1/1000" );
	/*: Text displayed in the Master Mixer Strip as a heading for the
	  humanization rotaries. Designed to hold eight characters but not
	  that flexible.*/
	m_sHumanizeLabel = tr( "Humanize" );
	/*: Text displayed in the Master Mixer Strip as a heading for the
	 swing humanization rotary. Designed to hold five characters but
	  flexible.*/
	m_sSwingLabel = tr( "Swing" );
	/*: Text displayed in the Master Mixer Strip as a heading for the
	 timing humanization rotary. Designed to hold six characters but
	  flexible.*/
	m_sTimingLabel = tr( "Timing" );
	/*: Text displayed in the Master Mixer Strip as a heading for the
	 velocity humanization rotary. Designed to hold eight characters
	 flexible.*/
	m_sVelocityLabel = tr( "Velocity" );
	/*: Text displayed as the title of the Master Mixer
	 Strip. Designed to hold six characters but flexible.*/
	m_sMasterLabel = tr( "Master" );
	/*: Text displayed on the buttons used to restart audio or MIDI driver in
	 *  the Preferences dialog. */
	m_sDriverRestartButton = tr( "Apply and restart driver" );
	/*: Combo or spin box item - e.g. used in the Settings tab of the
	 *  MidiControl - indicating that every option is permissible. */
	m_sAllLabel = tr( "All" );
	/*: Used as spin box item - in Midi Action table of the MidiControl -
	 *  indicating that an action is associated with the currently selected
	 *  instrument. Designed to hold about 7 characters. */
	m_sCurrentlySelectedLabel = tr( "Select." );
	/*: Shown as label text in song, pattern, and drumkit dialog. */
	m_sTagsLabel = tr( "Tags" );
	/*: Label shown in a tab of the Sound Library. */
	m_sDrumkitsLabel = tr( "Drumkits" );
	/*: Label shown in a tab of the Sound Library. Also the label of the
	 * info section's pattern count row in the embedded plugin UI's
	 * landing view. */
	m_sPatternsLabel = tr( "Patterns" );
	/*: Label shown in a tab of the Sound Library. */
	m_sSongsLabel = tr( "Songs" );

	/*: Displayed in the tooltip of input widgets. Indicates the
	  allowed values from minimum to maximum.*/
	m_sRangeToolTip = tr( "Range" );
	/*: Displayed in the tooltip of input widgets. General heading of
	  the part associating the Action of the widget with the MIDI
	  event and parameter it is bound to.*/
	m_sMidiToolTipHeading = tr( "MIDI" );
	/*: Displayed in the tooltip of input widgets. Body of the part
	  associating the Action of the widget with the MIDI event and
	  parameter it is bound to. It's full context is "ACTION bound to
	  [EVENT : PARAMETER]".*/
	m_sMidiToolTipBound = tr( "bound to" );
	/*: Displayed in the tooltip of input widgets. Body of the part
	  displaying the Action that is not associate to a MIDI event
	  yet. It's full context is "ACTION not bound".*/
	m_sMidiToolTipUnbound = tr( "not bound" );
	/*: Displayed on both LCDSpinBoxes used for the pattern size while
	  playback is rolling.*/
	m_sPatternSizeDisabledToolTip = tr( "It's not possible to change the pattern size when playing." );

	/*: Displayed when hovering over the button in the
	PatternEditorPanel to activate the DrumkitEditor.*/
	m_sShowDrumkitEditorToolTip = tr( "Show drumkit editor" );
	/*: Displayed when hovering over the button in the
	PatternEditorPanel to activate the PianoRollEditor.*/
	m_sShowPianoRollEditorToolTip = tr( "Show piano roll editor" );
	
	m_sAudioDriverStartError = tr( "Unable to start audio driver!" );
	m_sAudioDriverErrorHint = tr( "Please use the Preferences to select a different one." );
	m_sAudioDriverNotPresent = tr( "No audio driver set!" );

	m_sJackTimebaseToolTip = tr("JACK Timebase support deactivated. Press to make Hydrogen in control.");
	m_sJackTimebaseListenerToolTip = tr("External Timebase controller. Hydrogen is listening for tempo and position info.");
	m_sJackTimebaseControllerToolTip = tr("Hydrogen is Timebase controller and sends tempo and position info.");

	/*: Tool tip and menu description used for the tap button in the main tool
	 *  bar whenever tap tempo was selected. */
	m_sTapTempoToolTip = tr( "Adjust BPM by continuously tapping" );
	/*: Tool tip and menu description used for the tap button in the main tool
	 *  bar whenever plain beat counter was selected. */
	m_sBeatCounterTapToolTip = tr( "Adjust BPM using BeatCounter" );
	/*: Tool tip and menu description used for the tap button in the main tool
	 *  bar whenever beat counter was selected and playback is set to start
	 *  right after the tempo adjustment. */
	m_sBeatCounterTapAndPlayToolTip = tr( "Adjust BPM using BeatCounter and start playback" );
	/*: Tool tip and undo history entry for adjusting the tempo in the main tool
	 *  bar. */
	m_sTempoChangeAction = tr( "Alter the Playback Speed" );

	/*: Both the title of the MIDI control dialog and the name of the
	   corresponding action in the main menu. */
	m_sMidiControl = tr( "MIDI Control" );
	/*: Title of the window displayed when using the MIDI learning
	  capabilities of Hydrogen.*/
	m_sMidiSenseWindowTitle = tr( "Bind incoming MIDI event to action" );
	/*: Paragraph text within in the MidiSenseWidget - left click + shift on
	 * some buttons - which allows the user to associate incoming MIDI events to
	 * a particular action. After this paragraph a list of registered MIDI
	 * events will be shown.*/
	m_sMidiSenseCurrentBindings = tr( "Action is currently bound to" );
	/*: Text displayed when using the MIDI learning capabilities of
	  Hydrogen. Only displayed if the widget has an associated
	  action.*/
	m_sMidiSenseInput = tr( "Waiting for MIDI input..." );
	/*: Displayed in the  popup window when  using the  MIDI learning
	  capabilities of  Hydrogen. Indicating  that there is  not Action
	  which could be associated to a MIDI event.*/
	m_sMidiSenseUnavailable = tr( "This element is not MIDI operable." );

	m_sPatternLoadError = tr( "Unable to load pattern" );
	/*: Displayed in the plugin UI's status line if the selected
	   drumkit could not be loaded. */
	m_sDrumkitLoadError = tr( "Unable to load drumkit" );
	/*: Displayed in the plugin UI's status line if the external
	   editor could not be opened. */
	m_sEditorOpenError = tr( "Unable to open editor" );
	m_sInstrumentLoadError = tr( "Unable to load instrument" );

	/*: Error message shown when attempt to export a song, pattern,
	  drumkit, MIDI etc. into a read-only folder.*/
	m_sFileDialogMissingWritePermissions = tr( "You do not have permissions to write to the selected folder. Please select another one." );
	/*: Used as tool tip in property dialogs in case the user has not sufficient
	 *  permissions to write the path associated with the current artifact */
	m_sArtifactIsReadOnly =
		tr( "The artifact is read-only. Please use 'Duplicate' to "
			"move a copy into user space." );

	/*: Displayed within a status message when activating a widget as well as in
	 *  the preferences dialog as option to enable a setting.*/
	m_sStatusOn = tr( "On" );
	/*: Displayed within a status message when deactivating a widget as well as
	 *  in the preferences dialog as option to disable a setting and in spin
	 *  boxes when disabling a feature.*/
	m_sStatusOff = tr( "Off" );
	/*: Displayed within a status message when enabling a widget.*/
	m_sStatusEnabled = tr( "enabled" );
	/*: Displayed within a status message when disabling a widget.*/
	m_sStatusDisabled = tr( "disabled" );
	/*: Status message shown when a pattern was saved. */
	m_sStatusPatternLoaded = tr( "Pattern saved." );
		
	m_sTimelineEnabled = tr( "Enable the Timeline for custom tempo changes" );
	m_sTimelineDisabledPatternMode =
		tr( "The Timeline is only available in Song Mode" );
	m_sTimelineDisabledMidiClock =
		tr( "While MIDI clock handling is activated tempo can not be altered from within Hydrogen" );
	m_sTimelineDisabledTimebaseListener =
		tr( "In the presence of an external JACK Timebase controller the tempo can not be altered from within Hydrogen" );
	m_sPatternEditorLocked = tr( "Lock the Pattern Editor to only show and follow the pattern recorded notes will be inserted into while in Song Mode." );
	
	/*: Displayed in the Preferences dialog in the info section for a
	  particular driver in case it is not properly supported on the
	  system.*/
	m_sPreferencesNotCompiled = tr( "Not compiled" );
	/*: Displayed in the Preferences dialog within a driver combobox
	  in case no driver was selected.*/
	m_sPreferencesNone = tr( "None" );
	/*: Displayed in the Preferences dialog as a tooltip for both the
	  sample rate combobox and buffer size spinbox.*/
	m_sPreferencesJackToolTip = tr( "Both buffer size and sample rate can only be altered in the configuration of the JACK server itself." );
	/*: Displayed both as tooltip in the Preferences dialog >
	  Shortcuts tab as well as window title.*/
	m_sPreferencesShortcutCapture = tr( "Define a keybinding for the selected shortcut" );
	/*: Header of the narrow column in the Preferences dialog > Shortcuts
	 *  tab showing how many arguments a shortcut asks for. Keep it short. */
	m_sPreferencesShortcutArguments = tr( "Args" );
	/*: Tool tip of the header of the column in the Preferences dialog >
	 *  Shortcuts tab showing how many arguments a shortcut asks for. */
	m_sPreferencesShortcutArgumentsToolTip =
		tr( "Number of arguments asked for when the shortcut is used" );
	/*: Warning dialog shown when the Preferences dialog could not persist
	  its changes to the user configuration (e.g. the file is locked by
	  another process).*/
	m_sPreferencesSaveFailure =
		tr( "Unable to save preferences. The configuration file might be "
			"in use by another process. Please try again." );

	/*: Text displayed on a Ok button of a dialog. The character after
	  the '&' symbol can be used as a hotkey and the '&' symbol itself
	  will not be displayed.*/
	m_sButtonOk = tr( "&Ok" );
	/*: Text displayed on an Apply button of a dialog. The character after the
	  '&' symbol can be used as a hotkey and the '&' symbol itself will not be
	  displayed.*/
	m_sButtonApply = tr( "&Apply" );
	/*: Text displayed on a Save button of a dialog. The character after
	  the '&' symbol can be used as a hotkey and the '&' symbol itself
	  will not be displayed.*/
	m_sButtonSave = tr( "&Save" );
	/*: Text displayed on a Cancel button of a dialog. The character
	  after the '&' symbol can be used as a hotkey and the '&' symbol
	  itself will not be displayed.*/
	m_sButtonCancel = tr( "&Cancel" );
	/*: Text displayed on a Discard button of a dialog. The character
	  after the '&' symbol can be used as a hotkey and the '&' symbol
	  itself will not be displayed.*/
	m_sButtonDiscard = tr( "&Discard" );
	/*: Text displayed on a Keep button of a dialog. The character
	  after the '&' symbol can be used as a hotkey and the '&' symbol
	  itself will not be displayed.*/
	m_sButtonKeep = tr( "&Keep" );
	/*: Text displayed on a Play button which will start playback. The
	  character after the '&' symbol can be used as a hotkey and the
	  '&' symbol itself will not be displayed.*/
	m_sButtonPlay = tr( "&Play" );
	/*: Text displayed on a Play button in the SampleEditor which will
	  start playback of the original file. The character after the '&'
	  symbol can be used as a hotkey and the '&' symbol itself will
	  not be displayed.*/
	m_sButtonPlayOriginalSample = tr( "Play &original" );
	/*: Displayed in popup dialogs in case the user attempts to close
	  a window which still contains unsaved changes. The '\n'
	  character introduces a linebreak and must not be translated*/
	/*: Text displayed on the Fill button in the pattern fill dialog of the
	  song editor. The character after the '&' symbol can be used as a hotkey
	  and the '&' symbol itself will not be displayed. Note that this button
	  will be displayed in combination with "Cancel" and "Clear" and the symbol
	  after '&' should be different in all three translations. */
	m_sButtonFill = tr( "&Fill" );
	/*: Text displayed on the Clear button in the pattern fill dialog of the
	  song editor. The character after the '&' symbol can be used as a hotkey
	  and the '&' symbol itself will not be displayed. Note that this button
	  will be displayed in combination with "Cancel" and "Fill" and the symbol
	  after '&' should be different in all three translations. */
	m_sButtonClear = tr( "Clea&r" );
	/*: Text displayed on the Browse button in various dialog, which opens a
	 file browser to allow the user to select a particular file or path. The
	 character after the '&' symbol can be used as a hotkey and the '&' symbol
	 itself will not be displayed. */
	m_sButtonBrowse = tr( "&Browse..." );
	/*: Text displayed on the Browse button in UIs that render the
	 ampersand literally and thus cannot support the hotkey of
	 "Browse..." (the embedded plugin UI). */
	m_sButtonBrowsePlain = tr( "Browse..." );
	m_sUnsavedChanges = tr( "Unsaved changes left. These changes will be lost. \nAre you sure?" );
	m_sSavingChanges = tr( "Do you want to save the changes?" );

	m_sMutableDialog = tr( "Don't show this message again" );
	/*: Label of the tab in pattern/song/drumkit properties dialog containing
	 *  artifact parameters, like name or author. */
	m_sTabGeneralDialog = tr( "General" );
	/*: Label of the tab in pattern/song/drumkit properties dialog holding a
	 *  table of all contained licenses. */
	m_sTabLicensesDialog = tr( "Licenses" );
	/*: Label of the text input in pattern/song/drumkit properties dialog to set
	 *  the name of the particular artifact. */
	m_sNameDialog = tr( "Name" );
	/*: Label of the spin box in pattern/song/drumkit properties dialog to set
	 *  the version of the particular artifact. */
	m_sVersionDialog = tr( "Version" );
	/*: Label of the text input in pattern/song/drumkit properties dialog to set
	 *  the license of the particular artifact. */
	m_sLicenseDialog = tr( "License" );
	/*: Label of the text input in pattern/song/drumkit properties dialog to set
	 *  the author of the particular artifact. */
	m_sAuthorDialog = tr( "Author" );
	/*: Label of the text input in pattern/song/drumkit properties dialog to
	 *  fill in notes about the particular artifact. */
	m_sNotesDialog = tr( "Notes" );
	/*: Label of the read-only text input in pattern/song/drumkit properties
	 *  dialog displaying the absolute file backing the particular artifact. */
	m_sPathDialog = tr( "Path" );
	
	// Not used yet.
	/*: Heading displayed in the info box asking the user to recover
	  unsaved changes from an earlier session.*/
	// m_sDialogUnsavedChangedH1 = tr( "There are unsaved changes." );
	/*: Additional text displayed in the info box asking the user to
	  recover unsaved changes from an earlier session.*/
	// m_sDialogUnsavedChangedH2 = tr( "Do you want to recover them?" );

	/*: Label corresponding to the line edit in the drumkit and song
	  properties dialog used to enter the license*/
	m_sLicenseStringLbl = tr( "License String" );
	/*: Tool tip used for the combo boxes in both the drumkit and song
	  property dialog to set a predefined license type.*/
	m_sLicenseComboToolTip = tr( "License parsed from License String. You can use this combo box to overwrite the current license with a predefined one" );
	m_sLicenseStringToolTip = tr( "License string written to disk. You can customize it to e.g. include an attribution other then the author. But be aware that it will be overwritten once you select a different license" );
	
	m_sLicenseCopyleftWarning = tr( "You used drumkit samples holding a <b>copyleft license</b>. Be aware that <b>you are legally obliged to make a copy publicly available and can not prevent its redistribution by others.</b>" );
	m_sLicenseAttributionWarning = tr( "All license containing the letters 'CC BY' <b>require you to give an attribution</b> by naming drumkit, author, as well as the license itself." );
	/*: Shown as title in dialogs used to inform the user about
	  license issues and information.*/
	m_sLicenseWarningWindowTitle = tr( "License Warning" );
	/*: Shown in a warning dialog in case the user inserted a license string
	 within a properties dialog which does not comply with her selected
	 license (in the combo box). */
	m_sLicenseMismatchingUserInput =
		tr( "Specified license string does not comply with the license "
			"selected in the combo box." );

	/*: Label shown in the input capture dialog for querying a new
	  tempo value. */
	m_sInputCaptureBpm = tr( "BPM" );
	/*: Label shown in the input capture dialog for querying a new
	  volume value. */
	m_sInputCaptureVolume = tr( "Volume" );
	/*: Label shown in the input capture dialog for querying a
	  column number of the song editor grid value. */
	m_sInputCaptureColumn = tr( "Column number" );
	/*: Label shown in the input capture dialog for querying a
	  pattern number. */
	m_sInputCapturePattern = tr( "Pattern number" );
	/*: Label shown in the input capture dialog for querying a
	  song number of the current playlist. */
	m_sInputCaptureSong = tr( "Song number" );
	/*: Label shown in the input capture dialog for querying an
	  instrument number of the current drumkit. */
	m_sInputCaptureInstrument = tr( "Instrument number" );
	/*: Label shown in the input capture dialog for querying a
	  component number of the specified instrument. */
	m_sInputCaptureComponent = tr( "Component number" );
	/*: Label shown in the input capture dialog for querying a
	  layer number of the specified instrument component. */
	m_sInputCaptureLayer = tr( "Layer number" );
	/*: Label shown in the input capture dialog for querying a
	  new filter cutoff value for a specified instrument. */
	m_sInputCaptureFilterCutoff = tr( "Filter cutoff" );
	/*: Label shown in the input capture dialog for querying
	  text content for a new tag. */
	m_sInputCaptureTag = tr( "Tag text" );
	
	/*: Used as file type filter for .h2project files. */
	m_sHydrogenProject = tr( "Hydrogen Project" );
	/*: Menu action to export the current song as a self-contained .h2project
	 *  bundle (song + embedded samples). */
	m_sExportProject = tr( "Export Project" );
	/*: Shown in a dialog on .h2project export failure. */
	m_sExportProjectFailure = tr( "Unable to export project" );
	/*: Shown in a dialog on export failure. */
	m_sExportSongFailure = tr( "Unable to export song" );
	m_sExportDrumkitFailure = tr( "Unable to export drumkit" );
	/*: Shown in a dialog on successful drumkit import. The path imported kit
	 *  will be appended to the translated string.*/
	m_sImportDrumkitSuccess = tr( "Drumkit imported in" );
	m_sImportDrumkitFailure = tr( "Unable to import drumkit" );
	m_sImportDrumkitEncodingFailure =
		tr( "\nBut there were encoding issues.\n\nPlease set your system's locale to UTF-8!" );
	m_sPlaylistSaveFailure = tr( "Unable to save playlist" );
	/*: Shown e.g. as suffix in a window title in case an underlying file was
	 *  modified */
	m_sIsModified = tr( "modified" );
	m_sReadOnlyAdvice = tr( "Use 'Save as' to enable autosave." );
	/*: Warning dialog shown when the IPC connection to the remote headless
	 *  engine is lost unexpectedly (not user-initiated). */
	m_sIpcConnectionLost = tr( "The connection to the remote headless engine "
							   "was lost. Click the connection button to "
							   "reconnect." );
	/*: Error dialog shown when connecting to a remote headless engine fails.
	 *  The endpoint is appended via concatenation. */
	m_sIpcConnectionFailed = tr( "Could not connect to the remote headless "
								 "engine." );

	/*: Shown in table headers when referring to an instrument's id.*/
	m_sInstrumentId = tr( "Id" );
	/*: Shown in table headers when referring to an instrument's type (as part
	 *  of a Drumkit Map .h2map) as well as part of status messages referring to
	 *  this property.*/
	m_sInstrumentType = tr( "Type" );
		/*: Shown in table headers when referring to a component's name.*/
	m_sComponent = tr( "Component" );
		/*: Shown in table headers when referring to a sample's name.*/
	m_sSample = tr( "Sample" );
		/*: Shown in table headers when referring to a license of an object.*/
	m_sLicense = tr( "License" );

	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionNew = tr( "New" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionAdd = tr( "Add" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionDelete = tr( "Delete" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionRename = tr( "Rename" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionLoad = tr( "Load" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionAddDirToSoundLibrary = tr( "Add folder to Library" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionRemoveDirFromSoundLibrary = tr( "Remove folder from Library" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionExport = tr( "Export" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionProperties = tr( "Properties" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionDuplicate = tr( "Duplicate" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionImport = tr( "Import" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionOnlineImport = tr( "Online Import" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionSave = tr( "Save" );
	/*: Names an action in a drop down or pop up menu. (with no further text)*/
	m_sMenuActionSaveAs = tr( "Save As" );

	/*: Used both as name for the undo menu in the main and playlist menu bar as
	 *  well as for the undo action itself. Mind the & symbol. The character
	 *  right after it will be used as default shortcut (Alt + character) for
	 *  this action. You can place it somewhere else or even just drop it. But
	 *  please mind possible conflicts (double assignments) with other
	 *  shortcuts.*/
	m_sUndoMenuUndo = tr( "&Undo" );
	/*: Used name for the redo action in undo menus. Mind the & symbol. The
	 *  character right after it will be used as default shortcut (Alt +
	 *  character) for this action. You can place it somewhere else or even just
	 *  drop it. But please mind possible conflicts (double assignments) with
	 *  other shortcuts.*/
	m_sUndoMenuRedo = tr( "&Redo" );
	/*: Used name for the action in undo menus opening a context menu showing
	 *  the particular undo history. Mind the & symbol. The character right
	 *  after it will be used as default shortcut (Alt + character) for this
	 *  action. You can place it somewhere else or even just drop it. But please
	 *  mind possible conflicts (double assignments) with other shortcuts.*/
	m_sUndoMenuHistory = tr( "Undo &History" );
	/*: Window title of the dialog showing the undo history. */
	m_sUndoHistoryTitle = tr( "Undo history" );

	/*: Show as status message when changing the properties of the drumkit
	 *  embedded in the current song. */
	m_sActionEditCurrentDrumkitProperties =
		tr( "Edit properties of current drumkit" );
	/*: Show as status message when changing the properties of a drumkit in the
	 *  Sound Library. Separated by a whitespace the name of the drumkit will be
	 *  appended to the translated message. */
	m_sActionEditDrumkitProperties = tr( "Edit properties of drumkit" );
	m_sActionIrreversible = tr( "This action can not be undone!" );

	/*: Representing adding a new instrument in the undo history as well as
	 * names the action presenting when right-clicking the instrument list in
	 * the pattern editor. */
	m_sActionAddInstrument = tr( "Add instrument" );
	/*: Representing an instrument duplication in the undo history and in the
       popup menu of the sidebar of the pattern editor.  */
	m_sActionDuplicateInstrument = tr( "Duplicate instrument" );
	/*: Representing an instrument deletion in the undo history */
	m_sActionDeleteInstrument = tr( "Delete instrument" );
	/*: Representing a drag&drop event for an instrument in the undo history */
	m_sActionDropInstrument = tr( "Drop instrument" );
	/*: Representing a renaming of an instrument in the undo history and context
	 * menu. */
	m_sActionRenameInstrument = tr( "Rename instrument" );
	/*: Representing a renaming of an instrument in the undo history and context
	 * menu. */
	m_sActionMoveInstrument = tr( "Move instrument" );
	/*: Representing a drumkit loading in the undo history */
	m_sActionSwitchDrumkit = tr( "Switch drumkit" );
	/*: Representing the creation of a new drumkit in the undo history */
	m_sActionNewDrumkit = tr( "Replace current drumkit with new and empty one" );
	/*: Status message displayed when loading an drumkit into the current song.
	 *  Separated by a whitespace the name of the drumkit will be appended to
	 *  the translated message. */
	m_sActionLoadDrumkit = tr( "Load drumkit" );
	/*: Status message displayed when saving an drumkit into the Sound Library.
	 *  Separated by a whitespace the name of the drumkit as well as the path it
	 *  was stored in will be appended to the translated message. */
	m_sActionSaveDrumkit = tr( "Save drumkit" );
	m_sActionSaveSong = tr( "Save song" );
	/*: Label of the song properties entry in the undo history. */
	m_sActionModifySongProperties = tr( "Modify song properties" );
	/*: Status message displayed when the current drumkit is saved into the
	 *  Sound Library. Separated by a whitespace the path it was stored in will
	 *  be appended to the translated message. */
	m_sActionSaveCurrentDrumkit = tr( "Save current drumkit" );
	/*: Representing adding a new component to the currently selected instrument
	 * in the undo history and in the tooltip of the coresponding button. */
	m_sActionAddComponent = tr( "Add component" );
	/*: Represents duplicating a component based on the currently selected one
	 * in the undo history and in the tooltip of the coresponding button. */
	m_sActionDeleteComponent = tr( "Delete component" );
	/*: Representing deletion of a component from the currently selected
	 * instrument in the undo history and in the tooltip of the coresponding
	 * button. */
	m_sActionDuplicateComponent = tr( "Duplicate component" );
	/*: Representing renaming a component of the currently selected instrument
	 * in the undo history */
	m_sActionRenameComponent = tr( "Rename component" );
	/*: Representing adding a new instrument layer in the undo history and in
	 * the tooltip of the coresponding button. Both the name of the layer and
	 * the corresponding instrument will be appended in the former. */
	m_sActionAddInstrumentLayer = tr( "Add layer" );
	/*: Representing replacing an existing instrument layer with a new sample
	 * file in the undo history and in the tooltip of the coresponding button.
	 * Both the name of the layer and the corresponding instrument will be
	 * appended in the former. */
	m_sActionReplaceInstrumentLayer = tr( "Replace layer" );
	/*: Representing deleting an instrument layer in the undo history and in the
	 * tooltip of the coresponding button. Both the
	 *  name of the layer and the corresponding instrument will be appended in
	 * the former. */
	m_sActionDeleteInstrumentLayer = tr( "Delete layer" );
	/*: Representing deleting an instrument layer in the undo history and in the
	 * tooltip of the coresponding button. Both the
	 *  name of the layer and the corresponding instrument will be appended in
	 * the former. */
	m_sActionDuplicateInstrumentLayer = tr( "Duplicate layer" );
	/*: Representing editing an instrument layer in the undo history and in the
	 * tooltip of the coresponding button. Both the
	 *  name of the layer and the corresponding instrument will be appended in
	 * the former. */
	m_sActionEditInstrumentLayer = tr( "Edit layer" );
	/*: Representing moving an instrument layer in the undo history. */
	m_sActionMoveInstrumentLayer = tr( "Move layer" );
	/*: Representing deleting all notes of a specific row in the pattern editor
	 * in the undo history (the number of the row will be append) as well as in
	 * the right-click context menu within the sidebar of the pattern editor. */
	m_sActionClearAllNotesInRow = tr( "Clear notes in row" );
	/*: Representing deleting all notes in the pattern editor in the undo
	 * history as well as in the right-click context menu within the sidebar of
	 * the pattern editor. */
	m_sActionClearAllNotes = tr( "Clear notes" );
	/*: Representing cutting all notes of a particular row in all patterns in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionCutAllNotes = tr( "Cut notes" );
	/*: Representing pasting all notes of a particular row in all patterns in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor.*/
	m_sActionPasteAllNotes = tr( "Paste notes" );
	/*: Shown as an action item in the right-click popup menu of the pattern
	 *  editor. */
	m_sActionFillNotes = tr( "Fill notes ..." );
	/*: Representing filling all notes of a row in the pattern editor in the
	 * undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillAllNotes = tr( "Fill all notes" );
	/*: Representing filling every second note of a row in the pattern editor in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEverySecondNote = tr( "Fill 1/2 notes" );
	/*: Representing filling every third note of a row in the pattern editor in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEveryThirdNote = tr( "Fill 1/3 notes" );
	/*: Representing filling every fourth note of a row in the pattern editor in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEveryFourthNote = tr( "Fill 1/4 notes" );
	/*: Representing filling every sixth note of a row in the pattern editor in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEverySixthNote = tr( "Fill 1/6 notes" );
	/*: Representing filling every eighth note of a row in the pattern editor in
	 * the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEveryEighthNote = tr( "Fill 1/8 notes" );
	/*: Representing filling every twelfth note of a row in the pattern editor
	 * in the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEveryTwelfthNote = tr( "Fill 1/12 notes" );
	/*: Representing filling every sixteenth note of a row in the pattern editor
	 * in the undo history as well as in the right-click context menu within the
	 * sidebar of the pattern editor. */
	m_sActionFillEverySixteenthNote = tr( "Fill 1/16 notes" );
	/*: Delete one or many notes. Shown in the undo history. */
	m_sActionDeleteNotes = tr( "Delete notes" );
	/*: Shown as an action item in the right-click popup menu of the pattern
	 *  editor. */
	m_sActionSelectNotes = tr( "Select notes" );
	/*: Shown as an action item in the right-click popup menu of the pattern
	 *  editor. */
	m_sActionEditAllPatterns = tr( "Edit all patterns" );
	/*: Shown as an action item in the right-click popup menu of the pattern
	 *  editor. */
	m_sActionCopyNotes = tr( "Copy notes" );
	/*: Shown in the status bar when editting the type information of a row not
	 *  mapped to the current drumkit and as the title of the associated dialog.
	 *  Separated by a whitespace the corresponding column number will be
	 *  appended. */
	m_sActionEditTypes = tr( "Edit type for notes in row" );

	/*: Shown in the undo history after inserting a pattern and in the
	 * corresponding file dialog. */
	m_sActionInsertPattern = tr( "Open Pattern" );
	/*: Shown in the undo history after replacing a pattern and in the
	 * corresponding file dialog. */
	m_sActionReplacePattern = tr( "Open Pattern to Replace " );
	/*: Shown in the undo history after duplicating a pattern. */
	m_sActionDuplicatePattern = tr( "Duplicate pattern" );
	/*: Shown in the undo history after saving a loaded pattern to a file. */
	m_sActionSavePatternAs = tr( "Save Pattern as" );
	/*: Shown in the undo history after removing a pattern. */
	m_sActionRemovePattern = tr( "Delete pattern from list" );
	/*: Pattern Editor popup menu entry aligning the selected notes to the
	 *  current grid. Also shown in the undo history afterwards. */
	m_sActionAlignNotesToGrid = tr( "Align notes to grid" );
	/*: Pattern Editor popup menu entry randomizing the velocity of the
	 *  selected notes. Also shown in the undo history afterwards. */
	m_sActionRandomizeVelocity = tr( "Randomize velocity" );
	/*: Song Editor pattern list popup menu entry opening a dialog to fill or
	 *  clear a range of cells in the row of the pattern. Also used as the
	 *  description of the corresponding keyboard shortcut. */
	m_sActionFillClearCells = tr( "Fill/Clear cells" );
	/*: Song Editor pattern list popup menu entry selecting all cells in the
	 *  row of the pattern. Also used as the description of the
	 *  corresponding keyboard shortcut. */
	m_sActionSelectCells = tr( "Select cells" );
	/*: Description of the keyboard shortcut selecting the pattern in the row
	 *  below the selected one in the Song Editor. */
	m_sActionSelectPatternBelow = tr( "Select pattern below" );
	/*: Description of the keyboard shortcut selecting the pattern in the row
	 *  above the selected one in the Song Editor. */
	m_sActionSelectPatternAbove = tr( "Select pattern above" );
	/*: Description of the keyboard shortcut selecting the row below the
	 *  selected one in the Pattern Editor. */
	m_sActionSelectRowBelow = tr( "Select row below" );
	/*: Description of the keyboard shortcut selecting the row above the
	 *  selected one in the Pattern Editor. */
	m_sActionSelectRowAbove = tr( "Select row above" );
	/*: Description of the keyboard shortcut moving the cursor of the piano
	 *  roll to the next higher pitch. */
	m_sActionSelectPitchAbove = tr( "Select pitch above" );
	/*: Description of the keyboard shortcut moving the cursor of the piano
	 *  roll to the next lower pitch. */
	m_sActionSelectPitchBelow = tr( "Select pitch below" );
	/*: Description of the keyboard shortcut making the component below the
	 *  current one in the Component Editor the current one. */
	m_sActionSelectNextComponent = tr( "Select next component" );
	/*: Description of the keyboard shortcut making the component above the
	 *  current one in the Component Editor the current one. */
	m_sActionSelectPreviousComponent = tr( "Select previous component" );
	/*: Description of the keyboard shortcut selecting the next layer of the
	 *  current component in the Component Editor. */
	m_sActionSelectNextLayer = tr( "Select next layer" );
	/*: Description of the keyboard shortcut selecting the previous layer of
	 *  the current component in the Component Editor. */
	m_sActionSelectPreviousLayer = tr( "Select previous layer" );
	/*: Tooltip of the button expanding or collapsing a component in the
	 *  Component Editor and description of the corresponding keyboard
	 *  shortcut. */
	m_sActionShowHideLayers = tr( "Show/hide layers" );
	/*: Shown in the undo history after editing which patterns a virtual
	 * pattern is composed of. */
	m_sActionModifyVirtualPatterns = tr( "Modify virtual patterns" );
	/*: Shown in the undo history copying pattern cells in the song editor to
	 *  another location. */
	m_sActionCopyPatternCells = tr( "Copy selected cells" );
	/*: Shown in the undo history deleting pattern cells in the song editor. */
	m_sActionDeletePatternCells = tr( "Delete selected cells" );
	/*: Shown in the undo history moving pattern cells in the song editor to
	 *  another location. */
	m_sActionMovePatternCells = tr( "Move selected cells" );
	/*: Shown in the undo history pasting pattern cells in the song editor. */
	m_sActionPastePatternCells = tr( "Paste cells" );
	/*: Shown in the undo history adding or toggling pattern cells in the song
	 *  editor. */
	m_sActionTogglePatternCells = tr( "Toggle selected cells" );

	// The following strings are each used twice: as the undo-history description
	// of the edit and as the tooltip of the widget triggering it.
	/*: Mixer strip volume fader - undo history entry and widget tooltip. */
	m_sActionSetStripVolume = tr( "Set strip volume" );
	/*: Mixer strip pan rotary - undo history entry and widget tooltip. */
	m_sActionSetStripPan = tr( "Set strip pan" );
	/*: Mixer strip mute button - undo history entry and widget tooltip. */
	m_sActionToggleStripMute = tr( "Toggle strip mute" );
	/*: Mixer strip solo button - undo history entry and widget tooltip. */
	m_sActionToggleStripSolo = tr( "Toggle strip solo" );
	/*: Master volume fader - undo history entry and widget tooltip. */
	m_sActionSetMasterVolume = tr( "Set master volume" );
	/*: Master humanize-velocity rotary - undo history entry and widget tooltip. */
	m_sActionSetHumanizeVelocity = tr( "Set humanize velocity" );
	/*: Master humanize-time rotary - undo history entry and widget tooltip. */
	m_sActionSetHumanizeTime = tr( "Set humanize time" );
	/*: Master swing rotary - undo history entry and widget tooltip. */
	m_sActionSetSwing = tr( "Set 16th-note swing factor" );
	/*: Master mute button - undo history entry and widget tooltip. */
	m_sActionToggleMasterMute = tr( "Toggle master mute" );
	/*: Playback track volume fader - undo history entry and widget tooltip. */
	m_sActionSetPlaybackTrackVolume = tr( "Set playback track volume" );
	/*: Playback track mute button - undo history entry and widget tooltip. */
	m_sActionTogglePlaybackTrackMute = tr( "Toggle playback track mute" );
	/*: Instrument gain rotary - undo history entry and widget tooltip. */
	m_sActionSetInstrumentGain = tr( "Set instrument gain" );
	/*: Instrument pitch rotaries - undo history entry and widget tooltip. */
	m_sActionSetInstrumentPitch = tr( "Set instrument pitch" );
	/*: Instrument random-pitch rotary - undo history entry and widget tooltip. */
	m_sActionSetRandomPitch = tr( "Set random pitch" );
	/*: Instrument filter cutoff rotary - undo history entry and widget tooltip. */
	m_sActionSetFilterCutoff = tr( "Set filter cutoff" );
	/*: Instrument filter resonance rotary - undo history entry and widget tooltip. */
	m_sActionSetFilterResonance = tr( "Set filter resonance" );
	/*: Instrument ADSR attack rotary - undo history entry and widget tooltip. */
	m_sActionSetAttack = tr( "Set length of attack phase" );
	/*: Instrument ADSR decay rotary - undo history entry and widget tooltip. */
	m_sActionSetDecay = tr( "Set length of decay phase" );
	/*: Instrument ADSR sustain rotary - undo history entry and widget tooltip. */
	m_sActionSetSustain = tr( "Set sample volume in sustain phase" );
	/*: Instrument ADSR release rotary - undo history entry and widget tooltip. */
	m_sActionSetRelease = tr( "Set length of release phase" );
	/*: Instrument filter bypass button - undo history entry and widget tooltip. */
	m_sActionToggleFilter = tr( "Toggle filter" );
	/*: Instrument mute-group spin box - undo history entry and widget tooltip. */
	m_sActionSetMuteGroup = tr( "Set mute group" );
	/*: Instrument auto-stop-note check box - undo history entry and widget tooltip. */
	m_sActionToggleStopNotes = tr( "Toggle stop-notes" );
	/*: Instrument apply-velocity check box - undo history entry and widget tooltip. */
	m_sActionToggleApplyVelocity = tr( "Toggle apply-velocity" );
	/*: Instrument hi-hat group spin box - undo history entry and widget tooltip. */
	m_sActionSetHihatGroup = tr( "Set hi-hat group" );
	/*: Instrument hi-hat min-range spin box - undo history entry and widget tooltip. */
	m_sActionSetHihatMinRange = tr( "Set hi-hat min range" );
	/*: Instrument hi-hat max-range spin box - undo history entry and widget tooltip. */
	m_sActionSetHihatMaxRange = tr( "Set hi-hat max range" );
	/*: Component mute button - undo history entry and widget tooltip. */
	m_sActionToggleComponentMute = tr( "Toggle component mute" );
	/*: Component solo button - undo history entry and widget tooltip. */
	m_sActionToggleComponentSolo = tr( "Toggle component solo" );
	/*: Component gain rotary - undo history entry and widget tooltip. */
	m_sActionSetComponentGain = tr( "Set component gain" );
	/*: Component sample-selection (Velocity/Round Robin/Random) combo box - undo
	 *  history entry and widget tooltip. */
	m_sActionSetSampleSelection = tr( "Set sample selection algorithm" );
	/*: Layer mute button - undo history entry and widget tooltip. */
	m_sActionToggleLayerMute = tr( "Toggle layer mute" );
	/*: Layer solo button - undo history entry and widget tooltip. */
	m_sActionToggleLayerSolo = tr( "Toggle layer solo" );
	/*: Layer gain rotary - undo history entry and widget tooltip. */
	m_sActionSetLayerGain = tr( "Set layer gain" );
	/*: Layer pitch rotaries - undo history entry and widget tooltip. */
	m_sActionSetLayerPitch = tr( "Set layer pitch" );
	/*: Layer velocity-range start drag - undo history entry and widget tooltip. */
	m_sActionSetLayerVelocityStart = tr( "Set layer velocity start" );
	/*: Layer velocity-range end drag - undo history entry and widget tooltip. */
	m_sActionSetLayerVelocityEnd = tr( "Set layer velocity end" );
	/*: Instrument MIDI-out channel spin box - undo history entry and widget tooltip. */
	m_sActionSetMidiOutChannel = tr( "Set MIDI out channel" );
	/*: Instrument MIDI-out note spin box - undo history entry and widget tooltip. */
	m_sActionSetMidiOutNote = tr( "Set MIDI out note" );
	/*: Main toolbar button activating pattern mode - tooltip, undo history
	 *  entry and shortcut description. */
	m_sPatternMode = tr( "Pattern Mode" );
	/*: Main toolbar button activating song mode - tooltip, undo history entry
	 *  and shortcut description. */
	m_sSongMode = tr( "Song Mode" );
	/*: Main toolbar button toggling the Rubber Band batch mode - tooltip and
	 *  shortcut description. */
	m_sRubberBandBatchMode =
		tr( "Recalculate Rubberband modified samples if bpm will change" );
	/*: Shortcut description of the IPC connection button in the main
	 *  toolbar. */
	m_sActionToggleIpcConnection =
		tr( "Connect to/disconnect from headless engine" );
	/*: Shortcut description of the buttons changing the type of note tapped
	 *  in the BeatCounter of the main toolbar. */
	m_sActionBeatCounterNoteLength = tr( "BeatCounter note length" );
	/*: Shortcut description of the buttons changing the number of taps
	 *  averaged in the BeatCounter of the main toolbar. */
	m_sActionBeatCounterNumberOfTaps = tr( "BeatCounter number of taps" );
	/*: Shown in the undo history adding or deleting an envelope point in the
	 *  sample editor. */
	m_sActionEditEnvelopePoint = tr( "Add or remove envelope point in sample editor" );
	/*: Tool tip of the start frame spin box in the sample editor and
	 *  shortcut description moving the start marker. */
	m_sActionAdjustSampleStartFrame = tr( "Adjust sample start frame" );
	/*: Tool tip of the loop frame spin box in the sample editor and
	 *  shortcut description moving the loop marker. */
	m_sActionAdjustSampleLoopFrame = tr( "Adjust sample loop begin frame" );
	/*: Tool tip of the end frame spin box in the sample editor and shortcut
	 *  description moving the end marker. */
	m_sActionAdjustSampleEndFrame = tr( "Adjust sample and loop end frame" );
	/*: Shortcut description changing the loop count in the sample
	 *  editor. */
	m_sActionSetLoopCount = tr( "Set loop count" );
	/*: Shortcut description changing the loop mode (forward, reverse,
	 *  pingpong) in the sample editor. */
	m_sActionSetLoopMode = tr( "Set loop mode" );
	/*: Shortcut description changing the length in beats Rubber Band
	 *  stretches the sample to in the sample editor. */
	m_sActionSetSampleLength = tr( "Set sample length" );
	/*: Shortcut description changing the pitch Rubber Band shifts the
	 *  sample by in the sample editor. */
	m_sActionSetSamplePitch = tr( "Set sample pitch" );
	/*: Shortcut description changing the Rubber Band crispness in the
	 *  sample editor. */
	m_sActionSetCrispness = tr( "Set crispness" );
	/*: Shortcut description switching between the volume and panorama
	 *  envelope shown in the sample editor. */
	m_sActionToggleEnvelopeType = tr( "Toggle envelope type" );
	/*: Shortcut description playing the unmodified sample in the sample
	 *  editor. */
	m_sPlayOriginalSample = tr( "Play original sample" );
	/*: Shown in the undo history and as tool tip for loading a different sample
	 *  as playback track. */
	m_sActionAddPlaybackTrack = tr( "Load new playback track" );
	/*: Shown in the undo history and as tool tip for deleting the current
	 *  playback track. */
	m_sActionDeletePlaybackTrack = tr( "Delete playback track" );
	/*: Shown in the undo history and as tool tip for editing the current
	 *  instance of the playback track within the sample editor. */
	m_sActionEditPlaybackTrack = tr( "Edit playback track" );

	/*: Tool tip of the button opening the tag dialog of the song editor at
	 *  the column of the cursor. */
	m_sActionEditTag = tr( "Edit tag" );
	/*: Shown in the undo history and as tool tip of the button opening the
	 *  tempo marker dialog of the song editor at the column of the
	 *  cursor. */
	m_sActionEditTempoMarker = tr( "Edit tempo marker" );
	/*: Tool tip of the button in the song editor removing all patterns from
	 *  the song. */
	m_sActionClearPatternSequence = tr( "Clear pattern sequence" );
	/*: Tool tip of the button in the song editor letting pattern mode play
	 *  only the selected pattern. Shown in the undo history as well. */
	m_sSelectedPatternMode = tr( "Selected pattern mode" );
	/*: Tool tip of the button in the song editor letting pattern mode play
	 *  several patterns at once. Shown in the undo history as well. */
	m_sStackedPatternMode = tr( "Stacked pattern mode" );
	/*: Shown in the undo history when locking or unlocking the pattern
	 *  editor in song mode. */
	m_sActionTogglePatternEditorLock = tr( "Toggle pattern editor lock" );
	m_sZoomIn = tr( "Zoom in" );
	m_sZoomOut = tr( "Zoom out" );

	/*: Tool tip of the button in the pattern editor playing notes as they
	 *  are added. */
	m_sHearNewNotes = tr( "Hear new notes" );
	/*: Tool tip of the button in the pattern editor aligning notes recorded
	 *  from keyboard or MIDI to the grid. */
	m_sQuantizeEvents = tr( "Quantize keyboard/midi events to grid" );
	/*: Tool tip of the combo box in the pattern editor setting the
	 *  resolution of the grid. */
	m_sSelectGridResolution = tr( "Select grid resolution" );
	/*: Tool tip of the combo box in the pattern editor choosing the note
	 *  property shown below the notes. */
	m_sSelectNoteProperties = tr( "Select note properties" );
	/*: Tool tip of the spin box in the pattern editor setting the number of
	 *  beats of the pattern, as in the 3 of 3/4. */
	m_sPatternSizeNumerator = tr( "Pattern size numerator" );
	/*: Tool tip of the spin box in the pattern editor setting the length of
	 *  a beat of the pattern, as in the 4 of 3/4. */
	m_sPatternSizeDenominator = tr( "Pattern size denominator" );

	/*: Plays the sample of the instrument of a mixer strip, like a left
	 *  click on its play button. */
	m_sPlaySample = tr( "Play sample" );
	/*: Stops all samples of the instrument of a mixer strip, like a right
	 *  click on its play button. */
	m_sStopAllSamples = tr( "Stop all samples" );
	/*: Tool tip of the button in the mixer showing the peaks of all
	 *  instruments. */
	m_sShowInstrumentPeaks = tr( "Show instrument peaks" );
	/*: Title of the dialog with the settings of the mixer and tool tip of
	 *  the button opening it. */
	m_sMixerSettings = tr( "Mixer Settings" );
	/*: Shortcut expanding / collapsing the current item of the tree shown
	 *  in the library, like a folder or a drumkit. */
	m_sExpandItem = tr( "Expand item" );
	m_sCollapseItem = tr( "Collapse item" );
	/*: Tool tip of the button in the library searching the disk for new
	 *  drumkits, patterns, and songs. */
	m_sRescanSoundLibrary = tr( "Rescan library" );

	m_sErrorNotFound = tr( "File could not be found!" );
	/*: Shorter version of missing file warning. E.g. used as a prefix for the
	 *  song path in the Playlist editor.*/
	m_sErrorNotFoundShort = tr( "File not found" );
	m_sErrorEmptyType = tr( "An instrument type must not be empty!" );
	m_sErrorUniqueTypes = tr( "Instrument types must be unique!" );
	/*: Text of an error dialog shown in the properties dialogs of pattern and
	 * song. Above the text - in a separate line - the invalid path will be
	 * shown. Directly after the text - in the same line and contained in square
	 * brackets - the particular file extension will be appended. */
	m_sErrorInvalidPath =
		tr( "The provided path is invalid! Please ensure you have write access "
			"and use the file extension" );
	/*: Text in warning dialog shown in case a drumkit could not be saved. */
	m_sErrorDrumkitSaved = tr( "Saving of this drumkit failed." );
	/*: Text in warning dialog shown in case a pattern could not be saved. */
	m_sErrorPatternSaved = tr( "Could not save pattern" );
	/*: Text in warning dialog shown in case the line edit associated with the
	 * translatable string m_sNameDialog within a properties dialog has no
	 * content.. */
	m_sErrorEmptyName = tr( "'Name' must not be left empty" );

	/*: Node in the Sound Library corresponding to artifacts installed on
	 * system-level. */
	m_sSoundLibrarySystem = tr( "System" );
	/*: Node in the Sound Library corresponding to artifacts only available in
	 * the current Hydrogen session. */
	m_sSoundLibrarySession = tr( "Session" );
	/*: Node in the Sound Library corresponding to artifacts installed on
	 * user-level. */
	m_sSoundLibraryUser = tr( "User" );
	/*: Status bar readout while the background sound library scan is
	 * running. The percentage is appended (not part of the string) to
	 * keep the placeholder out of the translation. */
	m_sScanningSoundLibrary = tr( "Scanning sound library" );

	/*: Name of note property adjustable in NotePropertiesRuler, using
	 *  humanization in Mixer, or using automation path. */
	m_sNotePropertyVelocity = tr( "Velocity" );
	/*: Name of note property adjustable in NotePropertiesRuler and via input
	 *  capture actions. */
	m_sNotePropertyPan = tr( "Pan" );
	/*: Name of note property adjustable in NotePropertiesRuler. */
	m_sNotePropertyLeadLag = tr( "Lead and Lag" );
	/*: Name of note property adjustable in NotePropertiesRuler. */
	m_sNotePropertyKeyOctave = tr( "Key and Octave" );
	/*: Name of note property adjustable in NotePropertiesRuler. */
	m_sNotePropertyProbability = tr( "Probability" );
	/*: Name of note property adjustable by right click-dragging in
	 * DrumPatternEditor and PianoRollEditor. Also the label of the
	 * embedded plugin UI's info section row showing the current
	 * pattern's length in ticks. */
	m_sNotePropertyLength = tr( "Length" );

	/*: Displayed in a warning message in case the user tries to read
	 * or write data to a file/path Hydrogen can not handle in the
	 * current encoding.*/
	m_sEncodingError = tr( "The provided filename can not be handled by your current encoding" );

	/*: Indicates a menu section in which behavioural customizations can be
	 *  done. */
	m_sSettings = tr( "Settings" );
	/*: Indicates a menu section which affects patterns. Also labels the
	 * pattern tab of the embedded plugin UI as well as its info
	 * section's current pattern row and pattern mode value. */
	m_sPattern = tr( "Pattern" );
	/*: A single song, e.g. as a tab label. Also labels the embedded
	 * plugin UI's info section song name row and song mode value. */
	m_sSong = tr( "Song" );

	/*: Name of an editor of the main window. Also a category in
	 *  Preferences > Shortcuts. */
	m_sPatternEditorName = tr( "Pattern Editor" );
	/*: Name of an editor of the main window. Also a category in
	 *  Preferences > Shortcuts. */
	m_sSongEditorName = tr( "Song Editor" );
	/*: Name of the editor of an instrument's components and their
	 *  layers. Also a category in Preferences > Shortcuts. */
	m_sComponentEditorName = tr( "Component Editor" );
	/*: Name of the editor of an instrument's general parameters. Also a
	 *  category in Preferences > Shortcuts. */
	m_sInstrumentEditorName = tr( "Instrument Editor" );
	/*: Name of the toolbar at the top of the main window holding the
	 *  transport controls. Also a category in Preferences > Shortcuts. */
	m_sMainToolBarName = tr( "Main Toolbar" );
	/*: Descriptive text in the tab to view the sound library at the
	 *  bottom-right part of Hydrogen. Designed to hold 5 characters. Be sure
	 *  to check the corresponding tab bar! Also a category in Preferences >
	 *  Shortcuts. */
	m_sSoundLibraryName = tr( "Library" );
	/*: Name of the dialog editing the sample of an instrument layer. Also a
	 *  category in Preferences > Shortcuts. */
	m_sSampleEditorName = tr( "Sample Editor" );

	/*: Presented as an option to always e.g. perform an action. */
	m_sOptionAlways = tr( "Always" );
	/*: Presented as an option to never e.g. perform an action. */
	m_sOptionNever = tr( "Never" );

	/*: Table header shown in the Online Import dialog for the file
	 *  size column. */
	m_sSizeLabel = tr( "Size" );
	/*: Table header shown in the Online Import dialog for the
	 *  installation status column. */
	m_sStatusLabel = tr( "Status" );
	/*: Status label shown in the Online Import dialog for artifacts
	 *  already installed locally. */
	m_sOnlineInstalledStatus = tr( "Installed" );
	/*: Status label shown in the Online Import dialog for artifacts
	 *  that have been locally modified since installation. */
	m_sOnlineModifiedStatus = tr( "Modified" );
	/*: Status label shown in the Online Import dialog when a newer
	 *  version of an installed artifact is available online. */
	m_sOnlineUpdateStatus = tr( "Update" );
	/*: Placeholder text shown in search input fields. */
	m_sSearchPlaceholder = tr( "Search..." );
	/*: Label for the source repository filter button in the Online
	 *  Import dialog. */
	m_sSourcesLabel = tr( "Sources" );
	/*: Window title of the dialog for managing online import sources. */
	m_sManageSourcesTitle = tr( "Manage Sources" );
	/*: Button label in the sources dialog to check the connectivity
	 *  status of all sources. */
	m_sCheckSourcesButton = tr( "Check All" );
	/*: Title of the warning dialog shown when a source URL is invalid. */
	m_sInvalidUrl = tr( "Invalid URL" );
	/*: Message shown when a source URL is invalid. */
	m_sInvalidUrlMessage = tr( "The entered URL is not valid." );
	/*: Title of the detail panel group box in the Online Import
	 *  dialog. */
	m_sDetailsLabel = tr( "Details" );
	/*: Text displayed on a Close button of a dialog. */
	m_sButtonClose = tr( "Close" );
	/*: Text displayed on a Download button in the Online Import
	 *  dialog. */
	m_sButtonDownload = tr( "Download" );
	/*: Text displayed on the Download button in the Online Import
	 *  dialog when one or more items are selected. %1 is the number
	 *  of selected items. */
	m_sButtonDownloadN = tr( "Download (%1)" );
	/*: Title of the error dialog shown when one or more downloads
	 *  fail in the Online Import dialog. */
	m_sDownloadError = tr( "Download Error" );
	/*: Message shown in the error dialog when one or more downloads
	 *  fail in the Online Import dialog. */
	m_sDownloadFailed = tr( "One or more downloads failed." );
	/*: Label for the format version field in the Online Import
	 *  detail panel. */
	m_sFormatLabel = tr( "Format" );
	/*: Label for the hash value field in the Online Import detail
	 *  panel. */
	m_sHashLabel = tr( "Hash" );
	/*: Label for the instrument count shown in the Online Import
	 *  detail panel for drumkits and patterns. */
	m_sInstrumentsLabel = tr( "Instruments" );
	/*: Label for the component count shown in the Online Import
	 *  detail panel for drumkits. */
	m_sComponentsLabel = tr( "Components" );
	/*: Label for the sample count shown in the Online Import detail
	 *  panel for drumkits. */
	m_sSamplesLabel = tr( "Samples" );
	/*: Label for the description field in the Online Import detail
	 *  panel. */
	m_sDescriptionLabel = tr( "Description" );
	/*: Label for the number of musical notes contained in a pattern,
	 *  shown in the Online Import detail panel. Not to be confused
	 *  with the 'Notes' label for text annotations in property
	 *  dialogs. Also the label of the embedded plugin UI's info
	 *  section row showing the current pattern's note count. */
	m_sNoteCountLabel = tr( "Notes" );

	// Embedded plugin UI (proposal 0006). Texts the GUI vocabulary
	// already covers — the tabs' "General", the "Always"/"Never"/"All"/
	// "Off" options, the mapping table's "Instrument"/"Channel"/"Note"
	// columns and the mixer's "Master"/"Mute"/"Solo"/"Volume"/"Pan"
	// labels — reuse their members above instead of new ones.
	/*: Tab of the embedded plugin UI listing song, pattern and drumkit
	 *  loading as well as the MIDI configuration. */
	m_sMappingTab = tr( "Mapping" );
	/*: Tab of the embedded plugin UI showing per-instrument mixer
	 *  strips. Also a category in Preferences > Shortcuts. */
	m_sMixerTab = tr( "Mixer" );
	m_sLoadSongButton = tr( "Load song" );
	m_sLoadPatternButton = tr( "Load pattern" );
	/*: Button in the embedded plugin UI opening the full graphical
	 *  editor. */
	m_sOpenEditorButton = tr( "Open editor" );
	/*: Label of the line edit holding the path to the editor
	 *  executable in the embedded plugin UI. */
	m_sEditorExecutableLabel = tr( "Editor executable" );
	/*: Title of the file browser for songs in the embedded plugin
	 *  UI. */
	m_sSongFileDialogTitle = tr( "Choose a song file" );
	/*: Title of the file browser for patterns in the embedded plugin
	 *  UI. */
	m_sPatternFileDialogTitle = tr( "Choose a pattern file" );
	/*: Title of the directory browser for drumkits in the embedded
	 *  plugin UI. */
	m_sDrumkitFileDialogTitle = tr( "Choose a drumkit folder" );
	/*: Title of the file browser for the editor executable in the
	 *  embedded plugin UI. */
	m_sEditorFileDialogTitle = tr( "Choose an editor executable" );
	/*: Section header above the MIDI settings in the embedded plugin
	 *  UI. */
	m_sMidiConfigurationHeader = tr( "MIDI configuration" );
	/*: Checkbox in the embedded plugin UI; when checked, hydrogen
	 *  swallows incoming note-off events. */
	m_sIgnoreNoteOffLabel = tr( "Ignore note-off" );
	/*: Label of the MIDI channel carrying action messages in the
	 *  embedded plugin UI. */
	m_sActionChannelLabel = tr( "Action channel" );
	/*: Combo label in the embedded plugin UI controlling whether
	 *  note-off events are forwarded to the output. */
	m_sSendNoteOffLabel = tr( "Send note-off messages" );
	/*: Button applying the MIDI configuration in the embedded plugin
	 *  UI. */
	m_sApplyButton = tr( "Apply" );
	/*: Checkbox deciding whether a loaded pattern replaces the
	 *  pattern's notes or adds to them in the embedded plugin UI. */
	m_sReplaceLabel = tr( "Replace" );
	/*: Option of the note-off combo in the embedded plugin UI;
	 *  note-off events are only sent for notes with a custom note
	 *  length. */
	m_sOptionOnCustomNoteLengths = tr( "On custom note lengths" );
	/*: Section header of the note mapping table in the embedded
	 *  plugin UI. */
	m_sNoteMappingHeader = tr( "Note mapping" );
	/*: Label of the MIDI channel all input notes respond to in the
	 *  embedded plugin UI. */
	m_sGlobalChannelLabel = tr( "Global channel" );
	/*: Checkbox making an instrument follow the global input channel
	 *  in the embedded plugin UI. */
	m_sUseGlobalChannelLabel = tr( "Use global channel" );
	/*: Label of the output bus selector in the embedded plugin UI. */
	m_sBusLabel = tr( "Bus" );
	/*: Button resetting a mixer strip in the embedded plugin UI. */
	m_sResetButton = tr( "Reset" );
	/*: Checkbox limiting the mixer tab of the embedded plugin UI to
	 * the master strip. */
	m_sMasterOnlyLabel = tr( "Master only" );
	/*: Section header of the instrument-to-bus routing in the embedded
	 * plugin UI's mapping view. */
	m_sBusOutputHeader = tr( "Bus Output" );
	/*: Label of the info section's drumkit row in the embedded plugin
	 * UI's landing view — the name of the drumkit of the current song. */
	m_sDrumkitLabel = tr( "Drumkit" );
	/*: Label of the info section's mode row in the embedded plugin UI's
	 * landing view — whether the current song is in song or pattern
	 * mode. */
	m_sModeLabel = tr( "Mode" );
	/*: Label of the info section's row in the embedded plugin UI's
	 * landing view showing the total length of the current song in
	 * columns. */
	m_sColumnsLabel = tr( "Columns" );
	/*: Label of the info section's row in the embedded plugin UI's
	 * landing view showing the column the playback position is
	 * currently in. */
	m_sCurrentColumnLabel = tr( "Current column" );
	/*: Label of the info section's row in the embedded plugin UI's
	 *  landing view showing the names of the patterns currently being
	 *  played. */
	m_sPlayingLabel = tr( "Playing" );
	/*: Section header above the save-behavior settings in the embedded
	 *  plugin UI's landing view. */
	m_sConfigurationHeader = tr( "Configuration" );
	/*: Checkbox in the embedded plugin UI's landing view; when checked,
	 *  the state a host saves contains the drumkit's sample audio, so
	 *  it survives on machines without the drumkit installed. */
	m_sIncludeSamplesInStateLabel = tr( "Include samples in plugin state" );

	/*: File menu action for importing a Standard MIDI File as a new song.
	 *  The character after '&' is the hotkey. */
	m_sMenuActionImportMidi = tr( "Import &MIDI File..." );
	/*: Title of the file chooser, the note mapping dialog, and error
	 *  messages for MIDI import. */
	m_sImportMidiTitle = tr( "Import MIDI File" );
	/*: Name filter for Standard MIDI Files in the file chooser. */
	m_sMidiFileFilter = tr( "MIDI file (*.mid *.midi)" );
	/*: Column header of the MIDI import mapping table showing the MIDI note
	 *  number found in the imported file. */
	m_sMidiNoteHeader = tr( "Note" );
	/*: Column header of the MIDI import mapping table showing the MIDI
	 *  channel of the notes. */
	m_sMidiChannelHeader = tr( "Channel" );
	/*: Column header of the MIDI import mapping table showing how many
	 *  notes of that pitch are in the imported file. */
	m_sMidiCountHeader = tr( "Count" );
	/*: Column header of the MIDI import mapping table holding the combo box
	 *  to assign a drumkit instrument to a MIDI note. */
	m_sMidiInstrumentHeader = tr( "Instrument" );
	/*: Entry of the instrument combo box in the MIDI import dialog that
	 *  discards all notes with the corresponding MIDI pitch. */
	m_sMidiIgnoreInstrument = tr( "Ignore" );
	/*: Label of the spin box in the MIDI import dialog selecting the
	 *  quantization grid for note positions (0 disables quantization). */
	m_sMidiQuantizeLabel = tr( "Quantize (ticks)" );
	/*: Checkbox in the MIDI import dialog enabling detection of bars that
	 *  only differ in note velocity so they share one pattern. */
	m_sMidiSimilarBarsLabel = tr( "Merge similar bars" );
	/*: Label of the spin box in the MIDI import dialog setting the maximum
	 *  velocity difference for two bars to count as similar. */
	m_sMidiVelocityToleranceLabel = tr( "Velocity tolerance" );
	/*: Checkbox in the MIDI import dialog restricting the import to notes
	 *  on a single MIDI channel. */
	m_sMidiDrumChannelOnlyLabel = tr( "Import only drum channel" );
	/*: Error message shown when a MIDI file could not be read; the specific
	 *  reason is appended after a colon. */
	m_sMidiImportError = tr( "Unable to import MIDI file" );
	/*: Warning shown when the selected MIDI file contains no notes. */
	m_sMidiImportEmpty = tr( "The MIDI file contains no notes" );
	/*: Reason for a failed MIDI import: the file has no valid MThd header. */
	m_sMidiImportErrorInvalidHeader = tr( "Invalid MIDI file header" );
	/*: Reason for a failed MIDI import: the file uses an unsupported SMF
	 *  format. */
	m_sMidiImportErrorUnsupportedFormat =
		tr( "Unsupported MIDI file format" );
	/*: Reason for a failed MIDI import: the time division is invalid or
	 *  uses SMPTE ticks. */
	m_sMidiImportErrorInvalidDivision =
		tr( "Unsupported MIDI time division" );
	/*: Reason for a failed MIDI import: a track ends unexpectedly. */
	m_sMidiImportErrorTruncated = tr( "Truncated MIDI track" );
	/*: Reason for a failed MIDI import: a track has no End of Track event. */
	m_sMidiImportErrorMissingEndOfTrack =
		tr( "MIDI track is missing the End of Track event" );
	/*: Reason for a failed MIDI import: an event could not be decoded. */
	m_sMidiImportErrorMalformedEvent = tr( "Malformed MIDI event" );
	/*: Reason for a failed MIDI import: the file could not be read. */
	m_sMidiImportErrorIo = tr( "Could not read MIDI file" );
	/*: Reason for a failed MIDI import: an unknown parse error occurred. */
	m_sMidiImportErrorUnknown = tr( "Unknown MIDI import error" );
}

QString CommonStrings::getMidiImportErrorReason( SMFReader::Error error ) const
{
	switch ( error ) {
	case SMFReader::Error::InvalidHeader:
		return m_sMidiImportErrorInvalidHeader;
	case SMFReader::Error::UnsupportedFormat:
		return m_sMidiImportErrorUnsupportedFormat;
	case SMFReader::Error::InvalidDivision:
		return m_sMidiImportErrorInvalidDivision;
	case SMFReader::Error::TruncatedTrack:
		return m_sMidiImportErrorTruncated;
	case SMFReader::Error::MissingEndOfTrack:
		return m_sMidiImportErrorMissingEndOfTrack;
	case SMFReader::Error::MalformedEvent:
		return m_sMidiImportErrorMalformedEvent;
	case SMFReader::Error::IoError:
		return m_sMidiImportErrorIo;
	default:
		return m_sMidiImportErrorUnknown;
	}
}

QString CommonStrings::getChannelDisplayName( Midi::Channel channel ) const
{
	if ( channel == Midi::ChannelAll ) {
		return m_sAllLabel;
	}
	if ( channel == Midi::ChannelOff || channel == Midi::ChannelInvalid ) {
		return m_sStatusOff;
	}
	return QString::number( static_cast<int>( channel ) );
}

CommonStrings::~CommonStrings(){}

} // namespace H2Core
