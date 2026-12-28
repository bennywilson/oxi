// ELP 2022

#include "OxiSquad.h"
#include "Kismet/GameplayStatics.h"
#include "OxiAIManager.h"
#include "Components/OxiHumanDamageComponent.h"
#include "AIController.h"
#include "AI/OxiAITags.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "VisualLogger/VisualLogger.h"

namespace
{
	// Time between brain updates (s)
	constexpr double BrainInterval = 0.5;

	// Time a member's death keeps the squad cautious (s)
	constexpr double LossMemory = 10.0;

	// Threat health at or below which the squad turns aggressive (0..1)
	constexpr float AggressiveThreatHealth = 0.4f;

	// Share of members alive at or below which the squad turns cautious (0..1)
	constexpr float CautiousAliveShare = 0.5f;

	// Angle between neighboring areas on the arc around the threat (degrees)
	constexpr float AreaSpacingAngle = 30.0f;

	// Radius of each member's area (cm)
	constexpr float AreaRadius = 500.0f;

	// Range of an area for a member without a profile (cm)
	constexpr float DefaultAreaRange = 1000.0f;

	// Time a cover-me order lasts (s)
	constexpr double CoverMeTime = 3.0;

	// Speed below which a member counts as holding (cm/s)
	constexpr float HoldingSpeed = 50.0f;

	// Distance from his cover spot within which a member counts as holding (cm)
	constexpr float HoldingSpotDistance = 75.0f;

	// Time before the same bark may play again (s)
	constexpr double VORepeatTime = 10.0;

	// Returns true when Character has no damage component or is alive.
	bool IsMemberAlive(const AOxiCharacter* const Character)
	{
		if (IsValid(Character) == false)
		{
			return false;
		}
		const UOxiHumanDamageComponent* const DamageComp = Character->FindComponentByClass<UOxiHumanDamageComponent>();
		return DamageComp == nullptr || DamageComp->IsAlive();
	}

	// Returns the threat component on Character's controller, or null.
	UOxiThreatComponent* FindThreatComponent(const AOxiCharacter* const Character)
	{
		const AController* const Controller = IsValid(Character) ? Character->GetController() : nullptr;
		return (Controller != nullptr) ? Controller->FindComponentByClass<UOxiThreatComponent>() : nullptr;
	}

	// Returns the first registered player, or null.
	const AOxiFirstPersonCharacter* GetSquadThreat(UObject* const WorldContext)
	{
		const UOxiAIManager* const AIManager = GetOxiAIManager(WorldContext);
		return (AIManager != nullptr && AIManager->GetPlayerList().Num() > 0) ? AIManager->GetPlayerList()[0] : nullptr;
	}
}

/**
 * 
 */
AOxiSquad::AOxiSquad()
{
	PrimaryActorTick.bCanEverTick = true;
}

/**
 *
 */
void AOxiSquad::AddSquadMember(AOxiCharacter* const SquadMemberToAdd)
{
	if (ensure(SquadMemberToAdd) == false)
	{
		return;
	}

	SquadMemberToAdd->SetSquad(this);

	UOxiHumanDamageComponent* const DamageComp = Cast<UOxiHumanDamageComponent>(SquadMemberToAdd->GetComponentByClass(UOxiHumanDamageComponent::StaticClass()));
	if (DamageComp != nullptr)
	{
		DamageComp->OnDeath.AddUObject(this, &AOxiSquad::SquadMemberKilledCB);
	}

	CurrentSquadMembers.Add(SquadMemberToAdd);

	UOxiThreatComponent* const NewThreatComp = FindThreatComponent(SquadMemberToAdd);
	if (NewThreatComp == nullptr)
	{
		return;
	}
	if (NewThreatComp->IsAlerted())
	{
		AlertSquadmates(*SquadMemberToAdd);
		return;
	}
	for (const AOxiCharacter* const Other : CurrentSquadMembers)
	{
		const UOxiThreatComponent* const OtherThreatComp = FindThreatComponent(Other);
		if (Other != SquadMemberToAdd && OtherThreatComp != nullptr && OtherThreatComp->IsAlerted() && IsMemberAlive(Other))
		{
			const AOxiAICharacter* const NewAIMember = Cast<AOxiAICharacter>(SquadMemberToAdd);
			NewThreatComp->AlertAfter((NewAIMember != nullptr) ? NewAIMember->GetAlertDelay() : 0.0f);
			return;
		}
	}
}

