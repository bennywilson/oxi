// ELP 2022

#pragma once

#include "CoreMinimal.h"
#include "OxiCharacter.h"
#include "OxiCover.h"

#include "OxiSquad.generated.h"

class AOxiAICharacter;

/** How boldly a squad fights. */
UENUM(BlueprintType)
enum class EOxiSquadPosture : uint8
{
	/** Profiles decide. */
	Steady,
	/** The threat is hurt. Pushes and rushes are likelier and hides shorter. */
	Aggressive,
	/** The squad is thinned or just lost a member. No pushes, fewer rushes, more flees and longer hides. */
	Cautious,
};

/** News a soldier gives his squad. */
UENUM(BlueprintType)
enum class EOxiSquadReport : uint8
{
	Reloading,
	FallingBack,
	Rushing,
	/** His cover spot started failing a gate. */
	Flanked,
	Down,
	/** The threat started reloading. */
	ThreatReloading,
	/** The threat came close or dashed in. */
	Startled,
	/** He noticed the threat, took a hit, or a squadmate's alert reached him. */
	Alerted,
};

/** Multipliers a squad posture applies to profile tuning. */
struct FOxiPostureScales
{
	float Push = 1.0f;
	float Hide = 1.0f;
	float Rush = 1.0f;
	float Flee = 1.0f;
};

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

	/** Returns the squad's posture. Steady until the first brain update. */
	UFUNCTION(BlueprintPure)
	EOxiSquadPosture GetPosture() const { return Posture; }

	/** Returns the multipliers the squad's posture applies. All 1 when Character is null or has no squad. */
	static FOxiPostureScales GetPostureScales(const AOxiCharacter* Character);

	/**
	 * Takes SquadReport from Member, plays its bark, and asks a holding squadmate to cover him when he leaves or reloads.
	 * Does nothing for a null Member.
	 */
	void Report(AOxiCharacter* Member, const EOxiSquadReport SquadReport);

	/** Fills the area on the arc around the threat that Member's cover search rewards. Returns false when he has none or is null. */
	bool GetArea(const AActor* Member, FVector& OutCenter, float& OutRadius) const;

	/** Returns true while Member holds the squad's cover-me order. False for a null Member. */
	bool IsCovering(const AActor* Member) const;

private:
	void SquadMemberKilledCB(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel);

	/** Updates the posture from the alive share, recent losses and the threat's health, then reassigns areas. */
	void UpdateBrain();

	/** Gives each alive member an area on an arc around Threat at his preferred range, in bearing order. Threat must not be null. */
	void UpdateAreas(const AActor* Threat);

	/** Sends AI.Squad.CoverMe to the nearest holding member other than Reporter that sees the threat. Reporter must not be null. */
	void RequestCoverFire(const AOxiCharacter* Reporter);

	/** Alerts each alive member other than Alerted after his alert delay. */
	void AlertSquadmates(const AOxiCharacter* Alerted);

	EOxiSquadPosture Posture = EOxiSquadPosture::Steady;

	/** World time of the next brain update (s). */
	double NextBrainTime = 0.0;

	/** World times of member deaths (s). */
	TArray<double> LossTimes;

	/** Area center for each member, from the latest brain update. */
	TMap<TWeakObjectPtr<const AActor>, FVector> AreaCenters;

	/** Member holding the cover-me order. */
	TWeakObjectPtr<const AActor> CoverMeHolder;

	/** World time the cover-me order ends (s). */
	double CoverMeEndTime = 0.0;

protected:

	UPROPERTY(EditAnywhere)
	bool SuppressVO;

	UPROPERTY(Transient, BlueprintReadonly)
	TArray<AOxiCharacter*> CurrentSquadMembers;

private:
	TArray<FOxiVOData> RunningVO;
};
