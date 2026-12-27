// ELP 2026

#include "AI/StateTree/OxiCombatTasks.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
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

	// Largest turn from a spot's facing toward the threat while hiding or reloading (degrees)
	constexpr float HideMaxTurn = 45.0f;

	// Largest turn from a spot's facing toward the threat while leaning out (degrees)
	constexpr float LeanMaxTurn = 30.0f;

	// Largest distance to a spot on the same cover that he side steps to (cm)
	constexpr float SideStepDistance = 350.0f;

	// Walk speed during a side step (cm/s)
	constexpr float SideStepSpeed = 250.0f;

	// Score a flee spot loses when it lies straight away from a threat within the profile's StrafeMoveDistance
	constexpr float StraightBackPenalty = 1.5f;

	// Largest angle from straight away from the threat that counts as backing straight away (degrees)
	constexpr float StraightBackAngle = 45.0f;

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

	// Turns the soldier from his held spot's facing toward Threat by at most MaxTurn degrees. A threat more than 90 degrees off the
	// spot's facing he faces fully. Without Threat he faces the spot's facing. Does nothing without a spot.
	void FaceCoverSpot(AAIController& AIController, const AOxiAICharacter& Soldier, const AActor* const Threat, const float MaxTurn)
	{
		const UOxiCoverSpotComponent* const Spot = Soldier.GetCurrentCoverSpot();
		if (Spot == nullptr)
		{
			return;
		}

		const float SpotYaw = Spot->GetComponentRotation().Yaw;
		float Turn = 0.0f;
		if (Threat != nullptr)
		{
			const float ThreatYaw = (Threat->GetActorLocation() - Soldier.GetActorLocation()).Rotation().Yaw;
			const float Delta = FMath::FindDeltaAngleDegrees(SpotYaw, ThreatYaw);
			Turn = (FMath::Abs(Delta) > 90.0f) ? Delta : FMath::Clamp(Delta, -MaxTurn, MaxTurn);
		}
		const FVector Facing = FRotator(0.0f, SpotYaw + Turn, 0.0f).Vector();
		AIController.SetFocalPoint(Soldier.GetActorLocation() + Facing * SpotFacingDistance, EAIFocusPriority::Gameplay);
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

	// Returns the threat from AIController's threat component, or null.
	const APawn* GetThreat(const AAIController* const AIController)
	{
		const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(AIController);
		return (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	}

	// Ends a strafe. Restores the walk speed and the forward run blend.
	void EndStrafe(FOxiMoveToCoverTaskInstanceData& Data, AOxiAICharacter& Soldier)
	{
		if (Data.bStrafe)
		{
			Soldier.GetCharacterMovement()->MaxWalkSpeed = Data.SavedMaxWalkSpeed;
			Data.bStrafe = false;
		}
		Soldier.SetSoldierRunBlend(0.0f);
	}

	// Fires one shot from Weapon at where Threat was the profile's aim lag ago. Spread grows with Threat's sideways speed.
	void FireAtThreat(AOxiWeapon& Weapon, const UOxiThreatComponent& ThreatComp, const UOxiEnemyProfile& Profile, const APawn& Threat)
	{
		const FVector Muzzle = Weapon.GetMuzzleLocation();
		const FVector Target = ThreatComp.GetThreatLocationAgo(Profile.AimLag);
		const FVector ToThreat = (Threat.GetActorLocation() - Muzzle).GetSafeNormal();
		const FVector ThreatVelocity = Threat.GetVelocity();
		const float StrafeSpeed = (ThreatVelocity - ToThreat * (ThreatVelocity | ToThreat)).Size();
		const float Spread = Profile.AimSpread + Profile.StrafeSpread * FMath::Clamp(StrafeSpeed / Profile.StrafeSpreadSpeed, 0.0f, 1.0f);
		Weapon.StartFireWeapon(nullptr, false, Target - Muzzle, Spread, nullptr, 0);
	}
}

EStateTreeRunStatus FOxiMoveToCoverTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.TargetSpot = nullptr;
	Data.bStrafe = false;
	Data.bFireWhileMoving = false;
	Data.NextShotTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiCoverComponent* const CoverComp = GetControllerComponent<UOxiCoverComponent>(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
	if (Soldier == nullptr || CoverComp == nullptr || ThreatComp == nullptr || AIManager == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	FOxiCoverSpotScore Best = CoverComp->GetBestScore();
	if (ThreatComp->GetSnapshot().Threat != nullptr)
	{
		FOxiCoverQuery Query;
		Query.Querier = Soldier;
		Query.Threat = ThreatComp->GetSnapshot().Threat;
		Query.Settings = Soldier->GetProfile()->CoverSettings;
		if (Data.bFlee)
		{
			Query.Settings.RangeWeight = 0.0f;
			Query.Settings.PeekWeight = 0.0f;
			Query.Settings.StickinessWeight = 0.0f;
		}
		TArray<FOxiCoverSpotScore> Scores;
		const int32 BestIndex = AIManager->FindCoverSpot(Query, Scores);
		Best = Scores.IsValidIndex(BestIndex) ? Scores[BestIndex] : FOxiCoverSpotScore();

		// Within retreat range spots straight away from the threat lose up to StraightBackPenalty.
		const FVector SoldierLocation = Soldier->GetActorLocation();
		const FVector AwayFromThreat = (SoldierLocation - Query.Threat->GetActorLocation()).GetSafeNormal2D();
		const float StrafeMoveDistance = Soldier->GetProfile()->StrafeMoveDistance;
		if (Data.bFlee && FVector::Dist2D(SoldierLocation, Query.Threat->GetActorLocation()) <= StrafeMoveDistance)
		{
			const float StraightBackCos = FMath::Cos(FMath::DegreesToRadians(StraightBackAngle));
			float BestAdjusted = -UE_BIG_NUMBER;
			for (const FOxiCoverSpotScore& Score : Scores)
			{
				if (Score.Reject != EOxiCoverReject::None || Score.Spot == nullptr)
				{
					continue;
				}
				const float AwayDot = (Score.Spot->GetComponentLocation() - SoldierLocation).GetSafeNormal2D() | AwayFromThreat;
				const float BackShare = FMath::Clamp((AwayDot - StraightBackCos) / (1.0f - StraightBackCos), 0.0f, 1.0f);
				const float Adjusted = Score.Score - StraightBackPenalty * BackShare;
				if (Adjusted > BestAdjusted)
				{
					BestAdjusted = Adjusted;
					Best = Score;
				}
			}
		}
	}

	if (Best.Spot == nullptr || Best.Cover == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const bool bSameCover = Best.Cover == Soldier->GetCurrentCover();
	if (Best.Spot != Soldier->GetCurrentCoverSpot() && Soldier->AcquireCoverSpot(Best.Cover, Best.Spot) == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.TargetSpot = Best.Spot;
	APawn* const Threat = ThreatComp->GetSnapshot().Threat.Get();
	const FVector SpotLocation = Best.Spot->GetComponentLocation();
	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), SpotLocation);
	if (SpotDistance <= SpotArrivalDistance)
	{
		FaceCoverSpot(*Data.AIController, *Soldier, Threat, HideMaxTurn);
		Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
		return EStateTreeRunStatus::Succeeded;
	}

	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	const bool bSideStep = bSameCover && Threat != nullptr && SpotDistance <= SideStepDistance;
	const bool bStrafeMove = Threat != nullptr
		&& FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation()) <= Profile.StrafeMoveDistance;
	if (bSideStep || bStrafeMove)
	{
		Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
	}
	else
	{
		Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	const EPathFollowingRequestResult::Type Result = Data.AIController->MoveToLocation(SpotLocation, SpotArrivalDistance * 0.5f, false);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		Soldier->ReleaseCover();
		return EStateTreeRunStatus::Failed;
	}

	if (bSideStep || bStrafeMove)
	{
		Data.bStrafe = true;
		Data.bFireWhileMoving = bStrafeMove && bSideStep == false && Profile.bFireWhileStrafing;
		Data.SavedMaxWalkSpeed = Soldier->GetCharacterMovement()->MaxWalkSpeed;
		Soldier->GetCharacterMovement()->MaxWalkSpeed = bSideStep ? SideStepSpeed : Profile.StrafeMoveSpeed;
	}
	Soldier->SetSoldierRunBlend(0.0f);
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

	if (Data.bStrafe)
	{
		const FVector Velocity = Soldier->GetVelocity();
		const float Speed = Velocity.Size2D();
		const float Sideways = (Speed > UE_KINDA_SMALL_NUMBER) ? (Velocity | Soldier->GetActorRightVector()) / Speed : 0.0f;
		Soldier->SetSoldierRunBlend(Sideways);
	}

	if (Data.bFireWhileMoving && Data.ElapsedTime >= Data.NextShotTime)
	{
		Data.NextShotTime = Data.ElapsedTime + ((Soldier->GetProfile() != nullptr) ? Soldier->GetProfile()->StrafeShotInterval : 0.5f);
		const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
		AOxiWeapon* const Weapon = Soldier->GetWeapon();
		const APawn* const Threat = GetThreat(Data.AIController);
		const bool bCanFire = ThreatComp != nullptr && ThreatComp->GetSnapshot().bHasLineOfSight && Weapon != nullptr
			&& Weapon->GetCurrentAmmoCount() > 0 && Soldier->GetProfile() != nullptr && Threat != nullptr;
		if (bCanFire)
		{
			FireAtThreat(*Weapon, *ThreatComp, *Soldier->GetProfile(), *Threat);
		}
	}

	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), Spot->GetComponentLocation());
	const bool bPathEnded = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
	if (SpotDistance <= SpotArrivalDistance || (bPathEnded && SpotDistance <= SpotNearDistance))
	{
		Data.AIController->StopMovement();
		EndStrafe(Data, *Soldier);
		FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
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
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr && Data.AIController->GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
	}
	if (AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		EndStrafe(Data, *Soldier);
	}
}

