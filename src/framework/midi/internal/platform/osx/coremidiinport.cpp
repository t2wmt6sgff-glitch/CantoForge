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
#include "coremidiinport.h"

#include <CoreFoundation/CoreFoundation.h>
#include <TargetConditionals.h>
#include <CoreMIDI/CoreMIDI.h>

#include "coremidihelpers.h"
#include "translation.h"
#include "midierrors.h"
#include "defer.h"
#include "log.h"

using namespace muse;
using namespace muse::midi;

//#define DEBUG_COREMIDIINPORT
#ifdef DEBUG_COREMIDIINPORT
#define LOG_MIDI_D LOGD
#define LOG_MIDI_W LOGW
#else
#define LOG_MIDI_D LOGN
#define LOG_MIDI_W LOGN
#endif

struct muse::midi::CoreMidiInPort::Core {
    MIDIClientRef client = 0;
    MIDIPortRef inputPort = 0;
    MIDIEndpointRef sourceId = 0;
};

CoreMidiInPort::CoreMidiInPort()
    : m_core(std::make_unique<Core>())
{
}

CoreMidiInPort::~CoreMidiInPort()
{
}

void CoreMidiInPort::init()
{
    initCore();
}

void CoreMidiInPort::deinit()
{
    if (isConnected()) {
        disconnect();
    }

    if (m_core->inputPort) {
        MIDIPortDispose(m_core->inputPort);
        m_core->inputPort = 0;
    }

    if (m_core->client) {
        MIDIClientDispose(m_core->client);
        m_core->client = 0;
    }
}

MidiDeviceList CoreMidiInPort::availableDevices() const
{
    MidiDeviceList ret;

    ret.push_back({ NONE_DEVICE_ID, muse::trc("midi", "No device") });

    const ItemCount count = MIDIGetNumberOfSources();
    for (ItemCount index = 0; index < count; ++index) {
        if (auto device = coremidi::deviceForEndpoint(MIDIGetSource(index))) {
            ret.push_back(std::move(*device));
        }
    }

    return ret;
}

async::Notification CoreMidiInPort::availableDevicesChanged() const
{
    return m_availableDevicesChanged;
}

void CoreMidiInPort::initCore()
{
    OSStatus result;

    static auto onCoreMidiNotificationReceived = [](const MIDINotification* notification, void* refCon) {
        auto self = static_cast<CoreMidiInPort*>(refCon);
        IF_ASSERT_FAILED(self) {
            return;
        }

        if (!coremidi::shouldRefresh(notification, kMIDIObjectType_Source)) {
            return;
        }

        if (self->isConnected()) {
            MIDIEndpointRef current = 0;
            if (coremidi::findEndpoint(self->deviceID(), kMIDIObjectType_Source, current) != noErr
                || current != self->m_core->sourceId) {
                self->disconnect();
                self->m_deviceChanged.notify();
            }
        }
        self->m_availableDevicesChanged.notify();
    };

    result = MIDIClientCreate(CFSTR("MuseScore"), onCoreMidiNotificationReceived, this, &m_core->client);
    IF_ASSERT_FAILED(result == noErr) {
        LOGE() << "CoreMIDI input client creation failed, OSStatus " << result;
        return;
    }

    CFStringRef portName = CFSTR("MuseScore MIDI input port");
    if (__builtin_available(macOS 11.0, iOS 14.0, *)) {
        MIDIReceiveBlock receiveBlock = ^ (const MIDIEventList* eventList, void* /*srcConnRefCon*/) {
            const MIDIEventPacket* packet = eventList->packet;
            for (UInt32 index = 0; index < eventList->numPackets; index++) {
                LOG_MIDI_D() << "Receiving MIDIEventPacket with " << packet->wordCount << " words";
                // Handle packet
                uint32_t pos = 0;
                while (pos < packet->wordCount) {
                    uint32_t messageType = packet->words[pos] >> 28;
                    size_t messageWordCount = Event::wordCountForMessageType(static_cast<Event::MessageType>(messageType));

                    if (messageWordCount == 0 || messageWordCount > packet->wordCount - pos) {
                        LOG_MIDI_W() << "Incomplete CoreMIDI UMP message";
                        break;
                    }

                    Event e = Event::fromMidi20Words(&packet->words[pos], messageWordCount);
                    if (e.messageType() == Event::MessageType::ChannelVoice10
                        && e.opcode() == Event::Opcode::NoteOn && e.velocity7() == 0) {
                        e.setOpcode(Event::Opcode::NoteOff);
                    }
                    if (e) {
                        LOG_MIDI_D() << "Received midi message: " << e.to_string();
                        m_eventReceived.send((tick_t)packet->timeStamp, e);
                    }
                    pos += messageWordCount;
                }
                packet = MIDIEventPacketNext(packet);
            }
        };

        // The iPad editor uses MIDI 1.0 note semantics. CoreMIDI translates
        // incoming MIDI 2.0 channel messages to MIDI 1.0 UMP for this port.
#if TARGET_OS_IOS
        constexpr MIDIProtocolID protocol = kMIDIProtocol_1_0;
#else
        constexpr MIDIProtocolID protocol = kMIDIProtocol_2_0;
#endif
        result = MIDIInputPortCreateWithProtocol(m_core->client, portName, protocol, &m_core->inputPort, receiveBlock);
    } else {
        MIDIReadBlock readBlock = ^ (const MIDIPacketList* packetList, void* /*srcConnRefCon*/)
        {
            const MIDIPacket* packet = packetList->packet;
            for (UInt32 index = 0; index < packetList->numPackets; index++) {
                auto len = packet->length;
                int pos = 0;
                const Byte* pointer = static_cast<const Byte*>(&(packet->data[0]));
                while (pos < len) {
                    Byte status = pointer[pos] >> 4;
                    if (status < 8 || status >= 15) {
                        LOG_MIDI_W() << "Unhandled status byte: " << status;
                        return;
                    }
                    Event::Opcode opcode = static_cast<Event::Opcode>(status);
                    size_t msgLen = Event::midi10ByteCountForOpcode(opcode);
                    if (msgLen == 0 || msgLen > static_cast<size_t>(len - pos)) {
                        LOG_MIDI_W() << "Unhandled opcode:" << status;
                        return;
                    }
                    Event e = Event::fromMidi10Bytes(pointer + pos, msgLen);
                    LOG_MIDI_D() << "Received midi 1.0 message: " << e.to_string();
                    e = e.toMIDI20();
                    if (e) {
                        LOG_MIDI_D() << "Converted to midi 2.0 midi message: " << e.to_string();
                        m_eventReceived.send((tick_t)packet->timeStamp, e);
                    }
                    pos += msgLen;
                }
                packet = MIDIPacketNext(packet);
            }
        };

        result = MIDIInputPortCreateWithBlock(m_core->client, portName, &m_core->inputPort, readBlock);
    }

    IF_ASSERT_FAILED(result == noErr) {
        LOGE() << "CoreMIDI input port creation failed, OSStatus " << result;
    }
}

