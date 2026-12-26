// ELP 2026

#include "AI/OxiThreatComponent.h"
#include "AI/OxiEnemyProfile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "OxiCharacter.h"
#include "OxiDashAbility.h"
#include "TimerManager.h"

namespace
{
	// Returns true when a visibility trace from Start to End hits nothing besides Threat, Enemy and the actors attached to them.
	bool IsTraceClear(const UWorld& World, const FVector& Start, const FVector& End, const AActor& Threat, const AActor& Enemy)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiThreatTrace), false);
		for (const AActor* const Actor : { &Threat, &Enemy })
		{
			TArray<AActor*> AttachedActors;
			Actor->GetAttachedActors(AttachedActors, true, true);
			Params.AddIgnoredActor(Actor);
			Params.AddIgnoredActors(AttachedActors);
		}
		return World.LineTraceTestByChannel(Start, End, ECC_Visibility, Params) == false;
	}
}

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
	LastHitTime = GetWorld()->GetTimeSeconds();
}

void UOxiThreatComponent::RunChecks()
{
	const UWorld* const World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = static_cast<float>(Now - LastCheckTime);
	LastCheckTime = Now;

	APawn* const Threat = UGameplayStatics::GetPlayerPawn(this, 0);
	if (IsValid(Enemy) == false || Profile == nullptr || IsValid(Threat) == false)
	{
		Snapshot = FOxiThreatSnapshot();
		return;
	}

	Snapshot.Threat = Threat;

	const FVector EnemyCenter = Enemy->GetActorLocation();
	const FVector ThreatCenter = Threat->GetActorLocation();
	const FVector ThreatToEnemy = EnemyCenter - ThreatCenter;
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

	Snapshot.bIsExposed = IsTraceClear(*World, ThreatEyes, EnemyCenter, *Threat, *Enemy);
	Snapshot.bHasLineOfSight = IsTraceClear(*World, EnemyEyes, ThreatCenter, *Threat, *Enemy);

	const float ViewDot = ThreatView.Vector() | (EnemyCenter - ThreatEyes).GetSafeNormal();
	Snapshot.AimAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ViewDot, -1.0f, 1.0f)));
	const bool bIsInAimAngle = Snapshot.bIsExposed && Snapshot.AimAngle <= Profile->ThreatAimAngle;
	Snapshot.AimedTime = bIsInAimAngle ? Snapshot.AimedTime + DeltaSeconds : 0.0f;
	Snapshot.bIsAimedAt = bIsInAimAngle && Snapshot.AimedTime >= Profile->ThreatAimedTime;

	Snapshot.TimeSinceHit = (LastHitTime >= 0.0) ? static_cast<float>(Now - LastHitTime) : -1.0f;
	Snapshot.bWasJustHit = LastHitTime >= 0.0 && Snapshot.TimeSinceHit <= Profile->ThreatJustHitTime;

	const UOxiDamageComponent* const DamageComp = Enemy->FindComponentByClass<UOxiDamageComponent>();
	Snapshot.HealthFraction = (DamageComp != nullptr) ? DamageComp->GetHealthFraction() : 1.0f;

	const UOxiDashAbility* const DashAbility = Enemy->FindComponentByClass<UOxiDashAbility>();
	Snapshot.DashChargeLevel = (DashAbility != nullptr) ? DashAbility->GetChargeLevel() : 0.0f;

	const UOxiDamageComponent* const ThreatDamageComp = Threat->FindComponentByClass<UOxiDamageComponent>();
	Snapshot.ThreatHealthFraction = (ThreatDamageComp != nullptr) ? ThreatDamageComp->GetHealthFraction() : 1.0f;

	const UOxiDashAbility* const ThreatDashAbility = Threat->FindComponentByClass<UOxiDashAbility>();
	Snapshot.ThreatDashChargeLevel = (ThreatDashAbility != nullptr) ? ThreatDashAbility->GetChargeLevel() : 0.0f;

	const AOxiFirstPersonCharacter* const ThreatPlayer = Cast<AOxiFirstPersonCharacter>(Threat);
	Snapshot.bIsThreatReloading = (ThreatPlayer != nullptr) && ThreatPlayer->IsReloading();
}
