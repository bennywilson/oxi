// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Tasks/StateTreeAITask.h"
#include "OxiCombatTasks.generated.h"

class AAIController;
class UOxiCoverSpotComponent;

USTRUCT()
struct FOxiMoveToCoverTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that moves. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/**
	 * Flees to cover. The search ignores range, peek, the current spot and the squad area. With the threat within StrafeMoveDistance,
	 * spots straight away from it score lower.
	 */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bFlee = false;

	/** Spot the soldier walks to. */
	TWeakObjectPtr<UOxiCoverSpotComponent> TargetSpot;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Strafes to the spot while facing the threat instead of running. */
	bool bStrafe = false;

	/** Fires at the threat while strafing. */
	bool bFireWhileMoving = false;

	/** ElapsedTime at which the next moving shot fires (s). */
	float NextShotTime = 0.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). */
	float SavedMaxWalkSpeed = 0.0f;

	/** The target spot is on the cover held when the state entered. */
	bool bSameCover = false;

	/** Dash legs left before walking the rest. 0 once walking. */
	int32 DashLegsLeft = 0;

	/** ElapsedTime at which the next dash leg goes (s). */
	float NextDashTime = 0.0f;
};

/**
 * Reserves a cover spot and moves the soldier to it. With a threat, a fresh cover search picks the spot for bFlee or the squad
 * area. Without a threat, the cover component's best spot wins.
 * - A side step to a spot on the soldier's own cover within 350 cm strafes facing the threat.
 * - Within StrafeMoveDistance of the threat, the soldier strafes facing the threat and fires when bFireWhileStrafing is set.
 * - Beyond 350 cm, the soldier first dashes part of the way when fleeing, when the walk takes longer than CoverDashMinWalkTime or when
 *   the threat sees more than a quarter of the path.
 * Succeeds on arrival in the hide pose. Fails without a spot, a reservation or a path, or after 8 s.
 */
USTRUCT(meta = (DisplayName = "Move To Cover", Category = "Oxi"))
struct FOxiMoveToCoverTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiMoveToCoverTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

private:
	/**
	 * Starts the walk to SpotLocation. The soldier strafes facing Threat on a side step or within StrafeMoveDistance of Threat.
	 * Returns false and releases the soldier's cover without a path. Soldier must not be null. Threat may be null.
	 */
	static bool StartWalkToSpot(FInstanceDataType& Data, class AOxiAICharacter* Soldier, APawn* Threat, const FVector& SpotLocation);
};

USTRUCT()
struct FOxiFireBurstTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that fires. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Fires in the open pose from where the soldier stands and ignores the cover spot. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bPointBlank = false;

	/** Takes a shoot token on entry and fails without one. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bNeedsShootToken = true;

	/** Soldier holding a shoot token for this burst. Null without one. */
	TWeakObjectPtr<const AActor> ShootTokenHolder;

	/** Shots this burst fires. */
	int32 BurstShots = 0;

	/** Shots fired this burst. */
	int32 ShotsFired = 0;

	/** ElapsedTime at which the next shot fires (s). */
	float NextShotTime = 0.0f;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;
};

/**
 * Faces the threat, raises the weapon and fires the profile's burst at where the threat was AimLag ago. At the held cover spot the
 * soldier fires over crouch cover or leans around tall cover. Needs a clear trace from the soldier's eyes to the threat's eyes,
 * or a peek point at the spot that sees the threat. Succeeds after the burst, when the weapon needs a reload or when the threat is
 * gone. Fails on entry without a weapon, with a weapon that needs a reload, without a view of the threat or without a needed
 * shoot token.
 */
USTRUCT(meta = (DisplayName = "Fire Burst", Category = "Oxi"))
struct FOxiFireBurstTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiFireBurstTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct FOxiReloadTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that reloads. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;
};

/**
 * Plays the reload pose for the profile's reload time, then refills the weapon's ammo.
 * Succeeds at once with full ammo, with a weapon that never reloads or without a weapon.
 */
USTRUCT(meta = (DisplayName = "Reload", Category = "Oxi"))
struct FOxiReloadTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiReloadTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

USTRUCT()
struct FOxiHideTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that hides. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Succeeds after a random time between HideTimeMin and HideTimeMax, scaled by the squad posture. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bTimed = false;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Time the timed hide holds (s). */
	float Duration = 0.0f;
};

/**
 * Turns toward the threat and holds the hide pose for the soldier's cover type. Holds the open idle pose without cover.
 * Runs until the state exits unless bTimed is set.
 */
