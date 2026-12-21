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

#ifndef H2C_PLUGIN_MIDI_DRIVER_H
#define H2C_PLUGIN_MIDI_DRIVER_H

#include <core/IO/MidiBaseDriver.h>
#include <core/Midi/MidiMessage.h>

#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

namespace H2Core {

/**
 * Host-driven MIDI driver used when Hydrogen runs as a plugin (ADR 0013).
 *
 * Real-time MIDI drivers receive events on their own thread and feed them into
 * the base class's async input worker. A plugin instead receives MIDI as part
 * of each process block, each event carrying a sample offset within the block.
 * To keep rendering deterministic the host enqueues those events with
 * enqueueHostEvent() and the engine, at the start of the block, calls
 * dispatchHostEvents() — which runs them synchronously, in sample-offset order,
 * on the process thread so they take effect within the same block.
 *
 * Outgoing MIDI takes the reverse route (ADR 0042): messages are sent
 * synchronously, encoded into #HostOutputEvent, and collected until the plugin
 * hands them to the host at the end of the process block via
 * takeHostOutputEvents(). Only channel messages (notes and control changes)
 * reach the host. MIDI clock and transport messages are dropped as the host
 * owns transport (ADR 0026).
 *
 * \ingroup docCore docMIDI
 */
class PluginMidiDriver : public Object<PluginMidiDriver>, public MidiBaseDriver {
	H2_OBJECT( PluginMidiDriver )
public:
	PluginMidiDriver( Hydrogen* pHydrogen );
	virtual ~PluginMidiDriver();

	// MidiBaseDriver interface
	virtual void open() override;
	virtual void close() override;
	virtual std::vector<QString> getExternalPortList( const PortType& portType )
		override;

	// MidiInput / MidiOutput interface
	virtual bool isInputActive() const override;
	virtual bool isOutputActive() const override;

	/** A MIDI channel message for the host: status byte plus two data bytes,
	 * at a frame offset within the current process block. */
	struct HostOutputEvent {
		int nSampleOffset;
		std::array<uint8_t, 3> data;
	};
	/** Upper bound of outgoing events kept between two process blocks. Further
	 * messages are dropped, so senders outside the process cycle (e.g. GUI
	 * actions while the host does not process) cannot grow the queue. */
	static constexpr size_t nMaxHostOutputEvents = 1024;

	/** Sends @a msg right away instead of handing it to the output worker
	 * thread. Messages created during rendering (e.g. by the #Sampler) carry
	 * frame offsets into the current block and must be handed to the host at
	 * the end of the very same block. */
	virtual void enqueueOutputMessage( const MidiMessage& msg ) override;

	/** Moves the messages sent so far for the block of @a nFrames frames into
	 * @a rEvents, which is cleared first, ordered by sample offset (ties keep
	 * their sending order). Events beyond the block stay queued for the next
	 * one with their offset shifted by @a nFrames, negative offsets are moved
	 * to the start of the block.
	 *
	 * Reserve #nMaxHostOutputEvents in @a rEvents to keep this call free of
	 * allocations on the process thread. */
	void takeHostOutputEvents( uint32_t nFrames,
							   std::vector<HostOutputEvent>& rEvents );
	/** Drop all outgoing events not yet taken by the host. */
	void clearHostOutputEvents();

	/**
	 * Queue a host MIDI event for the current block.
	 * @param msg           The MIDI message.
	 * @param nSampleOffset Offset within the block, in frames (used to order
	 *                      events; sub-block scheduling lands with the
	 *                      host-transport follower, T3.3).
	 */
	void enqueueHostEvent( const MidiMessage& msg, int nSampleOffset = 0 );

	/** Process all queued host events synchronously, in sample-offset order,
	 * then clear the queue. Called at the start of the process block. */
	void dispatchHostEvents();

	/** Drop any queued-but-undispatched host events. */
	void clearHostEvents();

	size_t getHostEventCount() const;

	virtual QString toQString( const QString& sPrefix = "", bool bShort = true )
		const override;

private:
	// MidiOutput interface
	virtual void sendControlChangeMessage( const MidiMessage& msg ) override;
	virtual void sendNoteOffMessage( const MidiMessage& msg ) override;
	virtual void sendNoteOnMessage( const MidiMessage& msg ) override;
	/** Drops MIDI clock and transport messages (ADR 0026). */
	virtual void sendSystemRealTimeMessage( const MidiMessage& msg ) override;

	/** Encodes the channel message @a msg with @a nStatus (upper nibble) and
	 * queues it for the host. */
	void pushHostOutputEvent( const MidiMessage& msg, uint8_t nStatus );

	struct HostEvent {
		int nSampleOffset;
		MidiMessage msg;
	};

	std::vector<HostEvent> m_hostEvents;

	/** Guards #m_hostOutputEvents: messages are sent from the process
	 * thread as well as from others (GUI actions, OSC). */
	std::mutex m_hostOutputMutex;
	std::vector<HostOutputEvent> m_hostOutputEvents;
	bool m_bActive;
};

};

#endif
