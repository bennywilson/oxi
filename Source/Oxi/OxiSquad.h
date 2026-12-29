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

/** News a soldier gives the squad. */
UENUM(BlueprintType)
enum class EOxiSquadReport : uint8
{
	Reloading,
	FallingBack,
	Rushing,
	/** The soldier's cover spot started failing a gate. */
	Flanked,
	Down,
	/** The threat started reloading. */
	ThreatReloading,
	/** The threat came close or dashed in. */
	Startled,
	/** The soldier noticed the threat, took a hit, or a squadmate's alert arrived. */
	Alerted,
};

/** Multipliers a squad's posture applies to enemy profile values. All 1 in the Steady posture. */
struct FOxiPostureScales
{
	/** Scales the profile's PushWeight. 0 stops pushes. */
	float Push = 1.0f;

	/** Scales the duration of a timed Hide. */
	float Hide = 1.0f;

	/** Scales the profile's RushWeight. */
	float Rush = 1.0f;

	/** Scales the profile's FleeWeight. */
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

	/** Returns the number of living members. */
	int32 GetNumLivingSquadMembers() const;

	UFUNCTION(BlueprintCallable)
	bool PlaySquadMemberVO(class AOxiAICharacter* const SquadMember, EOxiVOType VOType, USoundAttenuation* const SoundAttenuation);

	/** Returns the squad's posture. Steady until the first brain update. */
	UFUNCTION(BlueprintPure)
	EOxiSquadPosture GetPosture() const { return Posture; }

	/** Returns the multipliers the squad's posture applies. */
	static FOxiPostureScales GetPostureScales(const AOxiCharacter* Character);

	/**
	 * Takes SquadReport from Member, plays its bark, and asks a holding squadmate to cover Member during a move or reload.
	 */
	void Report(AOxiCharacter* Member, const EOxiSquadReport SquadReport);

	/** Fills the area on the arc around the threat that Member's cover search rewards. Returns false when Member has none or is null. */
	bool GetArea(const AActor* Member, FVector& OutCenter, float& OutRadius) const;

	/** Returns true while Member holds the squad's cover-me order. */
	bool IsCovering(const AActor* Member) const;

private:
	void SquadMemberKilledCB(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel);

	/** Updates the posture from the squad's casualties and the threat's health, then reassigns areas. */
	void UpdateBrain();

	/**
	 * Gives each living member an area on an arc around Threat at the member's preferred range, in bearing order.
	 * Threat must not be null.
	 */
	void UpdateAreas(const AActor* Threat);

	/**
	 * Sends AI.Squad.CoverMe to the alerted squadmate nearest Reporter that holds a cover spot and sees the threat.
	 * Does nothing while an earlier cover-me order lasts. Reporter must not be null.
	 */
	void RequestCoverFire(const AOxiCharacter* Reporter);

	/** Alerts the rest of the squad. Each member reacts after their own delay. */
	void AlertSquadmates(const AOxiCharacter* Alerted);

	EOxiSquadPosture Posture = EOxiSquadPosture::Steady;

	/** World time of the next brain update (s). */
	double NextBrainTime = 0.0;

	/** World time of the latest casualty (s). Unset before any casualty. */
	TOptional<double> LastCasualtyTime;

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
