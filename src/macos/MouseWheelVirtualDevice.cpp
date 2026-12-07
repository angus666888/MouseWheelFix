// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MouseWheelVirtualDevice.hpp"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/hid/IOHIDKeys.h>

#define super IOHIDDevice
OSDefineMetaClassAndStructors(MouseWheelVirtualDevice, IOHIDDevice);

static OSString* copyStringProp(IORegistryEntry* a, IORegistryEntry* b, const char* key) {
    IORegistryEntry* srcs[2] = {a, b};
    for (int i = 0; i < 2; ++i) {
        IORegistryEntry* src = srcs[i];
        if (!src) continue;
        if (OSObject* obj = src->copyProperty(key)) {
            if (OSString* s = OSDynamicCast(OSString, obj)) {
                return s;  // already retained by copyProperty
            }
            obj->release();
        }
    }
    return nullptr;
}

static uint32_t readUintProp(IORegistryEntry* a, IORegistryEntry* b, const char* key, uint32_t fallback) {
    IORegistryEntry* srcs[2] = {a, b};
    for (int i = 0; i < 2; ++i) {
        IORegistryEntry* src = srcs[i];
        if (!src) continue;
        if (OSObject* obj = src->copyProperty(key)) {
            uint32_t val = fallback;
            bool ok = false;
            if (OSNumber* n = OSDynamicCast(OSNumber, obj)) {
                val = n->unsigned32BitValue();
                ok = true;
            }
            obj->release();
            if (ok) return val;
        }
    }
    return fallback;
}

bool MouseWheelVirtualDevice::initWithUpstream(IOHIDInterface* iface, IOHIDDevice* parentDev, OSData* reportDesc) {
    if (!iface || !reportDesc) return false;
    if (!super::init(nullptr)) return false;

    upstreamIface_ = iface;
    upstreamDev_ = parentDev;
    reportDesc_ = reportDesc;
    reportDesc_->retain();

    transport_    = copyStringProp(iface, parentDev, kIOHIDTransportKey);
    manufacturer_ = copyStringProp(iface, parentDev, kIOHIDManufacturerKey);
    product_      = copyStringProp(iface, parentDev, kIOHIDProductKey);
    serial_       = copyStringProp(iface, parentDev, kIOHIDSerialNumberKey);

    vendorId_         = readUintProp(iface, parentDev, kIOHIDVendorIDKey, 0);
    productId_        = readUintProp(iface, parentDev, kIOHIDProductIDKey, 0);
    versionNum_       = readUintProp(iface, parentDev, kIOHIDVersionNumberKey, 0);
    locationId_       = readUintProp(iface, parentDev, kIOHIDLocationIDKey, 0);
    countryCode_      = readUintProp(iface, parentDev, kIOHIDCountryCodeKey, 0);
    primaryUsagePage_ = readUintProp(iface, parentDev, kIOHIDPrimaryUsagePageKey, 1);
    primaryUsage_     = readUintProp(iface, parentDev, kIOHIDPrimaryUsageKey, 2);

    return true;
}

bool MouseWheelVirtualDevice::handleStart(IOService* provider) {
    if (!super::handleStart(provider)) return false;
    // Marker so MouseWheelFix::probe() skips our own child IOHIDInterface
    setProperty("MouseWheelFixVirtual", kOSBooleanTrue);
    return true;
}

void MouseWheelVirtualDevice::detachUpstream() {
    upstreamIface_ = nullptr;
    upstreamDev_ = nullptr;
}

bool MouseWheelVirtualDevice::willTerminate(IOService* provider, IOOptionBits options) {
    detachUpstream();
    return IOService::willTerminate(provider, options);
}

bool MouseWheelVirtualDevice::didTerminate(IOService* provider, IOOptionBits options, bool* defer) {
    detachUpstream();
    return IOService::didTerminate(provider, options, defer);
}

