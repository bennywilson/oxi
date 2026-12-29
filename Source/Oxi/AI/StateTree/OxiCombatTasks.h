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
	 * Picks the spot that hides the soldier best with no regard for range, peek or the current spot. With the threat within the
	 * profile's StrafeMoveDistance, spots straight away from it score lower.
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

	/** Time since the state entered at which the next shot on the move fires (s). */
	float NextShotTime = 0.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). */
	float SavedMaxWalkSpeed = 0.0f;

	/** The target spot is on the cover held when the state entered. */
	bool bSameCover = false;

	/** Dash legs left before walking the rest. 0 once walking. */
	int32 DashLegsLeft = 0;

	/** Time since the state entered at which the next dash leg goes (s). */
	float NextDashTime = 0.0f;
};

/**
 * Reserves a cover spot and walks the soldier to it. With a threat a fresh cover search picks the spot, weighted by bFlee or the
 * squad area. Without a threat the cover component's best spot wins. A spot on the soldier's own cover within side step range
 * (350 cm) is reached by strafing while facing the threat. With the threat within the profile's StrafeMoveDistance the soldier
 * strafes facing the threat and fires along the way. Beyond side step range the soldier dashes part of the way first when fleeing,
 * when the walk takes longer than the profile's HopMinWalkTime, or when the threat sees a quarter or more of the path.
 * Succeeds on arrival in the hide pose. Fails without a spot, a reservation or a path.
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
	 * Starts the walk to SpotLocation, strafing facing Threat when in range. Releases the soldier's cover and returns false without a path.
	 * Soldier must not be null. A null Threat walks without facing it.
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

	/** Fires from where the soldier stands in the open pose, with no regard for the cover spot. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bPointBlank = false;

	/** Waits for a squad shoot token before firing. Off for reactions, which fire at once. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bNeedsShootToken = true;

	/** Soldier holding a shoot token for this burst. Null without one. */
	TWeakObjectPtr<const AActor> ShootTokenHolder;

	/** Shots fired this burst. */
	int32 ShotsFired = 0;

	/** Time since the state entered at which the next shot fires (s). */
	float NextShotTime = 0.0f;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;
};

/**
 * Faces the threat, raises the weapon and fires the profile's burst at where the threat was the profile's aim lag ago.
 * From cover the soldier fires over or around it. Entry needs a clear trace from the soldier's eyes to the threat's, or from cover a
 * peek point that sees the threat. The soldier counts as in cover within 75 cm of the held spot.
 * Succeeds after the burst or when the weapon needs a reload. Fails without a weapon, with a weapon that needs a reload,
 * without a view of the threat or without a needed shoot token.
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

	/** Succeeds after a random time between the profile's HideTimeMin and HideTimeMax. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bTimed = false;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Time the timed hide holds (s). */
	float Duration = 0.0f;
};

/**
 * Holds the hide pose for the soldier's cover type, or the open idle pose without cover, turned toward the threat.
 * Runs until the state exits, or with bTimed succeeds after the profile's hide time.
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

	/** Rolls the profile's PushWeight for the squad push and fails without it. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bPush = false;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Holds the squad push this rush. */
	bool bHoldsPush = false;

	/** Dash legs left in the rush chain. 0 once running. */
	int32 DashLegsLeft = 0;

	/** Time since the state entered at which the next dash leg goes (s). */
	float NextDashTime = 0.0f;

	/** Side of the line to the threat the next leg turns to (1 or -1). */
	float DashSide = 1.0f;
};

/**
 * Leaves cover and closes on the threat. With the profile's bCanDash and a dash charge the soldier holds still for the profile's
 * telegraph time, then dashes legs that zig-zag in. Each leg lands closer to the threat. The soldier runs when a leg finds no clear
 * landing or the chain ends short. Succeeds when a leg lands within StopDistance plus 100 cm of the threat, when the run comes
 * within StopDistance or stops, or after MaxTime.
 * Fails without a threat, or with bPush when the push roll or token fails.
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

	/** Time since the state entered at which the next strafe point is picked (s). */
	float NextMoveTime = 0.0f;

	/** Time since the state entered at which the next moving shot goes (s). */
	float NextShotTime = 0.0f;

	/** Center of the leash, where the strafe started. */
	FVector Anchor = FVector::ZeroVector;

	/** Side of the line to the threat the next strafe point lies on (1 or -1). */
	float Side = 1.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). 0 until the strafe starts. */
	float SavedMaxWalkSpeed = 0.0f;

	/** The strafe started. False while waiting for a threat. */
	bool bStarted = false;
};

/**
 * Strafes in the open facing the threat. Holds the open idle pose until there is a threat.
 * Each point lies 2 to 4 m to a side, nudged toward the profile's preferred range
 * and kept within the profile's OpenLeashRadius of the start. Picks a new point at least every second and fires
 * moving shots with line of sight. Succeeds after the profile's OpenStrafeTime or when the weapon needs a reload.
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

	/** Landing beside cover the out dash goes to, checked on entry. */
	FVector Landing = FVector::ZeroVector;
};

/**
 * Out: on a roll of the profile's PopOutChance with two dash charges, holds still for the profile's telegraph time, then dashes
 * sideways from the held spot to a landing that sees the threat. Keeps the spot. Fails when the roll fails or no side sees the threat.
 * Back: dashes to the held spot, or walks there when the leg is blocked. Succeeds at the spot in the hide pose.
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
