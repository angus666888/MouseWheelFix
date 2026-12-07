// Copyright (c) 2026 MouseWheelFix Contributors.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MWF_MACOS_FILTER_HPP
#define MWF_MACOS_FILTER_HPP

#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/hid/IOHIDInterface.h>
#include "mwf/ScrollDescriptorParser.hpp"

class MouseWheelVirtualDevice;

class MouseWheelFix : public IOService {
    OSDeclareDefaultStructors(MouseWheelFix);

public:
    bool init(OSDictionary* dict = nullptr) override;
    IOService* probe(IOService* provider, SInt32* score) override;
    bool start(IOService* provider) override;
    bool willTerminate(IOService* provider, IOOptionBits options) override;
    void stop(IOService* provider) override;
    void free() override;

private:
    static void interruptReportCallback(OSObject* target,
                                        AbsoluteTime timestamp,
                                        IOMemoryDescriptor* report,
                                        IOHIDReportType type,
                                        UInt32 reportID,
                                        void* refcon);
    void handleUpstreamReport(IOMemoryDescriptor* report, IOHIDReportType type, UInt32 reportID);
    void loadPolicyForDevice(IOHIDInterface* iface, IOHIDDevice* parentDev);

    IOLock* stateLock_ = nullptr;
    IOHIDInterface* iface_ = nullptr;
    IOHIDDevice* parentDev_ = nullptr;
    OSData* reportDesc_ = nullptr;
    MouseWheelVirtualDevice* virtualDev_ = nullptr;

    mwf::ScrollReportMap scrollMap_;
    mwf::DeviceFilterConfig filterCfg_;
    bool bluetoothListed_ = false;
    bool opened_ = false;
    bool terminating_ = false;
};

#endif  // MWF_MACOS_FILTER_HPP
