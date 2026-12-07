// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MouseWheelFix.hpp"
#include "MouseWheelVirtualDevice.hpp"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <pexpert/pexpert.h>

#define super IOService
OSDefineMetaClassAndStructors(MouseWheelFix, IOService);

static OSData* copyReportDescriptorData(IOHIDDevice* dev) {
    if (!dev) return nullptr;
    IOMemoryDescriptor* rdMem = nullptr;
    if (dev->newReportDescriptor(&rdMem) == kIOReturnSuccess && rdMem) {
        const IOByteCount len = rdMem->getLength();
        OSData* out = nullptr;
        if (len > 0 && len <= 4096) {
            uint8_t* tmp = static_cast<uint8_t*>(IOMalloc(len));
            if (tmp) {
                if (rdMem->readBytes(0, tmp, len) == len) {
                    out = OSData::withBytes(tmp, static_cast<unsigned int>(len));
                }
                IOFree(tmp, len);
            }
        }
        rdMem->release();
        if (out) return out;
    }
    if (OSObject* obj = dev->copyProperty(kIOHIDReportDescriptorKey)) {
        if (OSData* d = OSDynamicCast(OSData, obj)) return d;
        obj->release();
    }
    return nullptr;
}

static bool readBoolProp(OSDictionary* dict, const char* key, bool fallback) {
    if (!dict) return fallback;
    if (OSBoolean* b = OSDynamicCast(OSBoolean, dict->getObject(key))) {
        return b->getValue();
    }
    if (OSNumber* n = OSDynamicCast(OSNumber, dict->getObject(key))) {
        return n->unsigned32BitValue() != 0;
    }
    return fallback;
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

static bool hasTrueProp(IORegistryEntry* entry, const char* key) {
    if (!entry) return false;
    OSObject* obj = entry->copyProperty(key);
    if (!obj) return false;
    bool res = (obj == kOSBooleanTrue);
    if (OSBoolean* b = OSDynamicCast(OSBoolean, obj)) res = b->getValue();
    obj->release();
    return res;
}

bool MouseWheelFix::init(OSDictionary* dict) {
    if (!super::init(dict)) return false;
    stateLock_ = IOLockAlloc();
    return stateLock_ != nullptr;
}

void MouseWheelFix::free() {
    if (virtualDev_) {
        virtualDev_->release();
        virtualDev_ = nullptr;
    }
    if (reportDesc_) {
        reportDesc_->release();
        reportDesc_ = nullptr;
    }
    if (stateLock_) {
        IOLockFree(stateLock_);
        stateLock_ = nullptr;
    }
    super::free();
}

void MouseWheelFix::loadPolicyForDevice(IOHIDInterface* iface, IOHIDDevice* parentDev) {
    filterCfg_ = mwf::DeviceFilterConfig{};
    bluetoothListed_ = false;

    if (OSObject* v = copyProperty("InvertUSB")) {
        if (OSBoolean* b = OSDynamicCast(OSBoolean, v)) filterCfg_.invertUsb = b->getValue();
        v->release();
    }
    if (OSObject* v = copyProperty("InvertBluetoothAll")) {
        if (OSBoolean* b = OSDynamicCast(OSBoolean, v)) filterCfg_.invertBluetoothAll = b->getValue();
        v->release();
    }
    if (OSObject* v = copyProperty("InvertVertical")) {
        if (OSBoolean* b = OSDynamicCast(OSBoolean, v)) filterCfg_.invertVertical = b->getValue();
        v->release();
    }
    if (OSObject* v = copyProperty("InvertHorizontal")) {
        if (OSBoolean* b = OSDynamicCast(OSBoolean, v)) filterCfg_.invertHorizontal = b->getValue();
        v->release();
    }

    const uint32_t vid = readUintProp(iface, parentDev, kIOHIDVendorIDKey, 0);
    const uint32_t pid = readUintProp(iface, parentDev, kIOHIDProductIDKey, 0);
    char vidPidKey[16];
    snprintf(vidPidKey, sizeof(vidPidKey), "%04X:%04X",
             static_cast<unsigned>(vid & 0xFFFFu), static_cast<unsigned>(pid & 0xFFFFu));

    if (OSObject* btObj = copyProperty("BluetoothDevices")) {
        if (OSDictionary* btDict = OSDynamicCast(OSDictionary, btObj)) {
            if (OSObject* entry = btDict->getObject(vidPidKey)) {
                if (OSBoolean* b = OSDynamicCast(OSBoolean, entry)) {
                    bluetoothListed_ = b->getValue();
                } else if (OSDictionary* d = OSDynamicCast(OSDictionary, entry)) {
                    bluetoothListed_ = readBoolProp(d, "Enabled", true);
                    filterCfg_.invertVertical = readBoolProp(d, "InvertVertical", filterCfg_.invertVertical);
                    filterCfg_.invertHorizontal = readBoolProp(d, "InvertHorizontal", filterCfg_.invertHorizontal);
                }
            }
        }
        btObj->release();
    }

    if (OSObject* ovObj = copyProperty("DeviceOverrides")) {
        if (OSDictionary* ovDict = OSDynamicCast(OSDictionary, ovObj)) {
            if (OSDictionary* d = OSDynamicCast(OSDictionary, ovDict->getObject(vidPidKey))) {
                filterCfg_.enabled = readBoolProp(d, "Enabled", filterCfg_.enabled);
                filterCfg_.invertVertical = readBoolProp(d, "InvertVertical", filterCfg_.invertVertical);
                filterCfg_.invertHorizontal = readBoolProp(d, "InvertHorizontal", filterCfg_.invertHorizontal);
            }
        }
        ovObj->release();
    }

    int flag = 0;
    if (PE_parse_boot_argn("-mwfoff", &flag, sizeof(flag))) {
        filterCfg_.enabled = false;
    }
    if (PE_parse_boot_argn("-mwfbtall", &flag, sizeof(flag))) {
        filterCfg_.invertBluetoothAll = true;
    }
    char btArg[32] = {0};
    if (PE_parse_boot_argn("-mwfbt", btArg, sizeof(btArg))) {
        if (strcmp(btArg, vidPidKey) == 0) {
            bluetoothListed_ = true;
        }
    }
    if (PE_parse_boot_argn("-mwfnovert", &flag, sizeof(flag))) {
        filterCfg_.invertVertical = false;
    }
    if (PE_parse_boot_argn("-mwfnohoriz", &flag, sizeof(flag))) {
        filterCfg_.invertHorizontal = false;
    }
}

IOService* MouseWheelFix::probe(IOService* provider, SInt32* /*score*/) {
    IOHIDInterface* iface = OSDynamicCast(IOHIDInterface, provider);
    if (!iface) return nullptr;

    IOHIDDevice* parentDev = OSDynamicCast(IOHIDDevice, iface->getProvider());
    if (!parentDev) return nullptr;

    if (hasTrueProp(parentDev, "MouseWheelFixVirtual") ||
        hasTrueProp(iface, "MouseWheelFixVirtual")) {
        return nullptr;
    }

    bool isTrackpad = hasTrueProp(parentDev, "MT Built-In") ||
                      hasTrueProp(iface, "MT Built-In");
    if (!isTrackpad) {
        if (OSObject* beh = parentDev->copyProperty("HIDDefaultBehavior")) {
            if (OSString* s = OSDynamicCast(OSString, beh)) {
                if (strcmp(s->getCStringNoCopy(), "Trackpad") == 0) isTrackpad = true;
            }
            beh->release();
        }
    }

    char transportBuf[48] = {0};
    if (OSString* ts = iface->getTransport()) {
        strncpy(transportBuf, ts->getCStringNoCopy(), sizeof(transportBuf) - 1);
    } else if (OSObject* to = parentDev->copyProperty(kIOHIDTransportKey)) {
        if (OSString* ts = OSDynamicCast(OSString, to)) {
            strncpy(transportBuf, ts->getCStringNoCopy(), sizeof(transportBuf) - 1);
        }
        to->release();
    }

    loadPolicyForDevice(iface, parentDev);
    const mwf::TransportKind kind = mwf::DeviceMatchPolicy::classifyTransport(transportBuf, isTrackpad);

    OSData* rdData = copyReportDescriptorData(parentDev);
    if (!rdData || rdData->getLength() == 0) {
        if (rdData) rdData->release();
        return nullptr;
    }

    mwf::ScrollReportMap map;
    const bool hasScroll = mwf::ScrollDescriptorParser::parse(
        static_cast<const uint8_t*>(rdData->getBytesNoCopy()),
        rdData->getLength(), map);
    rdData->release();

    if (!mwf::DeviceMatchPolicy::shouldAttach(kind, hasScroll, filterCfg_, bluetoothListed_)) {
        IOLog("MouseWheelFix: skip VID=0x%04x PID=0x%04x transport=%s hasScroll=%d btListed=%d\n",
              readUintProp(iface, parentDev, kIOHIDVendorIDKey, 0),
              readUintProp(iface, parentDev, kIOHIDProductIDKey, 0),
              transportBuf, hasScroll ? 1 : 0, bluetoothListed_ ? 1 : 0);
        return nullptr;
    }

    return this;
}

bool MouseWheelFix::start(IOService* provider) {
    if (!super::start(provider)) return false;

    iface_ = OSDynamicCast(IOHIDInterface, provider);
    if (!iface_) return false;
    parentDev_ = OSDynamicCast(IOHIDDevice, iface_->getProvider());
    if (!parentDev_) return false;

    reportDesc_ = copyReportDescriptorData(parentDev_);
    if (!reportDesc_) {
        return false;
    }

    if (!mwf::ScrollDescriptorParser::parse(
            static_cast<const uint8_t*>(reportDesc_->getBytesNoCopy()),
            reportDesc_->getLength(), scrollMap_)) {
        reportDesc_->release();
        reportDesc_ = nullptr;
        return false;
    }

    loadPolicyForDevice(iface_, parentDev_);

    virtualDev_ = OSTypeAlloc(MouseWheelVirtualDevice);
    if (!virtualDev_ ||
        !virtualDev_->initWithUpstream(iface_, parentDev_, reportDesc_) ||
        !virtualDev_->attach(this)) {
        if (virtualDev_) { virtualDev_->release(); virtualDev_ = nullptr; }
        reportDesc_->release();
        reportDesc_ = nullptr;
        return false;
    }

    if (!iface_->open(this, 0, &MouseWheelFix::interruptReportCallback, this)) {
        virtualDev_->detach(this);
        virtualDev_->release();
        virtualDev_ = nullptr;
        reportDesc_->release();
        reportDesc_ = nullptr;
        return false;
    }
    opened_ = true;
    terminating_ = false;

    if (!virtualDev_->start(this)) {
        iface_->close(this);
        opened_ = false;
        virtualDev_->detach(this);
        virtualDev_->release();
        virtualDev_ = nullptr;
        reportDesc_->release();
        reportDesc_ = nullptr;
        return false;
    }

    setProperty("InvertVertical", filterCfg_.invertVertical);
    setProperty("InvertHorizontal", filterCfg_.invertHorizontal);
    setProperty("HasVerticalWheel", scrollMap_.hasVertical);
    setProperty("HasHorizontalPan", scrollMap_.hasHorizontal);
    setProperty("ScrollFieldCount", static_cast<uint32_t>(scrollMap_.fieldCount), 32);
    registerService();

    IOLog("MouseWheelFix: active (VID=0x%04x PID=0x%04x V=%d H=%d fields=%u)\n",
          readUintProp(iface_, parentDev_, kIOHIDVendorIDKey, 0),
          readUintProp(iface_, parentDev_, kIOHIDProductIDKey, 0),
          filterCfg_.invertVertical ? 1 : 0,
          filterCfg_.invertHorizontal ? 1 : 0,
          static_cast<unsigned>(scrollMap_.fieldCount));
    return true;
}

bool MouseWheelFix::willTerminate(IOService* provider, IOOptionBits options) {
    IOLockLock(stateLock_);
    terminating_ = true;
    MouseWheelVirtualDevice* vdev = virtualDev_;
    if (vdev) vdev->detachUpstream();
    IOHIDInterface* iface = iface_;
    bool wasOpen = opened_;
    opened_ = false;
    IOLockUnlock(stateLock_);

    if (wasOpen && iface) {
        iface->close(this);
    }
    return super::willTerminate(provider, options);
}

void MouseWheelFix::stop(IOService* provider) {
    IOLockLock(stateLock_);
    terminating_ = true;
    MouseWheelVirtualDevice* vdev = virtualDev_;
    if (vdev) vdev->detachUpstream();
    IOHIDInterface* iface = iface_;
    bool wasOpen = opened_;
    opened_ = false;
    IOLockUnlock(stateLock_);

    if (wasOpen && iface) {
        iface->close(this);
    }
    // Let IOKit terminate/detach child MouseWheelVirtualDevice cleanly via terminate()
    if (vdev && !vdev->isInactive()) {
        vdev->terminate(kIOServiceRequired);
    }
    iface_ = nullptr;
    parentDev_ = nullptr;
    super::stop(provider);
}

void MouseWheelFix::interruptReportCallback(OSObject* target,
                                            AbsoluteTime /*timestamp*/,
                                            IOMemoryDescriptor* report,
                                            IOHIDReportType type,
                                            UInt32 reportID,
                                            void* refcon) {
    MouseWheelFix* self = static_cast<MouseWheelFix*>(refcon ? refcon : target);
    if (self) self->handleUpstreamReport(report, type, reportID);
}

void MouseWheelFix::handleUpstreamReport(IOMemoryDescriptor* report,
                                         IOHIDReportType type,
                                         UInt32 /*reportID*/) {
    if (!report) return;
    IOLockLock(stateLock_);
    if (terminating_ || !virtualDev_) {
        IOLockUnlock(stateLock_);
        return;
    }
    MouseWheelVirtualDevice* vdev = virtualDev_;
    vdev->retain();
    IOLockUnlock(stateLock_);

    if (type != kIOHIDReportTypeInput) {
        vdev->forwardInputReport(report, type, 0);
        vdev->release();
        return;
    }

    const IOByteCount len = report->getLength();
    if (len == 0 || len > 128) {
        vdev->forwardInputReport(report, type, 0);
        vdev->release();
        return;
    }

    uint8_t buf[128];
    if (report->readBytes(0, buf, len) != len) {
        vdev->forwardInputReport(report, type, 0);
        vdev->release();
        return;
    }

    const size_t changed = mwf::ScrollReportInverter::invertReport(
        scrollMap_, buf, static_cast<size_t>(len),
        filterCfg_.invertVertical, filterCfg_.invertHorizontal);
    if (changed == 0) {
        vdev->forwardInputReport(report, type, 0);
        vdev->release();
        return;
    }

    if (IOBufferMemoryDescriptor* mod = IOBufferMemoryDescriptor::withBytes(buf, len, kIODirectionIn)) {
        vdev->forwardInputReport(mod, type, 0);
        mod->release();
    } else {
        vdev->forwardInputReport(report, type, 0);
    }
    vdev->release();
}
