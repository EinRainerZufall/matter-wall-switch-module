/*
 * Battery monitoring for the CR2450 cell.
 *
 * Measures VDD with the SAADC (internal VDD input, no external divider) and publishes the
 * result in the Power Source cluster on endpoint 0 (BatVoltage, BatPercentRemaining,
 * BatChargeLevel, BatReplacementNeeded).
 */

#pragma once

#include <lib/core/CHIPError.h>

namespace Battery
{

/* Configures the ADC channel. Call once before the Matter server is started. */
CHIP_ERROR Init();

/* Schedules the first measurement and the periodic updates. Call after the Matter server is started. */
void Start();

} // namespace Battery
