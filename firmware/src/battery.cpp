/*
 * Battery monitoring for the CR2450 cell, see battery.h.
 */

#include "battery.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/power-source-server/power-source-server.h>
#include <platform/CHIPDeviceLayer.h>
#include <system/SystemClock.h>

#include <iterator>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace ::chip;
using namespace ::chip::app::Clusters;
using namespace ::chip::DeviceLayer;

#if !DT_NODE_HAS_PROP(DT_PATH(zephyr_user), io_channels)
#error "Battery measurement needs an io-channels entry in /zephyr,user (see the board overlay)"
#endif

namespace
{
constexpr EndpointId kPowerSourceEndpoint = 0;

/* All endpoints of the node are powered by the battery. */
EndpointId sPoweredEndpoints[] = { 0, 1, 2 };

constexpr System::Clock::Seconds32 kMeasurementInterval{ 30 * 60 };

/* Thresholds for BatChargeLevel, in percent. */
constexpr uint8_t kWarningPercent = 20;
constexpr uint8_t kCriticalPercent = 10;

const struct adc_dt_spec sVddChannel = ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0);

/*
 * Rough discharge curve of a CR2450 (Li-MnO2) at low load. The voltage is flat for most of the
 * capacity and drops quickly at the end, so the percentage is only an estimate.
 */
struct CurvePoint {
	uint16_t millivolts;
	uint8_t percent;
};

constexpr CurvePoint kDischargeCurve[] = {
	{ 3000, 100 }, { 2900, 80 }, { 2800, 60 }, { 2700, 40 },
	{ 2600, 20 },  { 2500, 10 }, { 2400, 5 },  { 2200, 0 },
};

uint8_t VoltageToPercent(int32_t millivolts)
{
	if (millivolts >= kDischargeCurve[0].millivolts) {
		return kDischargeCurve[0].percent;
	}

	for (size_t i = 1; i < std::size(kDischargeCurve); i++) {
		const CurvePoint &hi = kDischargeCurve[i - 1];
		const CurvePoint &lo = kDischargeCurve[i];

		if (millivolts >= lo.millivolts) {
			/* Linear interpolation between the two neighbouring points. */
			return lo.percent + (millivolts - lo.millivolts) * (hi.percent - lo.percent) /
						    (hi.millivolts - lo.millivolts);
		}
	}

	return 0;
}

CHIP_ERROR ReadVddMillivolts(int32_t &millivolts)
{
	int16_t sample = 0;
	struct adc_sequence sequence = {
		.buffer = &sample,
		.buffer_size = sizeof(sample),
		.oversampling = 4, /* average 16 samples to reduce noise */
	};

	VerifyOrReturnError(adc_sequence_init_dt(&sVddChannel, &sequence) == 0, CHIP_ERROR_INTERNAL);
	VerifyOrReturnError(adc_read_dt(&sVddChannel, &sequence) == 0, CHIP_ERROR_INTERNAL);

	millivolts = sample < 0 ? 0 : sample;
	VerifyOrReturnError(adc_raw_to_millivolts_dt(&sVddChannel, &millivolts) == 0, CHIP_ERROR_INTERNAL);

	return CHIP_NO_ERROR;
}

/* Executed in the Matter thread. */
void UpdateBatteryState()
{
	int32_t millivolts = 0;

	if (ReadVddMillivolts(millivolts) != CHIP_NO_ERROR) {
		LOG_ERR("Battery: VDD measurement failed");
		return;
	}

	uint8_t percent = VoltageToPercent(millivolts);

	PowerSource::BatChargeLevelEnum level = PowerSource::BatChargeLevelEnum::kOk;
	if (percent <= kCriticalPercent) {
		level = PowerSource::BatChargeLevelEnum::kCritical;
	} else if (percent <= kWarningPercent) {
		level = PowerSource::BatChargeLevelEnum::kWarning;
	}

	LOG_INF("Battery: %d mV, %u %%", static_cast<int>(millivolts), percent);

	PowerSource::Attributes::BatVoltage::Set(kPowerSourceEndpoint, static_cast<uint32_t>(millivolts));
	/* BatPercentRemaining is given in half percent (0..200). */
	PowerSource::Attributes::BatPercentRemaining::Set(kPowerSourceEndpoint, static_cast<uint8_t>(percent * 2));
	PowerSource::Attributes::BatChargeLevel::Set(kPowerSourceEndpoint, level);
	PowerSource::Attributes::BatReplacementNeeded::Set(kPowerSourceEndpoint,
							     level == PowerSource::BatChargeLevelEnum::kCritical);
}

void MeasurementTimerHandler(System::Layer *, void *)
{
	UpdateBatteryState();
	SystemLayer().StartTimer(kMeasurementInterval, MeasurementTimerHandler, nullptr);
}

void StartWork(intptr_t)
{
	CHIP_ERROR err = PowerSourceServer::Instance().SetEndpointList(kPowerSourceEndpoint,
								      Span<EndpointId>(sPoweredEndpoints));
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Battery: setting EndpointList failed: %" CHIP_ERROR_FORMAT, err.Format());
	}

	MeasurementTimerHandler(nullptr, nullptr);
}
} // namespace

namespace Battery
{

CHIP_ERROR Init()
{
	if (!adc_is_ready_dt(&sVddChannel)) {
		LOG_ERR("Battery: ADC not ready");
		return CHIP_ERROR_INCORRECT_STATE;
	}

	if (adc_channel_setup_dt(&sVddChannel) != 0) {
		LOG_ERR("Battery: ADC channel setup failed");
		return CHIP_ERROR_INTERNAL;
	}

	return CHIP_NO_ERROR;
}

void Start()
{
	PlatformMgr().ScheduleWork(StartWork);
}

} // namespace Battery
