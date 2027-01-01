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

	/** Distance inside which the threat counts as close when it approaches faster than ThreatCloseSpeed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatCloseDistance = 600.0f;

	/** Approaching speed above which the threat counts as close inside ThreatCloseDistance (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatCloseSpeed = 150.0f;

	/** The threat aims at the enemy when the enemy lies within this angle of the threat's view direction (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float ThreatAimAngle = 5.0f;

	/** Time the threat must keep aiming at the enemy before the enemy counts as aimed at (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatAimedTime = 0.3f;

	/** A hit that lands within this time of the previous hit gets no evade roll (s). Every hit restarts this time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatJustHitTime = 0.5f;

	/** Distance from the threat's dash end within which the enemy gets AI.Threat.DashLanding (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ThreatDashLandingDistance = 600.0f;

	/** Shortest time between two reaction events, AI.Threat.Close or AI.Threat.DashLanding (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Threat", meta = (ClampMin = "0.0"))
	float ReactionCooldown = 4.0f;

	/** Fewest shots in one burst. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "1"))
	int32 BurstShotsMin = 3;

	/** Most shots in one burst. Values below BurstShotsMin act as BurstShotsMin. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "1"))
	int32 BurstShotsMax = 5;

	/** Time between shots in a burst (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.05"))
	float ShotInterval = 0.25f;

	/** Time from raising the weapon to the first shot (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float BurstRaiseTime = 0.3f;

	/** Shots aim at where the threat was this long ago (s, clamped to 0.5). */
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

	/** Shortest time a timed Hide holds before the enemy peeks (s). The squad posture's Hide scale multiplies the rolled time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float HideTimeMin = 1.0f;

	/**
	 * Longest time a timed Hide holds before the enemy peeks (s). Values below HideTimeMin act as HideTimeMin.
	 * The squad posture's Hide scale multiplies the rolled time.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float HideTimeMax = 2.0f;

	/** Largest threat distance at which the enemy strafes between cover while facing the threat (cm). 0 means always run. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float StrafeMoveDistance = 800.0f;

	/** Walk speed while strafing between cover (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "50.0"))
	float StrafeMoveSpeed = 300.0f;

	/** Fires at the threat while strafing between cover when the threat is in view. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	bool bFireWhileStrafing = true;

	/** Time between shots while strafing between cover (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.05"))
	float StrafeShotInterval = 0.5f;

	/** Farthest an open strafe goes from where it started (cm). 0 holds the enemy in place, firing at the threat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0", Units = "cm"))
	float OpenStrafeRadius = 600.0f;

	/** Time an open strafe runs before it succeeds (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float OpenStrafeTime = 3.0f;

	/** Lets the enemy dash in rushes, cover moves, evades and pop-outs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	bool bCanDash = true;

	/** Time the enemy holds still before the first leg of a dash chain (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float DashTelegraphTime = 0.2f;

	/** Sound played when a dash telegraph starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<USoundBase> DashTelegraphSound;

	/** Outline palette style the enemy wears during a dash telegraph. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	FName DashTelegraphOutlineStyle = TEXT("EnemyTelegraph");

	/** Time between legs of a dash chain (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.05"))
	float DashLegGap = 0.3f;

	/** Most legs in a rush chain. A leg that can reach the threat lands at the rush's stop distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "1"))
	int32 RushDashLegs = 3;

	/** Angle between a rush leg and the line to the threat (degrees). Legs alternate sides. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float RushLegAngle = 35.0f;

	/**
	 * Walk time to a cover spot above which the enemy dashes part of the way (s). A move beyond side step range also dashes when
	 * fleeing or when the threat sees more than a quarter of the path.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float CoverDashMinWalkTime = 2.5f;

	/** Most legs dashed toward a cover spot before walking the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "1"))
	int32 CoverDashLegs = 2;

	/** Chance of a sideways dash when hit or aimed at away from cover (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EvadeChance = 0.3f;

	/** Shortest time between two evades (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float EvadeCooldown = 5.0f;

	/** Chance of dashing out of cover to fire instead of peeking (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PopOutChance = 0.3f;

	/** Length of the dash out of cover to fire (cm, at least 150). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "150.0", Units = "cm"))
	float PopOutDistance = 250.0f;

	/** Chance of charging on each push opening (0 never, 1 always). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PushWeight = 0.3f;

	/** Largest threat distance at which an opening starts a push (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushDistance = 1500.0f;

	/** Shortest time between two pushes by the same enemy (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushCooldown = 8.0f;

	/** Time after a passed-up push opening before PushWeight rolls again (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0"))
	float PushRetryTime = 2.0f;

	/** Threat health fraction at or below which the threat counts as an opening (0 to 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Push", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PushHealthFraction = 0.4f;

	/** Time without the threat aiming at the enemy that counts as an opening (s). Aim counts whether or not the enemy is exposed. */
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

	/** Searches for and moves to cover. False keeps the enemy in the open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover")
	bool bTakesCover = true;

	/** Distances and weights for this enemy's cover searches. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover")
	FOxiCoverSettings CoverSettings;
};
