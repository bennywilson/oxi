// ELP 2020

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OxiWeapon.h"
#include "OxiCover.h"
#include "Components/OxiDamageComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OxiCharacter.generated.h"

enum class EOxiSquadReport : uint8;

UENUM(BlueprintType)
enum class EOxiVOType : uint8
{
	EnemyDiscovered,
	BattleChatter,
	BattleCommand,
	NeighborhoodCallout,
	Reloading,
	Hurt,
};

USTRUCT(BlueprintType)
struct FOxiVOData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EOxiVOType VOType = EOxiVOType::EnemyDiscovered;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	USoundWave* SoundWave = nullptr;

	float StartTime = 0.0f;
};

/**
 * 
 */
UCLASS()
class OXI_API UOxiAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxi Anim")
	TMap<FName, UAnimSequence*> AnimSequenceMap;
};

/**
 * 
 */
UCLASS()
class UOxiCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

	virtual void RequestDirectMove(const FVector& MoveVelocity, bool bForceMaxSpeed);

	UFUNCTION(BlueprintCallable, Category = "Oxi Character Movement")
	FVector GetRequestedVelocity() const { return RequestedVelocity; }
};

/**
 *	AOxiCharacter
 */
UENUM(BlueprintType)
enum OxiPlayerState
{
	Normal,
	Interacting
};

UCLASS()
class AOxiCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AOxiCharacter();
	AOxiCharacter(const FObjectInitializer&);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void SetSquad(class AOxiSquad* NewSquad) { Squad = NewSquad; }

	/** Returns the squad this character belongs to. */
	AOxiSquad* GetSquad() const { return Squad; }

	/** Gives Report to this character's squad. */
	void ReportToSquad(const EOxiSquadReport Report);

	void SetVOData(const TArray<FOxiVOData>& InVO) { VOData = InVO; }

	TArray<FOxiVOData>& GetVOData() { return VOData; }

	/** Releases the current cover, then takes Spot on Cover. Returns false when Cover is null or refuses Spot. */
	bool TryAcquireCoverSpot(AOxiCover* const Cover, UOxiCoverSpotComponent* const Spot);

	/** Frees the current cover and spot if one is held. */
	UFUNCTION(BlueprintCallable)
	void ReleaseCover();

	UFUNCTION(BlueprintCallable)
	AOxiCover* GetCurrentCover() const { return CurrentCover; }

	/** Returns the cover spot this character holds. */
	UOxiCoverSpotComponent* GetCurrentCoverSpot() const { return CurrentCoverSpot; }

	/** Returns true when this character holds a cover spot and stands within 75 cm of it in 2D. */
	bool IsAtCoverSpot() const;

	const TMap<FName, float>& GetHitBoneToDamageMultiplier() const { return HitBoneToDamageMultiplier; }

	UFUNCTION(BlueprintCallable)
	void SetOxiCharacterBase(UPrimitiveComponent* NewBase, const FName BoneName = NAME_None, bool bNotifyActor = true) { SetBase(NewBase, BoneName, bNotifyActor); }

protected:
	UFUNCTION(BlueprintImplementableEvent)
	void OnDeath_Internal(UOxiDamageComponent* DamageComp, AActor* Victim, AActor* Killer);

	void DestroyCharacter();

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TMap<FName, float> HitBoneToDamageMultiplier;


	UPROPERTY(Transient, BlueprintReadOnly)
	AOxiCover* CurrentCover;

	UPROPERTY(Transient, BlueprintReadOnly)
	UOxiCoverSpotComponent* CurrentCoverSpot;

	UPROPERTY(Transient, BlueprintReadOnly)
	AOxiSquad* Squad;

	UPROPERTY(Transient, BlueprintReadWrite)
	TArray<FOxiVOData> VOData;

private:
	virtual void OnDeath(class UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel);
};

/**
 *
 */
