// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "AI/OxiCoverQuery.h"
#include "Components/ActorComponent.h"
#include "OxiCoverComponent.generated.h"

class AOxiAICharacter;
class UOxiCoverSpotComponent;
class UOxiEnemyProfile;
class UOxiThreatComponent;

/**
 * Keeps a soldier's cover choice current. Rates the held spot every CheckInterval and searches every spot every SearchInterval.
 * A search also runs at once when the soldier becomes exposed to the threat. Sends AI.Cover events to the owner's State Tree.
 */
UCLASS(ClassGroup = (AI))
class OXI_API UOxiCoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiCoverComponent();

	/**
	 * Starts checks for InSoldier with InProfile's cover settings and the threat in InThreat's snapshot. The first check runs after a
	 * random delay. Starts no checks when any argument is null.
	 */
	void StartChecks(AOxiAICharacter* InSoldier, const UOxiEnemyProfile* InProfile, const UOxiThreatComponent* InThreat);

	/** Stops checks and clears every result. */
	void StopChecks();

	/** Returns the held spot's latest check. Spot is null when the soldier holds no spot. */
	const FOxiCoverSpotScore& GetCurrentScore() const { return CurrentScore; }

	/**
	 * Returns true when the best spot isn't the held spot and one of these holds:
	 * - The soldier holds no spot.
	 * - The held spot fails a gate.
	 * - The soldier has stayed at the held spot for MinHoldTime and the best spot beats it by more than SwitchMargin.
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

	// Seconds between searches. Becoming exposed to the threat starts a search at once.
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
	TObjectPtr<AOxiAICharacter> Soldier;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiEnemyProfile> Profile;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiThreatComponent> Threat;

	/** World time of the latest search (s). Negative before the first search. */
	double LastSearchTime = -1.0;

	/** Threat snapshot's bIsExposed at the previous check. */
	bool bWasThreatExposed = false;

	/** World time the soldier reached ReachedSpot (s). */
	double SpotReachedTime = 0.0;

	/** Held spot at the latest check. SpotReachedTime belongs to this spot. */
	TWeakObjectPtr<const UOxiCoverSpotComponent> ReachedSpot;

	FTimerHandle CheckTimerHandle;
};
