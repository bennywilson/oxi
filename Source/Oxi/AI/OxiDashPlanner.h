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
	CoverDash,
	/** Every hit or aim away from cover evades when the evade cooldown allows. */
	Evade,
	/** Every peek pops out when a side sees the threat. */
	PopOut,
};

/** Why a planned dash leg failed. */
UENUM(BlueprintType)
enum class EOxiDashLegReject : uint8
{
	None,
	/** No navmesh lies under the start or the target. */
	OffNavmesh,
	/** A wall, ledge or cover cuts the navmesh between start and landing. */
	PathBlocked,
	/** The dasher's capsule overlaps something at the landing point. */
	NoRoom,
	/** The landing lies within MinThreatDistance of the threat in 2D. */
	TooCloseToThreat,
	/** The landing lies outside the dasher's teleport range from the start. */
	TooFar,
	/** The landing lies no closer to the threat than the start, on a leg that must close in. */
	NotCloser,
};

/** What TryFindDashLeg looks for. */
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
	 * Checks a dash leg for Dasher from Start to Target, both capsule centers. Returns the first check that fails, or None.
	 * OutLanding gets the capsule center resting on the floor at Target. A Target off the navmesh, or past where a navmesh raycast stops
	 * up to 30 cm short of it, lands 10 cm inside the navmesh edge.
	 * The landing must lie within Dasher's teleport range of Start, fit the capsule and lie at least MinThreatDistance from Threat
	 * in 2D (cm). A null Threat skips the threat check.
	 */
	UFUNCTION(BlueprintCallable, Category = "Oxi|AI")
	static EOxiDashLegReject CheckDashLeg(const ACharacter* Dasher, FVector Start, FVector Target, const AActor* Threat,
		float MinThreatDistance, FVector& OutLanding);

	/**
	 * Finds a leg for Query from Dasher's location. Returns true and fills OutLanding for the first leg that passes CheckDashLeg and
	 * Query.bMustCloseOnThreat. Tries 1, 0.75 and 0.5 times Query.Length and skips lengths under 150 cm. At each length, tries turns
	 * in 20 degree steps up to Query.MaxTurn, smallest first. Returns false for a null Dasher.
	 */
	static bool TryFindDashLeg(const ACharacter* Dasher, const FOxiDashLegQuery& Query, FVector& OutLanding);

	/** Returns the pattern oxi.ai.dash forces. None for an empty or unknown value. */
	static EOxiForcedDash GetForcedDash();
};
