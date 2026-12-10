/*
 * Switch type setting per Generic Switch endpoint ("push button" or "rocker switch").
 *
 * Exposed through the standard Mode Select cluster on endpoints 1 and 2. Home Assistant shows it
 * as a select entity under "Configuration". The selected mode is stored in the CurrentMode
 * attribute, which is persisted by the Matter stack (NVM storage in the ZAP file).
 *
 * The data model of the switch endpoints does not change with the mode (always a momentary
 * Generic Switch). Only the interpretation of the button signal changes, see app_task.cpp.
 */

#pragma once

#include <lib/core/CHIPError.h>
#include <lib/core/DataModelTypes.h>

namespace SwitchMode
{

enum class Type : uint8_t {
	kPushButton = 0, /* momentary push button: short, long and multi press */
	kRocker = 1, /* rocker switch: every change of the contact counts as one short press */
};

/* Registers the list of selectable modes. Call before the Matter server is started. */
void Init();

/* Current mode of the given switch endpoint. Must be called from the Matter thread. */
Type Get(chip::EndpointId endpoint);

} // namespace SwitchMode
