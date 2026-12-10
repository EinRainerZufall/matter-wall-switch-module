/*
 * Copyright (c) 2021 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "app_task.h"
#include "battery.h"
#include "factory_data_provider.h"
#include "switch_mode.h"

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "board/board.h"
#include "clusters/identify.h"
#include "lib/core/CHIPError.h"
#include "lib/support/CodeUtils.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/switch-server/switch-server.h>
#include <platform/CHIPDeviceLayer.h>
#include <setup_payload/OnboardingCodesUtil.h>
#include <system/SystemClock.h>

#include <dk_buttons_and_leds.h>
#include <iterator>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace ::chip;
using namespace ::chip::app;
using namespace ::chip::app::Clusters;
using namespace ::chip::DeviceLayer;

namespace
{
/* Timing of the momentary switch state machine. */
constexpr System::Clock::Milliseconds32 kLongPressTime{ 500 };
constexpr System::Clock::Milliseconds32 kMultiPressWindow{ 350 };

/* Must match the MultiPressMax attribute default in template.zap. */
constexpr uint8_t kMultiPressMax = 3;

/* Position values of a momentary switch: 0 = released, 1 = pressed. */
constexpr uint8_t kPositionReleased = 0;
constexpr uint8_t kPositionPressed = 1;

/*
 * One Generic Switch endpoint, driven by one DK button.
 * DK_BTN1 ("Button 0" on the nRF54L15 DK) stays the function button (commissioning, factory reset).
 */
struct MomentarySwitch {
	EndpointId endpoint;
	uint32_t buttonMask;
	Nrf::DeviceLeds led;

	/* State, only accessed from the Matter thread. */
	bool pressed;
	bool longPressed;
	uint8_t pressCount;
};

MomentarySwitch sSwitches[] = {
	{ 1, DK_BTN2_MSK, Nrf::DeviceLeds::LED3, false, false, 0 }, /* "Button 1" -> endpoint 1 */
	{ 2, DK_BTN3_MSK, Nrf::DeviceLeds::LED4, false, false, 0 }, /* "Button 2" -> endpoint 2 */
};

/* Factory data with a serial number derived from the chip ID (unique per device). */
FactoryDataProviderWithChipSerial sFactoryDataProvider;

Nrf::Matter::IdentifyCluster sIdentifyCluster1(1);
Nrf::Matter::IdentifyCluster sIdentifyCluster2(2);

/* Shows the state of the button contact on the switch LED (DK only). */
void SetLed(MomentarySwitch &sw, bool on)
{
#if defined(CONFIG_NCS_SAMPLE_MATTER_LEDS) && !defined(CONFIG_APP_LEDS_PAIRING_ONLY)
	Nrf::DeviceLeds led = sw.led;
	Nrf::PostTask([led, on] { Nrf::GetBoard().GetLED(led).Set(on); });
#endif
}

void SetPosition(MomentarySwitch &sw, uint8_t position)
{
	Protocols::InteractionModel::Status status = Switch::Attributes::CurrentPosition::Set(sw.endpoint, position);
	if (status != Protocols::InteractionModel::Status::Success) {
		LOG_ERR("Setting CurrentPosition on endpoint %u failed: 0x%02x", sw.endpoint,
			static_cast<unsigned>(status));
	}

	SetLed(sw, position == kPositionPressed);
}

#ifdef CONFIG_APP_LEDS_PAIRING_ONLY
/* Status LED blink rates in pairing mode. */
constexpr uint32_t kPairingBlink_ms = 500; /* advertising, waiting for the controller */
constexpr uint32_t kCommissioningBlink_ms = 100; /* Bluetooth LE connection, commissioning in progress */

/*
 * Replaces the default status LED handler of the board library: the LED only blinks while the
 * device is in pairing mode and stays off otherwise (including the connected state, where the
 * default handler would keep it on permanently).
 */
