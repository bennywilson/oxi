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
	 * Flees instead of keeping to the squad area. The search ignores range, peek, the current spot and the squad area.
	 */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bFlee = false;

	/** Spot the soldier moves to. */
	TWeakObjectPtr<UOxiCoverSpotComponent> TargetSpot;

	/** Time since the state was entered (s). */
	float ElapsedTime = 0.0f;

	/** Strafes to the spot while facing the threat. */
	bool bStrafe = false;

	/** Fires at the threat while strafing. */
	bool bFireWhileMoving = false;

	/** ElapsedTime at which the next moving shot fires (s). */
	float NextShotTime = 0.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). */
	float SavedMaxWalkSpeed = 0.0f;

	/** TargetSpot belongs to the cover the soldier held when the state was entered. */
	bool bSameCover = false;

	/** Dash legs left before TryStartMoveToSpot takes over. */
	int32 DashLegsLeft = 0;

	/** ElapsedTime at which the next dash leg goes (s). */
	float NextDashTime = 0.0f;
};

/**
 * Reserves a cover spot and moves the soldier to it. A fresh cover search picks the spot for bFlee or the squad area.
 * - A side step to a spot on the soldier's own cover within 350 cm strafes facing the threat.
 * - Within StrafeMoveDistance of the threat, the soldier strafes facing the threat and fires when bFireWhileStrafing is set.
 * - Beyond 350 cm, the soldier first dashes part of the way when fleeing, when the walk takes longer than CoverDashMinWalkTime or when
 *   the threat sees more than a quarter of the path.
 * Succeeds on arrival in the hide pose. Fails without a threat, a spot, a reservation or a path, or after 8 s.
 * On exit, releases the held spot unless the soldier is at it. See AOxiCharacter::IsAtCoverSpot.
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
	 * Starts the move to SpotLocation. The soldier runs there, or strafes facing Threat on a side step or within StrafeMoveDistance of Threat.
	 * Returns false without a path.
	 */
	static bool TryStartMoveToSpot(FInstanceDataType& OutData, class AOxiAICharacter* Soldier, APawn* Threat, const FVector& SpotLocation);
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

	/** The soldier took a shoot token on entry and returns it on exit. */
	bool bHasShootToken = false;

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
 * Faces the threat, raises the weapon and fires the profile's burst at where the threat was AimLag ago. Succeeds after the
 * burst, when the weapon needs a reload or when the threat is gone. Fails on entry without a weapon, with a weapon that needs
 * a reload, without a view of the threat or without a needed shoot token.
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

	/** Controller of the hiding soldier. */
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
 * Turns toward the threat and holds the hide pose for the cover type. Runs until the state exits unless bTimed is set.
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

	/** Controller of the rushing soldier. */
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
 * Leaves cover and closes on the threat.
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
	/** Starts the run at Threat. Returns false without a path. */
	static bool TryStartRun(FInstanceDataType& OutData, class AOxiAICharacter* Soldier, APawn* Threat);
};

USTRUCT()
struct FOxiStrafeTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the strafing soldier. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** ElapsedTime at which the next strafe point is picked (s). */
	float NextMoveTime = 0.0f;

	/** ElapsedTime at which the next moving shot fires (s). */
	float NextShotTime = 0.0f;

	/** Where the strafe started. Strafe points stay within OpenStrafeRadius of Anchor. */
	FVector Anchor = FVector::ZeroVector;

	/** Side of the line to the threat the next strafe point lies on (1 or -1). */
	float Side = 1.0f;

	/** MaxWalkSpeed of the soldier's movement component before strafing (cm/s). 0 until the strafe starts. */
	float SavedMaxWalkSpeed = 0.0f;

	/** The strafe started. False while waiting for a threat. */
	bool bStarted = false;
};

/**
 * Strafes in the open facing the threat. Holds in place when the profile's OpenStrafeRadius is 0.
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
	/** Sets Anchor to Soldier's location, sets the strafe speed and faces Threat. Soldier and Threat must not be null. */
	static void StartStrafe(FInstanceDataType& OutData, class AOxiAICharacter* Soldier, APawn* Threat);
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
 * Dashes one leg sideways off the threat's aim, to the side with more room.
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
