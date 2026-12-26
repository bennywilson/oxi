// ELP 2022

#pragma once

#include "CoreMinimal.h"
#include "OxiCharacter.h"
#include "OxiCover.h"

#include "OxiSquad.generated.h"

UCLASS(BlueprintType)
class OXI_API AOxiSquad : public AActor
{
	GENERATED_BODY()

public:
	AOxiSquad();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable)
	void AddSquadMember(AOxiCharacter* const SquadMember);

	int GetNumSquadMembers() const { return CurrentSquadMembers.Num(); }
	int GetNumAliveSquadMembers() const;

	const TArray<AOxiCharacter*>& GetSquadMembers() const { return CurrentSquadMembers; }
	void GetAliveSquadMembers(TArray<AOxiCharacter*>& outSquadMembers);

	UFUNCTION(BlueprintCallable)
	bool PlaySquadMemberVO(class AOxiAICharacter* const squadMember, EOxiVOType VOType, USoundAttenuation* const soundAttenuation);

private:
	void SquadMemberKilledCB(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel);

protected:

	UPROPERTY(EditAnywhere)
	bool SuppressVO;

	UPROPERTY(Transient, BlueprintReadonly)
	TArray<AOxiCharacter*> CurrentSquadMembers;

private:
	TArray<FOxiVOData> RunningVO;
};
