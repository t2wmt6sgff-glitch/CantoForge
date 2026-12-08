/*
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <charconv>
#include <cstddef>
#include <optional>

#include <CoreMIDI/CoreMIDI.h>

#include "log.h"
#include "miditypes.h"

namespace muse::midi::coremidi {
inline bool shouldRefresh(const MIDINotification* notification, MIDIObjectType endpointType)
{
    if (!notification || notification->messageSize < sizeof(MIDINotification)) {
        LOGW() << "CoreMIDI notification header is incomplete";
        return false;
    }

    switch (notification->messageID) {
    case kMIDIMsgSetupChanged:
        return true;
    case kMIDIMsgObjectAdded:
    case kMIDIMsgObjectRemoved: {
        constexpr size_t required = offsetof(MIDIObjectAddRemoveNotification, childType) + sizeof(MIDIObjectType);
        if (notification->messageSize < required) {
            LOGD() << "CoreMIDI topology notice has no complete endpoint type, size " << notification->messageSize
                   << ", need " << required << ". Refreshing endpoints.";
            return true;
        }

        const auto* change = reinterpret_cast<const MIDIObjectAddRemoveNotification*>(notification);
        // External objects carry an additional type flag.
        return (change->childType & ~kMIDIObjectType_ExternalMask) == endpointType;
    }
    case kMIDIMsgPropertyChanged: {
        constexpr size_t required = offsetof(MIDIObjectPropertyChangeNotification, propertyName) + sizeof(CFStringRef);
        if (notification->messageSize < required) {
            LOGD() << "CoreMIDI property notice is short, size " << notification->messageSize
                   << ", need " << required << ". Refreshing endpoints.";
            return true;
        }

        const auto* change = reinterpret_cast<const MIDIObjectPropertyChangeNotification*>(notification);
        const auto type = change->objectType & ~kMIDIObjectType_ExternalMask;
        if (type != kMIDIObjectType_Device && type != kMIDIObjectType_Entity && type != endpointType) {
            return false;
        }
        return !change->propertyName || CFEqual(change->propertyName, kMIDIPropertyOffline)
               || CFEqual(change->propertyName, kMIDIPropertyDisplayName) || CFEqual(change->propertyName, kMIDIPropertyName);
    }
    case kMIDIMsgIOError: {
        if (notification->messageSize >= sizeof(MIDIIOErrorNotification)) {
            const auto* error = reinterpret_cast<const MIDIIOErrorNotification*>(notification);
            LOGW() << "CoreMIDI I/O error " << error->errorCode;
        } else {
            LOGW() << "CoreMIDI reported an incomplete I/O error";
        }
        return true;
    }
    default:
        return false;
    }
}

inline bool isOnline(MIDIEndpointRef endpoint)
{
    SInt32 offline = 0;
    return endpoint && (MIDIObjectGetIntegerProperty(endpoint, kMIDIPropertyOffline, &offline) != noErr || !offline);
}

inline std::optional<MidiDevice> deviceForEndpoint(MIDIEndpointRef endpoint)
{
    if (!isOnline(endpoint)) {
        return std::nullopt;
    }

    SInt32 id = 0;
    const OSStatus idResult = MIDIObjectGetIntegerProperty(endpoint, kMIDIPropertyUniqueID, &id);
    if (idResult != noErr) {
        LOGW() << "CoreMIDI endpoint unique ID unavailable, OSStatus " << idResult;
        return std::nullopt;
    }

    MidiDevice device { std::to_string(id), std::to_string(id) };
    CFStringRef name = nullptr;
    if (MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &name) == noErr && name) {
        const CFIndex size = CFStringGetMaximumSizeForEncoding(CFStringGetLength(name), kCFStringEncodingUTF8);
        if (size >= 0) {
            std::string utf8(static_cast<size_t>(size) + 1, '\0');
            if (CFStringGetCString(name, utf8.data(), utf8.size(), kCFStringEncodingUTF8)) {
                device.name = utf8.c_str();
            }
        }
        CFRelease(name);
    }
    return device;
}

inline OSStatus findEndpoint(const MidiDeviceID& id, MIDIObjectType endpointType, MIDIEndpointRef& endpoint)
{
    SInt32 uniqueId = 0;
    const auto [end, error] = std::from_chars(id.data(), id.data() + id.size(), uniqueId);
    if (error != std::errc{} || end != id.data() + id.size()) {
        return kMIDIUnknownEndpoint;
    }

    MIDIObjectType type;
    const OSStatus result = MIDIObjectFindByUniqueID(uniqueId, &endpoint, &type);
    if (result != noErr) {
        return result;
    }
    return (type & ~kMIDIObjectType_ExternalMask) == endpointType && isOnline(endpoint) ? noErr : kMIDIUnknownEndpoint;
}
}
