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

	/** Returns the ammo left before the weapon needs a reload. */
	int32 GetCurrentAmmoCount() const { return CurrentAmmoCount; }

	/** Returns the ammo a reload restores. 0 means the weapon never reloads. */
	int32 GetAmmoPerReload() const { return AmmoPerReload; }

	/** Returns true when the weapon reloads and has no ammo left. */
	bool NeedsReload() const { return AmmoPerReload > 0 && CurrentAmmoCount <= 0; }

	/** Restores the ammo to AmmoPerReload. */
	void RefillAmmo() { CurrentAmmoCount = AmmoPerReload; }

	/** Returns the world location of Mesh1P's MuzzleFlash socket, or the weapon's location without one. */
	FVector GetMuzzleLocation() const;

protected:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	USkeletalMeshComponent* Mesh1P;

	/** Ammo a reload restores. 0 means the weapon has no ammo and never reloads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 AmmoPerReload;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 CurrentAmmoCount;

	/** True from the start of a reload until it completes. Set by the weapon BP. */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Weapon")
	bool bReloadInProgress = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponDamage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Bitmask, BitmaskEnum = "/Script/Oxi.EWoundLevel"))
	int32 WoundLevel;
};