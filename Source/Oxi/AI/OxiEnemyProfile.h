// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "AI/OxiCoverQuery.h"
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

	/** Distance inside which the threat counts as close at any speed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatPointBlankDistance = 300.0f;

	/** Distance inside which the threat counts as close when it closes faster than ThreatCloseSpeed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatCloseDistance = 600.0f;

	/** Closing speed above which the threat counts as close inside ThreatCloseDistance (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatCloseSpeed = 150.0f;

	/** Largest angle between the threat's view and the line to the enemy that counts as aiming at the enemy (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float ThreatAimAngle = 5.0f;

	/** Time the threat must keep aiming at the enemy before the enemy counts as aimed at (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatAimedTime = 0.3f;

	/** Time after taking damage during which the enemy counts as just hit (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatJustHitTime = 0.5f;

	/** Distance from the threat's dash end within which the enemy gets AI.Threat.DashLanding (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatDashLandingDistance = 600.0f;

	/** Distances and weights for this enemy's cover searches. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover")
	FOxiCoverSettings CoverSettings;
};
