/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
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
#include "coremidioutport.h"

#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <CoreMIDI/CoreMIDI.h>

#include "coremidihelpers.h"
#include "translation.h"
#include "midierrors.h"
#include "defer.h"
#include "log.h"

using namespace muse;
using namespace muse::midi;

//#define DEBUG_COREMIDIOUTPORT
#ifdef DEBUG_COREMIDIOUTPORT
#define LOG_MIDI_D LOGD
#define LOG_MIDI_W LOGW
#else
#define LOG_MIDI_D LOGN
#define LOG_MIDI_W LOGN
#endif

struct muse::midi::CoreMidiOutPort::Core {
    MIDIClientRef client = 0;
    MIDIPortRef outputPort = 0;
    MIDIEndpointRef destinationId = 0;
};

CoreMidiOutPort::CoreMidiOutPort()
    : m_core(std::make_unique<Core>())
{
}

CoreMidiOutPort::~CoreMidiOutPort()
{
}

void CoreMidiOutPort::init()
{
    initCore();
}

void CoreMidiOutPort::deinit()
{
    if (isConnected()) {
        disconnect();
    }

    if (m_core->outputPort) {
        MIDIPortDispose(m_core->outputPort);
        m_core->outputPort = 0;
    }

    if (m_core->client) {
        MIDIClientDispose(m_core->client);
        m_core->client = 0;
    }
}

void CoreMidiOutPort::initCore()
{
    OSStatus result;

    static auto onCoreMidiNotificationReceived = [](const MIDINotification* notification, void* refCon) {
        auto self = static_cast<CoreMidiOutPort*>(refCon);
        IF_ASSERT_FAILED(self) {
            return;
        }

        if (!coremidi::shouldRefresh(notification, kMIDIObjectType_Destination)) {
            return;
        }

        if (self->isConnected()) {
            MIDIEndpointRef current = 0;
            if (coremidi::findEndpoint(self->deviceID(), kMIDIObjectType_Destination, current) != noErr
                || current != self->m_core->destinationId) {
                self->disconnect();
                self->m_deviceChanged.notify();
            }
        }
        self->m_availableDevicesChanged.notify();
    };

    result = MIDIClientCreate(CFSTR("MuseScore"), onCoreMidiNotificationReceived, this, &m_core->client);
    if (result != noErr) {
        LOGE() << "CoreMIDI output client creation failed, OSStatus " << result;
        return;
    }

    result = MIDIOutputPortCreate(m_core->client, CFSTR("MuseScore output port"), &m_core->outputPort);
    if (result != noErr) {
        LOGE() << "CoreMIDI output port creation failed, OSStatus " << result;
    }
}

MidiDeviceList CoreMidiOutPort::availableDevices() const
{
    MidiDeviceList ret;

    ret.push_back({ NONE_DEVICE_ID, muse::trc("midi", "No device") });

    const ItemCount count = MIDIGetNumberOfDestinations();
    for (ItemCount index = 0; index < count; ++index) {
        if (auto device = coremidi::deviceForEndpoint(MIDIGetDestination(index))) {
            ret.push_back(std::move(*device));
        }
    }

    return ret;
}

async::Notification CoreMidiOutPort::availableDevicesChanged() const
{
    return m_availableDevicesChanged;
}

Ret CoreMidiOutPort::connect(const MidiDeviceID& deviceID)
{
    DEFER {
        m_deviceChanged.notify();
    };

    if (isConnected()) {
        disconnect();
    }

    if (!deviceID.empty() && deviceID != NONE_DEVICE_ID) {
        if (!m_core->client) {
            return make_ret(Err::MidiFailedConnect, "failed create client");
        }

        if (!m_core->outputPort) {
            return make_ret(Err::MidiFailedConnect, "failed create port");
        }

        MIDIEndpointRef destination = 0;
        const OSStatus result = coremidi::findEndpoint(deviceID, kMIDIObjectType_Destination, destination);
        if (result != noErr) {
            return make_ret(Err::MidiFailedConnect, "CoreMIDI destination lookup OSStatus " + std::to_string(result));
        }
        m_core->destinationId = destination;
    }

    m_deviceID = deviceID;

    if (isConnected()) {
        LOGI() << "CoreMIDI output selected, destination ID " << m_deviceID;
    }

    return Ret(true);
}

