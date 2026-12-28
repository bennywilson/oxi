// ELP 2026

#include "AI/OxiThreatComponent.h"
#include "AI/OxiAITags.h"
#include "AI/OxiAITrace.h"
#include "AI/OxiEnemyProfile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "OxiAIManager.h"
#include "OxiCharacter.h"
#include "OxiCover.h"
#include "OxiSquad.h"
#include "OxiDashAbility.h"
#include "AI/OxiDashPlanner.h"
#include "TimerManager.h"
#include "VisualLogger/VisualLogger.h"

UOxiThreatComponent::UOxiThreatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOxiThreatComponent::StartChecks(APawn& InEnemy, const UOxiEnemyProfile& InProfile)
{
	StopChecks();

	Enemy = &InEnemy;
	Profile = &InProfile;
	LastCheckTime = GetWorld()->GetTimeSeconds();
	LastHitTime = -1.0;
	LastThreatDashTime = -1.0;
	LastThreatDashEndLocation = FVector::ZeroVector;

	const AOxiAICharacter* const Soldier = Cast<AOxiAICharacter>(&InEnemy);
	AlertRadius = (Soldier != nullptr) ? Soldier->GetAlertRadius() : 0.0f;
	bAlerted = false;
	PendingAlertTime = -1.0;
	if (AlertRadius <= 0.0f)
	{
		BecomeAlerted();
	}

	if (UOxiDamageComponent* const DamageComp = InEnemy.FindComponentByClass<UOxiDamageComponent>())
	{
		DamageComp->OnTakeDamage.AddDynamic(this, &UOxiThreatComponent::OnEnemyTakeDamage);
	}

	// A random first delay keeps enemies that start together from checking on the same frame
	const float FirstDelay = FMath::FRandRange(0.0f, CheckInterval);
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UOxiThreatComponent::RunChecks, CheckInterval, true, FirstDelay);
}

void UOxiThreatComponent::StopChecks()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}

	if (IsValid(Enemy))
	{
		if (UOxiDamageComponent* const DamageComp = Enemy->FindComponentByClass<UOxiDamageComponent>())
		{
			DamageComp->OnTakeDamage.RemoveDynamic(this, &UOxiThreatComponent::OnEnemyTakeDamage);
		}
	}

	BindThreatDash(nullptr);
	ThreatHistory.Reset();
	LastAimedTime = -1.0;
	Enemy = nullptr;
	Profile = nullptr;
	Snapshot = FOxiThreatSnapshot();
}

void UOxiThreatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChecks();

	Super::EndPlay(EndPlayReason);
}

void UOxiThreatComponent::OnEnemyTakeDamage(AActor* DamagedActor, FOxiDamageInfo DamageInfo)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bWasJustHit = Profile != nullptr && LastHitTime >= 0.0 && Now - LastHitTime <= Profile->ThreatJustHitTime;
	LastHitTime = Now;

	if (bAlerted == false)
	{
		BecomeAlerted();
	}

	if (bWasJustHit == false)
	{
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Threat_Hit);
		TrySendEvade();
	}
}

void UOxiThreatComponent::AlertAfter(const float Delay)
{
	if (bAlerted)
	{
		return;
	}

	const double AlertTime = GetWorld()->GetTimeSeconds() + FMath::Max(Delay, 0.0f);
	if (PendingAlertTime < 0.0 || AlertTime < PendingAlertTime)
	{
		PendingAlertTime = AlertTime;
	}
}

void UOxiThreatComponent::BecomeAlerted()
{
	bAlerted = true;
	PendingAlertTime = -1.0;
	UE_VLOG_UELOG(GetOwner(), LogOxiAI, Verbose, TEXT("%s alerted"), *GetNameSafe(Enemy));

	OxiAITags::SendEvent(*GetOwner(), OxiAITags::Threat_Alerted);
	if (AOxiAICharacter* const Soldier = Cast<AOxiAICharacter>(Enemy))
	{
		Soldier->OnAlerted();
	}
	ReportToSquad(EOxiSquadReport::Alerted);
}

void UOxiThreatComponent::TrySendEvade()
{
	// Distance from a held cover spot within which he counts as in cover (cm)
	constexpr float InCoverDistance = 75.0f;

	if (bAlerted == false)
	{
		return;
	}

	const AOxiAICharacter* const Soldier = Cast<AOxiAICharacter>(Enemy);
	const UOxiDashAbility* const Dash = (Soldier != nullptr) ? Soldier->FindComponentByClass<UOxiDashAbility>() : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	const EOxiForcedDash Forced = UOxiDashPlanner::GetForcedDash();
	if (Profile == nullptr || Dash == nullptr || Profile->bCanDash == false || Forced == EOxiForcedDash::Off || Dash->GetChargeLevel() < 1.0f
		|| (LastEvadeTime >= 0.0 && Now - LastEvadeTime < Profile->EvadeCooldown))
	{
		return;
	}

	const UOxiCoverSpotComponent* const Spot = Soldier->GetCurrentCoverSpot();
	if (Spot != nullptr && FVector::Dist2D(Spot->GetComponentLocation(), Soldier->GetActorLocation()) <= InCoverDistance)
	{
		return;
	}

	if (Forced == EOxiForcedDash::Evade || FMath::FRand() < Profile->EvadeChance)
	{
		LastEvadeTime = Now;
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Threat_Evade);
	}
}