UCLASS()
class AOxiFirstPersonCharacter : public AOxiCharacter
{
	GENERATED_BODY()

public:
	AOxiFirstPersonCharacter();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;

	virtual void TickActor(float DeltaTime, enum ELevelTick TickType, FActorTickFunction& ThisTickFunction);

	/** Returns Mesh1P subobject **/
	FORCEINLINE class USkeletalMeshComponent* GetMesh1P() const { return Mesh1P; }
	/** Returns FirstPersonCameraComponent subobject **/
	FORCEINLINE class UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

	/** Returns true while the equipped weapon reloads. */
	bool IsReloading() const { return EquippedItem != nullptr && EquippedItem->IsReloading(); }

	/** Returns the weapon in the player's hands, or null without one. */
	AOxiWeapon* GetEquippedItem() const { return EquippedItem; }

	/** Returns true while a takedown runs. */
	bool IsTakedownRunning() const;

protected:
	void OnStartFire(const struct FInputActionValue& Value);
	void OnStopFire(const struct FInputActionValue& Value);

	void OnInteraction(const struct FInputActionValue& Value);

	void OnDash(const struct FInputActionValue& Value);

	/** Starts the BehindHeadshot takedown on F and the RetreatSnipe takedown on G. */
	void OnTakedownKey(FKey Key);

	/** Returns true when the player is alive, not interacting and not in a takedown. */
	bool CanStartAbilities() const;

	void Move(const struct FInputActionValue& Value);
	void Look(const struct FInputActionValue& Value);
	void GamePadLook(const struct FInputActionValue& Value);

	void MoveForward(float Val);
	void MoveRight(float Val);

