// ELP 2026

#include "AI/OxiAITags.h"
#include "Components/StateTreeComponent.h"
#include "GameFramework/Actor.h"
#include "OxiAIManager.h"
#include "VisualLogger/VisualLogger.h"

namespace OxiAITags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Close, "AI.Threat.Close", "The threat came inside the enemy's close range.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_DashLanding, "AI.Threat.DashLanding", "The threat started a dash that ends near the enemy.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Evade, "AI.Threat.Evade", "The enemy rolled an evade after a hit or aim away from cover.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cover_Compromised, "AI.Cover.Compromised", "The enemy's cover spot started failing a cover search gate.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cover_BetterSpot, "AI.Cover.BetterSpot", "A search found a spot that beats the enemy's by the switch margin.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Squad_CoverMe, "AI.Squad.CoverMe", "The squad asked the enemy to fire while a squadmate moves or reloads.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Alerted, "AI.Threat.Alerted", "The enemy noticed the threat, took a hit, or got a squadmate's alert.");

	void SendEvent(const AActor* Owner, const FGameplayTag& Tag)
	{
		UStateTreeComponent* const StateTree = (Owner != nullptr) ? Owner->FindComponentByClass<UStateTreeComponent>() : nullptr;
		if (StateTree == nullptr || StateTree->IsRunning() == false)
		{
			return;
		}

		UE_VLOG_UELOG(Owner, LogOxiAI, Verbose, TEXT("%s AI event %s"), *Owner->GetName(), *Tag.ToString());
		StateTree->SendStateTreeEvent(Tag);
	}
}
