/*
 * Factory data provider with a per-chip serial number, see factory_data_provider.h.
 */

#include "factory_data_provider.h"

#include <lib/support/CodeUtils.h>

#include <zephyr/drivers/hwinfo.h>
#include <zephyr/logging/log.h>

#include <cstdio>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{
constexpr char kSerialPrefix[] = "WS-";
}

CHIP_ERROR FactoryDataProviderWithChipSerial::GetSerialNumber(char *buf, size_t bufSize)
{
	uint8_t id[8];
	ssize_t len = hwinfo_get_device_id(id, sizeof(id));

	if (len != static_cast<ssize_t>(sizeof(id))) {
		/* Should not happen on nRF54L; fall back to the serial number from the factory data. */
		LOG_WRN("Device ID not available (%d), using factory data serial number", static_cast<int>(len));
		return FactoryDataProvider::GetSerialNumber(buf, bufSize);
	}

	int written = snprintf(buf, bufSize, "%s%02X%02X%02X%02X%02X%02X%02X%02X", kSerialPrefix, id[0], id[1], id[2],
			       id[3], id[4], id[5], id[6], id[7]);
	VerifyOrReturnError(written > 0 && static_cast<size_t>(written) < bufSize, CHIP_ERROR_BUFFER_TOO_SMALL);

	return CHIP_NO_ERROR;
}