USTRUCT(meta = (DisplayName = "Hide", Category = "Oxi"))
struct FOxiHideTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiHideTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

USTRUCT()
struct FOxiRushTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that rushes. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Distance from the threat at which the rush ends (cm). */
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0.0"))
	float StopDistance = 200.0f;

	/** Longest the rush runs (s). */
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0.0"))
	float MaxTime = 2.5f;

	/** Starts a push on entry with the soldier's push chance and fails when the push doesn't start. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bPush = false;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** This rush started a push and ends it on exit. */
	bool bHoldsPush = false;

	/** Dash legs left in the rush chain. 0 once running. */
	int32 DashLegsLeft = 0;

	/** ElapsedTime at which the next dash leg goes (s). */
	float NextDashTime = 0.0f;

	/** Side of the line to the threat the next leg turns to (1 or -1). */
	float DashSide = 1.0f;
};

/**
 * Leaves cover and closes on the threat. With bCanDash and a dash charge, the soldier holds still for DashTelegraphTime and then
 * dashes legs that zig-zag toward the threat. The soldier runs the rest when a leg finds no clear landing or the legs run out.
 * Succeeds within StopDistance of the threat (StopDistance + 100 cm after a dash), when the run stops or after MaxTime.
 * Fails without a threat, or with bPush when the push doesn't start.
 */
USTRUCT(meta = (DisplayName = "Rush", Category = "Oxi"))
struct FOxiRushTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiRushTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

private:
	/** Starts the run at Threat. Returns false without a path. Soldier and Threat must not be null. */
	static bool StartRun(FInstanceDataType& Data, class AOxiAICharacter* Soldier, APawn* Threat);
};

USTRUCT()
struct FOxiStrafeTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that strafes. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** ElapsedTime at which the next strafe point is picked (s). */
	float NextMoveTime = 0.0f;

	/** ElapsedTime at which the next moving shot fires (s). */
	float NextShotTime = 0.0f;

	/** Where the strafe started. Center of the leash. */
	FVector Anchor = FVector::ZeroVector;

	/** Side of the line to the threat the next strafe point lies on (1 or -1). */
	float Side = 1.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). 0 until the strafe starts. */
	float SavedMaxWalkSpeed = 0.0f;

	/** The strafe started. False while waiting for a threat. */
	bool bStarted = false;
};

/**
 * Strafes in the open facing the threat. Holds the open idle pose until there is a threat. Walks to a new point at least every
 * second. Each point lies 2 to 4 m to one side, up to 3 m nearer the cover PreferredRange, and within OpenStrafeRadius of the start.
 * Fires every StrafeShotInterval while the soldier sees the threat. Succeeds after OpenStrafeTime, when the weapon needs a reload
 * or when the threat is gone.
 */
USTRUCT(meta = (DisplayName = "Strafe", Category = "Oxi"))
struct FOxiStrafeTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiStrafeTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

private:
	/** Anchors the leash at Soldier's location, sets the strafe speed and faces Threat. Soldier and Threat must not be null. */
	static void StartStrafe(FInstanceDataType& Data, class AOxiAICharacter* Soldier, APawn* Threat);
};

USTRUCT()
struct FOxiEvadeTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that evades. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;
};

/**
 * Dashes one leg sideways off the threat's aim, to the side with more room. Releases the soldier's cover first.
 * Succeeds after the dash. Fails without a threat, a dash charge or a clear leg on either side.
 */
USTRUCT(meta = (DisplayName = "Evade", Category = "Oxi"))
struct FOxiEvadeTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiEvadeTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct FOxiPopOutTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that pops out. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Returns to the held cover spot instead of leaving it. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bBack = false;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Landing of the out dash, picked on entry. */
	FVector Landing = FVector::ZeroVector;
};

/**
 * Dashes out from the held cover spot to fire, or back to it with bBack. The soldier keeps the spot while out.
 * Out: needs the soldier at the spot, two dash charges and a roll of PopOutChance. Holds still for DashTelegraphTime, then dashes
 * up to PopOutDistance sideways to a landing that sees the threat. Fails when a need is unmet or neither side sees the threat.
 * Back: dashes to the spot, or walks there when the leg is blocked. Succeeds at the spot in the hide pose. Fails when the walk
 * stops short or takes longer than 3 s.
 */
USTRUCT(meta = (DisplayName = "Pop Out", Category = "Oxi"))
struct FOxiPopOutTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiPopOutTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