/**
 *
 */
void AOxiSquad::AlertSquadmates(const AOxiCharacter& Alerted)
{
	for (const AOxiCharacter* const Other : CurrentSquadMembers)
	{
		UOxiThreatComponent* const OtherThreatComp = FindThreatComponent(Other);
		if (Other != &Alerted && OtherThreatComp != nullptr && IsMemberAlive(Other))
		{
			const AOxiAICharacter* const OtherAI = Cast<AOxiAICharacter>(Other);
			OtherThreatComp->AlertAfter((OtherAI != nullptr) ? OtherAI->GetAlertDelay() : 0.0f);
		}
	}
}

/**
 *
 */
void AOxiSquad::SquadMemberKilledCB(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel)
{
	check(DamageComp);

	AOxiCharacter* const OxiChar = Cast<AOxiCharacter>(Victim);
	check(OxiChar != nullptr);

	DamageComp->OnDeath.RemoveAll(this);
	Report(*OxiChar, EOxiSquadReport::Down);
}

/**
 *
 */
void AOxiSquad::BeginPlay()
{
	Super::BeginPlay();

	GetOxiAIManager(this)->RegisterSquad(this);
}

/**
 *
 */
void AOxiSquad::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

/*	for (int i = 0; i < CurrentSquadMembers.Num(); i++)
	{
		GWorld->DestroyActor(CurrentSquadMembers[i]);
	}
*/
	CurrentSquadMembers.Empty();

	UOxiAIManager* AIMgr = GetOxiAIManager(this);
	AIMgr->UnregisterSquad(this);
}

/**
 *
 */
void AOxiSquad::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const double curTimeSec = GetWorld()->GetTimeSeconds();
	for (int i = RunningVO.Num() - 1; i >= 0; i--)
	{
		if (curTimeSec > RunningVO[i].StartTime + 5.0f)
		{
			RunningVO.RemoveAt(i);
		}
	}

	if (curTimeSec >= NextBrainTime)
	{
		NextBrainTime = curTimeSec + BrainInterval;
		UpdateBrain();
	}
}

/**
 *
 */
void AOxiSquad::UpdateBrain()
{
	const double Now = GetWorld()->GetTimeSeconds();
	LossTimes.RemoveAll([Now](const double LossTime) { return Now - LossTime > LossMemory; });

	const int32 Total = CurrentSquadMembers.Num();
	if (Total == 0)
	{
		return;
	}

	const AOxiFirstPersonCharacter* const Threat = GetSquadThreat(this);
	const UOxiDamageComponent* const ThreatDamage = (Threat != nullptr) ? Threat->FindComponentByClass<UOxiDamageComponent>() : nullptr;
	const float ThreatHealth = (ThreatDamage != nullptr) ? ThreatDamage->GetHealthFraction() : 1.0f;
	const float AliveShare = static_cast<float>(GetNumAliveSquadMembers()) / static_cast<float>(Total);

	EOxiSquadPosture NewPosture = EOxiSquadPosture::Steady;
	if (ThreatHealth <= AggressiveThreatHealth)
	{
		NewPosture = EOxiSquadPosture::Aggressive;
	}
	else if (AliveShare <= CautiousAliveShare || LossTimes.Num() > 0)
	{
		NewPosture = EOxiSquadPosture::Cautious;
	}

	if (NewPosture != Posture)
	{
		Posture = NewPosture;
		UE_VLOG_UELOG(this, LogOxiAI, Verbose, TEXT("%s posture %s"), *GetName(), *UEnum::GetValueAsString(Posture));
	}

	if (Threat != nullptr)
	{
		UpdateAreas(*Threat);
	}
}