	virtual void OnDeath(class UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh")
	class USkeletalMeshComponent* Mesh1P;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	class UCameraComponent* FirstPersonCameraComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	class USpringArmComponent* SpringArmComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities", meta = (AllowPrivateAccess = "true"))
	class UOxiDashAbility* DashAbility;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities", meta = (AllowPrivateAccess = "true"))
	class UOxiTakedownAbility* TakedownAbility;

	UFUNCTION(BlueprintCallable, Category = "Oxi Character")
	void ChangeOxiPlayerState(OxiPlayerState NewPlayerState, FVector InteractionPos, bool MovePlayer, FRotator InteractionRot, bool RotatePlayer);

	UFUNCTION(BlueprintCallable, Category = "Oxi Character")
	OxiPlayerState GetOxiPlayerState() const { return PlayerState; }

	UPROPERTY(Transient, BlueprintReadWrite)
	AOxiWeapon* EquippedItem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory")
	TSubclassOf<AOxiWeapon> DefaultWeapon;

protected:

	/** Look  Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* LookAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* MoveAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* JumpAction;

	/** Fire Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* FireAction;

	/** Reload Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* ReloadAction;

	/** Swap Weapon Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwapWeaponAction;

	/** Aim Down Sights Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* AimDownSightsAction;

	/** Dash Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputAction* DashAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	class UInputMappingContext* MappingContext;

private:
	UFUNCTION()
	void OnCharacterDeathEvent(class UOxiDamageComponent* Victim, UOxiDamageComponent* Killer);

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	float BaseTurnRate;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	float BaseLookUpRate;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gameplay")
	FVector GunOffset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gameplay")
	float BaseHealth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gameplay")
	FName GripPointName;

	UPROPERTY(BlueprintReadWrite, interp, Category = "Light")
	FLinearColor OxiColor;

	UPROPERTY(BlueprintReadWrite, interp, Category = "Light")
	FLinearColor BloodColor;

	UPROPERTY(BlueprintReadWrite, interp, Category = "Light")
	FLinearColor OxiLightColor;

	UPROPERTY(BlueprintReadWrite, interp, Category = "Light")
	FLinearColor BloodLightColor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxi Damage")
	TArray<ULightComponent*> OxiPulseLightList;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VO")
	TArray<class USoundBase*> EnemyKilledVO;

	UPROPERTY(Transient, BlueprintReadOnly)
	bool AimingDownSights;

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Weapon")
	bool StartFireWeapon(const UCameraComponent* const CameraComp1P);

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Weapon")
	void TryReload();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Weapon")
	void TrySwitchWeapon();

	/** Swaps to a new WeaponClass weapon at once, skipping the lower and raise animations. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon")
	void EquipWeaponNow(TSubclassOf<AOxiWeapon> WeaponClass);

	UFUNCTION(BlueprintImplementableEvent)
	void DamageTakenCB(AActor* DamagedActor, FOxiDamageInfo DamageInfo);

	UFUNCTION(BlueprintNativeEvent, Category = "Weapon")
	void StartADS();

	UFUNCTION(BlueprintNativeEvent, Category = "Weapon")
	void EndADS();

	/** Socket on the equipped weapon that marks the line of sight: on the rear sight, +X toward the front sight, +Z up. While aiming, the hands move so this socket sits on the center of the screen. A weapon without it keeps its Blueprint ADS offset only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|ADS")
	FName ADSSightSocketName = TEXT("Sight");

	/** Seconds to blend the hands onto the sight line when aiming starts or stops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|ADS", meta = (ClampMin = "0.0"))
	float ADSAlignBlendTime = 0.15f;

	/** Also turn the hands so the sight points straight down the view. Off only moves the sight onto the screen's center. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|ADS")
	bool bADSAlignRotation = true;

	/** Stops aiming and refuses to start again until unblocked.  Prevents ADS doing things like while switching weapons. */
	UFUNCTION(BlueprintCallable, Category = "Weapon|ADS")
	void SetADSBlocked(bool bBlocked);

	UFUNCTION(BlueprintPure, Category = "Weapon|ADS")
	bool IsADSBlocked() const { return bADSBlocked; }

	/** Seconds for a full zoom in or out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|ADS", meta = (ClampMin = "0.0"))
	float ADSZoomTime = 0.1f;

	/** How far the aim zoom currently is. 1 fully zoomed. Drives FOV and DOF. */
	UFUNCTION(BlueprintPure, Category = "Weapon|ADS")
	float GetADSZoomAlpha() const { return ADSZoomAlpha; }

	/** The view's FOV for the current zoom: BaseFOV when not aiming, the equipped weapon's ADSFieldOfView when fully zoomed. */
	UFUNCTION(BlueprintPure, Category = "Weapon|ADS")
	float GetADSFieldOfView(float BaseFOV) const;

	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;

private:
	void UpdateADSSightAlignment(float DeltaTime);
	USceneComponent* FindADSSightComponent() const;

	/** Mesh1P's relative transform without the ADS sight correction, saved each time the correction starts. */
	FTransform Mesh1PBaseRelativeTransform;

	/** Linear 0-1 progress of the sight correction blend. */
	float ADSAlignAlpha = 0.0f;

	bool bADSBlocked = false;

	float ADSZoomAlpha = 0.0f;

	UMaterialInstanceDynamic* HandsMaterial;

	float CurrentHealth;

	FDelegateHandle OnCharacterDeathEventHandle;

	// Player State	
	OxiPlayerState PlayerState;

	float CurT;
	FVector StartLocation;
	FVector TargetLocation;
	bool ShouldMoveTowardsTarget;

	FRotator StartRotation;
	FRotator TargetRotation;
	bool ShouldRotateTowardsTarget;

	UPROPERTY(Transient)
	bool IsFireDown;
};

/**
 *
 */
UCLASS(BlueprintType, Blueprintable)
class AOxiPlayerController : public APlayerController
{
	GENERATED_BODY()

	AOxiPlayerController();

	virtual void TickActor(float DeltaTime, enum ELevelTick TickType, FActorTickFunction& ThisTickFunction) override;

private:
	void UpdateAutoAim(const float DT);
};
