// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "OxiCoverQuery.generated.h"

class AOxiCharacter;
class AOxiCover;
class UOxiCoverSpotComponent;

/** Tuning for cover spot scoring. Each weight scales a term from 0 to 1. A weight of 0 turns its term off. */
USTRUCT(BlueprintType)
struct FOxiCoverSettings
{
	GENERATED_BODY()

	/** Distance from the threat that the range term rewards most (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "1.0"))
	float PreferredRange = 1000.0f;

	/** Distance from the threat inside which spots are rejected (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float MinThreatDistance = 300.0f;

	/** Straight-line distance from the querier beyond which spots are rejected. The distance term reaches 0 here (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "1.0"))
	float SearchDistance = 2000.0f;

	/** Distance from another character's spot at which the spacing term reaches 1 (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "1.0"))
	float SpacingDistance = 300.0f;

	/** Score by which a new spot must beat the current spot to count as better. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float SwitchMargin = 0.5f;

	/** Time a soldier stays at a reached spot before a merely better spot can draw the soldier away (s). Compromised spots ignore it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float MinHoldTime = 3.0f;

	/** Weight of the term for a short path to the spot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float DistanceWeight = 1.0f;

	/** Weight of the term for a spot near PreferredRange from the threat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float RangeWeight = 1.0f;

	/** Weight of the term for a path the threat can't see. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float PathWeight = 1.0f;

	/** Weight of the term for distance from other characters' spots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float SpacingWeight = 0.5f;

	/** Weight of the term for a spot inside the query's area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float AreaWeight = 1.0f;

	/** Weight of the bonus for the querier's current spot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float StickinessWeight = 0.3f;

	/** Weight of the term for a spot whose peek points see the threat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.0"))
	float PeekWeight = 1.0f;
};

/** What a cover search asks for. */
USTRUCT()
struct FOxiCoverQuery
{
	GENERATED_BODY()

	/** Character looking for cover. Its own spot doesn't count as taken. */
	UPROPERTY()
	TObjectPtr<AOxiCharacter> Querier = nullptr;

	/** Pawn the spot must hide from. */
	UPROPERTY()
	TObjectPtr<APawn> Threat = nullptr;

	/** Distances and weights for this search. */
	UPROPERTY()
	FOxiCoverSettings Settings;

	/** Center of the area the area term rewards. */
	UPROPERTY()
	FVector AreaCenter = FVector::ZeroVector;

	/** Radius of the area the area term rewards (cm). 0 means anywhere. */
	UPROPERTY()
	float AreaRadius = 0.0f;

	/** Score a spot straight away from the threat loses, scaled by its straight-back term. 0 turns the penalty off. */
	UPROPERTY()
	float StraightBackPenalty = 0.0f;
};

/** Why a cover search rejected a spot. */
UENUM(BlueprintType)
enum class EOxiCoverReject : uint8
{
	/** The spot passed every gate. */
	None,
	/** Another character holds the spot. */
	Taken,
	/** The spot's cover is broken. */
	Broken,
	/** The spot is farther than the search distance. */
	TooFar,
	/** The spot is past the threat, beside it, or inside its minimum distance. */
	WrongSide,
	/** A trace from the threat's eyes reaches the spot's head or chest point. */
	Visible,
	/** No navigation path leads to the spot. */
	Unreachable,
};

/** One spot's result from a cover search. Terms hold unweighted values from 0 to 1. */
USTRUCT(BlueprintType)
struct FOxiCoverSpotScore
{
	GENERATED_BODY()

	/** Spot this result rates. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UOxiCoverSpotComponent> Spot = nullptr;

	/** Cover that owns Spot. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<AOxiCover> Cover = nullptr;

	/** First gate the spot failed. None when it passed every gate. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	EOxiCoverReject Reject = EOxiCoverReject::None;

	/** Weighted sum of the terms less the query's straight-back penalty. 0 for a rejected spot. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Score = 0.0f;

	/** 1 at the querier and 0 at the search distance. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Distance = 0.0f;

	/** 1 at the preferred range from the threat. Falls to 0 at twice that range or at the threat. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Range = 0.0f;

	/** Share of the path to the spot that the threat can't see. 1 until the path is checked. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Path = 0.0f;

	/** Distance to the nearest spot another character holds, over the spacing distance (clamped to 1). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Spacing = 0.0f;

	/** 1 inside the query's area or with no area. Falls to 0 at twice the area's radius. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Area = 0.0f;

	/** 1 for the querier's current spot, else 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Stickiness = 0.0f;

	/** Best visibility of the threat from the spot's peek points. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float Peek = 0.0f;

	/** 1 for a spot straight away from the threat as seen from the querier. Falls to 0 at 45 degrees off that line. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float StraightBack = 0.0f;

	/** Navigation path length to the spot. Straight-line distance until the path is checked (cm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	float PathLength = 0.0f;

	/** The search found a navigation path to the spot and checked it against the threat's view. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	bool bPathChecked = false;

	/** The threat can see part of the checked path. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cover")
	bool bPathExposed = false;
};
