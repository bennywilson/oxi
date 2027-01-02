// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "OxiAbility.h"
#include "OxiDashAbility.generated.h"

class UCharacterMovementComponent;
class USoundBase;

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
};

class UOxiDashAbility;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOxiDashStartedSignature, UOxiDashAbility*, Dash, FVector, StartLocation, FVector, TargetEndLocation);

/**
 * A quick horizontal move. Player-controlled owners move by root motion and smear the view.
 * Other owners teleport and leave an outline smear.
 * Starts only through TryDashInDirection. StartAbility and CanStartAbility return Blocked.
 */
UCLASS(Blueprintable, ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class OXI_API UOxiDashAbility : public UOxiAbility
{
	GENERATED_BODY()

public:
	UOxiDashAbility();

	/** Dashes along Direction in 2D. Returns Blocked when Direction has no horizontal part, or when a teleporting owner has no room at the end. */
	UFUNCTION(BlueprintCallable)
	EOxiAbilityFailReason TryDashInDirection(FVector Direction);

	/**
	 * Teleports a non-player owner's capsule center to Location.
	 * Returns Blocked for player-controlled owners, for a Location with no horizontal offset, or one farther than the dash Distance.
	 */
	UFUNCTION(BlueprintCallable)
	EOxiAbilityFailReason TryDashToLocation(FVector Location);

	/** Returns true when Location lies within the dash Distance of From in 2D (1 cm slack), the range TryDashToLocation accepts. */
	bool IsInTeleportRange(const FVector& From, const FVector& Location) const;

	/** Replaces the dash's numbers, for upgrades. Takes effect on the next dash. */
	UFUNCTION(BlueprintCallable)
	void SetDashSettings(const FOxiDashSettings& NewSettings) { DashSettings = NewSettings; }

	UFUNCTION(BlueprintPure)
	FOxiDashSettings GetDashSettings() const { return DashSettings; }

	/** Returns how long a teleporting owner's outline smear lasts (s). */
	float GetTeleportSmearDuration() const { return TeleportSmearDuration; }

	/** Called when a dash starts. TargetEndLocation ignores collision. */
	UPROPERTY(BlueprintAssignable)
	FOxiDashStartedSignature OnDashStarted;

protected:
	virtual EOxiAbilityFailReason NativeCanStartAbility() const override;
	virtual void NativeStartAbility() override;
	virtual void NativeStopAbility(const EOxiAbilityStopReason StopReason) override;
	virtual float GetRunDuration() const override { return DashSettings.Duration; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	FOxiDashSettings DashSettings;
	
	/** How long a teleporting owner's outline smear lasts (s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.01", Units = "s"))
	float TeleportSmearDuration = 0.4f;

	/** Sound attached to the owner as a dash starts. A teleporting owner plays it at the landing. Null plays no sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<USoundBase> DashSound;

private:
	UCharacterMovementComponent* GetOwnerMovement() const;

	FVector PendingDirection = FVector::ZeroVector;

	/** Exact landing of the dash TryDashToLocation starts. Unset for TryDashInDirection. */
	TOptional<FVector> PendingLocation;
	uint16 RootMotionSourceID = 0;
};
