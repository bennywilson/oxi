// ELP 2022

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ArrowComponent.h"
#include "OxiCover.generated.h"

class AOxiCharacter;

/**
 *
 */
UENUM()
enum class EOxiCoverProtectionLevel
{
	Unbreakable,
	High,
	Medium,
	Low,
	Broken
};

/**
 *
 */
struct FDebugTraceData
{
	FVector Start;
	FVector End;
	bool HitSomething;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnProtectionLevel, class AOxiCover* const, EOxiCoverProtectionLevel);

UCLASS(Blueprintable, editinlinenew, meta = (BlueprintSpawnableComponent))
class OXI_API UOxiCoverSpotComponent : public UArrowComponent
{
	friend class AOxiCover;

	GENERATED_UCLASS_BODY()

	virtual void BeginPlay() override;

	FVector GetLeanLeftFirePoint() const { return LeanLeftWorldFirePoint; }
	FVector GetLeanRightFirePoint() const { return LeanRightWorldFirePoint; }

	/** Returns the world point a crouching user fires over the cover from. */
	FVector GetOverTopFirePoint() const { return OverTopWorldFirePoint; }

	void SetLeftLeanVisibilityToTarget(const float visibility) { LeftLeanVisibilityToTarget = visibility; }
	void SetRightLeanVisibilityToTarget(const float visibility) { RightLeanVisibilityToTarget = visibility; }
	void SetOverTopVisibilityToTarget(const float visibility) { OverTopVisibilityToTarget = visibility; }

	UFUNCTION(BlueprintCallable)
	float GetLeftLeanVisibilityToTarget() const { return LeftLeanVisibilityToTarget; }

	UFUNCTION(BlueprintCallable)
	float GetRightLeanVisibilityToTarget() const { return RightLeanVisibilityToTarget; }

	/** Returns the share of the target's cells visible from the over-the-top fire point (0 to 1). Stays 0 on standing cover. */
	UFUNCTION(BlueprintCallable)
	float GetOverTopVisibilityToTarget() const { return OverTopVisibilityToTarget; }

	/** Returns the best visibility of the target from any of this spot's fire points (0 to 1). */
	float GetPeekVisibilityToTarget() const
	{
		return FMath::Max3(LeftLeanVisibilityToTarget, RightLeanVisibilityToTarget, OverTopVisibilityToTarget);
	}

	TArray<FDebugTraceData>& GetDebugTraceDataList() { return DebugTraceDataList; }

	/** Returns true while a character holds this spot. A destroyed character frees it. */
	bool IsTaken() const { return Occupant.IsValid(); }

	/** Returns the character holding this spot, or null when the spot is free. */
	AOxiCharacter* GetOccupant() const { return Occupant.Get(); }

protected:

	TArray<FTraceHandle>& GetVisibilityHandles() { return VisibilityTraceHandles; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EOxiCoverProtectionLevel Bleh;

private:
	FVector LeanLeftWorldFirePoint;
	FVector LeanRightWorldFirePoint;
	FVector OverTopWorldFirePoint;

	TArray<FDebugTraceData> DebugTraceDataList;

	TArray<FTraceHandle> VisibilityTraceHandles;
	float LeftLeanVisibilityToTarget;
	float RightLeanVisibilityToTarget;
	float OverTopVisibilityToTarget;

	/** Character holding this spot. AOxiCover::AddUser and RemoveUser set it. */
	TWeakObjectPtr<AOxiCharacter> Occupant;
};

/**
 * 
 */
UCLASS(Blueprintable)
class OXI_API AOxiCover : public AActor
{
	GENERATED_BODY()
	
public:
	AOxiCover();

	virtual void Tick(float DeltaTime) override;

	/** Gives Spot to NewUser. Returns false when Spot is taken or isn't one of this cover's spots. */
	UFUNCTION(BlueprintCallable)
	bool AddUser(AOxiCharacter* const NewUser, UOxiCoverSpotComponent* const Spot);

	/** Removes UserToRemove from this cover and frees its spot. */
	UFUNCTION(BlueprintCallable)
	void RemoveUser(AOxiCharacter* const UserToRemove);

	int GetNumUsers() const { return CurrentUsers.Num(); }

	EOxiCoverProtectionLevel GetCoverProtectionLevel() const { return ProtectionLevel;}

	/** Returns true when users crouch behind this cover and fire over it. False when they stand and lean around it. */
	bool IsCrouchCover() const;

	/** Returns the free spot that faces TargetPosition most directly, or null when every spot is taken. */
	UFUNCTION(BlueprintCallable)
	UOxiCoverSpotComponent* GetBestCoverSpot(const FVector TargetPosition);

	const TArray<UOxiCoverSpotComponent*>& GetCoverSpots() const { return CoverSpots; }

	uint32 GetCoverIndex() const { return CoverIndex; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void OnDestructibleTakeDamage(AActor* const DamageCauser, float DamageAmount);

public:
	FOnProtectionLevel OnProtectionLevelChanged;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	class UOxiDestructibleComponent* DestructibleComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EOxiCoverProtectionLevel ProtectionLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	class UStaticMeshComponent* UndamagedMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	class USkeletalMeshComponent* DamagedMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FComponentReference> CoverSpotList;

	// At init, the components in CoverSpotList are moved into CoverSpots
	TArray<UOxiCoverSpotComponent*> CoverSpots;

private:

	void UpdateVisTraces();

	void DebugDrawCoverInfo();

	UPROPERTY(Transient)
	TArray<AOxiCharacter*> CurrentUsers;

	uint32 CoverIndex;

	FScriptDelegate TakeDamageDelegate;
};
