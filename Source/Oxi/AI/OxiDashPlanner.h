// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OxiDashPlanner.generated.h"

class ACharacter;

/** Dash pattern the oxi.ai.dash console variable forces. */
enum class EOxiForcedDash : uint8
{
	/** Profiles decide. */
	None,
	/** No enemy dashes. */
	Off,
	/** Pushes ignore openings and the push weight. */
	Rush,
	/** Every cover move beyond a sidestep dashes. */
	Hop,
	/** Every hit or aim away from cover evades, cooldown permitting. */
	Evade,
	/** Every peek pops out when a side sees the threat. */
	PopOut,
};

/** Why a planned dash leg failed. */
UENUM(BlueprintType)
enum class EOxiDashLegReject : uint8
{
	None,
	/** No navmesh lies near the landing point. */
	OffNavmesh,
	/** A wall, ledge or cover cuts the navmesh between start and landing. */
	PathBlocked,
	/** The dasher's capsule overlaps something at the landing point. */
	NoRoom,
	/** The landing point lies closer to the threat than allowed. */
	TooCloseToThreat,
	/** The landing lies beyond the dash distance from the start. */
	TooFar,
	/** The landing lies no closer to the threat than the start, on a leg that must close in. */
	NotCloser,
};

/** What FindDashLeg looks for. */
struct FOxiDashLegQuery
{
	/** Direction the leg heads in 2D. */
	FVector Direction = FVector::ZeroVector;

	/** Longest leg tried (cm). */
	float Length = 0.0f;

	/** Actor the landing is measured against. Null skips both threat checks. */
	const AActor* Threat = nullptr;

	/** Closest the landing may lie to Threat in 2D (cm). */
	float MinThreatDistance = 0.0f;

	/** Largest turn from Direction a leg may take (degrees). */
	float MaxTurn = 0.0f;

	/** The landing must lie closer to Threat in 2D than the start. */
	bool bMustCloseOnThreat = false;
};

/** Checks for planned dash legs. */
UCLASS()
class OXI_API UOxiDashPlanner : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Checks a dash leg for Dasher from Start to Target, both capsule centers. Fills OutLanding with the capsule center on the navmesh
	 * under Target, or where the path stops within 30 cm short of it. Rejects a landing outside Dasher's dash range from Start, as
	 * UOxiDashAbility::IsInTeleportRange measures it, and a landing within MinThreatDistance of Threat in 2D (cm).
	 * A null Threat skips the threat check.
	 */
	UFUNCTION(BlueprintCallable, Category = "Oxi|AI")
	static EOxiDashLegReject CheckDashLeg(const ACharacter* Dasher, FVector Start, FVector Target, const AActor* Threat,
		float MinThreatDistance, FVector& OutLanding);

	/**
	 * Finds a passing leg for Dasher from its location for Query. Tries turns in 20 degree steps up to Query.MaxTurn at 1, 0.75
	 * and 0.5 times Query.Length, nearest first, and skips legs shorter than 150 cm. Fills OutLanding and returns true on the first
	 * leg CheckDashLeg passes that also meets Query.bMustCloseOnThreat. Returns false for a null Dasher.
	 */
	static bool FindDashLeg(const ACharacter* Dasher, const FOxiDashLegQuery& Query, FVector& OutLanding);

	/** Returns the pattern oxi.ai.dash forces. None for an empty or unknown value. */
	static EOxiForcedDash GetForcedDash();
};
