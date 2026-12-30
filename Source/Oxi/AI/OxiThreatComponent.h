// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/OxiDamageComponent.h"
#include "OxiThreatComponent.generated.h"

class AOxiAICharacter;
class UOxiDashAbility;
class UOxiEnemyProfile;
struct FGameplayTag;

/** What a soldier knows about its threat. UOxiThreatComponent refreshes it every check. */
USTRUCT(BlueprintType)
struct FOxiThreatSnapshot
{
	GENERATED_BODY()

	/** Actor the checks measure against. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	TObjectPtr<APawn> Threat = nullptr;

	/** Distance to the threat (cm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float Distance = 0.0f;

	/** Threat's speed toward the soldier (cm/s). Negative when the threat moves away. The soldier's own movement doesn't count. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ClosingSpeed = 0.0f;

	/** The threat is within ThreatPointBlankDistance, or within ThreatCloseDistance and closing faster than ThreatCloseSpeed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsClose = false;

	/** A trace from the threat's eyes reaches the soldier's collision center. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsExposed = false;

	/** Angle between the threat's view and the line from the threat's eyes to the soldier's collision center (degrees, 0 to 180). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float AimAngle = 180.0f;

	/** Time the soldier has stayed exposed within ThreatAimAngle of the threat's view (s). 0 while the soldier is hidden or outside the angle. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float AimedTime = 0.0f;

	/** AimedTime has reached ThreatAimedTime. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsAimedAt = false;

	/** A trace from the soldier's eyes reaches the threat's collision center. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bHasLineOfSight = false;

	/** Soldier's health as a fraction of its base health (0 to 1). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float HealthFraction = 1.0f;

	/** Threat's health as a fraction of its base health (0 to 1). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ThreatHealthFraction = 1.0f;

	/** Threat's dash charge level. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ThreatDashChargeLevel = 0.0f;

	/** The threat is a player whose equipped weapon is reloading. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsThreatReloading = false;

	/**
	 * Time since the soldier was last within ThreatAimAngle of the threat's view (s). Aim at a hidden soldier also resets the time.
	 * Starts at 0 on the first check.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float TimeSinceAimedAt = 0.0f;
};

/**
 * Measures the threat to the controlled soldier every CheckInterval seconds and keeps the result in a snapshot.
 */
UCLASS(ClassGroup = (AI))
class OXI_API UOxiThreatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiThreatComponent();

	/**
	 * Starts checks on InSoldier with InProfile's thresholds.
	 */
	void StartChecks(AOxiAICharacter* InSoldier, const UOxiEnemyProfile* InProfile);

	/** Stops checks and resets the snapshot to its defaults. */
	void StopChecks();

	/** Returns the result of the latest check. */
	const FOxiThreatSnapshot& GetSnapshot() const { return Snapshot; }

	/** Returns where the threat's center was Seconds ago (clamped to the last half second). */
	FVector GetThreatLocationAgo(const float Seconds) const;

	/** Returns true once the soldier noticed the threat, took a hit, or a squadmate's alert arrived. */
	bool IsAlerted() const { return bAlerted; }

	/** Alerts the soldier after Delay seconds (clamped to 0). An earlier pending alert wins. Does nothing once the soldier is alerted. */
	void AlertAfter(const float Delay);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RunChecks();

	UFUNCTION()
	void OnSoldierTakeDamage(AActor* DamagedActor, FOxiDamageInfo DamageInfo);

	UFUNCTION()
	void OnThreatDashStarted(UOxiDashAbility* Dash, FVector StartLocation, FVector TargetEndLocation);

	/** Listens to NewThreatDash's OnDashStarted and stops listening to the previous one. Null stops listening. */
	void BindThreatDash(UOxiDashAbility* const NewThreatDash);

	/** Marks the soldier alerted, sends AI.Threat.Alerted, calls the soldier's OnAlerted and reports to the squad. */
	void BecomeAlerted();

	// Seconds between checks
	static constexpr float CheckInterval = 0.1f;

	// Seconds of threat locations kept for GetThreatLocationAgo
	static constexpr float HistoryDuration = 0.5f;

	/** Threat's center at one check. */
	struct FThreatSample
	{
		double Time = 0.0;
		FVector Location = FVector::ZeroVector;
	};

	/** Threat's center at recent checks, oldest first. */
	TArray<FThreatSample, TInlineAllocator<8>> ThreatHistory;

	/** Result of the latest check. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Threat")
	FOxiThreatSnapshot Snapshot;

	UPROPERTY(Transient)
	TObjectPtr<AOxiAICharacter> Soldier;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiEnemyProfile> Profile;

	/** World time of the previous check (s). */
	double LastCheckTime = 0.0;

	/** World time of the soldier's latest damage (s). Negative before any damage. */
	double LastHitTime = -1.0;

	/** World time of the latest reaction event (s). Negative before the first. */
	double LastReactionTime = -1.0;

	/** Distance within which the soldier notices a visible threat (cm). 0 alerts the soldier when checks start. */
	float AlertRadius = 0.0f;

	/** The soldier noticed the threat, took a hit, or a squadmate's alert arrived. */
	bool bAlerted = false;

	/** World time a squadmate's alert reaches the soldier (s). Negative without one pending. */
	double PendingAlertTime = -1.0;

	/** World time the threat last aimed at the soldier, or of the first check (s). Negative before the first check. */
	double LastAimedTime = -1.0;

	/** World time of the latest evade event (s). Negative before the first. */
	double LastEvadeTime = -1.0;

	/** Sends Tag unless a reaction event went out within the profile's ReactionCooldown. Reports Startled to the squad when sent. */
	void SendReactionEvent(const FGameplayTag& Tag);

	/**
	 * Sends AI.Threat.Evade on a roll of EvadeChance. Skips the roll before the soldier is alerted, within EvadeCooldown of the last
	 * evade, at a cover spot, or when the soldier can't dash or lacks a full charge.
	 */
	void TrySendEvade();

	/** Dash ability that OnThreatDashStarted listens to. */
	TWeakObjectPtr<UOxiDashAbility> BoundThreatDash;

	FTimerHandle CheckTimerHandle;
};
