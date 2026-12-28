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
	/** The leg is longer than the dash distance. */
	TooFar,
};

/** Checks for planned dash legs. */
UCLASS()
class OXI_API UOxiDashPlanner : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Checks a dash leg for Dasher from Start to Target, both capsule centers. Fills OutLanding with the capsule center on the navmesh
	 * under Target, or where the path stops within 30 cm short of it. Rejects a landing within MinThreatDistance of Threat in 2D (cm).
	 * A null Threat skips that check.
	 */
	UFUNCTION(BlueprintCallable, Category = "Oxi|AI")
	static EOxiDashLegReject CheckDashLeg(const ACharacter* Dasher, FVector Start, FVector Target, const AActor* Threat,
		float MinThreatDistance, FVector& OutLanding);

	/**
	 * Finds a passing leg for Dasher from its location along Direction in 2D, Length long (cm). Tries turns in 20 degree steps
	 * up to MaxTurn and lengths down to half, nearest first. Fills OutLanding and returns true on the first leg CheckDashLeg passes.
	 */
	static bool FindDashLeg(const ACharacter& Dasher, const FVector& Direction, const float Length, const AActor* Threat,
		const float MinThreatDistance, const float MaxTurn, FVector& OutLanding);

	/** Returns the pattern oxi.ai.dash forces. None for an empty or unknown value. */
	static EOxiForcedDash GetForcedDash();
};
