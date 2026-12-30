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
#include "OxiWeapon.h"
#include "VisualLogger/VisualLogger.h"

namespace
{
	// Time between brain updates (s)
	constexpr double BrainInterval = 0.5;

	// Time a casualty keeps the squad cautious (s)
	constexpr double CasualtyMemory = 10.0;

	// Threat health at or below which the squad turns aggressive (0..1)
	constexpr float AggressiveThreatHealth = 0.4f;

	// Share of members still living at or below which the squad turns cautious (0..1)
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
		// Alert squadmates if the new member is on alert
		AlertSquadmates(SquadMemberToAdd);
		return;
	}
	for (const AOxiCharacter* const Other : CurrentSquadMembers)
	{
		const UOxiThreatComponent* const OtherThreatComp = FindThreatComponent(Other);
		if (Other != SquadMemberToAdd && OtherThreatComp != nullptr && OtherThreatComp->IsAlerted() && IsMemberAlive(Other))
		{
			// Alert new squad member of an active alert
			const AOxiAICharacter* const NewAIMember = Cast<AOxiAICharacter>(SquadMemberToAdd);
			NewThreatComp->AlertAfter((NewAIMember != nullptr) ? NewAIMember->GetAlertDelay() : 0.0f);
			return;
		}
	}
}

/**
 *
 */
void AOxiSquad::AlertSquadmates(const AOxiCharacter* Alerted)
{
	for (const AOxiCharacter* const Other : CurrentSquadMembers)
	{
		UOxiThreatComponent* const OtherThreatComp = FindThreatComponent(Other);
		if (Other != Alerted && OtherThreatComp != nullptr && IsMemberAlive(Other))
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
	Report(OxiChar, EOxiSquadReport::Down);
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

	const double CurrentTime = GetWorld()->GetTimeSeconds();
	for (int i = RunningVO.Num() - 1; i >= 0; i--)
	{
		if (CurrentTime > RunningVO[i].StartTime + 5.0f)
		{
			RunningVO.RemoveAt(i);
		}
	}

	if (CurrentTime >= NextBrainTime)
	{
		NextBrainTime = CurrentTime + BrainInterval;
		UpdateBrain();
	}
}

/**
 *
 */
void AOxiSquad::UpdateBrain()
{
	const int32 Total = CurrentSquadMembers.Num();
	if (Total == 0)
	{
		return;
	}

	const AOxiFirstPersonCharacter* const Threat = GetSquadThreat(this);
	const UOxiDamageComponent* const ThreatDamage = (Threat != nullptr) ? Threat->FindComponentByClass<UOxiDamageComponent>() : nullptr;
	const float ThreatHealth = (ThreatDamage != nullptr) ? ThreatDamage->GetHealthFraction() : 1.0f;
	const float AliveShare = static_cast<float>(GetNumLivingSquadMembers()) / static_cast<float>(Total);
	const bool bRecentCasualty = LastCasualtyTime.IsSet() && GetWorld()->GetTimeSeconds() - LastCasualtyTime.GetValue() <= CasualtyMemory;

	EOxiSquadPosture NewPosture = EOxiSquadPosture::Steady;
	if (ThreatHealth <= AggressiveThreatHealth)
	{
		NewPosture = EOxiSquadPosture::Aggressive;
	}
	else if (AliveShare <= CautiousAliveShare || bRecentCasualty)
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
		UpdateAreas(Threat);
	}
}

/**
 * Spreads the living members on an arc facing the threat, one area per member.
 */
