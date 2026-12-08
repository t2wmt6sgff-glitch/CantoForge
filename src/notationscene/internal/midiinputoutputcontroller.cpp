/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "midiinputoutputcontroller.h"

#include <algorithm>

#include "midi/miditypes.h"

#include "log.h"

using namespace mu::notation;
using namespace muse;
using namespace muse::midi;

#ifdef MUE_IOS_MIDI_DIAGNOSTICS
static bool isNoteEvent(const Event& event)
{
    return (event.messageType() == Event::MessageType::ChannelVoice10 || event.isChannelVoice20())
           && (event.opcode() == Event::Opcode::NoteOn || event.opcode() == Event::Opcode::NoteOff);
}
#endif

void MidiInputOutputController::init()
{
    if (!midiConfiguration()->midiPortIsAvalaible()) {
        return;
    }

    midiInPort()->availableDevicesChanged().onNotify(this, [this]() {
        checkInputConnection();
    });

    midiConfiguration()->midiInputDeviceIdChanged().onNotify(this, [this]() {
        checkInputConnection();
    });

    configuration()->isMidiInputEnabledChanged().onNotify(this, [this]() {
        const bool enabled = configuration()->isMidiInputEnabled();
        LOGI() << "MIDI note input enabled: " << enabled;
        if (enabled) {
            checkInputConnection();
        }
    });

    midiOutPort()->availableDevicesChanged().onNotify(this, [this]() {
        checkOutputConnection();
    });

    midiConfiguration()->midiOutputDeviceIdChanged().onNotify(this, [this]() {
        MidiDeviceID deviceId = midiConfiguration()->midiOutputDeviceId();
        Ret ret = midiOutPort()->connect(deviceId);
        if (!ret) {
            LOGW() << "failed connect to output device, deviceID: " << deviceId << ", err: " << ret.text();
        }
    });

    midiInPort()->eventReceived().onReceive(this, [this](const muse::midi::tick_t tick, const muse::midi::Event& event) {
        const bool enabled = configuration()->isMidiInputEnabled();
#ifdef MUE_IOS_MIDI_DIAGNOSTICS
        if (isNoteEvent(event)) {
            LOGI() << "CoreMIDI note received: " << event.to_string() << ", tick " << tick << ", enabled " << enabled;
        }
#endif
        if (enabled) {
            onMidiEventReceived(tick, event);
        }
    });

    LOGI() << "MIDI note input enabled at startup: " << configuration()->isMidiInputEnabled();
    checkInputConnection();
    checkOutputConnection();
}

void MidiInputOutputController::checkInputConnection()
{
    const MidiDeviceID preferred = midiConfiguration()->midiInputDeviceId();
    const MidiDeviceList devices = midiInPort()->availableDevices();
#ifdef MUE_IOS_MIDI_DIAGNOSTICS
    if (devices.size() == 1) {
        LOGI() << "CoreMIDI input scan found no sources";
    }
    for (const MidiDevice& device : devices) {
        if (device.id != NONE_DEVICE_ID) {
            LOGI() << "CoreMIDI input source: " << device.id << " " << device.name;
        }
    }
    LOGI() << "MIDI input selection: " << (preferred.empty() ? "automatic" : preferred)
           << ", current " << midiInPort()->deviceID();
#endif

    MidiDeviceID selected = preferred;
    if (preferred.empty()) {
        const MidiDeviceID current = midiInPort()->deviceID();
        if (midiInPort()->isConnected() && std::any_of(devices.begin(), devices.end(), [&current](const MidiDevice& device) {
            return device.id == current;
        })) {
            return;
        }

        selected = firstAvailableDeviceId(devices);
    } else if (preferred != NONE_DEVICE_ID && std::none_of(devices.begin(), devices.end(), [&preferred](const MidiDevice& device) {
        return device.id == preferred;
    })) {
        // Keep the configured ID so a returning device can be reconnected.
        selected.clear();
    }

    if (selected == midiInPort()->deviceID() && (midiInPort()->isConnected() || selected.empty() || selected == NONE_DEVICE_ID)) {
        return;
    }

    const Ret ret = midiInPort()->connect(selected);
    if (!ret) {
        LOGW() << "MIDI input connection failed, source ID " << selected << ", " << ret.text();
    }
}

void MidiInputOutputController::checkOutputConnection()
{
    checkConnection(midiConfiguration()->midiOutputDeviceId(),
                    midiOutPort()->deviceID(),
                    midiOutPort()->availableDevices(),
                    [this](const muse::midi::MidiDeviceID& deviceId) {
        return midiOutPort()->connect(deviceId);
    });
}

void MidiInputOutputController::checkConnection(const muse::midi::MidiDeviceID& preferredDeviceId,
                                                const muse::midi::MidiDeviceID& currentDeviceId,
                                                const muse::midi::MidiDeviceList& availableDevices,
                                                const std::function<Ret(const muse::midi::MidiDeviceID&)>& connectCallback)
{
    auto containsDevice = [](const MidiDeviceList& devices, const MidiDeviceID& deviceId) {
        for (const MidiDevice& device : devices) {
            if (device.id == deviceId) {
                return true;
            }
        }

        return false;
    };

    if (!preferredDeviceId.empty() && preferredDeviceId != currentDeviceId && containsDevice(availableDevices, preferredDeviceId)) {
        Ret ret = connectCallback(preferredDeviceId);
        if (!ret) {
            LOGW() << "failed connect to device, deviceID: " << preferredDeviceId << ", err: " << ret.text();
        }

        return;
    }

    if (containsDevice(availableDevices, currentDeviceId)) {
        return;
    }

    MidiDeviceID deviceId = firstAvailableDeviceId(availableDevices);
    if (deviceId.empty()) {
        deviceId = NONE_DEVICE_ID;
    }

    Ret ret = connectCallback(deviceId);
    if (!ret) {
        LOGW() << "failed connect to device, deviceID: " << deviceId << ", err: " << ret.text();
    }
}

void MidiInputOutputController::onMidiEventReceived(const muse::midi::tick_t tick, const muse::midi::Event& event)
{
    UNUSED(tick)

    Ret ret = midiRemote()->process(event);
    if (check_ret(ret, Ret::Code::Undefined)) {
        //! NOTE Event not command, pass further
        // pass
    } else if (!ret) {
        LOGE() << "failed midi remote process, err: " << ret.toString();
        // pass
    } else {
#ifdef MUE_IOS_MIDI_DIAGNOSTICS
        if (isNoteEvent(event)) {
            LOGI() << "MIDI note handled by a remote-control mapping";
        }
#endif
        return;
    }

    auto notation = globalContext()->currentNotation();
#ifdef MUE_IOS_MIDI_DIAGNOSTICS
    if (isNoteEvent(event)) {
        LOGI() << (notation ? "MIDI note forwarded to notation" : "MIDI note dropped: no score open");
    }
#endif
    if (notation) {
        notation->midiInput()->onMidiEventReceived(event);
    }
}

muse::midi::MidiDeviceID MidiInputOutputController::firstAvailableDeviceId(const muse::midi::MidiDeviceList& devices) const
{
    for (const muse::midi::MidiDevice& device : devices) {
        if (device.id == muse::midi::NONE_DEVICE_ID) {
            continue;
        }

        return device.id;
    }

    return muse::midi::MidiDeviceID();
}
