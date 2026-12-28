// ELP 2026

#include "AI/StateTree/OxiCombatTasks.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AI/OxiDashPlanner.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "OxiAIManager.h"
#include "OxiCover.h"
#include "OxiDashAbility.h"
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

	// Closest a dash leg lands to the threat, except a rush's last leg (cm)
	constexpr float DashMinThreatDistance = 200.0f;

	// Share of a cover path hidden from the threat below which he dashes it (0..1)
	constexpr float HopPathHiddenShare = 0.75f;

	// Largest turn from the planned direction for a hop leg (degrees)
	constexpr float HopMaxTurn = 40.0f;

	// Largest turn from the planned direction for a rush leg. Lets the first leg step out from behind cover (degrees)
	constexpr float RushMaxTurn = 80.0f;

	// Largest turn from straight sideways for an evade or pop-out leg (degrees)
	constexpr float SideLegMaxTurn = 20.0f;

	// Longest walk back to cover after a blocked pop-out return (s)
	constexpr float PopBackWalkTime = 3.0f;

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
	APawn* ThreatOf(const AAIController* const AIController)
	{
		const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(AIController);
		return (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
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

	// Returns true when a visibility trace from Soldier's eye height at Landing reaches Threat's eye height.
	bool SeesThreatFrom(const AOxiAICharacter& Soldier, const FVector& Landing, const APawn& Threat)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiPopOutSight), false, &Soldier);
		Params.AddIgnoredActor(&Threat);
		const FVector Eye = Landing + FVector(0.0f, 0.0f, Soldier.BaseEyeHeight);
		return Soldier.GetWorld()->LineTraceTestByChannel(Eye, Threat.GetPawnViewLocation(), ECC_Visibility, Params) == false;
	}

	// Returns Profile's push weight, or 1 while oxi.ai.dash forces rushes.
	float PushWeight(const UOxiEnemyProfile& Profile)
	{
		return (UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::Rush) ? 1.0f : Profile.PushWeight;
	}

	// Returns the soldier's dash when his profile allows dashing and a charge is ready, or null.
	UOxiDashAbility* GetReadyDash(const AOxiAICharacter& Soldier)
	{
		const UOxiEnemyProfile* const Profile = Soldier.GetProfile();
		UOxiDashAbility* const Dash = Soldier.FindComponentByClass<UOxiDashAbility>();
		const bool bReady = Profile != nullptr && Profile->bCanDash && Dash != nullptr && Dash->GetChargeLevel() >= 1.0f
			&& UOxiDashPlanner::GetForcedDash() != EOxiForcedDash::Off;
		return bReady ? Dash : nullptr;
	}

	// Plans a leg within MaxTurn of Direction no longer than Length and the dash distance, then dashes it. Returns true when he dashed.
	bool DashLeg(AOxiAICharacter& Soldier, UOxiDashAbility& Dash, const FVector& Direction, const float Length, const AActor* Threat,
		const float MinThreatDistance, const float MaxTurn)
	{
		Soldier.EndDashCue();
		FVector Landing;
		const float LegLength = FMath::Min(Length, Dash.GetDashSettings().Distance);
		return UOxiDashPlanner::FindDashLeg(Soldier, Direction, LegLength, Threat, MinThreatDistance, MaxTurn, Landing)
			&& Dash.TryDashTo(Landing) == EOxiAbilityFailReason::Succeeded;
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
	Data.DashLegsLeft = 0;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	UOxiCoverComponent* const CoverComp = GetControllerComponent<UOxiCoverComponent>(Data.AIController);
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

	// The fresh search replaces the cover component's last answer until its next check.
	CoverComp->ClearBetterSpot();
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

	Data.bSameCover = bSameCover;
	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	const float WalkTime = SpotDistance / FMath::Max(Soldier->GetCharacterMovement()->MaxWalkSpeed, 1.0f);
	const bool bHop = SpotDistance > SideStepDistance && GetReadyDash(*Soldier) != nullptr
		&& (Data.bFlee || Best.Path < HopPathHiddenShare || WalkTime > Profile.HopMinWalkTime
			|| UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::Hop);
	if (bHop)
	{
		Data.DashLegsLeft = Profile.HopDashLegs;
		Data.NextDashTime = Profile.DashCueTime;
		Soldier->StartDashCue();
		Data.AIController->StopMovement();
		if (Threat != nullptr)
		{
			Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
		}
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::HoldPositionStanding);
		return EStateTreeRunStatus::Running;
	}

	return StartWalkToSpot(Data, *Soldier, Threat, SpotLocation) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

