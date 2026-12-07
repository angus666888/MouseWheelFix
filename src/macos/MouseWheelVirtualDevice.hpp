// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MWF_MACOS_VIRTUAL_DEVICE_HPP
#define MWF_MACOS_VIRTUAL_DEVICE_HPP

#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/hid/IOHIDInterface.h>

class MouseWheelVirtualDevice : public IOHIDDevice {
    OSDeclareDefaultStructors(MouseWheelVirtualDevice);

public:
    bool initWithUpstream(IOHIDInterface* iface, IOHIDDevice* parentDev, OSData* reportDesc);
    bool handleStart(IOService* provider) override;
    bool willTerminate(IOService* provider, IOOptionBits options) override;
    bool didTerminate(IOService* provider, IOOptionBits options, bool* defer) override;
    void handleStop(IOService* provider) override;
    void free() override;

    IOReturn newReportDescriptor(IOMemoryDescriptor** descriptor) const override;
    IOReturn getReport(IOMemoryDescriptor* report, IOHIDReportType reportType, IOOptionBits options) override;
    IOReturn setReport(IOMemoryDescriptor* report, IOHIDReportType reportType, IOOptionBits options) override;

    OSString* newTransportString() const override;
    OSString* newManufacturerString() const override;
    OSString* newProductString() const override;
    OSString* newSerialNumberString() const override;
    OSNumber* newVendorIDNumber() const override;
    OSNumber* newProductIDNumber() const override;
    OSNumber* newVersionNumber() const override;
    OSNumber* newLocationIDNumber() const override;
    OSNumber* newCountryCodeNumber() const override;
    OSNumber* newPrimaryUsagePageNumber() const override;
    OSNumber* newPrimaryUsageNumber() const override;

    void detachUpstream();
    void forwardInputReport(IOMemoryDescriptor* report, IOHIDReportType reportType, IOOptionBits options);

private:
    // ABI safety padding: newer macOS IOHIDFamily versions (e.g. macOS 15/26) have a larger
    // IOHIDDevice instance layout than MacKernelSDK headers. Keeping 512 bytes of untouched
    // leading padding ensures our ivars never overlap IOHIDDevice's internal _reserved fields.
    uint8_t abiPad_[512];

    IOHIDInterface* upstreamIface_ = nullptr;
    IOHIDDevice* upstreamDev_ = nullptr;
    OSData* reportDesc_ = nullptr;
    OSString* transport_ = nullptr;
    OSString* manufacturer_ = nullptr;
    OSString* product_ = nullptr;
    OSString* serial_ = nullptr;
    uint32_t vendorId_ = 0;
    uint32_t productId_ = 0;
    uint32_t versionNum_ = 0;
    uint32_t locationId_ = 0;
    uint32_t countryCode_ = 0;
    uint32_t primaryUsagePage_ = 1;
    uint32_t primaryUsage_ = 2;
};

#endif  // MWF_MACOS_VIRTUAL_DEVICE_HPP