void UOxiThreatComponent::OnThreatDashStarted(UOxiDashAbility* Dash, FVector StartLocation, FVector TargetEndLocation)
{
	LastThreatDashTime = GetWorld()->GetTimeSeconds();
	LastThreatDashEndLocation = TargetEndLocation;
	Snapshot.ThreatDashEndLocation = TargetEndLocation;
	Snapshot.TimeSinceThreatDash = 0.0f;

	if (IsValid(Enemy) && Profile != nullptr
		&& FVector::Dist(Enemy->GetActorLocation(), TargetEndLocation) <= Profile->ThreatDashLandingDistance)
	{
		SendReactionEvent(OxiAITags::Threat_DashLanding);
	}
}

void UOxiThreatComponent::SendReactionEvent(const FGameplayTag& Tag)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (bAlerted == false || Profile == nullptr || (LastReactionTime >= 0.0 && Now - LastReactionTime < Profile->ReactionCooldown))
	{
		return;
	}

	LastReactionTime = Now;
	OxiAITags::SendEvent(*GetOwner(), Tag);
	ReportToSquad(EOxiSquadReport::Startled);
}

void UOxiThreatComponent::ReportToSquad(const EOxiSquadReport Report) const
{
	AOxiCharacter* const Character = Cast<AOxiCharacter>(Enemy);
	if (AOxiSquad* const Squad = (Character != nullptr) ? Character->GetSquad() : nullptr)
	{
		Squad->Report(*Character, Report);
	}
}

void UOxiThreatComponent::BindThreatDash(UOxiDashAbility* const NewThreatDash)
{
	UOxiDashAbility* const OldThreatDash = BoundThreatDash.Get();
	if (NewThreatDash == OldThreatDash)
	{
		return;
	}

	if (OldThreatDash != nullptr)
	{
		OldThreatDash->OnDashStarted.RemoveDynamic(this, &UOxiThreatComponent::OnThreatDashStarted);
	}
	if (NewThreatDash != nullptr)
	{
		NewThreatDash->OnDashStarted.AddDynamic(this, &UOxiThreatComponent::OnThreatDashStarted);
	}
	BoundThreatDash = NewThreatDash;
}

