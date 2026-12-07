// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later
// Clean-room USB HID 1.11 scroll-field locator & bit-exact report inverter.

#ifndef MWF_SCROLL_DESCRIPTOR_PARSER_HPP
#define MWF_SCROLL_DESCRIPTOR_PARSER_HPP

#include <stddef.h>
#include <stdint.h>

namespace mwf {

enum class ScrollAxis : uint8_t {
    Vertical = 0,   // Generic Desktop (0x01) : Wheel (0x38)
    Horizontal = 1, // Consumer (0x0C)        : AC Pan (0x0238)
};

struct ScrollField {
    uint8_t reportId = 0;      // 0 if descriptor has no Report IDs
    ScrollAxis axis = ScrollAxis::Vertical;
    uint16_t bitOffset = 0;    // Bit offset from start of report payload (after Report ID if usesReportId)
    uint8_t bitSize = 0;       // 1..32
    int32_t logicalMin = -127;
    int32_t logicalMax = 127;
};

struct ScrollReportMap {
    static constexpr size_t kMaxFields = 16;

    bool usesReportId = false;
    bool hasVertical = false;
    bool hasHorizontal = false;
    size_t fieldCount = 0;
    ScrollField fields[kMaxFields];

    bool hasAnyScroll() const { return fieldCount > 0; }
};

class ScrollDescriptorParser {
public:
    static bool parse(const uint8_t* desc, size_t len, ScrollReportMap& outMap);
};

class ScrollReportInverter {
public:
    // Modifies reportBytes in-place (Report ID byte at index 0 when map.usesReportId is true).
    // Returns number of scroll fields inverted.
    static size_t invertReport(const ScrollReportMap& map,
                               uint8_t* reportBytes,
                               size_t reportLen,
                               bool invertVertical,
                               bool invertHorizontal);
};

enum class TransportKind : uint8_t {
    Other = 0,
    Usb = 1,
    Bluetooth = 2,
    InternalTrackpad = 3,
};

struct DeviceFilterConfig {
    bool invertUsb = true;
    bool invertBluetoothAll = false;
    bool invertVertical = true;
    bool invertHorizontal = true;
    bool enabled = true;
};

class DeviceMatchPolicy {
public:
    static TransportKind classifyTransport(const char* transport,
                                           bool isBuiltInTrackpad);
    static bool shouldAttach(TransportKind kind,
                             bool hasScrollFields,
                             const DeviceFilterConfig& cfg,
                             bool bluetoothExplicitlyListed);
};

}  // namespace mwf

#endif  // MWF_SCROLL_DESCRIPTOR_PARSER_HPP
