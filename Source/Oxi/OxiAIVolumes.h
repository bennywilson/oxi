// ELP 2022

#pragma once

#include "CoreMinimal.h"
#include "OxiCharacter.h"
#include "OxiAIManager.h"
#include "OxiSquad.h"
#include "GameFramework/PhysicsVolume.h"
#include "OxiAIVolumes.generated.h"

class UOxiEnemyProfile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSquadSpawned, class AOxiCharacter* const, character);

/**
 * 
 */
UCLASS()
class OXI_API AOxiAISquadMemberSpawn : public AActor
{
	GENERATED_BODY()

public:
	AOxiAISquadMemberSpawn(const FObjectInitializer&);

	TSubclassOf<AOxiCharacter> GetOxiCharacterClassToSpawn() const { return OxiCharacterToSpawn; }

	/** Returns the profile given to the spawned character, or null to keep the character's own. */
	UOxiEnemyProfile* GetProfileOverride() const { return ProfileOverride; }

private:
	UPROPERTY(EditAnywhere)
	TSubclassOf<AOxiCharacter> OxiCharacterToSpawn;

	/** Profile given to the spawned character. Null keeps the profile set on the character class. */
	UPROPERTY(EditAnywhere)
	TObjectPtr<UOxiEnemyProfile> ProfileOverride;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	UBillboardComponent* SpriteComponent;

	UPROPERTY()
	UArrowComponent* ArrowComponent;
#endif
};

/**
 * 
 */
UENUM()
enum class EAISpawnSquadTriggerCondition
{
	PlayerEntersVolume = 0,
};

/**
 *
 */
UCLASS()
class OXI_API AOxiBattlefieldVolume : public APhysicsVolume
{
	 GENERATED_BODY()
};

/**
 * 
 */
UCLASS()
class OXI_API AOxiAISpawnSquadTrigger : public APhysicsVolume
{
	GENERATED_BODY()
	
	AOxiAISpawnSquadTrigger();

	virtual void ActorEnteredVolume(class AActor* Other) override;

	UFUNCTION(BlueprintCallable)
	void ActivateSpawnSquadTrigger();

protected:

	UPROPERTY(EditAnywhere)
	TArray<TSubclassOf<AOxiSquad>> SquadTypes;

	UPROPERTY(EditAnywhere)
	TArray<AOxiAISquadMemberSpawn*> SquadMembersToSpawn;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite)
	TArray<AOxiAICharacter*> PosedSquadMembersToSpawn;

	UPROPERTY()
	EAISpawnSquadTriggerCondition SpawnCondition;

	UPROPERTY(EditAnywhere)
	struct FOxiSquadBehaviorContexts BehaviorOverrides;

	UPROPERTY(Transient)
	class AOxiSquad* Squad;

	UPROPERTY(Transient)
	bool HasFired;

	UPROPERTY(BlueprintAssignable)
	FOnSquadSpawned OnSquadSpawned;
};