/**
 *
 */
void AOxiSquad::UpdateAreas(const AActor& Threat)
{
	const FVector ThreatLocation = Threat.GetActorLocation();
	TArray<TPair<float, const AOxiCharacter*>> Bearings;
	FVector BearingSum = FVector::ZeroVector;
	for (const AOxiCharacter* const Member : CurrentSquadMembers)
	{
		if (IsMemberAlive(Member))
		{
			const FVector Away = (Member->GetActorLocation() - ThreatLocation).GetSafeNormal2D();
			BearingSum += Away;
			Bearings.Emplace(FMath::RadiansToDegrees(FMath::Atan2(Away.Y, Away.X)), Member);
		}
	}

	AreaCenters.Reset();
	if (Bearings.Num() == 0)
	{
		return;
	}

	const float BaseAngle = BearingSum.IsNearlyZero() ? Bearings[0].Key : FMath::RadiansToDegrees(FMath::Atan2(BearingSum.Y, BearingSum.X));
	Bearings.Sort([BaseAngle](const TPair<float, const AOxiCharacter*>& A, const TPair<float, const AOxiCharacter*>& B)
	{
		return FMath::FindDeltaAngleDegrees(BaseAngle, A.Key) < FMath::FindDeltaAngleDegrees(BaseAngle, B.Key);
	});

	const float FirstSlot = -0.5f * static_cast<float>(Bearings.Num() - 1);
	for (int32 Index = 0; Index < Bearings.Num(); ++Index)
	{
		const AOxiAICharacter* const AIMember = Cast<AOxiAICharacter>(Bearings[Index].Value);
		const UOxiEnemyProfile* const Profile = (AIMember != nullptr) ? AIMember->GetProfile() : nullptr;
		const float Range = (Profile != nullptr) ? Profile->CoverSettings.PreferredRange : DefaultAreaRange;
		const float Angle = FMath::DegreesToRadians(BaseAngle + (FirstSlot + Index) * AreaSpacingAngle);
		const FVector Center = ThreatLocation + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Range;
		AreaCenters.Add(Bearings[Index].Value, Center);
		UE_VLOG_LOCATION(Bearings[Index].Value, LogOxiAI, Verbose, Center, AreaRadius, FColor::Cyan, TEXT("area"));
	}
}

/**
 *
 */
bool AOxiSquad::GetArea(const AActor& Member, FVector& OutCenter, float& OutRadius) const
{
	const FVector* const Center = AreaCenters.Find(&Member);
	if (Center == nullptr)
	{
		return false;
	}
	OutCenter = *Center;
	OutRadius = AreaRadius;
	return true;
}

/**
 *
 */
bool AOxiSquad::IsCovering(const AActor& Member) const
{
	return CoverMeHolder.Get() == &Member && GetWorld()->GetTimeSeconds() < CoverMeEndTime;
}

/**
 *
 */
FOxiPostureScales AOxiSquad::GetPostureScales(const AOxiCharacter& Character)
{
	FOxiPostureScales Scales;
	const AOxiSquad* const Squad = Character.GetSquad();
	const EOxiSquadPosture SquadPosture = (Squad != nullptr) ? Squad->GetPosture() : EOxiSquadPosture::Steady;
	if (SquadPosture == EOxiSquadPosture::Aggressive)
	{
		Scales.Push = 2.0f;
		Scales.Hide = 0.6f;
		Scales.Rush = 1.5f;
		Scales.Flee = 0.5f;
	}
	else if (SquadPosture == EOxiSquadPosture::Cautious)
	{
		Scales.Push = 0.0f;
		Scales.Hide = 1.5f;
		Scales.Rush = 0.5f;
		Scales.Flee = 1.5f;
	}
	return Scales;
}

