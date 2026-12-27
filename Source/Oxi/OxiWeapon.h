// ELP 2020

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Components/OxiDamageComponent.h"
#include "OxiWeapon.generated.h"

/**
 *
 */
UCLASS(BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class OXI_API AItem : public AActor
{
	GENERATED_BODY()

};

/**
 *
 */
UCLASS(BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class OXI_API AOxiWeapon : public AItem
{
	GENERATED_BODY()

public:

	AOxiWeapon();
	
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Animations")
	bool StartFireWeapon(const UCameraComponent* const FirstPersonCameraComponent, const bool bIsOutline, const FVector VecToTarget, const float SpreadMultiplier, const AOxiCharacter* const WeaponOwner, const int NumTimesToFire);

	UFUNCTION(BlueprintCallable)
	FName GetBodyName(const UStaticMeshComponent* const StaticMeshComp, const int ElementIndex);

	UFUNCTION(BlueprintCallable)
	EWoundLevel GetWoundLevel() const { return (EWoundLevel)WoundLevel; }

	/** Camera field of view, in degrees, when fully aimed down this weapon's sights. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|ADS", meta = (ClampMin = "5.0", ClampMax = "170.0"))
	float ADSFieldOfView = 70.0f;

	/** Returns true from the start of a reload until it completes. */
	bool IsReloading() const { return bReloadInProgress; }

	/** Returns the rounds left in the clip. */
	int32 GetCurrentAmmoCount() const { return CurrentAmmoCount; }

	/** Returns the rounds a full clip holds. */
	int32 GetClipSize() const { return ClipSize; }

	/** Fills the clip. */
	void RefillAmmo() { CurrentAmmoCount = ClipSize; }

	/** Returns the world location of Mesh1P's MuzzleFlash socket, or the weapon's location without one. */
	FVector GetMuzzleLocation() const;

protected:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	USkeletalMeshComponent* Mesh1P;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int ClipSize;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int CurrentAmmoCount;

	/** True from the start of a reload until it completes. The weapon Blueprint sets it. */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Weapon")
	bool bReloadInProgress = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponDamage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Bitmask, BitmaskEnum = "/Script/Oxi.EWoundLevel"))
	int32 WoundLevel;
};