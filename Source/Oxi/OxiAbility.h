// ELP 2023


#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OxiAbility.generated.h"

/**
 *
 */
UENUM(BlueprintType)
enum class EOxiAbilityFailReason : uint8
{
	Succeeded,
	CoolDown,
	AlreadyRunning,
	// Refused by the subclass's own checks
	Blocked
};

/**
 *
 */
UENUM(BlueprintType)
enum class EOxiAbilityStopReason : uint8
{
	Finished,
	Cancelled,
	Interuppted,
};

/**
 *
 */
UENUM(BlueprintType)
enum class EOxiAbilityType : uint8
{
	Dash
};

/**
 * An ability whose spent uses recharge one at a time.
 */
UCLASS(Blueprintable, ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class OXI_API UOxiAbility : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiAbility();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable)
	EOxiAbilityFailReason StartAbility();

	UFUNCTION(BlueprintCallable)
	void StopAbility(const EOxiAbilityStopReason stopReason);

	/** Returns what StartAbility would return, without starting the ability. */
	UFUNCTION(BlueprintPure)
	EOxiAbilityFailReason CanStartAbility() const;

	/** Available uses plus the recharged fraction of the next use. Ranges from 0 to MaxNumCharges, or 0 to 1 when MaxNumCharges is 0. */
	UFUNCTION(BlueprintPure)
	float GetChargeLevel() const;

	UFUNCTION(BlueprintCallable)
	float GetNormalizedRunningTime();

	EOxiAbilityType GetAbilityType() const { return AbilityType; }

	bool IsRunning() const { return bIsRunning; }

	float GetDamageScale() const { return DamageScale; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** C++ subclasses refuse to start here, after the base checks for charges and gap have passed. */
	virtual EOxiAbilityFailReason NativeCanStartAbility() const { return EOxiAbilityFailReason::Succeeded; }

	/** C++ subclasses do their work here. Called just before the StartAbility_Internal Blueprint event. */
	virtual void NativeStartAbility() {}

	/** Called just before the StopAbility_Internal Blueprint event. */
	virtual void NativeStopAbility(const EOxiAbilityStopReason stopReason) {}

	/** Seconds this use runs before it finishes by itself. 0 or less finishes it right after it starts. */
	virtual float GetRunDuration() const { return FMath::RandRange(MinDurationSec, MaxDurationSec); }

	/** Whether the current or most recent use ran for its full duration. */
	bool HasDurationElapsed() const { return bDurationElapsed; }

	UFUNCTION(BlueprintImplementableEvent)
	void StartAbility_Internal();

	UFUNCTION(BlueprintImplementableEvent)
	void StopAbility_Internal(const EOxiAbilityStopReason stopReason);

	/** Called when a use comes back after the ability had run out. */
	UFUNCTION(BlueprintImplementableEvent)
	void CoolDownFinished_Internal();

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EOxiAbilityType AbilityType;

	/** Shortest time for one spent use to come back. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MinCoolDownSec;

	/** Longest time for one spent use to come back. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MaxCoolDownSec;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MinDurationSec;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MaxDurationSec;

	/** Uses held when full. 0 means a single use, and CurrentNumOfCharges then stays 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int MaxNumCharges;

	/** Shortest gap between the end of one use and the start of the next. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SecondsBetweenCharges;

	/** Multiplier on damage the owner takes while this ability runs. 0 is invulnerable, 1 is full damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0"))
	float DamageScale = 1.0f;

	UPROPERTY(Transient)
	float AbilityStartTimeSec;

	UPROPERTY(Transient)
	float AbilityDurationSec;

	/** Charges available right now. Mirrors the available uses when MaxNumCharges is above 0, otherwise always 0. */
	UPROPERTY(Transient, BlueprintReadOnly)
	int CurrentNumOfCharges;

private:
	int32 GetMaxUses() const { return FMath::Max(MaxNumCharges, 1); }
	void SetAvailableUses(const int32 NewAvailableUses);
	void StartRechargeIfNeeded();
	void OnRechargeFinished();
	void OnDurationFinished();

	int32 AvailableUses = 0;
	bool bIsRunning = false;
	bool bDurationElapsed = false;
	double NextUseAllowedTimeSec = 0.0;

	FTimerHandle DurationTimerHandle;
	FTimerHandle RechargeTimerHandle;
};

/**
 *
 */
UCLASS(Blueprintable, ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class OXI_API UOxiAbilitySystem : public UActorComponent
{
	GENERATED_BODY()

public:
	UOxiAbilitySystem();

	virtual void TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction) override;

	UFUNCTION(BlueprintCallable)
	const UOxiAbility* GetAbilityByType(const EOxiAbilityType abilityType);

	UFUNCTION(BlueprintCallable)
	TArray<UOxiAbility*> GetAbilitiesByType(const EOxiAbilityType abilityType);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (EditInline="true"))
	TArray<UOxiAbility*> AbilitiesList;
};
