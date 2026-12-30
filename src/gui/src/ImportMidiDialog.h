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
 * along with this program. If not, see https://www.gnu.org/licenses/
 *
 */

#ifndef H2C_IMPORT_MIDI_DIALOG_H
#define H2C_IMPORT_MIDI_DIALOG_H

#include <memory>
#include <vector>

#include "ui_ImportMidiDialog_UI.h"
#include <core/Midi/MidiImport.h>
#include <core/Object.h>

namespace H2Core {
class Drumkit;
}

/** Dialog showing the MIDI notes found in a file along with import options.
 *
 * Each distinct (channel, note) pair gets a row with a combo box to pick the
 * target drumkit instrument or discard that pitch. Auto-populated from
 * MidiImport::defaultNoteToInstrument(). */
class ImportMidiDialog : public QDialog,
						 public Ui_ImportMidiDialog_UI,
						 public H2Core::Object<ImportMidiDialog> {
	H2_OBJECT( ImportMidiDialog )
	Q_OBJECT

   public:
	explicit ImportMidiDialog(
		const QByteArray& smfData,
		std::shared_ptr<H2Core::Drumkit> pDrumkit,
		QWidget* pParent );

	H2Core::MidiImportOptions getOptions() const;

   private:
	std::shared_ptr<H2Core::Drumkit> m_pDrumkit;
	std::vector<H2Core::MidiNoteUsage> m_usages;
	std::vector<QComboBox*> m_pCombos;
};

#endif
