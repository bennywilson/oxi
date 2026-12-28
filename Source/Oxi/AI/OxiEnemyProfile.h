// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "AI/OxiCoverQuery.h"
#include "Engine/DataAsset.h"
#include "StateTreeReference.h"
#include "OxiEnemyProfile.generated.h"

class USoundBase;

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

	/** Time after taking damage during which another hit rolls no evade (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatJustHitTime = 0.5f;

	/** Distance from the threat's dash end within which the enemy gets AI.Threat.DashLanding (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatDashLandingDistance = 600.0f;

	/** Shortest time between two reaction events, AI.Threat.Close or AI.Threat.DashLanding (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ReactionCooldown = 4.0f;

	/** Shots in one burst. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "1"))
	int32 BurstShots = 3;

	/** Time between shots in a burst (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.05"))
	float ShotInterval = 0.25f;

	/** Time from raising the weapon to the first shot of a burst (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float BurstRaiseTime = 0.3f;

	/** Age of the threat location that shots aim at (s, clamped to 0.5). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float AimLag = 0.2f;

	/** Spread multiplier the weapon gets against a still threat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float AimSpread = 1.0f;

	/** Spread multiplier added against a threat strafing at StrafeSpreadSpeed or faster. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float StrafeSpread = 2.0f;

	/** Sideways threat speed that adds the full StrafeSpread (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "1.0"))
	float StrafeSpreadSpeed = 600.0f;

	/** Time a reload takes (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float ReloadTime = 2.0f;

	/** Shortest time a timed Hide holds before he peeks (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float HideTimeMin = 1.0f;

	/** Longest time a timed Hide holds before he peeks. Below HideTimeMin acts as HideTimeMin (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float HideTimeMax = 2.0f;

	/** Largest threat distance at which he moves between cover facing the threat and strafing. 0 means he always runs (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float StrafeMoveDistance = 800.0f;

	/** Walk speed while strafing between cover (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "50.0"))
	float StrafeMoveSpeed = 300.0f;

	/** Fires at the threat while strafing between cover when he can see it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	bool bFireWhileStrafing = true;

	/** Time between shots while strafing between cover (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.05"))
	float StrafeShotInterval = 0.5f;

	/** Farthest he strafes in the open from where the strafe started (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0", Units = "cm"))
	float OpenLeashRadius = 600.0f;

	/** Time an open strafe runs before he fires a standing burst (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float OpenStrafeTime = 3.0f;

	/** Uses dash chains for rushes and long cover moves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	bool bCanDash = true;

	/** Time he holds still before the first leg of a dash chain (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float DashCueTime = 0.2f;

	/** Sound played at him when a dash cue starts. Null plays none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<USoundBase> DashCueSound;

	/** Outline palette style he wears during a dash cue. None, or a name the palette lacks, keeps his outline. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	FName DashCueOutlineStyle = TEXT("EnemyCue");

	/** Time between legs of a dash chain (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.05"))
	float DashLegGap = 0.3f;

	/** Most legs in a rush chain. The last leg lands point blank when it reaches the threat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "1"))
	int32 RushDashLegs = 3;

	/** Angle between a rush leg and the line to the threat. Legs alternate sides (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float RushLegAngle = 35.0f;

	/**
	 * Walk time to a cover spot above which he dashes part of the way (s). A move beyond side step range also dashes when he flees
	 * or the threat sees a quarter or more of the path.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float HopMinWalkTime = 2.5f;

	/** Most legs he dashes toward a cover spot before walking the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "1"))
	int32 HopDashLegs = 2;

	/** Chance that he dashes sideways when hit or aimed at away from cover (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EvadeChance = 0.3f;

	/** Shortest time between two evades (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float EvadeCooldown = 5.0f;

	/** Chance that he dashes out of cover to fire instead of peeking (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PopOutChance = 0.3f;

	/** Length of the dash out of cover to fire (cm, at least the dash planner's 150 cm shortest leg). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "150.0", Units = "cm"))
	float PopOutDistance = 250.0f;

	/** Chance that he charges on each push opening (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PushWeight = 0.3f;

	/** Largest threat distance at which an opening starts a push (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushDistance = 1500.0f;

	/** Shortest time between two of his pushes (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushCooldown = 8.0f;

	/** Time after a push opening he passed up before he rolls PushWeight again (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushRetryTime = 2.0f;

	/** Threat health fraction at or below which the threat counts as an opening (0 to 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PushHealthFraction = 0.4f;

	/** Time the threat must go without aiming at him, exposed or hidden, to count as an opening (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushUnaimedTime = 2.0f;

	/** Base weight of firing at once when the threat comes close. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ClampMin = "0.0"))
	float SnapFireWeight = 1.0f;

	/** Base weight of falling back to cover when the threat comes close. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ClampMin = "0.0"))
	float FleeWeight = 1.0f;

	/** Base weight of charging the threat when it comes close. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ClampMin = "0.0"))
	float RushWeight = 1.0f;

	/** Distances and weights for this enemy's cover searches. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover")
	FOxiCoverSettings CoverSettings;
};