/**
 *
 */
void AOxiSquad::Report(AOxiCharacter& Member, const EOxiSquadReport SquadReport)
{
	UE_VLOG_UELOG(this, LogOxiAI, Verbose, TEXT("%s reports %s"), *Member.GetName(), *UEnum::GetValueAsString(SquadReport));
	AOxiAICharacter* const AIMember = Cast<AOxiAICharacter>(&Member);
	switch (SquadReport)
	{
	case EOxiSquadReport::Reloading:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::Reloading, nullptr);
		}
		RequestCoverFire(Member);
		break;
	case EOxiSquadReport::FallingBack:
	case EOxiSquadReport::Rushing:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::BattleCommand, nullptr);
		}
		RequestCoverFire(Member);
		break;
	case EOxiSquadReport::Flanked:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::BattleChatter, nullptr);
		}
		if (const AOxiFirstPersonCharacter* const Threat = GetSquadThreat(this))
		{
			UpdateAreas(*Threat);
		}
		break;
	case EOxiSquadReport::Down:
		LossTimes.Add(GetWorld()->GetTimeSeconds());
		UpdateBrain();
		for (AOxiCharacter* const Other : CurrentSquadMembers)
		{
			AOxiAICharacter* const OtherAI = Cast<AOxiAICharacter>(Other);
			if (OtherAI != nullptr && OtherAI != &Member && IsMemberAlive(OtherAI))
			{
				PlaySquadMemberVO(OtherAI, EOxiVOType::BattleChatter, nullptr);
				break;
			}
		}
		break;
	case EOxiSquadReport::ThreatReloading:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::BattleCommand, nullptr);
		}
		break;
	case EOxiSquadReport::Startled:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::EnemyDiscovered, nullptr);
		}
		break;
	case EOxiSquadReport::Alerted:
		if (AIMember != nullptr)
		{
			PlaySquadMemberVO(AIMember, EOxiVOType::EnemyDiscovered, nullptr);
		}
		AlertSquadmates(Member);
		break;
	}
}

/**
 *
 */
void AOxiSquad::RequestCoverFire(const AOxiCharacter& Reporter)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (CoverMeHolder.IsValid() && Now < CoverMeEndTime)
	{
		return;
	}

	const AOxiAICharacter* BestMember = nullptr;
	float BestDistance = UE_BIG_NUMBER;
	for (const AOxiCharacter* const Member : CurrentSquadMembers)
	{
		const AOxiAICharacter* const AIMember = Cast<AOxiAICharacter>(Member);
		const AAIController* const AIController = (AIMember != nullptr) ? Cast<AAIController>(AIMember->GetController()) : nullptr;
		const UOxiThreatComponent* const ThreatComp = (AIController != nullptr) ? AIController->FindComponentByClass<UOxiThreatComponent>() : nullptr;
		if (ThreatComp == nullptr || ThreatComp->IsAlerted() == false || AIMember == &Reporter || IsMemberAlive(AIMember) == false)
		{
			continue;
		}

		const UOxiCoverSpotComponent* const Spot = AIMember->GetCurrentCoverSpot();
		const bool bHolding = Spot != nullptr && AIMember->GetVelocity().Size2D() < HoldingSpeed
			&& FVector::Dist2D(Spot->GetComponentLocation(), AIMember->GetActorLocation()) <= HoldingSpotDistance;
		const bool bSeesThreat = ThreatComp->GetSnapshot().bHasLineOfSight || (Spot != nullptr && Spot->GetPeekVisibilityToTarget() > 0.0f);
		const float Distance = FVector::Dist2D(AIMember->GetActorLocation(), Reporter.GetActorLocation());
		if (bHolding && bSeesThreat && Distance < BestDistance)
		{
			BestDistance = Distance;
			BestMember = AIMember;
		}
	}

	if (BestMember != nullptr)
	{
		CoverMeHolder = BestMember;
		CoverMeEndTime = Now + CoverMeTime;
		UE_VLOG_UELOG(BestMember, LogOxiAI, Verbose, TEXT("%s covers %s"), *BestMember->GetName(), *Reporter.GetName());
		OxiAITags::SendEvent(*BestMember->GetController(), OxiAITags::Squad_CoverMe);
	}
}

