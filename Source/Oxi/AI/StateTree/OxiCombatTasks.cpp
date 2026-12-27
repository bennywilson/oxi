// ELP 2026

#include "AI/StateTree/OxiCombatTasks.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "OxiAIManager.h"
#include "OxiCover.h"
#include "OxiWeapon.h"
#include "StateTreeExecutionContext.h"

namespace
{
	// Distance from a cover spot that counts as arrived (cm)
	constexpr float SpotArrivalDistance = 25.0f;

	// Distance from a cover spot that counts as arrived once the path ends short of it (cm)
	constexpr float SpotNearDistance = 75.0f;

	// Distance ahead of a cover spot that a soldier in it looks at (cm)
	constexpr float SpotFacingDistance = 1000.0f;

	// Longest walk to a cover spot (s)
	constexpr float MaxMoveToCoverTime = 8.0f;

	enum class EPose : uint8
	{
		Hide,
		Reload,
		Fire,
	};

	// Returns the anim state for Pose at the soldier's held cover, or the open version without cover or with bInOpen.
	EOxiSoldierAnimState GetPoseAnimState(const AOxiAICharacter& Soldier, const EPose Pose, const bool bInOpen)
	{
		const AOxiCover* const Cover = bInOpen ? nullptr : Soldier.GetCurrentCover();
		const UOxiCoverSpotComponent* const Spot = bInOpen ? nullptr : Soldier.GetCurrentCoverSpot();
		const bool bCrouch = Cover != nullptr && Cover->IsCrouchCover();
		switch (Pose)
		{
		case EPose::Hide:
			if (Cover == nullptr)
			{
				return EOxiSoldierAnimState::StandingAimNoShooting;
			}
			return bCrouch ? EOxiSoldierAnimState::TakeCoverCrouching : EOxiSoldierAnimState::TakeCoverStanding;
		case EPose::Reload:
			return bCrouch ? EOxiSoldierAnimState::ReloadCrouching : EOxiSoldierAnimState::ReloadStanding;
		case EPose::Fire:
		default:
			if (Cover == nullptr || Spot == nullptr)
			{
				return EOxiSoldierAnimState::HoldPositionStanding;
			}
			if (bCrouch)
			{
				return EOxiSoldierAnimState::ShootOverCoverCrouching;
			}
			return (Spot->GetLeftLeanVisibilityToTarget() > Spot->GetRightLeanVisibilityToTarget())
				? EOxiSoldierAnimState::LeanLeftStanding : EOxiSoldierAnimState::LeanRightStanding;
		}
	}

	// Turns the soldier toward the facing of his held spot. Does nothing without a spot.
	void FaceCoverSpot(AAIController& AIController, const AOxiAICharacter& Soldier)
	{
		if (const UOxiCoverSpotComponent* const Spot = Soldier.GetCurrentCoverSpot())
		{
			const FVector Facing = Spot->GetComponentRotation().Vector().GetSafeNormal2D();
			AIController.SetFocalPoint(Spot->GetComponentLocation() + Facing * SpotFacingDistance, EAIFocusPriority::Gameplay);
		}
	}

	// Returns the soldier AIController possesses, or null.
	AOxiAICharacter* GetSoldier(const AAIController* const AIController)
	{
		return (AIController != nullptr) ? Cast<AOxiAICharacter>(AIController->GetPawn()) : nullptr;
	}

	// Returns AIController's component of type T, or null.
	template <typename T>
	T* GetControllerComponent(const AAIController* const AIController)
	{
		return (AIController != nullptr) ? AIController->FindComponentByClass<T>() : nullptr;
	}
}

EStateTreeRunStatus FOxiMoveToCoverTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.TargetSpot = nullptr;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiCoverComponent* const CoverComp = GetControllerComponent<UOxiCoverComponent>(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
	if (Soldier == nullptr || CoverComp == nullptr || ThreatComp == nullptr || AIManager == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	FOxiCoverSpotScore Best = CoverComp->GetBestScore();
	if (Data.bFlee && ThreatComp->GetSnapshot().Threat != nullptr)
	{
		FOxiCoverQuery Query;
		Query.Querier = Soldier;
		Query.Threat = ThreatComp->GetSnapshot().Threat;
		Query.Settings = Soldier->GetProfile()->CoverSettings;
		Query.Settings.RangeWeight = 0.0f;
		Query.Settings.PeekWeight = 0.0f;
		Query.Settings.StickinessWeight = 0.0f;
		TArray<FOxiCoverSpotScore> Scores;
		const int32 BestIndex = AIManager->FindCoverSpot(Query, Scores);
		Best = Scores.IsValidIndex(BestIndex) ? Scores[BestIndex] : FOxiCoverSpotScore();
	}

	if (Best.Spot == nullptr || Best.Cover == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Best.Spot != Soldier->GetCurrentCoverSpot() && Soldier->AcquireCoverSpot(Best.Cover, Best.Spot) == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.TargetSpot = Best.Spot;
	const FVector SpotLocation = Best.Spot->GetComponentLocation();
	if (FVector::Dist2D(Soldier->GetActorLocation(), SpotLocation) <= SpotArrivalDistance)
	{
		FaceCoverSpot(*Data.AIController, *Soldier);
		Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
		return EStateTreeRunStatus::Succeeded;
	}

	Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	const EPathFollowingRequestResult::Type Result = Data.AIController->MoveToLocation(SpotLocation, SpotArrivalDistance * 0.5f, false);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		Soldier->ReleaseCover();
		return EStateTreeRunStatus::Failed;
	}

	Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiMoveToCoverTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiCoverSpotComponent* const Spot = Data.TargetSpot.Get();
	if (Soldier == nullptr || Spot == nullptr || Soldier->GetCurrentCoverSpot() != Spot)
	{
		return EStateTreeRunStatus::Failed;
	}

	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), Spot->GetComponentLocation());
	const bool bPathEnded = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
	if (SpotDistance <= SpotArrivalDistance || (bPathEnded && SpotDistance <= SpotNearDistance))
	{
		Data.AIController->StopMovement();
		FaceCoverSpot(*Data.AIController, *Soldier);
		Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
		return EStateTreeRunStatus::Succeeded;
	}

	if (bPathEnded || Data.ElapsedTime > MaxMoveToCoverTime)
	{
		return EStateTreeRunStatus::Failed;
	}
	return EStateTreeRunStatus::Running;
}

void FOxiMoveToCoverTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr && Data.AIController->GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
	}
}

EStateTreeRunStatus FOxiFireBurstTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ShotsFired = 0;
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	const AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || ThreatComp == nullptr || Soldier->GetProfile() == nullptr || Weapon->GetCurrentAmmoCount() <= 0)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FOxiThreatSnapshot& Snapshot = ThreatComp->GetSnapshot();
	const UOxiCoverSpotComponent* const Spot = Data.bPointBlank ? nullptr : Soldier->GetCurrentCoverSpot();
	const bool bCanSeeThreat = (Spot != nullptr) ? Spot->GetPeekVisibilityToTarget() > 0.0f : Snapshot.bHasLineOfSight;
	if (Snapshot.Threat == nullptr || bCanSeeThreat == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Spot != nullptr)
	{
		FaceCoverSpot(*Data.AIController, *Soldier);
	}
	else
	{
		Data.AIController->SetFocus(Snapshot.Threat, EAIFocusPriority::Gameplay);
	}
	Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Fire, Data.bPointBlank));
	Data.NextShotTime = Soldier->GetProfile()->BurstRaiseTime;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiFireBurstTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;
	if (Data.ElapsedTime < Data.NextShotTime)
	{
		return EStateTreeRunStatus::Running;
	}

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	const UOxiEnemyProfile* const Profile = (Soldier != nullptr) ? Soldier->GetProfile() : nullptr;
	const APawn* const Threat = (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	if (Weapon == nullptr || Profile == nullptr || Threat == nullptr || Weapon->GetCurrentAmmoCount() <= 0)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	const FVector Muzzle = Weapon->GetMuzzleLocation();
	const FVector Target = ThreatComp->GetThreatLocationAgo(Profile->AimLag);
	const FVector ToThreat = (Threat->GetActorLocation() - Muzzle).GetSafeNormal();
	const FVector ThreatVelocity = Threat->GetVelocity();
	const float StrafeSpeed = (ThreatVelocity - ToThreat * (ThreatVelocity | ToThreat)).Size();
	const float Spread = Profile->AimSpread + Profile->StrafeSpread * FMath::Clamp(StrafeSpeed / Profile->StrafeSpreadSpeed, 0.0f, 1.0f);
	Weapon->StartFireWeapon(nullptr, false, Target - Muzzle, Spread, nullptr, 0);

	Data.ShotsFired++;
	Data.NextShotTime += Profile->ShotInterval;
	return (Data.ShotsFired >= Profile->BurstShots) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FOxiFireBurstTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr)
	{
		Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}
}

EStateTreeRunStatus FOxiReloadTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || Soldier->GetProfile() == nullptr || Weapon->GetCurrentAmmoCount() >= Weapon->GetClipSize())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FaceCoverSpot(*Data.AIController, *Soldier);
	Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Reload, false));
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiReloadTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	const AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	if (Data.ElapsedTime < Soldier->GetProfile()->ReloadTime)
	{
		return EStateTreeRunStatus::Running;
	}

	Weapon->RefillAmmo();
	return EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FOxiHideTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		FaceCoverSpot(*Data.AIController, *Soldier);
		Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiRushTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	APawn* const Threat = (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	if (Soldier == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	Soldier->ReleaseCover();
	if (FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation()) <= Data.StopDistance)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	if (Data.AIController->MoveToActor(Threat, Data.StopDistance * 0.5f) == EPathFollowingRequestResult::Failed)
	{
		return EStateTreeRunStatus::Failed;
	}

	Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiRushTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	const AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	const APawn* const Threat = (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	if (Soldier == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const bool bArrived = FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation()) <= Data.StopDistance;
	if (bArrived || Data.ElapsedTime > Data.MaxTime || Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
		return EStateTreeRunStatus::Succeeded;
	}
	return EStateTreeRunStatus::Running;
}

void FOxiRushTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr && Data.AIController->GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
	}
}