void AOxiSquad::UpdateAreas(const AActor* Threat)
{
	const FVector ThreatLocation = Threat->GetActorLocation();

	// Bearing of each living member from the threat (degrees)
	TArray<TPair<float, const AOxiCharacter*>> Bearings;
	FVector BearingSum = FVector::ZeroVector;
	for (const AOxiCharacter* const Member : CurrentSquadMembers)
	{
		if (IsMemberAlive(Member))
		{
			const FVector FromThreat = (Member->GetActorLocation() - ThreatLocation).GetSafeNormal2D();
			BearingSum += FromThreat;
			Bearings.Emplace(FMath::RadiansToDegrees(FMath::Atan2(FromThreat.Y, FromThreat.X)), Member);
		}
	}

	AreaCenters.Reset();
	if (Bearings.Num() == 0)
	{
		return;
	}

	// The arc centers on the squad's average bearing. Bearings that cancel out fall back to the first member's bearing.
	const float BaseAngle = BearingSum.IsNearlyZero() ? Bearings[0].Key : FMath::RadiansToDegrees(FMath::Atan2(BearingSum.Y, BearingSum.X));

	// Members are sorted by angle from BaseAngle so each takes the slot on its own side and no two members swap sides.
	Bearings.Sort([BaseAngle](const TPair<float, const AOxiCharacter*>& A, const TPair<float, const AOxiCharacter*>& B)
	{
		return FMath::FindDeltaAngleDegrees(BaseAngle, A.Key) < FMath::FindDeltaAngleDegrees(BaseAngle, B.Key);
	});

	// Slots sit AreaSpacingAngle apart and center on BaseAngle. Each area lies at the member's preferred range.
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
bool AOxiSquad::TryGetArea(const AActor* Member, FVector& OutCenter, float& OutRadius) const
{
	const FVector* const Center = (Member != nullptr) ? AreaCenters.Find(Member) : nullptr;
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
bool AOxiSquad::IsCovering(const AActor* Member) const
{
	return Member != nullptr && CoverMeHolder.Get() == Member && GetWorld()->GetTimeSeconds() < CoverMeEndTime;
}

/**
 *
 */
FOxiPostureScales AOxiSquad::GetPostureScales(const AOxiCharacter* Character)
{
	FOxiPostureScales Scales;
	const AOxiSquad* const Squad = (Character != nullptr) ? Character->GetSquad() : nullptr;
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
void AOxiSquad::Report(AOxiCharacter* Member, const EOxiSquadReport SquadReport)
{
	if (Member == nullptr)
	{
		return;
	}

	UE_VLOG_UELOG(this, LogOxiAI, Verbose, TEXT("%s reports %s"), *Member->GetName(), *UEnum::GetValueAsString(SquadReport));
	AOxiAICharacter* const AIMember = Cast<AOxiAICharacter>(Member);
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
			UpdateAreas(Threat);
		}
		break;
	case EOxiSquadReport::Down:
		LastCasualtyTime = GetWorld()->GetTimeSeconds();
		UpdateBrain();
		for (AOxiCharacter* const Other : CurrentSquadMembers)
		{
			AOxiAICharacter* const OtherAI = Cast<AOxiAICharacter>(Other);
			if (OtherAI != nullptr && OtherAI != Member && IsMemberAlive(OtherAI))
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
	default:
		break;
	}
}

/**
 *
 */
void AOxiSquad::RequestCoverFire(const AOxiCharacter* Reporter)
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
		if (ThreatComp == nullptr || ThreatComp->IsAlerted() == false || AIMember == Reporter || IsMemberAlive(AIMember) == false)
		{
			continue;
		}

		const UOxiCoverSpotComponent* const Spot = AIMember->GetCurrentCoverSpot();
		const AOxiWeapon* const Weapon = AIMember->GetWeapon();
		const bool bHolding = AIMember->IsAtCoverSpot() && AIMember->GetVelocity().Size2D() < HoldingSpeed;
		const bool bSeesThreat = ThreatComp->GetSnapshot().bHasLineOfSight || (Spot != nullptr && Spot->GetPeekVisibilityToTarget() > 0.0f);
		const bool bCanFire = Weapon != nullptr && Weapon->NeedsReload() == false;
		const float Distance = FVector::Dist2D(AIMember->GetActorLocation(), Reporter->GetActorLocation());
		if (bHolding && bSeesThreat && bCanFire && Distance < BestDistance)
		{
			BestDistance = Distance;
			BestMember = AIMember;
		}
	}

	if (BestMember != nullptr)
	{
		CoverMeHolder = BestMember;
		CoverMeEndTime = Now + CoverMeTime;
		UE_VLOG_UELOG(BestMember, LogOxiAI, Verbose, TEXT("%s covers %s"), *BestMember->GetName(), *Reporter->GetName());
		OxiAITags::SendEvent(BestMember->GetController(), OxiAITags::Squad_CoverMe);
	}
}

/**
 *
 */
int32 AOxiSquad::GetNumLivingSquadMembers() const
{
	int32 NumAlive = 0;
	for (const AOxiCharacter* const Member : CurrentSquadMembers)
	{
		if (IsMemberAlive(Member))
		{
			++NumAlive;
		}
	}
	return NumAlive;
}

/**
 *
 */
bool AOxiSquad::PlaySquadMemberVO(class AOxiAICharacter* const SquadMember, EOxiVOType VOType, USoundAttenuation* const SoundAttenuation)
{
	check(SquadMember != nullptr);

	if (SuppressVO)
	{
		return false;
	}

	TArray<FOxiVOData*> AvailableVO;
	TArray<FOxiVOData>& SquadVO = SquadMember->GetVOData();
	for (int i = 0; i < SquadVO.Num(); i++)
	{
		if (SquadVO[i].VOType == VOType)
		{
			AvailableVO.Add(&SquadVO[i]);
		}
	}

	if (AvailableVO.Num() == 0)
	{
		return false;
	}

	const double CurrentTimeSeconds = GetWorld()->GetTimeSeconds();
	float DelayBetween = 5.0f;
	if (VOType == EOxiVOType::Hurt)
	{
		DelayBetween = 3.0f;
	}

	for (int i = 0; i < RunningVO.Num(); i++)
	{
		if (CurrentTimeSeconds < RunningVO[i].StartTime + DelayBetween)
		{
			return false;
		}
	}

	while (AvailableVO.Num())
	{
		const int RandomIndex = FMath::RandRange(0, AvailableVO.Num() - 1);
		FOxiVOData& SelectedVO = *AvailableVO[RandomIndex];
		AvailableVO.RemoveAtSwap(RandomIndex);
		if (SelectedVO.StartTime <= 0.0f || CurrentTimeSeconds - SelectedVO.StartTime > VORepeatTime)
		{
			SelectedVO.StartTime = CurrentTimeSeconds;
			RunningVO.Add(SelectedVO);

			FVector AttachOffset(ForceInitToZero);
			UGameplayStatics::SpawnSoundAttached(SelectedVO.SoundWave, SquadMember->GetRootComponent(), EName(), AttachOffset,
				(FRotator)FRotator::ZeroRotator, (EAttachLocation::Type)EAttachLocation::KeepRelativeOffset, true, 1.0f, 1.0f, 0.0f,
				SoundAttenuation, nullptr, true);

			break;
		}

		if (AvailableVO.Num() == 0)
		{
			return false;
		}
	}

	return true;
}