/**
 *
 */
int AOxiSquad::GetNumAliveSquadMembers() const
{
	int NumAlive = 0;

	for (int i = 0; i < CurrentSquadMembers.Num(); i++)
	{
		AOxiCharacter* const SquadMember = CurrentSquadMembers[i];
		UOxiHumanDamageComponent* const DamageComp = Cast<UOxiHumanDamageComponent>(SquadMember->GetComponentByClass(UOxiHumanDamageComponent::StaticClass()));
		if (DamageComp == nullptr || DamageComp->IsAlive())
		{
			NumAlive++;
		}
	}

	return NumAlive;
}

/**
 *
 */
void AOxiSquad::GetAliveSquadMembers(TArray<AOxiCharacter*>& outSquadMembers)
{
	check(outSquadMembers.Num() == 0);

	for (int i = 0; i < CurrentSquadMembers.Num(); i++)
	{
		AOxiCharacter* const SquadMember = CurrentSquadMembers[i];
		UOxiHumanDamageComponent* const DamageComp = Cast<UOxiHumanDamageComponent>(SquadMember->GetComponentByClass(UOxiHumanDamageComponent::StaticClass()));
		if (DamageComp != nullptr && DamageComp->IsAlive() == false)
		{
			continue;
		}
		outSquadMembers.Add(SquadMember);
	}
}

/**
 *
 */
bool AOxiSquad::PlaySquadMemberVO(class AOxiAICharacter* const squadMember, EOxiVOType VOType, USoundAttenuation* const soundAttenuation)
{
	check(squadMember != nullptr);

	if (SuppressVO)
	{
		return false;
	}

	TArray<FOxiVOData*> availableVO;
	TArray<FOxiVOData>& squadVO = squadMember->GetVOData();
	for (int i = 0; i < squadVO.Num(); i++)
	{
		if (squadVO[i].VOType == VOType)
		{
			availableVO.Add(&squadVO[i]);
		}
	}

	if (availableVO.Num() == 0)
	{
		return false;
	}

	const double currentTimeSeconds = GetWorld()->GetTimeSeconds();
	float delayBetween = 5.0f;
	if (VOType == EOxiVOType::Hurt)
	{
		delayBetween = 3.0f;
	}

	for (int i = 0; i < RunningVO.Num(); i++)
	{
		if (currentTimeSeconds < RunningVO[i].StartTime + delayBetween)
		{
			return false;
		}
	}

	while (availableVO.Num())
	{
		const int randIdx = FMath::RandRange(0, availableVO.Num() - 1);
		FOxiVOData& selectedVO = *availableVO[randIdx];
		availableVO.RemoveAtSwap(randIdx);
		if (selectedVO.StartTime <= 0.0f || currentTimeSeconds - selectedVO.StartTime > VORepeatTime)
		{
			selectedVO.StartTime = currentTimeSeconds;
			RunningVO.Add(selectedVO);

			FVector someVec(ForceInitToZero);
			UGameplayStatics::SpawnSoundAttached(selectedVO.SoundWave, squadMember->GetRootComponent(), EName(), someVec, (FRotator)FRotator::ZeroRotator, (EAttachLocation::Type)EAttachLocation::KeepRelativeOffset, true, 1.0f, 1.0f, 0.0f, soundAttenuation, nullptr, true);

			break;
		}

		if (availableVO.Num() == 0)
		{
			return false;
		}
	}

	return true;
}