void MouseWheelVirtualDevice::handleStop(IOService* provider) {
    upstreamIface_ = nullptr;
    upstreamDev_ = nullptr;
    super::handleStop(provider);
}

void MouseWheelVirtualDevice::free() {
    if (reportDesc_) { reportDesc_->release(); reportDesc_ = nullptr; }
    if (transport_) { transport_->release(); transport_ = nullptr; }
    if (manufacturer_) { manufacturer_->release(); manufacturer_ = nullptr; }
    if (product_) { product_->release(); product_ = nullptr; }
    if (serial_) { serial_->release(); serial_ = nullptr; }
    upstreamIface_ = nullptr;
    upstreamDev_ = nullptr;
    super::free();
}

IOReturn MouseWheelVirtualDevice::newReportDescriptor(IOMemoryDescriptor** descriptor) const {
    if (!descriptor || !reportDesc_) return kIOReturnBadArgument;
    IOBufferMemoryDescriptor* buf = IOBufferMemoryDescriptor::withBytes(
        reportDesc_->getBytesNoCopy(), reportDesc_->getLength(), kIODirectionNone);
    if (!buf) return kIOReturnNoMemory;
    *descriptor = buf;
    return kIOReturnSuccess;
}

IOReturn MouseWheelVirtualDevice::getReport(IOMemoryDescriptor* report, IOHIDReportType reportType, IOOptionBits options) {
    IOHIDInterface* iface = upstreamIface_;
    if (!iface) return kIOReturnNotReady;
    const UInt32 reportId = static_cast<UInt32>(options & 0xFFu);
    return iface->getReport(report, reportType, reportId, options);
}

IOReturn MouseWheelVirtualDevice::setReport(IOMemoryDescriptor* report, IOHIDReportType reportType, IOOptionBits options) {
    IOHIDInterface* iface = upstreamIface_;
    if (!iface) return kIOReturnNotReady;
    const UInt32 reportId = static_cast<UInt32>(options & 0xFFu);
    return iface->setReport(report, reportType, reportId, options);
}

OSString* MouseWheelVirtualDevice::newTransportString() const {
    return transport_ ? OSString::withString(transport_) : OSString::withCString("USB");
}
OSString* MouseWheelVirtualDevice::newManufacturerString() const {
    return manufacturer_ ? OSString::withString(manufacturer_) : nullptr;
}
OSString* MouseWheelVirtualDevice::newProductString() const {
    return product_ ? OSString::withString(product_) : nullptr;
}
OSString* MouseWheelVirtualDevice::newSerialNumberString() const {
    return serial_ ? OSString::withString(serial_) : nullptr;
}
OSNumber* MouseWheelVirtualDevice::newVendorIDNumber() const {
    return OSNumber::withNumber(vendorId_, 32);
}
OSNumber* MouseWheelVirtualDevice::newProductIDNumber() const {
    return OSNumber::withNumber(productId_, 32);
}
OSNumber* MouseWheelVirtualDevice::newVersionNumber() const {
    return OSNumber::withNumber(versionNum_, 32);
}
OSNumber* MouseWheelVirtualDevice::newLocationIDNumber() const {
    return OSNumber::withNumber(locationId_, 32);
}
OSNumber* MouseWheelVirtualDevice::newCountryCodeNumber() const {
    return OSNumber::withNumber(countryCode_, 32);
}
OSNumber* MouseWheelVirtualDevice::newPrimaryUsagePageNumber() const {
    return OSNumber::withNumber(primaryUsagePage_, 16);
}
OSNumber* MouseWheelVirtualDevice::newPrimaryUsageNumber() const {
    return OSNumber::withNumber(primaryUsage_, 16);
}

void MouseWheelVirtualDevice::forwardInputReport(IOMemoryDescriptor* report,
                                                 IOHIDReportType reportType,
                                                 IOOptionBits options) {
    if (!report) return;
    (void)handleReport(report, reportType, options);
}