void PairingOnlyStatusLedHandler()
{
	Nrf::LEDWidget &led = Nrf::GetBoard().GetLED(Nrf::DeviceLeds::LED1);

	led.Set(false);
	switch (Nrf::GetBoard().GetDeviceState()) {
	case Nrf::DeviceState::DeviceAdvertisingBLE:
		led.Blink(kPairingBlink_ms, kPairingBlink_ms);
		break;
	case Nrf::DeviceState::DeviceConnectedBLE:
		led.Blink(kCommissioningBlink_ms, kCommissioningBlink_ms);
		break;
	default:
		break;
	}
}
#endif

/* Timer callbacks, executed in the Matter thread. */
void LongPressTimerHandler(System::Layer *, void *context)
{
	auto &sw = *static_cast<MomentarySwitch *>(context);

	if (!sw.pressed || sw.pressCount != 1) {
		return;
	}

	sw.longPressed = true;
	LOG_INF("Switch %u: long press", sw.endpoint);
	SwitchServer::Instance().OnLongPress(sw.endpoint, kPositionPressed);
}

void MultiPressTimerHandler(System::Layer *, void *context)
{
	auto &sw = *static_cast<MomentarySwitch *>(context);

	/* Per spec, 0 is reported when more presses than MultiPressMax were counted. */
	uint8_t count = sw.pressCount > kMultiPressMax ? 0 : sw.pressCount;

	LOG_INF("Switch %u: multi press complete (%u)", sw.endpoint, count);
	SwitchServer::Instance().OnMultiPressComplete(sw.endpoint, kPositionPressed, count);
	sw.pressCount = 0;
}

void OnSwitchPressed(MomentarySwitch &sw)
{
	if (sw.pressed) {
		return;
	}

	sw.pressed = true;
	sw.longPressed = false;
	SystemLayer().CancelTimer(MultiPressTimerHandler, &sw);

	if (sw.pressCount < UINT8_MAX) {
		sw.pressCount++;
	}

	SetPosition(sw, kPositionPressed);

	LOG_INF("Switch %u: initial press (%u)", sw.endpoint, sw.pressCount);
	SwitchServer::Instance().OnInitialPress(sw.endpoint, kPositionPressed);

	if (sw.pressCount > 1 && sw.pressCount <= kMultiPressMax) {
		SwitchServer::Instance().OnMultiPressOngoing(sw.endpoint, kPositionPressed, sw.pressCount);
	}

	/* A long press is only recognized as the first press of a sequence. */
	if (sw.pressCount == 1) {
		SystemLayer().StartTimer(kLongPressTime, LongPressTimerHandler, &sw);
	}
}

void OnSwitchReleased(MomentarySwitch &sw)
{
	if (!sw.pressed) {
		return;
	}

	sw.pressed = false;
	SystemLayer().CancelTimer(LongPressTimerHandler, &sw);

	SetPosition(sw, kPositionReleased);

	if (sw.longPressed) {
		/* A long press ends the sequence without a MultiPressComplete event. */
		LOG_INF("Switch %u: long release", sw.endpoint);
		SwitchServer::Instance().OnLongRelease(sw.endpoint, kPositionPressed);
		sw.longPressed = false;
		sw.pressCount = 0;
		return;
	}

	LOG_INF("Switch %u: short release", sw.endpoint);
	SwitchServer::Instance().OnShortRelease(sw.endpoint, kPositionPressed);
	SystemLayer().StartTimer(kMultiPressWindow, MultiPressTimerHandler, &sw);
}

/*
 * Rocker switch mode: the contact stays open or closed, so every change of the contact (in
 * either direction) counts as one complete short press. Flipping the rocker several times within
 * the multi-press window gives a double or triple press. There is no long press in this mode, and
 * CurrentPosition stays 0 like a momentary switch at rest.
 */