bool FOxiMoveToCoverTask::StartWalkToSpot(FInstanceDataType& Data, AOxiAICharacter& Soldier, APawn* const Threat, const FVector& SpotLocation)
{
	Data.DashLegsLeft = 0;
	Soldier.EndDashCue();
	const UOxiEnemyProfile& Profile = *Soldier.GetProfile();
	const float SpotDistance = FVector::Dist2D(Soldier.GetActorLocation(), SpotLocation);
	const bool bSideStep = Data.bSameCover && Threat != nullptr && SpotDistance <= SideStepDistance;
	const bool bStrafeMove = Threat != nullptr
		&& FVector::Dist2D(Soldier.GetActorLocation(), Threat->GetActorLocation()) <= Profile.StrafeMoveDistance;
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
		Soldier.ReleaseCover();
		return false;
	}

	if ((bSideStep || bStrafeMove) && Data.bStrafe == false)
	{
		Data.bStrafe = true;
		Data.bFireWhileMoving = bStrafeMove && bSideStep == false && Profile.bFireWhileStrafing;
		Data.SavedMaxWalkSpeed = Soldier.GetCharacterMovement()->MaxWalkSpeed;
		Soldier.GetCharacterMovement()->MaxWalkSpeed = bSideStep ? SideStepSpeed : Profile.StrafeMoveSpeed;
	}
	Soldier.SetSoldierRunBlend(0.0f);
	Soldier.SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return true;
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

	if (Data.DashLegsLeft > 0)
	{
		if (Data.ElapsedTime < Data.NextDashTime)
		{
			return EStateTreeRunStatus::Running;
		}

		APawn* const Threat = ThreatOf(Data.AIController);
		const FVector ToSpot = Spot->GetComponentLocation() - Soldier->GetActorLocation();
		UOxiDashAbility* const Dash = GetReadyDash(*Soldier);
		const bool bDashed = Dash != nullptr && DashLeg(*Soldier, *Dash, ToSpot, ToSpot.Size2D(), Threat, DashMinThreatDistance, HopMaxTurn);
		Data.DashLegsLeft = bDashed ? Data.DashLegsLeft - 1 : 0;
		Data.NextDashTime = Data.ElapsedTime + Soldier->GetProfile()->DashLegGap;
		const bool bArrived = FVector::Dist2D(Soldier->GetActorLocation(), Spot->GetComponentLocation()) <= SpotNearDistance;
		if (bArrived == false && Data.DashLegsLeft > 0)
		{
			return EStateTreeRunStatus::Running;
		}
		if (bArrived == false && StartWalkToSpot(Data, *Soldier, Threat, Spot->GetComponentLocation()) == false)
		{
			return EStateTreeRunStatus::Failed;
		}
		if (bArrived)
		{
			Data.DashLegsLeft = 0;
			FaceCoverSpot(*Data.AIController, *Soldier, Threat, HideMaxTurn);
			Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
			return EStateTreeRunStatus::Succeeded;
		}
		return EStateTreeRunStatus::Running;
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
		Soldier->EndDashCue();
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
	const UOxiCoverSpotComponent* Spot = Data.bPointBlank ? nullptr : Soldier->GetCurrentCoverSpot();
	if (Spot != nullptr && FVector::Dist2D(Spot->GetComponentLocation(), Soldier->GetActorLocation()) > SpotNearDistance)
	{
		Spot = nullptr;
	}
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
	Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Fire, Spot == nullptr));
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
			|| AIManager->TryStartPush(*Soldier, PushWeight(*Profile), Profile->PushCooldown, Profile->PushRetryTime) == false)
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

	Data.DashLegsLeft = 0;
	Data.DashSide = FMath::RandBool() ? 1.0f : -1.0f;
	if (GetReadyDash(*Soldier) != nullptr)
	{
		Data.DashLegsLeft = Soldier->GetProfile()->RushDashLegs;
		Data.NextDashTime = Soldier->GetProfile()->DashCueTime;
		Soldier->StartDashCue();
		Data.AIController->StopMovement();
		Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::HoldPositionStanding);
		return EStateTreeRunStatus::Running;
	}

	return StartRun(Data, *Soldier, *Threat) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

