// ELP 2026

#pragma once

#include "NativeGameplayTags.h"

class AActor;

/** Gameplay tags that enemy AI sends to its State Tree as events. */
namespace OxiAITags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Close);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Exposed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Aimed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Hit);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_DashLanding);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Evade);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cover_Compromised);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cover_BetterSpot);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Squad_CoverMe);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Alerted);

	/** Sends Tag to Owner's State Tree while it runs, and logs it to the Visual Logger. Does nothing without a State Tree. */
	void SendEvent(const AActor& Owner, const FGameplayTag& Tag);
}