Ret CoreMidiInPort::connect(const MidiDeviceID& deviceID)
{
    DEFER {
        m_deviceChanged.notify();
    };

    if (isConnected()) {
        disconnect();
    }

    if (deviceID.empty() || deviceID == NONE_DEVICE_ID) {
        m_deviceID = deviceID;
        return muse::make_ok();
    }

    if (!m_core->inputPort) {
        return make_ret(Err::MidiFailedConnect, "CoreMIDI input port unavailable");
    }

    MIDIEndpointRef source = 0;
    OSStatus result = coremidi::findEndpoint(deviceID, kMIDIObjectType_Source, source);
    if (result != noErr) {
        return make_ret(Err::MidiFailedConnect, "CoreMIDI source lookup OSStatus " + std::to_string(result));
    }

    result = MIDIPortConnectSource(m_core->inputPort, source, nullptr);
    if (result != noErr) {
        return make_ret(Err::MidiFailedConnect, "MIDIPortConnectSource OSStatus " + std::to_string(result));
    }

    m_core->sourceId = source;
    m_deviceID = deviceID;
    LOGI() << "CoreMIDI input connected, source ID " << m_deviceID;
    return muse::make_ok();
}

void CoreMidiInPort::disconnect()
{
    if (!isConnected()) {
        return;
    }

    const OSStatus result = MIDIPortDisconnectSource(m_core->inputPort, m_core->sourceId);
    if (result != noErr && result != kMIDINoConnection && result != kMIDIUnknownEndpoint) {
        LOGW() << "MIDIPortDisconnectSource OSStatus " << result;
    }
    LOGI() << "CoreMIDI input disconnected, source ID " << m_deviceID;

    m_core->sourceId = 0;
    m_deviceID.clear();
}

bool CoreMidiInPort::isConnected() const
{
    return m_core->sourceId && !m_deviceID.empty();
}

MidiDeviceID CoreMidiInPort::deviceID() const
{
    return m_deviceID;
}

async::Notification CoreMidiInPort::deviceChanged() const
{
    return m_deviceChanged;
}

async::Channel<tick_t, Event> CoreMidiInPort::eventReceived() const
{
    return m_eventReceived;
}