bool FOxiRushTask::StartRun(FInstanceDataType& Data, AOxiAICharacter& Soldier, APawn& Threat)
{
	Data.DashLegsLeft = 0;
	Soldier.EndDashCue();
	Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	if (Data.AIController->MoveToActor(&Threat, Data.StopDistance * 0.5f) == EPathFollowingRequestResult::Failed)
	{
		return false;
	}

	Soldier.SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return true;
}

EStateTreeRunStatus FOxiRushTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = ThreatOf(Data.AIController);
	if (Soldier == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.DashLegsLeft > 0)
	{
		if (Data.ElapsedTime < Data.NextDashTime)
		{
			return EStateTreeRunStatus::Running;
		}

		const FVector ToThreat = Threat->GetActorLocation() - Soldier->GetActorLocation();
		const float Remaining = ToThreat.Size2D() - Data.StopDistance;
		UOxiDashAbility* const Dash = GetReadyDash(*Soldier);
		const bool bLastLeg = Dash != nullptr && Remaining <= Dash->GetDashSettings().Distance;
		const FVector LegDirection = bLastLeg ? ToThreat
			: ToThreat.RotateAngleAxis(Data.DashSide * Soldier->GetProfile()->RushLegAngle, FVector::UpVector);
		const float LegLength = bLastLeg ? Remaining : Dash != nullptr ? Dash->GetDashSettings().Distance : 0.0f;
		const bool bDashed = Dash != nullptr && Remaining > 0.0f
			&& DashLeg(*Soldier, *Dash, LegDirection, LegLength, Threat, bLastLeg ? 0.0f : DashMinThreatDistance, RushMaxTurn);
		if (bDashed && bLastLeg)
		{
			Data.DashLegsLeft = 0;
			return EStateTreeRunStatus::Succeeded;
		}

		Data.DashLegsLeft = bDashed ? Data.DashLegsLeft - 1 : 0;
		Data.DashSide = -Data.DashSide;
		Data.NextDashTime = Data.ElapsedTime + Soldier->GetProfile()->DashLegGap;
		if (Data.DashLegsLeft > 0)
		{
			return EStateTreeRunStatus::Running;
		}
		return StartRun(Data, *Soldier, *Threat) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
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

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
	if (Data.bHoldsPush && Soldier != nullptr && AIManager != nullptr)
	{
		AIManager->EndPush(*Soldier);
	}
	Data.bHoldsPush = false;
	if (Soldier != nullptr)
	{
		Soldier->EndDashCue();
	}
}

