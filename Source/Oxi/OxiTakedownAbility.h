// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "OxiAbility.h"
#include "OxiTakedownAbility.generated.h"

class AOxiAICharacter;
class AOxiFirstPersonCharacter;
class AOxiWeapon;

/** The scripted takedowns UOxiTakedownAbility can run. */
UENUM(BlueprintType)
enum class EOxiTakedownType : uint8
{
	/** Dashes through the target to a spot behind it and shoots the back of its head. */
	BehindHeadshot,

	/**
	 * Dashes straight away from the target, swaps to rifle, and snipes from a distance.
	 */
	RetreatSnipe,
};

/** Settings for one takedown. */
USTRUCT(BlueprintType)
struct FOxiTakedownSettings
{
	GENERATED_BODY()

	/** Farthest target the takedown accepts, measured from the camera to the target's head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "cm"))
	float MaxRange = 1000.0f;

	/** BehindHeadshot: distance from the target's center to the landing spot. RetreatSnipe: length of the dash. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "cm"))
	float MoveDistance = 150.0f;

	/** Time the dash + screen smear take. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01", Units = "s"))
	float MoveDuration = 0.15f;

	/**
	 * RetreatSnipe: time the snipe weapon replaces the held weapon, which starts lowering at 0.
	 * Lowered hands refuse to aim down the sights, so keep it before AimStartTime.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float SwapTime = 0.0f;

	/** Time the view starts turning toward the target's head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float AimStartTime = 0.0f;

	/** Time the view takes to reach the target's head. 0 snaps the view at AimStartTime. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float AimDuration = 0.15f;

	/** Time of the first shot. A shot before AimStartTime + AimDuration fires before the aim settles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float FireTime = 0.25f;

	/** Shots the takedown fires. The first fires at FireTime. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
	int32 BurstShots = 1;

	/** Game time between two shots. Keep this at or above the weapon's cooldown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float BurstInterval = 0.12f;

	/** Length of the whole takedown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", Units = "s"))
	float Duration = 0.6f;

	/** Global time dilation during the takedown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float TimeDilation = 1.0f;

	/** Multiplier on the play rate of the player's hand animations while the takedown runs. Stacks with TimeDilation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.1"))
	float HandsAnimRate = 1.0f;

	/** RetreatSnipe: replaces HandsAnimRate from SwapTime to the end of the takedown. Stacks with TimeDilation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.1"))
	float RaiseAnimRate = 1.0f;
};

/**
 * A scripted player takedown of the enemy nearest the crosshair.  Locks players controls, player is invulnerable, and 
 * AI logic pauses. */
UCLASS(Blueprintable, ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class OXI_API UOxiTakedownAbility : public UOxiAbility
{
	GENERATED_BODY()

public:
	UOxiTakedownAbility();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Runs a takedown on FindTarget(Type). Returns Blocked when no enemy qualifies. */
	UFUNCTION(BlueprintCallable)
	EOxiAbilityFailReason TryTakedown(EOxiTakedownType Type);
	
	/** Returns the living enemy nearest the crosshair within TargetConeHalfAngle and the Type takedown's MaxRange, with a clear line of sight to its head. */
	UFUNCTION(BlueprintPure)
	AOxiAICharacter* FindTarget(EOxiTakedownType Type) const;

protected:
	virtual EOxiAbilityFailReason NativeCanStartAbility() const override;
	virtual void NativeStartAbility() override;
	virtual void NativeStopAbility(const EOxiAbilityStopReason StopReason) override;
	virtual float GetRunDuration() const override { return GetSettings(TakedownType).Duration; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Takedown")
	FOxiTakedownSettings BehindHeadshotSettings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Takedown")
	FOxiTakedownSettings RetreatSnipeSettings;

	/** Widest angle between the view and an enemy's head that FindTarget accepts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Takedown", meta = (ClampMin = "0.0", ClampMax = "90.0", Units = "deg"))
	float TargetConeHalfAngle = 15.0f;

	/** Bone on the enemy's mesh that the takedown aims at and damages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Takedown")
	FName HeadBoneName = TEXT("spine_006");

	/**
	 * Weapon RetreatSnipe swaps to. The previous weapon comes back when the takedown stops.
	 * RetreatSnipe keeps the held weapon when the owner's Blueprint doesn't implement EquipWeaponNow.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Takedown")
	TSoftClassPtr<AOxiWeapon> SnipeWeaponClass;

private:
	const FOxiTakedownSettings& GetSettings(const EOxiTakedownType Type) const;
	AOxiFirstPersonCharacter* GetPlayer() const;

	/** Returns true when Enemy has a damage component with health left. */
	static bool IsEnemyAlive(const AActor* Enemy);

	/** FindTarget, plus the BehindHeadshot landing spot in OutBehindSpot. OutBehindSpot is untouched for other takedowns or a null result. */
	AOxiAICharacter* FindTargetAndSpot(const EOxiTakedownType Type, FVector& OutBehindSpot) const;

	/** Returns the world location of Enemy's HeadBoneName, or Enemy's eye location if the bone isn't found. */
	FVector GetHeadLocation(const AOxiAICharacter* Enemy) const;

	/** Finds where the player's capsule center lands behind Enemy. */
	bool FindBehindSpot(const AOxiAICharacter* Enemy, FVector& OutSpot) const;

	/** Stops Enemy's movement and focus and pauses its AI logic, or resumes the logic when bFrozen is false. */
	static void SetEnemyFrozen(AOxiAICharacter* Enemy, const bool bFrozen);

	/** Moves the player to Destination over MoveDuration by root motion and smears the view. */
	void StartDash(const FVector& Destination);

	/** Sets the hands AnimBP variable that lowers the held weapon while true. */
	void SetHandsLowered(const bool bLowered) const;

	/** Turns the view toward the target's head. RetreatSnipe also starts aiming down the sights on the first call. */
	void UpdateAim(const float Elapsed);

	/** Fires the equipped weapon, then deals lethal head damage to a target that survived the shot. */
	void Fire();

	/** Target FindTarget picked for the StartAbility call in progress. Null outside TryTakedown. */
	AOxiAICharacter* PendingTarget = nullptr;

	/** BehindHeadshot landing spot for the StartAbility call in progress. */
	FVector PendingBehindSpot = FVector::ZeroVector;

	EOxiTakedownType TakedownType = EOxiTakedownType::BehindHeadshot;
	TWeakObjectPtr<AOxiAICharacter> Target;

	/** Camera location at the end of the dash. The aim uses it while the dash runs. Unset when the dash end is unknown. */
	TOptional<FVector> PlannedEyeLocation;

	/** Weapon to swap back to when the takedown stops. Null when the takedown swapped nothing. */
	UPROPERTY(Transient)
	TSubclassOf<AOxiWeapon> PreviousWeaponClass;

	FRotator AimStartRotation = FRotator::ZeroRotator;
	float PreviousTimeDilation = 1.0f;
	float PreviousHandsAnimRate = 1.0f;

	/** True while the held weapon lowers and the snipe weapon waits for SwapTime. */
	bool bSwapPending = false;

	bool bAimStarted = false;
	bool bAimingDownSights = false;

	/** Shots fired this takedown. */
	int32 ShotsFired = 0;

	/** Time of the latest shot, counted from the start of the takedown. */
	float LastShotTime = 0.0f;

	uint16 RootMotionSourceID = 0;
};