FVector UOxiThreatComponent::GetThreatLocationAgo(const float Seconds) const
{
	const APawn* const Threat = Snapshot.Threat;
	if (Threat == nullptr || ThreatHistory.Num() == 0)
	{
		return (Threat != nullptr) ? Threat->GetActorLocation() : FVector::ZeroVector;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double Target = Now - FMath::Clamp(Seconds, 0.0f, HistoryDuration);
	const FThreatSample& Latest = ThreatHistory.Last();
	if (Target >= Latest.Time)
	{
		const double Span = Now - Latest.Time;
		const float Alpha = (Span > UE_DOUBLE_SMALL_NUMBER) ? static_cast<float>((Target - Latest.Time) / Span) : 1.0f;
		return FMath::Lerp(Latest.Location, Threat->GetActorLocation(), Alpha);
	}

	for (int32 Index = ThreatHistory.Num() - 1; Index > 0; Index--)
	{
		const FThreatSample& Older = ThreatHistory[Index - 1];
		const FThreatSample& Newer = ThreatHistory[Index];
		if (Older.Time <= Target)
		{
			const float Alpha = static_cast<float>((Target - Older.Time) / FMath::Max(Newer.Time - Older.Time, UE_DOUBLE_SMALL_NUMBER));
			return FMath::Lerp(Older.Location, Newer.Location, Alpha);
		}
	}
	return ThreatHistory[0].Location;
}

void UOxiThreatComponent::RunChecks()
{
	const UWorld* const World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = static_cast<float>(Now - LastCheckTime);
	LastCheckTime = Now;

	APawn* const Threat = UGameplayStatics::GetPlayerPawn(this, 0);
	UOxiDashAbility* const ThreatDashAbility = IsValid(Threat) ? Threat->FindComponentByClass<UOxiDashAbility>() : nullptr;
	BindThreatDash(ThreatDashAbility);

	if (IsValid(Enemy) == false || Profile == nullptr || IsValid(Threat) == false)
	{
		Snapshot = FOxiThreatSnapshot();
		ThreatHistory.Reset();
		return;
	}

	const bool bWasClose = Snapshot.bIsClose;
	const bool bWasExposed = Snapshot.bIsExposed;
	const bool bWasAimedAt = Snapshot.bIsAimedAt;

	Snapshot.Threat = Threat;

	const FVector EnemyCenter = Enemy->GetActorLocation();
	const FVector ThreatCenter = Threat->GetActorLocation();
	const FVector ThreatToEnemy = EnemyCenter - ThreatCenter;

	ThreatHistory.Add({ Now, ThreatCenter });
	while (ThreatHistory.Num() > 2 && ThreatHistory[1].Time < Now - HistoryDuration)
	{
		ThreatHistory.RemoveAt(0, EAllowShrinking::No);
	}
	Snapshot.Distance = ThreatToEnemy.Size();
	Snapshot.ClosingSpeed = Threat->GetVelocity() | ThreatToEnemy.GetSafeNormal();
	Snapshot.bIsClose = Snapshot.Distance < Profile->ThreatPointBlankDistance
		|| (Snapshot.Distance < Profile->ThreatCloseDistance && Snapshot.ClosingSpeed > Profile->ThreatCloseSpeed);

	FVector ThreatEyes;
	FRotator ThreatView;
	Threat->GetActorEyesViewPoint(ThreatEyes, ThreatView);
	FVector EnemyEyes;
	FRotator EnemyView;
	Enemy->GetActorEyesViewPoint(EnemyEyes, EnemyView);

	Snapshot.bIsExposed = OxiAITrace::IsTraceClear(*World, ThreatEyes, EnemyCenter, *Threat, *Enemy);
	Snapshot.bHasLineOfSight = OxiAITrace::IsTraceClear(*World, EnemyEyes, ThreatCenter, *Threat, *Enemy);

	const float ViewDot = ThreatView.Vector() | (EnemyCenter - ThreatEyes).GetSafeNormal();
	Snapshot.AimAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ViewDot, -1.0f, 1.0f)));
	const bool bIsInAimAngle = Snapshot.bIsExposed && Snapshot.AimAngle <= Profile->ThreatAimAngle;
	Snapshot.AimedTime = bIsInAimAngle ? Snapshot.AimedTime + DeltaSeconds : 0.0f;
	Snapshot.bIsAimedAt = bIsInAimAngle && Snapshot.AimedTime >= Profile->ThreatAimedTime;
	if (Snapshot.AimAngle <= Profile->ThreatAimAngle || LastAimedTime < 0.0)
	{
		LastAimedTime = Now;
	}
	Snapshot.TimeSinceAimedAt = static_cast<float>(Now - LastAimedTime);

	Snapshot.TimeSinceHit = (LastHitTime >= 0.0) ? static_cast<float>(Now - LastHitTime) : -1.0f;
	Snapshot.bWasJustHit = LastHitTime >= 0.0 && Snapshot.TimeSinceHit <= Profile->ThreatJustHitTime;

	const UOxiDamageComponent* const DamageComp = Enemy->FindComponentByClass<UOxiDamageComponent>();
	Snapshot.HealthFraction = (DamageComp != nullptr) ? DamageComp->GetHealthFraction() : 1.0f;

	const UOxiDashAbility* const DashAbility = Enemy->FindComponentByClass<UOxiDashAbility>();
	Snapshot.DashChargeLevel = (DashAbility != nullptr) ? DashAbility->GetChargeLevel() : 0.0f;

	const UOxiDamageComponent* const ThreatDamageComp = Threat->FindComponentByClass<UOxiDamageComponent>();
	Snapshot.ThreatHealthFraction = (ThreatDamageComp != nullptr) ? ThreatDamageComp->GetHealthFraction() : 1.0f;

	Snapshot.ThreatDashChargeLevel = (ThreatDashAbility != nullptr) ? ThreatDashAbility->GetChargeLevel() : 0.0f;

	if (bAlerted == false && ((PendingAlertTime >= 0.0 && Now >= PendingAlertTime)
		|| (Snapshot.bHasLineOfSight && Snapshot.Distance <= AlertRadius)))
	{
		BecomeAlerted();
	}

	const AOxiFirstPersonCharacter* const ThreatPlayer = Cast<AOxiFirstPersonCharacter>(Threat);
	const bool bWasThreatReloading = Snapshot.bIsThreatReloading;
	Snapshot.bIsThreatReloading = (ThreatPlayer != nullptr) && ThreatPlayer->IsReloading();
	if (bAlerted && Snapshot.bIsThreatReloading && bWasThreatReloading == false && Snapshot.bHasLineOfSight)
	{
		ReportToSquad(EOxiSquadReport::ThreatReloading);
	}

	Snapshot.ThreatDashEndLocation = LastThreatDashEndLocation;
	Snapshot.TimeSinceThreatDash = (LastThreatDashTime >= 0.0) ? static_cast<float>(Now - LastThreatDashTime) : -1.0f;

	if (bAlerted == false)
	{
		return;
	}

	if (Snapshot.bIsClose && bWasClose == false)
	{
		SendReactionEvent(OxiAITags::Threat_Close);
	}
	if (Snapshot.bIsExposed && bWasExposed == false)
	{
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Threat_Exposed);
	}
	if (Snapshot.bIsAimedAt && bWasAimedAt == false)
	{
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Threat_Aimed);
		TrySendEvade();
	}
}
