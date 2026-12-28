// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "AI/OxiCoverQuery.h"
#include "Components/ActorComponent.h"
#include "OxiCoverComponent.generated.h"

class AOxiCharacter;
class UOxiEnemyProfile;
class UOxiThreatComponent;

/**
 * Keeps an enemy's cover choice current. Re-checks the held spot every check and searches every spot each search interval,
 * or at once when the threat gains a clear line to the enemy. Sends AI.Cover events to the owner's State Tree.
 */
UCLASS(ClassGroup = (AI))
class OXI_API UOxiCoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiCoverComponent();

	/**
	 * Starts checks for InEnemy with InProfile's cover settings against InThreat's threat. The first check runs after a random delay.
	 * Only stops checks when any of them is null.
	 */
	void StartChecks(AOxiCharacter* InEnemy, const UOxiEnemyProfile* InProfile, const UOxiThreatComponent* InThreat);

	/** Stops checks and clears every result. */
	void StopChecks();

	/** Returns the held spot's latest check. Spot is null when the enemy holds no spot. */
	const FOxiCoverSpotScore& GetCurrentScore() const { return CurrentScore; }

	/** Returns the best spot from the latest search. Spot is null when no spot passed every gate. */
	const FOxiCoverSpotScore& GetBestScore() const { return BestScore; }

	/**
	 * Returns true when the best spot differs from the held spot and the enemy holds none, the held spot fails a gate, or the best
	 * spot beats it by the switch margin once the enemy has stayed at the held spot for the settings' MinHoldTime.
	 */
	bool HasBetterSpot() const { return bHasBetterSpot; }

	/** Clears the better-spot flag until the next check. */
	void ClearBetterSpot() { bHasBetterSpot = false; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RunCheck();

	/** Clears every result. */
	void ClearResults();

	// Seconds between checks of the held spot
	static constexpr float CheckInterval = 0.25f;

	// Seconds between searches while the threat stays hidden or exposed
	static constexpr float SearchInterval = 1.0f;

	/** Latest check of the held spot. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Cover", meta = (AllowPrivateAccess = "true"))
	FOxiCoverSpotScore CurrentScore;

	/** Best spot from the latest search. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Cover", meta = (AllowPrivateAccess = "true"))
	FOxiCoverSpotScore BestScore;

	/** See HasBetterSpot. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Cover", meta = (AllowPrivateAccess = "true"))
	bool bHasBetterSpot = false;

	/** Every spot's result from the latest search. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Cover", meta = (AllowPrivateAccess = "true"))
	TArray<FOxiCoverSpotScore> SearchScores;

	UPROPERTY(Transient)
	TObjectPtr<AOxiCharacter> Enemy;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiEnemyProfile> Profile;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiThreatComponent> Threat;

	/** World time of the latest search (s). Negative before the first search. */
	double LastSearchTime = -1.0;

	/** Threat snapshot's bIsExposed at the previous check. */
	bool bWasThreatExposed = false;

	/** World time at which the soldier last reached or changed the held spot (s). */
	double SpotReachedTime = 0.0;

	FTimerHandle CheckTimerHandle;
};
