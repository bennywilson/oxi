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

	/** Picks the spot that hides him best with no regard for range, peek or his current spot. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bFlee = false;

	/** Spot he walks to. */
	TWeakObjectPtr<UOxiCoverSpotComponent> TargetSpot;

	/** Time since the state entered (s). */
	float ElapsedTime = 0.0f;

	/** Strafes to the spot while facing the threat instead of running. */
	bool bStrafe = false;

	/** Fires at the threat while strafing. */
	bool bFireWhileMoving = false;

	/** Time since the state entered at which the next shot on the move fires (s). */
	float NextShotTime = 0.0f;

	/** His movement component's MaxWalkSpeed before strafing (cm/s). */
	float SavedMaxWalkSpeed = 0.0f;
};

/**
 * Reserves a cover spot and walks the soldier to it. Takes the cover component's best spot, or with bFlee a fresh search for
 * the spot that hides him best. A spot on his own cover within side step range he reaches by strafing while facing the threat.
 * With the threat within the profile's StrafeMoveDistance he strafes facing the threat and fires as he goes.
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
};

USTRUCT()
struct FOxiFireBurstTaskInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that fires. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;

	/** Fires from where he stands in the open pose, with no regard for his cover spot. */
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
 * From cover he fires over or around it. He needs line of sight, or from cover a peek point that sees the threat.
 * Succeeds after the burst or when the clip runs dry. Fails without a weapon, ammo, a view of the threat or a needed shoot token.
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

/** Plays the reload pose for the profile's reload time, then fills the clip. Succeeds at once with a full clip or no weapon. */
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
};

/** Holds the hide pose for his cover type, or the open idle pose without cover, turned toward the threat. Runs until the state exits. */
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
};

/**
 * Leaves cover and runs at the threat. Succeeds within StopDistance of it, when the run stops, or after MaxTime.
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
};
