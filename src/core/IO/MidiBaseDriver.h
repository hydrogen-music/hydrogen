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

#ifndef H2C_MIDI_BASE_DRIVER_H
#define H2C_MIDI_BASE_DRIVER_H

#include <core/IO/MidiInput.h>
#include <core/IO/MidiOutput.h>
#include <core/Midi/MidiMessage.h>

#include <QString>
#include <QtCore/QMutex>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <thread>
#include <vector>

namespace H2Core {

/** \ingroup docCore docMIDI */
class MidiBaseDriver : public Object<MidiBaseDriver>,
					   public virtual MidiInput,
					   public virtual MidiOutput {
	H2_OBJECT( MidiBaseDriver )

   public:
	enum class PortType { Input, Output };
	static QString portTypeToQString( const PortType& portType );

	static constexpr int nBacklogSize = 200;
	static constexpr int nAllNotesOffThresholdInSeconds = 15;

	/** @param pHydrogen Owning Hydrogen instance (ADR 0015), forwarded to the
	 * MidiInput/MidiOutput virtual bases. */
	MidiBaseDriver( Hydrogen* pHydrogen );
	virtual ~MidiBaseDriver();

	/** Owning Hydrogen instance (ADR 0015). Public accessor for the static C
	 * callbacks and free-function threads that reach the driver via a void*
	 * instance pointer and so cannot use the protected MidiInput::m_pHydrogen
	 * directly. */
	Hydrogen* getHydrogen() const { return MidiInput::m_pHydrogen; }

	virtual void close() = 0;
	virtual std::vector<QString> getExternalPortList( const PortType& portType
	) = 0;
	virtual void open() = 0;

	void clearHandledInput();
	void clearHandledOutput();

	void enqueueInputMessage( const MidiMessage& msg );
	/** Hands @a msg to the output worker thread, which sends it. Drivers
	 * that have to deliver messages within the current process cycle send
	 * them synchronously instead. */
	virtual void enqueueOutputMessage( const MidiMessage& msg );

	std::vector<std::shared_ptr<MidiInput::HandledInput> > getHandledInputs();
	std::vector<std::shared_ptr<MidiOutput::HandledOutput> > getHandledOutputs(
	);

	/** Sends Note-Off messages for all Note-On messages send during the last
	 * #nAllNotesOffThresholdInSeconds seconds allowed by a "All Notes Off"
	 * Channel Mode message.*/
	void sendAllNotesOff();

	/** In an ideal MIDI device the audio engine would be driven by either
	 * an internal or external clock providing the next tick on predefined
	 * rate/tempo. But in Hydrogen we do not process tick by tick in the
	 * audio engine but act on a buffer of frames (which can be converted
	 * into ticks) the audio driver provided us for the current process
	 * cycle. These buffers are a lot bigger than the resolution of a MIDI
	 * clock thus #H2Core::AudioEngine can not itself trigger those
	 * messages.
	 *
	 * Instead, we use a timer sending them at a predefined rate (which we
	 * have to change every time a new tempo is encountered). That is far
	 * from ideal as it easily allows for clock drifts. But hopefully it is
	 * enough to be useful.
	 *
	 * For now Hydrogen does not support continuous tempo changes but tempo
	 * is either changed on user interaction or when entering a new column.
	 * Either event occur much more rarely then MIDI Clock ticks. Thus, we
	 * went for a lock-free sending routine in order to save resources and
	 * require for restarting the routine in case the tempo/interval does
	 * change. This can be done by consecutive calls for this method with
	 * different @a fBpm values. */
	void startMidiClockStream( float fBpm );
	void stopMidiClockStream();

	/** Blocks the invoking thread till the next MIDI clock tick was sent by
	 * Hydrogen. */
	void waitForNextMidiClockTick();

	/** Timer slack the MIDI clock thread runs with, see
	 * TimeHelper::minimizeTimerSlack(). std::nullopt while no clock thread
	 * is running or on platforms without a per-thread timer slack. */
	std::optional<std::chrono::nanoseconds> getMidiClockTimerSlack() const;

	virtual QString toQString( const QString& sPrefix = "", bool bShort = true )
		const override
	{
		return "";
	}

   protected:
	/** Handle one input message synchronously on the calling thread, running
	 * the full input pipeline (note/CC/program handling, handled-input backlog,
	 * MidiInput event). The async drivers feed their worker thread instead; the
	 * host-driven PluginMidiDriver has no worker and dispatches its host events
	 * through here so they take effect within the current process block. */
	std::shared_ptr<MidiInput::HandledInput> handleInputMessageSync(
		const MidiMessage& msg ) {
		return handleMessage( msg );
	}
	/** Send one output message synchronously on the calling thread, including
	 * the handled-output backlog and MidiOutput event. The output counterpart
	 * of handleInputMessageSync(): the host-driven PluginMidiDriver must hand
	 * messages created during rendering to the host within the same block. */
	std::shared_ptr<MidiOutput::HandledOutput> sendOutputMessageSync(
		const MidiMessage& msg ) {
		return sendMessage( msg );
	}

   private:
	/** The Core thread running the #AudioEngine and the MIDI drivers does
	 * fill both #m_handledInputs and #m_handledOutputs. It is accessed,
	 * however, by a different thread running the GUI.
	 *
	 * To avoid race conditions, we wrap all summary handlers in shared_ptr
	 * and do not return the actual deques holding the latest value, but a
	 * snapshot taken at the time the getter method was called.
	 *
	 * @{ */
	QMutex m_handledInputsMutex;
	QMutex m_handledOutputMutex;

	std::deque<std::shared_ptr<MidiInput::HandledInput> > m_handledInputs;
	std::deque<std::shared_ptr<MidiOutput::HandledOutput> > m_handledOutputs;
	/** #} */

	static void midiClockStream( void* pInstance );

	/** Shared data for the clock thread
	 * @{ */
	std::condition_variable m_midiClockCV;
	std::mutex m_midiClockMutex;
	bool m_bSendClockTick;
	bool m_bNotifyOnNextTick;
	std::chrono::duration<float> m_interval;
	std::chrono::duration<float> m_intervalCompensation;
	long m_nAverageIntervalNs;
	TimePoint m_lastTick;
	long long m_nTickCount;
	/** Timer slack of the clock thread in nanoseconds. Negative while no
	 * clock thread is running or if not supported by the platform. */
	std::atomic<long long> m_nClockTimerSlackNs;
	/** @} */

	std::shared_ptr<std::thread> m_pClockThread;

	/** These shared members are used to provide a separate worker thread for
	 * incoming MIDI messages. This is done in order to keep the MIDI driver as
	 * responsive as possible - since on Note-On events
	 * #Hydrogen::addRealtimeNote() is called, which locks the audio engine.
	 * Otherwise MIDI clock signals interwoved with other messages would yield
	 * poor results.
	 *
	 * @{ */
	std::shared_ptr<MidiInput::HandledInput> handleMessage(
		const MidiMessage& msg
	) override;
	static void inputMessageHandler( void* pInstance );
	std::shared_ptr<std::thread> m_pInputMessageHandler;
	std::condition_variable m_inputMessageHandlerCV;
	std::mutex m_inputMessageHandlerMutex;
	std::queue<MidiMessage> m_inputMessageQueue;
	bool m_bInputActive;
	/** @} */

	/** These shared members are used to provide a separate worker thread for
	 * outgoing MIDI messages. This is done in order to keep the audio engine as
	 * responsive as possible. Otherwise we might get worse latency or X-runs on
	 * larger amounts of MIDI messages sent..
	 *
	 * @{ */
	std::shared_ptr<MidiOutput::HandledOutput> sendMessage(
		const MidiMessage& msg
	) override;
	static void outputMessageHandler( void* pInstance );
	std::shared_ptr<std::thread> m_pOutputMessageHandler;
	std::condition_variable m_outputMessageHandlerCV;
	std::mutex m_outputMessageHandlerMutex;
	std::queue<MidiMessage> m_outputMessageQueue;
	bool m_bOutputActive;
	/** @} */
};

inline void MidiBaseDriver::clearHandledInput()
{
	QMutexLocker mx( &m_handledInputsMutex );
	m_handledInputs.clear();
}
inline void MidiBaseDriver::clearHandledOutput()
{
	QMutexLocker mx( &m_handledOutputMutex );
	m_handledOutputs.clear();
}

};	// namespace H2Core

#endif