void CoreMidiOutPort::disconnect()
{
    if (!isConnected()) {
        return;
    }

    LOGD() << "Disconnected from " << m_deviceID;

    m_core->destinationId = 0;
    m_deviceID.clear();
}

bool CoreMidiOutPort::isConnected() const
{
    return m_core->destinationId && !m_deviceID.empty();
}

std::string CoreMidiOutPort::deviceID() const
{
    return m_deviceID;
}

async::Notification CoreMidiOutPort::deviceChanged() const
{
    return m_deviceChanged;
}

bool CoreMidiOutPort::supportsMIDI20Output() const
{
    if (__builtin_available(macOS 11.0, iOS 14.0, *)) {
        return true;
    }

    return false;
}

Ret CoreMidiOutPort::sendEvent(const Event& e)
{
    if (!isConnected()) {
        return make_ret(Err::MidiNotConnected);
    }

    OSStatus result = noErr;
    MIDITimeStamp timeStamp = mach_absolute_time();

    // Note: there could be three cases: MIDI2+MIDIEventList, MIDI1+MIDIEventList, MIDI1+MIDIPacketList.
    //       But we only maintain 2 code paths and may drop configuration()->useMIDI20Output() and MIDIPacketList later.

    if (supportsMIDI20Output() && configuration()->useMIDI20Output()) {
        if (__builtin_available(macOS 11.0, iOS 14.0, *)) {
            MIDIProtocolID protocolId = kMIDIProtocol_2_0;

            ByteCount wordCount = e.midi20WordCount();
            if (wordCount == 0) {
                LOG_MIDI_W() << "Failed to send message for event: " << e.to_string();
                return make_ret(Err::MidiSendError, "failed send message. unknown word count");
            }
            LOG_MIDI_D() << "Sending MIDIEventList event: " << e.to_string();

            MIDIEventList eventList;
            MIDIEventPacket* packet = MIDIEventListInit(&eventList, protocolId);

            MIDIEventListAdd(&eventList, sizeof(eventList), packet, timeStamp, wordCount, e.midi20Words());

            result = MIDISendEventList(m_core->outputPort, m_core->destinationId, &eventList);
        } else {
            __builtin_unreachable();
        }
    } else {
        const std::vector<Event> events = e.toMIDI10();

        if (events.empty()) {
            return make_ret(Err::MidiSendError, "midi 1.0 messages list was empty");
        }

        MIDIPacketList packetList;
        // packetList has one packet of 256 bytes by default, which is more than enough for one midi 2.0 event.
        MIDIPacket* packet = MIDIPacketListInit(&packetList);
        ByteCount packetListSize = sizeof(packetList);
        Byte bytesPackage[4];

        for (const Event& event : events) {
            int length = event.toMidi10Bytes(bytesPackage);
            assert(length <= 3);
            if (length == 0) {
                LOG_MIDI_W() << "Failed Sending MIDIPacketList event: " << event.to_string();
            } else {
                LOG_MIDI_D() << "Sending MIDIPacketList event: " << event.to_string();
                packet = MIDIPacketListAdd(&packetList, packetListSize, packet, timeStamp, length, bytesPackage);
            }
        }

        result = MIDISend(m_core->outputPort, m_core->destinationId, &packetList);
    }

    if (result != noErr) {
        LOGE() << "midi send error: " << result;
        return make_ret(Err::MidiSendError, "failed send message. Core error: " + std::to_string(result));
    }

    return Ret(true);
}
