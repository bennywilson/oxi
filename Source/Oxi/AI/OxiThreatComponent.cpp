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
#include "OxiSquad.h"
#include "OxiDashAbility.h"
#include "AI/OxiDashPlanner.h"
#include "TimerManager.h"
#include "VisualLogger/VisualLogger.h"

UOxiThreatComponent::UOxiThreatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOxiThreatComponent::StartChecks(AOxiAICharacter* InSoldier, const UOxiEnemyProfile* InProfile)
{
	StopChecks();
	if (InSoldier == nullptr || InProfile == nullptr)
	{
		return;
	}

	Soldier = InSoldier;
	Profile = InProfile;
	LastCheckTime = GetWorld()->GetTimeSeconds();
	LastHitTime = -1.0;

	AlertRadius = InSoldier->GetAlertRadius();
	bAlerted = false;
	PendingAlertTime = -1.0;
	if (AlertRadius <= 0.0f)
	{
		BecomeAlerted();
	}

	if (UOxiDamageComponent* const DamageComp = InSoldier->FindComponentByClass<UOxiDamageComponent>())
	{
		DamageComp->OnTakeDamage.AddDynamic(this, &UOxiThreatComponent::OnSoldierTakeDamage);
	}

	// A random first delay keeps soldiers that start together from checking on the same frame
	const float FirstDelay = FMath::FRandRange(0.0f, CheckInterval);
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UOxiThreatComponent::RunChecks, CheckInterval, true, FirstDelay);
}

void UOxiThreatComponent::StopChecks()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}

	if (IsValid(Soldier))
	{
		if (UOxiDamageComponent* const DamageComp = Soldier->FindComponentByClass<UOxiDamageComponent>())
		{
			DamageComp->OnTakeDamage.RemoveDynamic(this, &UOxiThreatComponent::OnSoldierTakeDamage);
		}
	}

	BindThreatDash(nullptr);
	ThreatHistory.Reset();
	LastAimedTime = -1.0;
	Soldier = nullptr;
	Profile = nullptr;
	Snapshot = FOxiThreatSnapshot();
}

void UOxiThreatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChecks();

	Super::EndPlay(EndPlayReason);
}

void UOxiThreatComponent::OnSoldierTakeDamage(AActor* DamagedActor, FOxiDamageInfo DamageInfo)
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
	UE_VLOG_UELOG(GetOwner(), LogOxiAI, Verbose, TEXT("%s alerted"), *GetNameSafe(Soldier));

	OxiAITags::SendEvent(GetOwner(), OxiAITags::Threat_Alerted);
	if (Soldier != nullptr)
	{
		Soldier->OnAlerted();
		Soldier->ReportToSquad(EOxiSquadReport::Alerted);
	}
}

void UOxiThreatComponent::TrySendEvade()
{
	if (bAlerted == false)
	{
		return;
	}

	const UOxiDashAbility* const Dash = (Soldier != nullptr) ? Soldier->FindComponentByClass<UOxiDashAbility>() : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	const EOxiForcedDash Forced = UOxiDashPlanner::GetForcedDash();
	if (Profile == nullptr || Dash == nullptr || Profile->bCanDash == false || Forced == EOxiForcedDash::Off || Dash->GetChargeLevel() < 1.0f
		|| (LastEvadeTime >= 0.0 && Now - LastEvadeTime < Profile->EvadeCooldown))
	{
		return;
	}

	if (Soldier->IsAtCoverSpot())
	{
		return;
	}

	if (Forced == EOxiForcedDash::Evade || FMath::FRand() < Profile->EvadeChance)
	{
		LastEvadeTime = Now;
		OxiAITags::SendEvent(GetOwner(), OxiAITags::Threat_Evade);
	}
}

void UOxiThreatComponent::OnThreatDashStarted(UOxiDashAbility* Dash, FVector StartLocation, FVector TargetEndLocation)
{
	if (IsValid(Soldier) && Profile != nullptr
		&& FVector::Dist(Soldier->GetActorLocation(), TargetEndLocation) <= Profile->ThreatDashLandingDistance)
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
	OxiAITags::SendEvent(GetOwner(), Tag);
	if (Soldier != nullptr)
	{
		Soldier->ReportToSquad(EOxiSquadReport::Startled);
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

	if (IsValid(Soldier) == false || Profile == nullptr || IsValid(Threat) == false)
	{
		Snapshot = FOxiThreatSnapshot();
		ThreatHistory.Reset();
		return;
	}

	const bool bWasClose = Snapshot.bIsClose;
	const bool bWasAimedAt = Snapshot.bIsAimedAt;

	Snapshot.Threat = Threat;

	const FVector SoldierCenter = Soldier->GetActorLocation();
	const FVector ThreatCenter = Threat->GetActorLocation();
	const FVector ThreatToSoldier = SoldierCenter - ThreatCenter;

	ThreatHistory.Add({ Now, ThreatCenter });
	while (ThreatHistory.Num() > 2 && ThreatHistory[1].Time < Now - HistoryDuration)
	{
		ThreatHistory.RemoveAt(0, EAllowShrinking::No);
	}
	Snapshot.Distance = ThreatToSoldier.Size();
	Snapshot.ClosingSpeed = Threat->GetVelocity() | ThreatToSoldier.GetSafeNormal();
	Snapshot.bIsClose = Snapshot.Distance < Profile->ThreatPointBlankDistance
		|| (Snapshot.Distance < Profile->ThreatCloseDistance && Snapshot.ClosingSpeed > Profile->ThreatCloseSpeed);

	FVector ThreatEyes;
	FRotator ThreatView;
	Threat->GetActorEyesViewPoint(ThreatEyes, ThreatView);
	FVector SoldierEyes;
	FRotator SoldierView;
	Soldier->GetActorEyesViewPoint(SoldierEyes, SoldierView);

	Snapshot.bIsExposed = OxiAITrace::IsTraceClear(World, ThreatEyes, SoldierCenter, Threat, Soldier);
	Snapshot.bHasLineOfSight = OxiAITrace::IsTraceClear(World, SoldierEyes, ThreatCenter, Threat, Soldier);

	const float ViewDot = ThreatView.Vector() | (SoldierCenter - ThreatEyes).GetSafeNormal();
	Snapshot.AimAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ViewDot, -1.0f, 1.0f)));
	const bool bIsInAimAngle = Snapshot.bIsExposed && Snapshot.AimAngle <= Profile->ThreatAimAngle;
	Snapshot.AimedTime = bIsInAimAngle ? Snapshot.AimedTime + DeltaSeconds : 0.0f;
	Snapshot.bIsAimedAt = bIsInAimAngle && Snapshot.AimedTime >= Profile->ThreatAimedTime;
	if (Snapshot.AimAngle <= Profile->ThreatAimAngle || LastAimedTime < 0.0)
	{
		LastAimedTime = Now;
	}
	Snapshot.TimeSinceAimedAt = static_cast<float>(Now - LastAimedTime);

	const UOxiDamageComponent* const DamageComp = Soldier->FindComponentByClass<UOxiDamageComponent>();
	Snapshot.HealthFraction = (DamageComp != nullptr) ? DamageComp->GetHealthFraction() : 1.0f;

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
		Soldier->ReportToSquad(EOxiSquadReport::ThreatReloading);
	}

	if (bAlerted == false)
	{
		return;
	}

	if (Snapshot.bIsClose && bWasClose == false)
	{
		SendReactionEvent(OxiAITags::Threat_Close);
	}
	if (Snapshot.bIsAimedAt && bWasAimedAt == false)
	{
		TrySendEvade();
	}
}
