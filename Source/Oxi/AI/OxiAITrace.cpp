// ELP 2026

#include "AI/OxiAITrace.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool OxiAITrace::IsTraceClear(const UWorld* World, const FVector& Start, const FVector& End, const AActor* Threat, const AActor* Soldier)
{
	if (World == nullptr)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiAITrace), false);
	for (const AActor* const Actor : { Threat, Soldier })
	{
		if (Actor != nullptr)
		{
			TArray<AActor*> AttachedActors;
			Actor->GetAttachedActors(AttachedActors, true, true);
			Params.AddIgnoredActor(Actor);
			Params.AddIgnoredActors(AttachedActors);
		}
	}
	return World->LineTraceTestByChannel(Start, End, ECC_Visibility, Params) == false;
}
