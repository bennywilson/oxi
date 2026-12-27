// ELP 2026

#pragma once

#include "NativeGameplayTags.h"

/** Gameplay tags that enemy AI sends to its State Tree as events. */
namespace OxiAITags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Close);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Exposed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Aimed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Hit);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_DashLanding);
}
