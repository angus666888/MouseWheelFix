// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mwf/ScrollDescriptorParser.hpp"
#include <string.h>

namespace mwf {

namespace {

struct HidGlobalState {
    uint32_t usagePage = 0;
    int32_t logicalMin = 0;
    int32_t logicalMax = 0;
    uint32_t reportSize = 0;
    uint32_t reportCount = 0;
    uint32_t reportId = 0;
};

static uint32_t readUnsignedLE(const uint8_t* p, uint8_t size) {
    uint32_t v = 0;
    for (uint8_t i = 0; i < size; ++i) {
        v |= static_cast<uint32_t>(p[i]) << (i * 8u);
    }
    return v;
}

static int32_t readSignedLE(const uint8_t* p, uint8_t size) {
    if (size == 0) return 0;
    uint32_t u = readUnsignedLE(p, size);
    const uint32_t bits = static_cast<uint32_t>(size) * 8u;
    if (bits < 32u && (u & (1u << (bits - 1u)))) {
        u |= (~0u << bits);
    }
    return static_cast<int32_t>(u);
}

static int32_t readSignedBits(const uint8_t* buf, size_t bufLen, uint16_t bitOffset, uint8_t bitSize) {
    uint32_t raw = 0;
    for (uint8_t b = 0; b < bitSize; ++b) {
        const size_t pos = static_cast<size_t>(bitOffset) + b;
        const size_t byteIdx = pos >> 3u;
        const uint8_t bitIdx = static_cast<uint8_t>(pos & 7u);
        if (byteIdx < bufLen && ((buf[byteIdx] >> bitIdx) & 1u)) {
            raw |= (1u << b);
        }
    }
    if (bitSize < 32u && (raw & (1u << (bitSize - 1u)))) {
        raw |= (~0u << bitSize);
    }
    return static_cast<int32_t>(raw);
}

static void writeSignedBits(uint8_t* buf, size_t bufLen, uint16_t bitOffset, uint8_t bitSize, int32_t val) {
    const uint32_t u = static_cast<uint32_t>(val);
    for (uint8_t b = 0; b < bitSize; ++b) {
        const size_t pos = static_cast<size_t>(bitOffset) + b;
        const size_t byteIdx = pos >> 3u;
        const uint8_t bitIdx = static_cast<uint8_t>(pos & 7u);
        if (byteIdx >= bufLen) break;
        if ((u >> b) & 1u) {
            buf[byteIdx] |= static_cast<uint8_t>(1u << bitIdx);
        } else {
            buf[byteIdx] &= static_cast<uint8_t>(~(1u << bitIdx));
        }
    }
}

static bool asciiCaseInsensitiveEq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

}  // namespace

bool ScrollDescriptorParser::parse(const uint8_t* desc, size_t len, ScrollReportMap& outMap) {
    outMap = ScrollReportMap{};
    if (!desc || len == 0) return false;

    static constexpr size_t kMaxStack = 8;
    static constexpr size_t kMaxLocalUsages = 32;

    HidGlobalState global{};
    HidGlobalState stack[kMaxStack];
    size_t sp = 0;

    uint32_t localUsages[kMaxLocalUsages] = {0};
    size_t localUsageCount = 0;
    uint32_t usageMin = 0;
    uint32_t usageMax = 0;
    bool hasUsageMinMax = false;

    uint16_t bitCursorByReport[256];
    memset(bitCursorByReport, 0, sizeof(bitCursorByReport));

    size_t idx = 0;
    while (idx < len) {
        const uint8_t prefix = desc[idx++];
        if (prefix == 0xFEu) {
            // Long item: [0xFE][len][tag][data...]
            if (idx + 2 > len) return false;
            const uint8_t dataLen = desc[idx];
            idx += 2u + dataLen;
            continue;
        }

        uint8_t sizeCode = prefix & 0x03u;
        uint8_t dataSize = (sizeCode == 3u) ? 4u : sizeCode;
        uint8_t type = (prefix >> 2) & 0x03u;
        uint8_t tag  = (prefix >> 4) & 0x0Fu;

        if (idx + dataSize > len) return false;
        const uint8_t* data = desc + idx;
        idx += dataSize;

        if (type == 1u) {
            // Global item
            switch (tag) {
                case 0x0u: global.usagePage = readUnsignedLE(data, dataSize); break;
                case 0x1u: global.logicalMin = readSignedLE(data, dataSize); break;
                case 0x2u: global.logicalMax = readSignedLE(data, dataSize); break;
                case 0x7u: global.reportSize = readUnsignedLE(data, dataSize); break;
                case 0x8u:
                    global.reportId = readUnsignedLE(data, dataSize) & 0xFFu;
                    outMap.usesReportId = true;
                    break;
                case 0x9u: global.reportCount = readUnsignedLE(data, dataSize); break;
                case 0xAu:
                    if (sp < kMaxStack) stack[sp++] = global;
                    break;
                case 0xBu:
                    if (sp > 0) global = stack[--sp];
                    break;
                default: break;
            }
        } else if (type == 2u) {
            // Local item
            switch (tag) {
                case 0x0u: {
                    uint32_t u = readUnsignedLE(data, dataSize);
                    if (dataSize <= 2u && (u >> 16) == 0) {
                        u = (global.usagePage << 16) | (u & 0xFFFFu);
                    }
                    if (localUsageCount < kMaxLocalUsages) {
                        localUsages[localUsageCount++] = u;
                    }
                    break;
                }
                case 0x1u: {
                    uint32_t u = readUnsignedLE(data, dataSize);
                    if (dataSize <= 2u && (u >> 16) == 0) {
                        u = (global.usagePage << 16) | (u & 0xFFFFu);
                    }
                    usageMin = u;
                    hasUsageMinMax = true;
                    break;
                }
                case 0x2u: {
                    uint32_t u = readUnsignedLE(data, dataSize);
                    if (dataSize <= 2u && (u >> 16) == 0) {
                        u = (global.usagePage << 16) | (u & 0xFFFFu);
                    }
                    usageMax = u;
                    hasUsageMinMax = true;
                    break;
                }
                default: break;
            }
        } else if (type == 0u) {
            // Main item
            if (tag == 0x8u) {
                // Input item
                const uint32_t flags = readUnsignedLE(data, dataSize);
                const bool isConstant = (flags & 0x01u) != 0;
                const bool isVariable = (flags & 0x02u) != 0;
                const uint8_t rid = static_cast<uint8_t>(global.reportId & 0xFFu);
                uint16_t& cursor = bitCursorByReport[rid];

                if (!isConstant && isVariable && global.reportSize > 0 && global.reportSize <= 32u) {
                    for (uint32_t c = 0; c < global.reportCount; ++c) {
                        uint32_t fullUsage = 0;
                        if (localUsageCount > 0) {
                            fullUsage = (c < localUsageCount)
                                            ? localUsages[c]
                                            : localUsages[localUsageCount - 1u];
                        } else if (hasUsageMinMax && usageMin <= usageMax) {
                            fullUsage = usageMin + c;
                        }

                        const uint16_t up = static_cast<uint16_t>((fullUsage >> 16) & 0xFFFFu);
                        const uint16_t u  = static_cast<uint16_t>(fullUsage & 0xFFFFu);
                        const bool isWheel = (up == 0x0001u && u == 0x0038u);
                        const bool isPan   = (up == 0x000Cu && u == 0x0238u);

                        if ((isWheel || isPan) && outMap.fieldCount < ScrollReportMap::kMaxFields) {
                            ScrollField f{};
                            f.reportId   = rid;
                            f.axis       = isWheel ? ScrollAxis::Vertical : ScrollAxis::Horizontal;
                            f.bitOffset  = static_cast<uint16_t>(cursor + c * global.reportSize);
                            f.bitSize    = static_cast<uint8_t>(global.reportSize);
                            f.logicalMin = global.logicalMin;
                            f.logicalMax = global.logicalMax;
                            outMap.fields[outMap.fieldCount++] = f;
                            if (isWheel) outMap.hasVertical = true;
                            else outMap.hasHorizontal = true;
                        }
                    }
                }
                cursor = static_cast<uint16_t>(cursor + global.reportCount * global.reportSize);
            }
            // Clear local state at every Main item (Input/Output/Feature/Collection/EndCollection)
            localUsageCount = 0;
            usageMin = 0;
            usageMax = 0;
            hasUsageMinMax = false;
        }
    }

    return outMap.hasAnyScroll();
}

size_t ScrollReportInverter::invertReport(const ScrollReportMap& map,
                                          uint8_t* reportBytes,
                                          size_t reportLen,
                                          bool invertVertical,
                                          bool invertHorizontal) {
    if (!reportBytes || reportLen == 0 || !map.hasAnyScroll()) return 0;
    if (!invertVertical && !invertHorizontal) return 0;

    uint8_t pktReportId = 0;
    uint8_t* payload = reportBytes;
    size_t payloadLen = reportLen;
    if (map.usesReportId) {
        pktReportId = reportBytes[0];
        payload = reportBytes + 1;
        payloadLen = reportLen - 1u;
    }

    size_t inverted = 0;
    for (size_t i = 0; i < map.fieldCount; ++i) {
        const ScrollField& f = map.fields[i];
        if (map.usesReportId && f.reportId != pktReportId) continue;
        if (f.axis == ScrollAxis::Vertical && !invertVertical) continue;
        if (f.axis == ScrollAxis::Horizontal && !invertHorizontal) continue;
        if (f.bitSize == 0 || f.bitSize > 32u) continue;
        const size_t endByte = (static_cast<size_t>(f.bitOffset) + f.bitSize + 7u) >> 3u;
        if (endByte > payloadLen) continue;

        const int32_t val = readSignedBits(payload, payloadLen, f.bitOffset, f.bitSize);
        if (val == 0) continue;

        int64_t neg = -static_cast<int64_t>(val);
        // Clamp to field's signed range (e.g. -128 -> +127 for 8-bit) to prevent two's-complement wrap
        const int64_t typeMax = (f.bitSize == 32u)
                                    ? 0x7FFFFFFFLL
                                    : ((1LL << (f.bitSize - 1u)) - 1LL);
        const int64_t typeMin = (f.bitSize == 32u)
                                    ? (-0x7FFFFFFFLL - 1LL)
                                    : -(1LL << (f.bitSize - 1u));
        if (neg > typeMax) neg = typeMax;
        if (neg < typeMin) neg = typeMin;

        writeSignedBits(payload, payloadLen, f.bitOffset, f.bitSize, static_cast<int32_t>(neg));
        ++inverted;
    }
    return inverted;
}

TransportKind DeviceMatchPolicy::classifyTransport(const char* transport, bool isBuiltInTrackpad) {
    if (isBuiltInTrackpad) return TransportKind::InternalTrackpad;
    if (!transport || transport[0] == '\0') return TransportKind::Other;
    if (asciiCaseInsensitiveEq(transport, "USB")) return TransportKind::Usb;
    auto startsWithCI = [](const char* s, const char* prefix) -> bool {
        if (!s || !prefix) return false;
        while (*prefix) {
            char cs = (*s >= 'A' && *s <= 'Z') ? static_cast<char>(*s + 32) : *s;
            char cp = (*prefix >= 'A' && *prefix <= 'Z') ? static_cast<char>(*prefix + 32) : *prefix;
            if (cs != cp) return false;
            ++s;
            ++prefix;
        }
        return true;
    };
    if (startsWithCI(transport, "Bluetooth")) {
        return TransportKind::Bluetooth;
    }
    if (asciiCaseInsensitiveEq(transport, "I2C") ||
        asciiCaseInsensitiveEq(transport, "SPI") ||
        asciiCaseInsensitiveEq(transport, "ADB")) {
        return TransportKind::InternalTrackpad;
    }
    return TransportKind::Other;
}

bool DeviceMatchPolicy::shouldAttach(TransportKind kind,
                                     bool hasScrollFields,
                                     const DeviceFilterConfig& cfg,
                                     bool bluetoothExplicitlyListed) {
    if (!cfg.enabled || !hasScrollFields) return false;
    switch (kind) {
        case TransportKind::Usb:
            return cfg.invertUsb;
        case TransportKind::Bluetooth:
            return cfg.invertBluetoothAll || bluetoothExplicitlyListed;
        case TransportKind::InternalTrackpad:
        case TransportKind::Other:
        default:
            return false;
    }
}

}  // namespace mwf
