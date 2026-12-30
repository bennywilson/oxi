// ELP 2026

#pragma once

#include "NativeGameplayTags.h"

class AActor;

/** Gameplay tags that enemy AI sends to its State Tree as events. */
namespace OxiAITags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Close);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_DashLanding);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Evade);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cover_Compromised);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cover_BetterSpot);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Squad_CoverMe);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Threat_Alerted);

	/** Sends Tag to Owner's running State Tree and logs it to the Visual Logger. Does nothing for a null Owner or without a running State Tree. */
	void SendEvent(const AActor* Owner, const FGameplayTag& Tag);
}
