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
	/** The soldier stands at a held cover spot that passes every cover gate. See AOxiCharacter::IsAtCoverSpot. */
	HoldsSafeSpot,
	/**
	 * The soldier's cover component found a better spot, or the soldier holds a spot and stands away from it.
	 * See UOxiCoverComponent::HasBetterSpot and AOxiCharacter::IsAtCoverSpot.
	 */
	HasBetterSpot,
	/** The soldier's weapon needs a reload. */
	NeedsReload,
	/** A push is allowed and the threat is within PushDistance while reloading, short of a dash charge, hurt or not aiming at the soldier. */
	HasPushOpening,
	/** The soldier noticed the threat, took a hit, or a squadmate's alert arrived. */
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

/** Tests one fact about the soldier, the soldier's cover or the threat. */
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
	/** Fires at once from where the soldier stands. */
	SnapFire,
	/** Falls back to the spot that hides the soldier best. */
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
 * Scores one reaction from the profile's base weight and the threat snapshot (0 to 1).
 * - SnapFire rises when the soldier is loaded, faces the threat and isn't aimed at.
 * - Flee rises when the soldier needs a reload, is hurt or is aimed at.
 * - Rush rises when the threat reloads, is hurt or lacks a full dash charge.
 * Flee and Rush also scale with the squad posture.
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