EStateTreeRunStatus FOxiFireBurstTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ShotsFired = 0;
	Data.ElapsedTime = 0.0f;
	Data.ShootTokenHolder = nullptr;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	const AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || ThreatComp == nullptr || Soldier->GetProfile() == nullptr || Weapon->GetCurrentAmmoCount() <= 0)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FOxiThreatSnapshot& Snapshot = ThreatComp->GetSnapshot();
	const UOxiCoverSpotComponent* const Spot = Data.bPointBlank ? nullptr : Soldier->GetCurrentCoverSpot();
	const bool bCanSeeThreat = Snapshot.bHasLineOfSight || (Spot != nullptr && Spot->GetPeekVisibilityToTarget() > 0.0f);
	if (Snapshot.Threat == nullptr || bCanSeeThreat == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.bNeedsShootToken)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
		if (AIManager == nullptr || AIManager->TryTakeShootToken(*Soldier) == false)
		{
			return EStateTreeRunStatus::Failed;
		}
		Data.ShootTokenHolder = Soldier;
	}

	if (Spot != nullptr)
	{
		const AOxiCover* const Cover = Soldier->GetCurrentCover();
		const bool bCrouch = Cover != nullptr && Cover->IsCrouchCover();
		FaceCoverSpot(*Data.AIController, *Soldier, Snapshot.Threat, bCrouch ? 180.0f : LeanMaxTurn);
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

	FireAtThreat(*Weapon, *ThreatComp, *Profile, *Threat);

	Data.ShotsFired++;
	Data.NextShotTime += Profile->ShotInterval;
	return (Data.ShotsFired >= Profile->BurstShots) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FOxiFireBurstTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr)
	{
		Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	const AActor* const Holder = Data.ShootTokenHolder.Get();
	UOxiAIManager* const AIManager = (Data.AIController != nullptr) ? GetOxiAIManager(Data.AIController) : nullptr;
	if (Holder != nullptr && AIManager != nullptr)
	{
		AIManager->ReleaseShootToken(*Holder);
	}
	Data.ShootTokenHolder = nullptr;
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

	FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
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
		FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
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
		FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
		Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiHideTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (const AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiRushTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.bHoldsPush = false;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	APawn* const Threat = (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	if (Soldier == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.bPush)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		if (AIManager == nullptr || Profile == nullptr
			|| AIManager->TryStartPush(*Soldier, Profile->PushWeight, Profile->PushCooldown, Profile->PushRetryTime) == false)
		{
			return EStateTreeRunStatus::Failed;
		}
		Data.bHoldsPush = true;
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
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr && Data.AIController->GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
	}

	const AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
	if (Data.bHoldsPush && Soldier != nullptr && AIManager != nullptr)
	{
		AIManager->EndPush(*Soldier);
	}
	Data.bHoldsPush = false;
}
