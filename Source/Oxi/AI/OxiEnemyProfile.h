// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "StateTreeReference.h"
#include "OxiEnemyProfile.generated.h"

/** Behavior and tuning for one enemy type. */
UCLASS(BlueprintType)
class OXI_API UOxiEnemyProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** State Tree that the enemy's AI controller runs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI",
		meta = (Schema = "/Script/GameplayStateTreeModule.StateTreeAIComponentSchema"))
	FStateTreeReference StateTreeRef;
};
