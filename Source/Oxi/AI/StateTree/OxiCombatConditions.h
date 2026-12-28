// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Conditions/StateTreeAIConditionBase.h"
#include "StateTreeConsiderationBase.h"
#include "OxiCombatConditions.generated.h"

class AAIController;

/** What FOxiSoldierCondition tests. */
UENUM()
enum class EOxiSoldierCheck : uint8
{
	/** He holds a cover spot that passes every cover gate. */
	HoldsSafeSpot,
	/** His cover component found a better spot. */
	HasBetterSpot,
	/** His clip is empty. */
	NeedsReload,
	/** A trace from his eyes reaches the threat. */
	HasLineOfSight,
	/** The threat is inside his close range. */
	IsThreatClose,
	/** The threat is within his push distance and reloading, without a dash charge, hurt or not aiming at him, and he may push. */
	HasPushOpening,
	/** He noticed the threat, took a hit, or a squadmate's alert reached him. */
	IsAlerted,
};

USTRUCT()
struct FOxiSoldierConditionInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier tested. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;
};

/** Tests one fact about the soldier, his cover or his threat. */
USTRUCT(meta = (DisplayName = "Soldier Check", Category = "Oxi"))
struct FOxiSoldierCondition : public FStateTreeAIConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiSoldierConditionInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	/** Fact to test. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	EOxiSoldierCheck Check = EOxiSoldierCheck::HoldsSafeSpot;

	/** Passes when the fact is false. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bInvert = false;
};

/** Reactions a soldier picks from when the threat comes close. */
UENUM()
enum class EOxiReaction : uint8
{
	/** Fires at once from where he stands. */
	SnapFire,
	/** Falls back to the spot that hides him best. */
	Flee,
	/** Charges the threat. */
	Rush,
};

USTRUCT()
struct FOxiReactionConsiderationInstanceData
{
	GENERATED_BODY()

	/** Controller of the soldier that reacts. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;
};

/**
 * Scores one reaction from the profile's base weight and the threat snapshot. SnapFire rises when he's loaded and facing the threat
 * and the threat isn't aiming at him. Flee rises with an empty clip, lost health or the threat's aim. Rush rises when the threat
 * reloads, is hurt or has no dash charge.
 */
USTRUCT(meta = (DisplayName = "Reaction Weight", Category = "Oxi"))
struct FOxiReactionConsideration : public FStateTreeConsiderationCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiReactionConsiderationInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	/** Reaction to score. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	EOxiReaction Reaction = EOxiReaction::SnapFire;

protected:
	virtual float GetScore(FStateTreeExecutionContext& Context) const override;
};
