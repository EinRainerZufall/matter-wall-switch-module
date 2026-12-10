/*
 * Switch type setting per Generic Switch endpoint, see switch_mode.h.
 */

#include "switch_mode.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/mode-select-server/supported-modes-manager.h>

#include <iterator>

using namespace chip;
using namespace chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

namespace
{
using ModeOption = ModeSelect::Structs::ModeOptionStruct::Type;

ModeOption MakeOption(const char *label, SwitchMode::Type mode)
{
	ModeOption option;
	option.label = CharSpan::fromCharString(label);
	option.mode = static_cast<uint8_t>(mode);
	/* semanticTags stays empty */
	return option;
}

/* The same two options are offered on every switch endpoint. */
const ModeOption kOptions[] = {
	MakeOption("Taster", SwitchMode::Type::kPushButton),
	MakeOption("Wippschalter", SwitchMode::Type::kRocker),
};

bool IsSwitchEndpoint(EndpointId endpoint)
{
	return endpoint == 1 || endpoint == 2;
}

class SupportedModesManager : public ModeSelect::SupportedModesManager {
public:
	ModeOptionsProvider getModeOptionsProvider(EndpointId endpoint) const override
	{
		if (!IsSwitchEndpoint(endpoint)) {
			return ModeOptionsProvider();
		}
		return ModeOptionsProvider(std::begin(kOptions), std::end(kOptions));
	}

	Status getModeOptionByMode(EndpointId endpoint, uint8_t mode, const ModeOption **dataPtr) const override
	{
		if (!IsSwitchEndpoint(endpoint)) {
			return Status::UnsupportedCluster;
		}
		for (const ModeOption &option : kOptions) {
			if (option.mode == mode) {
				*dataPtr = &option;
				return Status::Success;
			}
		}
		return Status::InvalidCommand;
	}
};

SupportedModesManager sSupportedModesManager;
} // namespace

namespace SwitchMode
{

void Init()
{
	ModeSelect::setSupportedModesManager(&sSupportedModesManager);
}

Type Get(EndpointId endpoint)
{
	uint8_t mode = 0;
	if (ModeSelect::Attributes::CurrentMode::Get(endpoint, &mode) != Status::Success) {
		return Type::kPushButton;
	}
	return mode == static_cast<uint8_t>(Type::kRocker) ? Type::kRocker : Type::kPushButton;
}

} // namespace SwitchMode