EStateTreeRunStatus FOxiEvadeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = ThreatOf(Data.AIController);
	UOxiDashAbility* const Dash = (Soldier != nullptr) ? GetReadyDash(*Soldier) : nullptr;
	if (Dash == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FVector Start = Soldier->GetActorLocation();
	const FVector Side = FVector::CrossProduct(Threat->GetActorLocation() - Start, FVector::UpVector).GetSafeNormal2D();
	const float Length = Dash->GetDashSettings().Distance;
	FVector BestLanding;
	float BestRoom = 0.0f;
	for (const float Sign : { 1.0f, -1.0f })
	{
		FVector Landing;
		const bool bFound = UOxiDashPlanner::FindDashLeg(*Soldier, Side * Sign, Length, Threat, DashMinThreatDistance, SideLegMaxTurn, Landing);
		const float Room = bFound ? FVector::Dist2D(Start, Landing) : 0.0f;
		if (Room > BestRoom || (Room == BestRoom && Room > 0.0f && FMath::RandBool()))
		{
			BestRoom = Room;
			BestLanding = Landing;
		}
	}

	if (BestRoom <= 0.0f)
	{
		return EStateTreeRunStatus::Failed;
	}

	Soldier->ReleaseCover();
	Data.AIController->StopMovement();
	if (Dash->TryDashTo(BestLanding) != EOxiAbilityFailReason::Succeeded)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
	Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, true));
	return EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FOxiPopOutTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = ThreatOf(Data.AIController);
	const UOxiCoverSpotComponent* const Spot = (Soldier != nullptr) ? Soldier->GetCurrentCoverSpot() : nullptr;
	if (Spot == nullptr || Threat == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FVector Start = Soldier->GetActorLocation();
	const FVector SpotLocation = Spot->GetComponentLocation();
	UOxiDashAbility* const Dash = GetReadyDash(*Soldier);
	if (Data.bBack)
	{
		if (FVector::Dist2D(Start, SpotLocation) <= SpotArrivalDistance)
		{
			FaceCoverSpot(*Data.AIController, *Soldier, Threat, HideMaxTurn);
			Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
			return EStateTreeRunStatus::Succeeded;
		}

		FVector Landing;
		const EOxiDashLegReject Reject = UOxiDashPlanner::CheckDashLeg(Soldier, Start, SpotLocation, nullptr, 0.0f, Landing);
		const bool bClear = Dash != nullptr && Reject == EOxiDashLegReject::None;
		UE_CVLOG_UELOG(bClear == false, Soldier, LogOxiAI, Verbose, TEXT("%s pop back walks: dash %d, leg %s"), *Soldier->GetName(),
			Dash != nullptr, *UEnum::GetValueAsString(Reject));
		if (bClear && Dash->TryDashTo(Landing) == EOxiAbilityFailReason::Succeeded)
		{
			FaceCoverSpot(*Data.AIController, *Soldier, Threat, HideMaxTurn);
			Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
			return EStateTreeRunStatus::Succeeded;
		}

		if (Data.AIController->MoveToLocation(SpotLocation, SpotArrivalDistance * 0.5f, false) == EPathFollowingRequestResult::Failed)
		{
			return EStateTreeRunStatus::Failed;
		}
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
		return EStateTreeRunStatus::Running;
	}

	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	const bool bAtSpot = FVector::Dist2D(Start, SpotLocation) <= SpotNearDistance;
	const float Charges = (Dash != nullptr) ? Dash->GetChargeLevel() : 0.0f;
	const float Chance = (UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::PopOut) ? 1.0f : Profile.PopOutChance;
	if (bAtSpot == false || Charges < 2.0f || FMath::FRand() >= Chance)
	{
		UE_VLOG_UELOG(Soldier, LogOxiAI, Verbose, TEXT("%s pop out skipped: at spot %d, charges %.1f, chance %.2f"), *Soldier->GetName(),
			bAtSpot, Charges, Chance);
		return EStateTreeRunStatus::Failed;
	}

	const FVector Side = FVector::CrossProduct(Threat->GetActorLocation() - Start, FVector::UpVector).GetSafeNormal2D();
	const float FirstSign = FMath::RandBool() ? 1.0f : -1.0f;
	const float Length = FMath::Min(Profile.PopOutDistance, Dash->GetDashSettings().Distance);
	for (const float Sign : { FirstSign, -FirstSign })
	{
		FVector Landing;
		if (UOxiDashPlanner::FindDashLeg(*Soldier, Side * Sign, Length, Threat, DashMinThreatDistance, SideLegMaxTurn, Landing)
			&& SeesThreatFrom(*Soldier, Landing, *Threat))
		{
			Data.Landing = Landing;
			Soldier->StartDashCue();
			Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
			Soldier->SetSoldierAnimState(EOxiSoldierAnimState::HoldPositionStanding);
			return EStateTreeRunStatus::Running;
		}
	}
	UE_VLOG_UELOG(Soldier, LogOxiAI, Verbose, TEXT("%s pop out found no side that sees the threat"), *Soldier->GetName());
	return EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FOxiPopOutTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiCoverSpotComponent* const Spot = (Soldier != nullptr) ? Soldier->GetCurrentCoverSpot() : nullptr;
	if (Spot == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.bBack)
	{
		if (FVector::Dist2D(Soldier->GetActorLocation(), Spot->GetComponentLocation()) <= SpotArrivalDistance)
		{
			Data.AIController->StopMovement();
			FaceCoverSpot(*Data.AIController, *Soldier, GetThreat(Data.AIController), HideMaxTurn);
			Soldier->SetSoldierAnimState(GetPoseAnimState(*Soldier, EPose::Hide, false));
			return EStateTreeRunStatus::Succeeded;
		}
		const bool bStopped = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
		return (bStopped || Data.ElapsedTime > PopBackWalkTime) ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Running;
	}

	if (Data.ElapsedTime < Soldier->GetProfile()->DashCueTime)
	{
		return EStateTreeRunStatus::Running;
	}

	Soldier->EndDashCue();
	UOxiDashAbility* const Dash = GetReadyDash(*Soldier);
	const bool bDashed = Dash != nullptr && Dash->TryDashTo(Data.Landing) == EOxiAbilityFailReason::Succeeded;
	return bDashed ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void FOxiPopOutTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		Soldier->EndDashCue();
	}
}