void OnRockerToggled(MomentarySwitch &sw, bool contactClosed)
{
	/* Drop any push button state, e.g. after the mode was changed while the button was held. */
	SystemLayer().CancelTimer(LongPressTimerHandler, &sw);
	SystemLayer().CancelTimer(MultiPressTimerHandler, &sw);
	if (sw.pressed) {
		SetPosition(sw, kPositionReleased);
	}
	sw.pressed = false;
	sw.longPressed = false;

	if (sw.pressCount < UINT8_MAX) {
		sw.pressCount++;
	}

	SetLed(sw, contactClosed);

	LOG_INF("Switch %u: rocker toggled (%u)", sw.endpoint, sw.pressCount);
	SwitchServer::Instance().OnInitialPress(sw.endpoint, kPositionPressed);
	if (sw.pressCount > 1 && sw.pressCount <= kMultiPressMax) {
		SwitchServer::Instance().OnMultiPressOngoing(sw.endpoint, kPositionPressed, sw.pressCount);
	}
	SwitchServer::Instance().OnShortRelease(sw.endpoint, kPositionPressed);

	SystemLayer().StartTimer(kMultiPressWindow, MultiPressTimerHandler, &sw);
}

/* Work item for the Matter thread. arg: bit 0 = pressed, bits 1.. = switch index. */
void SwitchWorkHandler(intptr_t arg)
{
	size_t index = static_cast<size_t>(arg >> 1);
	bool pressed = arg & 1;

	VerifyOrReturn(index < std::size(sSwitches));

	if (SwitchMode::Get(sSwitches[index].endpoint) == SwitchMode::Type::kRocker) {
		OnRockerToggled(sSwitches[index], pressed);
		return;
	}

	if (pressed) {
		OnSwitchPressed(sSwitches[index]);
	} else {
		OnSwitchReleased(sSwitches[index]);
	}
}
} /* namespace */

void AppTask::ButtonEventHandler(Nrf::ButtonState state, Nrf::ButtonMask hasChanged)
{
	/* Called from the button library context: hand the event over to the Matter thread. */
	for (size_t i = 0; i < std::size(sSwitches); i++) {
		if (sSwitches[i].buttonMask & hasChanged) {
			bool pressed = sSwitches[i].buttonMask & state;
			PlatformMgr().ScheduleWork(SwitchWorkHandler, static_cast<intptr_t>((i << 1) | pressed));
		}
	}
}

CHIP_ERROR AppTask::Init()
{
	/* Initialize Matter stack */
	Nrf::Matter::InitData initData;
	initData.mFactoryDataProvider = &sFactoryDataProvider;
	ReturnErrorOnFailure(Nrf::Matter::PrepareServer(initData));

#ifdef CONFIG_APP_LEDS_PAIRING_ONLY
	const bool boardReady = Nrf::GetBoard().Init(ButtonEventHandler, PairingOnlyStatusLedHandler);
#else
	const bool boardReady = Nrf::GetBoard().Init(ButtonEventHandler);
#endif
	if (!boardReady) {
		LOG_ERR("User interface initialization failed.");
		return CHIP_ERROR_INCORRECT_STATE;
	}

	/* Register Matter event handler that controls the connectivity status LED based on the captured Matter network
	 * state. */
	ReturnErrorOnFailure(Nrf::Matter::RegisterEventHandler(Nrf::Board::DefaultMatterEventHandler, 0));

	ReturnErrorOnFailure(sIdentifyCluster1.Init());
	ReturnErrorOnFailure(sIdentifyCluster2.Init());

	SwitchMode::Init();

	ReturnErrorOnFailure(Battery::Init());

	ReturnErrorOnFailure(Nrf::Matter::StartServer());

	Battery::Start();

	return CHIP_NO_ERROR;
}

CHIP_ERROR AppTask::StartApp()
{
	ReturnErrorOnFailure(Init());

	while (true) {
		Nrf::DispatchNextTask();
	}

	return CHIP_NO_ERROR;
}
