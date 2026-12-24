// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "OxiAbility.h"
#include "OxiDashAbility.generated.h"

class UCharacterMovementComponent;

/**
 * The settings for a dash. */
USTRUCT(BlueprintType)
struct FOxiDashSettings
{
	GENERATED_BODY()

	/** The distance the dash travels in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "cm"))
	float Distance = 500.0f;

	/** How long the dash takes to cover Distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 0.1f;

	/** Fraction of damage taken during the dash. 0 is invulnerable, 1 is full damage. Needs a UOxiPlayerDamageComponent on the owner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DamageMultiplier = 0.0f;
};

class UOxiDashAbility;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOxiDashStartedSignature, UOxiDashAbility*, Dash, FVector, StartLocation, FVector, TargetEndLocation);

/**
 * A quick horizontal move. Player-controlled owners are driven by the character movement component. Other owners
 * teleport and leave an outline smear. Starts only through TryDash. StartAbility and CanStartAbility return Blocked.
 */
UCLASS(Blueprintable, ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class OXI_API UOxiDashAbility : public UOxiAbility
{
	GENERATED_BODY()

public:
	UOxiDashAbility();

	/** Dashes along Direction in 2D. Returns Blocked when Direction has no horizontal part. */
	UFUNCTION(BlueprintCallable)
	EOxiAbilityFailReason TryDash(FVector Direction);

	/** Replaces the dash's numbers, for upgrades. Takes effect on the next dash. */
	UFUNCTION(BlueprintCallable)
	void SetDashSettings(const FOxiDashSettings& NewSettings) { DashSettings = NewSettings; }

	UFUNCTION(BlueprintPure)
	FOxiDashSettings GetDashSettings() const { return DashSettings; }

	/** Called when a dash starts. TargetEndLocation ignores collision. */
	UPROPERTY(BlueprintAssignable)
	FOxiDashStartedSignature OnDashStarted;

protected:
	virtual EOxiAbilityFailReason NativeCanStartAbility() const override;
	virtual void NativeStartAbility() override;
	virtual void NativeStopAbility(const EOxiAbilityStopReason stopReason) override;
	virtual float GetRunDuration() const override { return DashSettings.Duration; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	FOxiDashSettings DashSettings;

private:
	UCharacterMovementComponent* GetOwnerMovement() const;

	FVector PendingDirection = FVector::ZeroVector;
	uint16 RootMotionSourceID = 0;
};
