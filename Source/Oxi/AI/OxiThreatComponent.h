// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/OxiDamageComponent.h"
#include "OxiThreatComponent.generated.h"

class UOxiDashAbility;
class UOxiEnemyProfile;
enum class EOxiSquadReport : uint8;
struct FGameplayTag;

/** What an enemy knows about its threat. UOxiThreatComponent refreshes it every check. */
USTRUCT(BlueprintType)
struct FOxiThreatSnapshot
{
	GENERATED_BODY()

	/** Actor the checks measure against. Null when there is no threat. Every other field then holds its default. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	TObjectPtr<APawn> Threat = nullptr;

	/** Distance from the threat to the enemy (cm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float Distance = 0.0f;

	/** Threat's speed toward the enemy (cm/s). Negative when it moves away. The enemy's own movement doesn't count. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ClosingSpeed = 0.0f;

	/** Inside the profile's point-blank distance, or inside its close distance while closing faster than its close speed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsClose = false;

	/** A trace from the threat's eyes reaches the enemy's collision center. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsExposed = false;

	/** Angle between the threat's view and the line from its eyes to the enemy's collision center (degrees, 0 to 180). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float AimAngle = 180.0f;

	/** Time the enemy has stayed exposed inside the profile's aim angle (s). Drops to 0 when either stops. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float AimedTime = 0.0f;

	/** AimedTime has reached the profile's aimed time. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsAimedAt = false;

	/** Time since the enemy last took damage (s). Negative when it hasn't taken any. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float TimeSinceHit = -1.0f;

	/** The enemy took damage within the profile's just-hit time. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bWasJustHit = false;

	/** A trace from the enemy's eyes reaches the threat's collision center. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bHasLineOfSight = false;

	/** Enemy's health as a fraction of its base health (0 to 1). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float HealthFraction = 1.0f;

	/** Enemy's dash charge level, as UOxiAbility::GetChargeLevel returns it. 0 when the enemy has no dash. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float DashChargeLevel = 0.0f;

	/** Threat's health as a fraction of its base health (0 to 1). 1 when the threat has no damage component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ThreatHealthFraction = 1.0f;

	/** Threat's dash charge level, as UOxiAbility::GetChargeLevel returns it. 0 when the threat has no dash. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float ThreatDashChargeLevel = 0.0f;

	/** The threat is a player whose equipped weapon is reloading. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	bool bIsThreatReloading = false;

	/** Where the threat's latest dash ends, ignoring collision (world space). Zero before its first dash. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	FVector ThreatDashEndLocation = FVector::ZeroVector;

	/** Time since the threat's latest dash started (s). Negative before its first dash. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float TimeSinceThreatDash = -1.0f;

	/** Time since the threat last aimed within the profile's ThreatAimAngle of the enemy, exposed or not, or since checks started (s). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Threat")
	float TimeSinceAimedAt = 0.0f;
};

/**
 * Measures the threat to the controlled enemy every CheckInterval seconds and keeps the result in a snapshot.
 * The threat is the first player's pawn. Sends an AI.Threat event to the owner's State Tree when the threat
 * comes close, gets a clear line, holds its aim, lands a hit after a quiet spell, or dashes to near the enemy.
 * Until the enemy is alerted it sends only AI.Threat.Alerted and makes no squad reports.
 */
UCLASS(ClassGroup = (AI))
class OXI_API UOxiThreatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiThreatComponent();

	/** Starts checks on InEnemy with InProfile's thresholds. The first check runs after a random delay of up to one interval. */
	void StartChecks(APawn& InEnemy, const UOxiEnemyProfile& InProfile);

	/** Stops checks and resets the snapshot to its defaults. */
	void StopChecks();

	/** Returns the result of the latest check. */
	const FOxiThreatSnapshot& GetSnapshot() const { return Snapshot; }

	/** Returns where the threat's center was Seconds ago (clamped to the last half second). Returns zero without a threat. */
	FVector GetThreatLocationAgo(const float Seconds) const;

	/** Returns true once the enemy noticed the threat, took a hit, or a squadmate's alert reached him. */
	bool IsAlerted() const { return bAlerted; }

	/** Alerts the enemy after Delay seconds (clamped to 0). An earlier pending alert wins. Does nothing once he is alerted. */
	void AlertAfter(const float Delay);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RunChecks();

	UFUNCTION()
	void OnEnemyTakeDamage(AActor* DamagedActor, FOxiDamageInfo DamageInfo);

	UFUNCTION()
	void OnThreatDashStarted(UOxiDashAbility* Dash, FVector StartLocation, FVector TargetEndLocation);

	/** Listens to NewThreatDash's OnDashStarted and stops listening to the previous one. Null stops listening. */
	void BindThreatDash(UOxiDashAbility* const NewThreatDash);

	/** Marks the enemy alerted, sends AI.Threat.Alerted, calls the soldier's OnAlerted and reports to his squad. */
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
	TObjectPtr<APawn> Enemy;

	UPROPERTY(Transient)
	TObjectPtr<const UOxiEnemyProfile> Profile;

	/** World time of the previous check (s). */
	double LastCheckTime = 0.0;

	/** World time of the enemy's latest damage (s). Negative before any damage. */
	double LastHitTime = -1.0;

	/** World time the threat's latest dash started (s). Negative before its first dash. */
	double LastThreatDashTime = -1.0;

	/** World time of the latest reaction event (s). Negative before the first. */
	double LastReactionTime = -1.0;

	/** Distance within which the enemy notices a threat he sees (cm). */
	float AlertRadius = 0.0f;

	/** The enemy noticed the threat, took a hit, or a squadmate's alert reached him. */
	bool bAlerted = false;

	/** World time a squadmate's alert reaches the enemy (s). Negative without one pending. */
	double PendingAlertTime = -1.0;

	/** World time the threat last aimed at the enemy, or of the first check (s). Negative before the first check. */
	double LastAimedTime = -1.0;

	/** World time of the latest evade event (s). Negative before the first. */
	double LastEvadeTime = -1.0;

	/** Sends Tag unless a reaction event went out within the profile's ReactionCooldown. Reports Startled to the squad when sent. */
	void SendReactionEvent(const FGameplayTag& Tag);

	/** Gives Report to the enemy's squad. Does nothing without a squad. */
	void ReportToSquad(const EOxiSquadReport Report) const;

	/**
	 * Sends AI.Threat.Evade on a roll of the profile's EvadeChance. Skips it within the profile's EvadeCooldown,
	 * near the enemy's held cover spot, or without a dash charge.
	 */
	void TrySendEvade();

	/** Where the threat's latest dash ends, ignoring collision (world space). */
	FVector LastThreatDashEndLocation = FVector::ZeroVector;

	/** Dash ability that OnThreatDashStarted listens to. */
	TWeakObjectPtr<UOxiDashAbility> BoundThreatDash;

	FTimerHandle CheckTimerHandle;
};
