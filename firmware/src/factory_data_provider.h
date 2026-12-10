/*
 * Factory data provider with a per-chip serial number.
 *
 * All devices share the same factory data (fixed passcode and QR code, so one published .hex
 * works for everybody). The serial number, however, must be unique: Home Assistant uses it as
 * device identifier, and devices with the same serial number would be merged into one device.
 * This provider therefore derives the serial number from the unique device ID of the chip
 * (FICR DEVICEID, read with Zephyr hwinfo) and takes everything else from the factory data.
 */

#pragma once

#include <platform/nrfconnect/FactoryDataProvider.h>

class FactoryDataProviderWithChipSerial
	: public chip::DeviceLayer::FactoryDataProvider<chip::DeviceLayer::InternalFlashFactoryData> {
public:
	/* Serial number: "WS-" followed by the 64-bit device ID in hex, e.g. "WS-1A2B3C4D5E6F7081". */
	CHIP_ERROR GetSerialNumber(char *buf, size_t bufSize) override;
};
