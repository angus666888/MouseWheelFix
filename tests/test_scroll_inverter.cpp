// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mwf/ScrollDescriptorParser.hpp"
#include <stdio.h>
#include <string.h>

using namespace mwf;

static int g_passed = 0;
static int g_failed = 0;

#define ASSERT_TRUE(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failed; \
            return; \
        } \
    } while (0)

#define ASSERT_EQ(a, b) \
    do { \
        if ((a) != (b)) { \
            fprintf(stderr, "  [FAIL] %s:%d: %s (%lld) != %s (%lld)\n", __FILE__, __LINE__, \
                    #a, static_cast<long long>(a), #b, static_cast<long long>(b)); \
            ++g_failed; \
            return; \
        } \
    } while (0)

#define RUN_TEST(fn) \
    do { \
        int before = g_failed; \
        fn(); \
        if (g_failed == before) { \
            printf("  [PASS] %s\n", #fn); \
            ++g_passed; \
        } \
    } while (0)

// 1. Standard 3-button + X/Y + 8-bit Wheel USB mouse (no Report ID)
static const uint8_t kStdUsbMouseDesc[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x05, 0x09,        //     Usage Page (Buttons)
    0x19, 0x01,        //     Usage Min (1)
    0x29, 0x03,        //     Usage Max (3)
    0x15, 0x00,        //     Logical Min (0)
    0x25, 0x01,        //     Logical Max (1)
    0x95, 0x03,        //     Report Count (3)
    0x75, 0x01,        //     Report Size (1)
    0x81, 0x02,        //     Input (Data,Var,Abs)
    0x95, 0x01,        //     Report Count (1)
    0x75, 0x05,        //     Report Size (5)
    0x81, 0x01,        //     Input (Const)
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x09, 0x38,        //     Usage (Wheel)
    0x15, 0x81,        //     Logical Min (-127)
    0x25, 0x7F,        //     Logical Max (127)
    0x75, 0x08,        //     Report Size (8)
    0x95, 0x03,        //     Report Count (3)
    0x81, 0x06,        //     Input (Data,Var,Rel)
    0xC0,              //   End Collection
    0xC0               // End Collection
};

// 2. Multi-Report-ID Bluetooth/2.4G mouse (16-bit X/Y, 16-bit Wheel, 8-bit AC Pan on Report ID 2)
static const uint8_t kBtHighResMouseDesc[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x02,        //   Report ID (2)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x05, 0x09,        //     Usage Page (Buttons)
    0x19, 0x01,        //     Usage Min (1)
    0x29, 0x08,        //     Usage Max (8)
    0x15, 0x00,        //     Logical Min (0)
    0x25, 0x01,        //     Logical Max (1)
    0x95, 0x08,        //     Report Count (8)
    0x75, 0x01,        //     Report Size (1)
    0x81, 0x02,        //     Input (Data,Var,Abs) -> 8 bits
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x16, 0x01, 0x80,  //     Logical Min (-32767)
    0x26, 0xFF, 0x7F,  //     Logical Max (32767)
    0x75, 0x10,        //     Report Size (16)
    0x95, 0x02,        //     Report Count (2)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x81, 0x06,        //     Input (Data,Var,Rel) -> 32 bits
    0x09, 0x38,        //     Usage (Wheel)
    0x95, 0x01,        //     Report Count (1)
    0x81, 0x06,        //     Input (Data,Var,Rel) -> 16 bits at bitOffset 40
    0x05, 0x0C,        //     Usage Page (Consumer)
    0x0A, 0x38, 0x02,  //     Usage (AC Pan)
    0x15, 0x81,        //     Logical Min (-127)
    0x25, 0x7F,        //     Logical Max (127)
    0x75, 0x08,        //     Report Size (8)
    0x95, 0x01,        //     Report Count (1)
    0x81, 0x06,        //     Input (Data,Var,Rel) -> 8 bits at bitOffset 56
    0xC0,              //   End Collection
    0xC0               // End Collection
};

static void test_standard_usb_mouse_vertical_invert() {
    ScrollReportMap map;
    ASSERT_TRUE(ScrollDescriptorParser::parse(kStdUsbMouseDesc, sizeof(kStdUsbMouseDesc), map));
    ASSERT_TRUE(!map.usesReportId);
    ASSERT_TRUE(map.hasVertical);
    ASSERT_TRUE(!map.hasHorizontal);
    ASSERT_EQ(map.fieldCount, 1u);
    ASSERT_EQ(map.fields[0].bitOffset, 24u);
    ASSERT_EQ(map.fields[0].bitSize, 8u);

    // [btn=1, dx=10, dy=-5 (0xFB), wheel=-3 (0xFD)]
    uint8_t pkt[4] = {0x01, 10, 0xFB, 0xFD};
    size_t changed = ScrollReportInverter::invertReport(map, pkt, sizeof(pkt), true, true);
    ASSERT_EQ(changed, 1u);
    ASSERT_EQ(pkt[0], 0x01);
    ASSERT_EQ(pkt[1], 10);
    ASSERT_EQ(pkt[2], 0xFB);
    ASSERT_EQ(static_cast<int8_t>(pkt[3]), 3);

    // Clamp -128 -> +127 (never wrap back to -128)
    uint8_t minPkt[4] = {0x00, 0, 0, 0x80};
    ASSERT_EQ(ScrollReportInverter::invertReport(map, minPkt, sizeof(minPkt), true, true), 1u);
    ASSERT_EQ(static_cast<int8_t>(minPkt[3]), 127);

    // Zero wheel stays untouched
    uint8_t zeroPkt[4] = {0x02, 5, 6, 0};
    ASSERT_EQ(ScrollReportInverter::invertReport(map, zeroPkt, sizeof(zeroPkt), true, true), 0u);
    ASSERT_EQ(zeroPkt[3], 0);
}

static void test_bt_highres_independent_axes_and_report_id() {
    ScrollReportMap map;
    ASSERT_TRUE(ScrollDescriptorParser::parse(kBtHighResMouseDesc, sizeof(kBtHighResMouseDesc), map));
    ASSERT_TRUE(map.usesReportId);
    ASSERT_TRUE(map.hasVertical);
    ASSERT_TRUE(map.hasHorizontal);
    ASSERT_EQ(map.fieldCount, 2u);
    ASSERT_EQ(map.fields[0].reportId, 2u);
    ASSERT_EQ(map.fields[0].bitOffset, 40u);
    ASSERT_EQ(map.fields[0].bitSize, 16u);
    ASSERT_EQ(map.fields[1].reportId, 2u);
    ASSERT_EQ(map.fields[1].bitOffset, 56u);
    ASSERT_EQ(map.fields[1].bitSize, 8u);

    // Report ID 2: [rid=2, btn=0x01, dx=0x0100(256), dy=0xFFFE(-2), wheel=-120(0xFF88), pan=+4]
    uint8_t pkt[9] = {0x02, 0x01, 0x00, 0x01, 0xFE, 0xFF, 0x88, 0xFF, 0x04};

    // Independent Vertical only (Horizontal left alone)
    ASSERT_EQ(ScrollReportInverter::invertReport(map, pkt, sizeof(pkt), true, false), 1u);
    int16_t wheel = static_cast<int16_t>(pkt[6] | (pkt[7] << 8));
    ASSERT_EQ(wheel, 120);
    ASSERT_EQ(static_cast<int8_t>(pkt[8]), 4);
    // Buttons & XY untouched
    ASSERT_EQ(pkt[1], 0x01);
    ASSERT_EQ(pkt[2], 0x00);
    ASSERT_EQ(pkt[3], 0x01);
    ASSERT_EQ(pkt[4], 0xFE);
    ASSERT_EQ(pkt[5], 0xFF);

    // Independent Horizontal only
    ASSERT_EQ(ScrollReportInverter::invertReport(map, pkt, sizeof(pkt), false, true), 1u);
    wheel = static_cast<int16_t>(pkt[6] | (pkt[7] << 8));
    ASSERT_EQ(wheel, 120);
    ASSERT_EQ(static_cast<int8_t>(pkt[8]), -4);

    // Unrelated Report ID (e.g. battery/vendor report ID 5) is ignored
    uint8_t otherRid[9] = {0x05, 0x01, 0x00, 0x01, 0xFE, 0xFF, 0x88, 0xFF, 0x04};
    ASSERT_EQ(ScrollReportInverter::invertReport(map, otherRid, sizeof(otherRid), true, true), 0u);
    ASSERT_EQ(otherRid[6], 0x88);
    ASSERT_EQ(otherRid[8], 0x04);
}

static void test_device_match_policy_usb_bt_trackpad() {
    DeviceFilterConfig cfg;
    cfg.invertUsb = true;
    cfg.invertBluetoothAll = false;

    const auto usb = DeviceMatchPolicy::classifyTransport("USB", false);
    const auto bt  = DeviceMatchPolicy::classifyTransport("Bluetooth Low Energy", false);
    const auto i2c = DeviceMatchPolicy::classifyTransport("I2C", false);
    const auto tp  = DeviceMatchPolicy::classifyTransport("USB", true);

    ASSERT_TRUE(DeviceMatchPolicy::shouldAttach(usb, true, cfg, false));
    ASSERT_TRUE(!DeviceMatchPolicy::shouldAttach(usb, false, cfg, false));  // no wheel -> skip
    ASSERT_TRUE(!DeviceMatchPolicy::shouldAttach(bt, true, cfg, false));   // BT not listed -> skip
    ASSERT_TRUE(DeviceMatchPolicy::shouldAttach(bt, true, cfg, true));     // BT listed -> attach!
    ASSERT_TRUE(!DeviceMatchPolicy::shouldAttach(i2c, true, cfg, true));   // internal I2C -> never
    ASSERT_TRUE(!DeviceMatchPolicy::shouldAttach(tp, true, cfg, true));    // trackpad -> never

    cfg.invertBluetoothAll = true;
    ASSERT_TRUE(DeviceMatchPolicy::shouldAttach(bt, true, cfg, false));
}

int main() {
    RUN_TEST(test_standard_usb_mouse_vertical_invert);
    RUN_TEST(test_bt_highres_independent_axes_and_report_id);
    RUN_TEST(test_device_match_policy_usb_bt_trackpad);
    printf("== MouseWheelFix Tests: %d passed, %d failed ==\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
