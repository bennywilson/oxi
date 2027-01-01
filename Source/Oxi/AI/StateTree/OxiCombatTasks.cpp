// ELP 2026

#include "AI/StateTree/OxiCombatTasks.h"
#include "AI/OxiAITrace.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiDashPlanner.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "OxiAIManager.h"
#include "OxiCover.h"
#include "OxiDashAbility.h"
#include "OxiSquad.h"
#include "OxiWeapon.h"
#include "StateTreeExecutionContext.h"
#include "VisualLogger/VisualLogger.h"

namespace
{
	// Distance from a cover spot that counts as arrived (cm)
	constexpr float SpotArrivalDistance = 25.0f;

	// Fraction of an arrival distance used as a move's acceptance radius (0 to 1)
	constexpr float AcceptanceRadiusShare = 0.5f;

	// Moves don't end early when the soldier's capsule overlaps the goal
	constexpr bool bMoveStopsOnOverlap = false;

	// Distance of the focal point ahead of a soldier at a cover spot (cm)
	constexpr float SpotFacingDistance = 1000.0f;

	// A threat farther than this angle off a cover spot's facing gets a full turn (degrees)
	constexpr float FullTurnAngle = 90.0f;

	// Largest turn from a spot's facing toward the threat while hiding or reloading (degrees)
	constexpr float HideMaxTurn = 45.0f;

	// Largest turn from a spot's facing toward the threat while leaning out (degrees)
	constexpr float LeanMaxTurn = 30.0f;

	// Largest turn from a spot's facing toward the threat while firing over crouch cover (degrees)
	constexpr float CrouchFireMaxTurn = 180.0f;

	// Farthest spot on the same cover that a side step reaches (cm)
	constexpr float SideStepDistance = 350.0f;

	// Walk speed during a side step (cm/s)
	constexpr float SideStepSpeed = 250.0f;

	// Score a flee spot loses for lying straight away from a threat within StrafeMoveDistance
	constexpr float StraightBackPenalty = 1.5f;

	// Closest a dash leg lands to the threat, except a rush's last leg (cm)
	constexpr float DashMinThreatDistance = 200.0f;

	// A cover move dashes when less than this fraction of its path is hidden from the threat (0 to 1)
	constexpr float CoverDashPathHiddenShare = 0.75f;

	// Largest turn from the planned direction for a cover dash leg (degrees)
	constexpr float CoverDashMaxTurn = 40.0f;

	// Largest turn from the planned direction for a rush leg (degrees). Wide enough for the first leg to clear the soldier's cover.
	constexpr float RushMaxTurn = 80.0f;

	// Distance past the rush's StopDistance within which a dash landing ends the rush (cm)
	constexpr float RushArrivalTolerance = 100.0f;

	// Largest turn from straight sideways for an evade or pop-out leg (degrees)
	constexpr float SideLegMaxTurn = 20.0f;

	// Dash charges a pop-out needs, one out and one back
	constexpr float PopOutCharges = 2.0f;

	// Longest walk back to the spot when the pop-out return dash is blocked (s)
	constexpr float PopBackWalkTime = 3.0f;

	// Range of the sideways step to each open strafe point (cm)
	constexpr float StrafeStepMin = 200.0f;
	constexpr float StrafeStepMax = 400.0f;

	// Largest step toward or away from the threat per open strafe point (cm)
	constexpr float StrafeRangeStep = 300.0f;

	// Largest offset between an open strafe point and the navmesh point under it (cm)
	const FVector StrafeProjectExtent(100.0f, 100.0f, 200.0f);

	// Longest walk to one open strafe point before picking the next (s)
	constexpr float StrafePointTime = 1.0f;

	// Chance that the next open strafe point switches sides (0..1)
	constexpr float StrafeSwitchChance = 0.7f;

	// Longest move to a cover spot (s)
	constexpr float MaxMoveToCoverTime = 8.0f;

	// Clearance a shot keeps from other soldiers along its line of fire (cm)
	constexpr float LineOfFireClearance = 25.0f;

	enum class EPose : uint8
	{
		Hide,
		Reload,
		Fire,
	};

	// Returns the anim state for Pose in the open.
	EOxiSoldierAnimState GetOpenPoseAnimState(const EPose Pose)
	{
		switch (Pose)
		{
		case EPose::Hide:
			return EOxiSoldierAnimState::StandingAimNoShooting;
		case EPose::Reload:
			return EOxiSoldierAnimState::ReloadStanding;
		case EPose::Fire:
		default:
			return EOxiSoldierAnimState::HoldPositionStanding;
		}
	}

	// Returns the anim state for Pose at Soldier's held cover, or GetOpenPoseAnimState without cover. Soldier must not be null.
	EOxiSoldierAnimState GetPoseAnimState(const AOxiAICharacter* Soldier, const EPose Pose)
	{
		const AOxiCover* const Cover = Soldier->GetCurrentCover();
		const UOxiCoverSpotComponent* const Spot = Soldier->GetCurrentCoverSpot();
		if (Cover == nullptr || Spot == nullptr)
		{
			return GetOpenPoseAnimState(Pose);
		}

		const bool bCrouch = Cover->IsCrouchCover();
		switch (Pose)
		{
		case EPose::Hide:
			return bCrouch ? EOxiSoldierAnimState::TakeCoverCrouching : EOxiSoldierAnimState::TakeCoverStanding;
		case EPose::Reload:
			return bCrouch ? EOxiSoldierAnimState::ReloadCrouching : EOxiSoldierAnimState::ReloadStanding;
		case EPose::Fire:
		default:
			if (bCrouch)
			{
				return EOxiSoldierAnimState::ShootOverCoverCrouching;
			}
			return (Spot->GetLeftLeanVisibilityToTarget() > Spot->GetRightLeanVisibilityToTarget())
				? EOxiSoldierAnimState::LeanLeftStanding : EOxiSoldierAnimState::LeanRightStanding;
		}
	}

	// Turns the soldier from the held spot's facing toward Threat by at most MaxTurn degrees. A threat more than FullTurnAngle off
	// the spot's facing gets a full turn.
	void FaceCoverSpot(AAIController* AIController, const AOxiAICharacter* Soldier, const AActor* Threat, const float MaxTurn)
	{
		const UOxiCoverSpotComponent* const Spot = Soldier->GetCurrentCoverSpot();
		if (Spot == nullptr)
		{
			return;
		}

		const float SpotYaw = Spot->GetComponentRotation().Yaw;
		float Turn = 0.0f;
		if (Threat != nullptr)
		{
			const float ThreatYaw = (Threat->GetActorLocation() - Soldier->GetActorLocation()).Rotation().Yaw;
			const float Delta = FMath::FindDeltaAngleDegrees(SpotYaw, ThreatYaw);
			Turn = (FMath::Abs(Delta) > FullTurnAngle) ? Delta : FMath::Clamp(Delta, -MaxTurn, MaxTurn);
		}
		const FVector Facing = FRotator(0.0f, SpotYaw + Turn, 0.0f).Vector();
		AIController->SetFocalPoint(Soldier->GetActorLocation() + Facing * SpotFacingDistance, EAIFocusPriority::Gameplay);
	}

	// Turns Soldier toward Threat by at most HideMaxTurn from the held spot's facing and sets the hide pose for the held cover.
	void SettleAtSpot(AAIController* AIController, AOxiAICharacter* Soldier, const AActor* Threat)
	{
		FaceCoverSpot(AIController, Soldier, Threat, HideMaxTurn);
		Soldier->SetSoldierAnimState(GetPoseAnimState(Soldier, EPose::Hide));
	}

	// Starts Soldier's dash telegraph, stops the move and holds the standing pose facing Threat.
	void BeginDashChainPose(AAIController* AIController, AOxiAICharacter* Soldier, AActor* Threat)
	{
		Soldier->StartDashTelegraph();
		AIController->StopMovement();
		AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::HoldPositionStanding);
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
	APawn* GetThreat(const AAIController* const AIController)
	{
		const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(AIController);
		return (ThreatComp != nullptr) ? ThreatComp->GetSnapshot().Threat.Get() : nullptr;
	}

	// Sets Soldier's run blend to the rightward share of its velocity (-1 to 1).
	void UpdateRunBlend(AOxiAICharacter* Soldier)
	{
		const FVector Velocity = Soldier->GetVelocity();
		const float Speed = Velocity.Size2D();
		Soldier->SetSoldierRunBlend((Speed > UE_KINDA_SMALL_NUMBER) ? (Velocity | Soldier->GetActorRightVector()) / Speed : 0.0f);
	}

	// Ends a strafe. Restores the walk speed and the forward run blend. Soldier must not be null.
	void EndStrafe(FOxiMoveToCoverTaskInstanceData& OutData, AOxiAICharacter* Soldier)
	{
		if (OutData.bStrafe)
		{
			Soldier->GetCharacterMovement()->MaxWalkSpeed = OutData.SavedMaxWalkSpeed;
			OutData.bStrafe = false;
		}
		Soldier->SetSoldierRunBlend(0.0f);
	}

	// Returns true when a visibility trace from Soldier's eye height over Location reaches Threat's eyes.
	bool SeesThreatFrom(const AOxiAICharacter* Soldier, const FVector& Location, const APawn* Threat)
	{
		const FVector Eye = Location + FVector(0.0f, 0.0f, Soldier->BaseEyeHeight);
		return OxiAITrace::IsTraceClear(Soldier->GetWorld(), Eye, Threat->GetPawnViewLocation(), Threat, Soldier);
	}

	// Returns true when the level-wide dash token lets Soldier start a chain.
	bool TryStartDashChain(AOxiAICharacter* Soldier)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Soldier);
		return AIManager != nullptr && AIManager->TryStartDashChain(Soldier);
	}

	// Returns the soldier's dash when the profile allows dashing and a charge is ready.
	UOxiDashAbility* GetReadyDash(const AOxiAICharacter* Soldier)
	{
		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		UOxiDashAbility* const Dash = Soldier->FindComponentByClass<UOxiDashAbility>();
		const bool bReady = Profile != nullptr && Profile->bCanDash && Dash != nullptr && Dash->GetChargeLevel() >= 1.0f
			&& UOxiDashPlanner::GetForcedDash() != EOxiForcedDash::Off;
		return bReady ? Dash : nullptr;
	}

	// Plans a leg for Query then dashes it. Returns true when Soldier dashed.
	bool TryDashLeg(AOxiAICharacter* Soldier, UOxiDashAbility* Dash, FOxiDashLegQuery Query)
	{
		Soldier->EndDashTelegraph();
		Query.Length = FMath::Min(Query.Length, Dash->GetDashSettings().Distance);
		FVector Landing;
		return UOxiDashPlanner::TryFindDashLeg(Soldier, Query, Landing) && Dash->TryDashToLocation(Landing) == EOxiAbilityFailReason::Succeeded;
	}

	// Returns true when a soldier other than the one holding Weapon is within LineOfFireClearance of the segment from Start to End.
	bool IsSoldierInLineOfFire(const AOxiWeapon* Weapon, const FVector& Start, const FVector& End)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiLineOfFire), false);
		Params.AddIgnoredActor(Weapon->GetAttachParentActor());
		const FCollisionShape Sphere = FCollisionShape::MakeSphere(LineOfFireClearance);
		TArray<FHitResult> Hits;
		Weapon->GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), Sphere, Params);
		return Hits.ContainsByPredicate([](const FHitResult& Hit) { return Cast<AOxiAICharacter>(Hit.GetActor()) != nullptr; });
	}

	// Fires one shot from Weapon at where Threat was the profile's aim lag ago. Spread grows with Threat's sideways speed.
	// Holds fire when another soldier is within LineOfFireClearance of the line from the muzzle to the aim point.
	void FireAtThreat(AOxiWeapon* Weapon, const UOxiThreatComponent* ThreatComp, const UOxiEnemyProfile* Profile, const APawn* Threat)
	{
		const FVector Muzzle = Weapon->GetMuzzleLocation();
		const FVector Target = ThreatComp->GetThreatLocationAgo(Profile->AimLag);
		if (IsSoldierInLineOfFire(Weapon, Muzzle, Target))
		{
			return;
		}

		const FVector ToThreat = (Threat->GetActorLocation() - Muzzle).GetSafeNormal();
		const FVector ThreatVelocity = Threat->GetVelocity();
		const float StrafeSpeed = (ThreatVelocity - ToThreat * (ThreatVelocity | ToThreat)).Size();
		const float Spread = Profile->AimSpread + Profile->StrafeSpread * FMath::Clamp(StrafeSpeed / Profile->StrafeSpreadSpeed, 0.0f, 1.0f);

		const UCameraComponent* const NoCamera = nullptr;
		constexpr bool bOutlineShot = false;
		const AOxiCharacter* const NoWeaponOwner = nullptr;
		constexpr int32 NumTimesToFire = 0;
		Weapon->StartFireWeapon(NoCamera, bOutlineShot, Target - Muzzle, Spread, NoWeaponOwner, NumTimesToFire);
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

	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	APawn* const Threat = ThreatComp->GetSnapshot().Threat.Get();
	if (Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	FOxiCoverQuery Query;
	Query.Querier = Soldier;
	Query.Threat = Threat;
	Query.Settings = Profile.CoverSettings;
	if (Data.bFlee)
	{
		Query.Settings.RangeFitWeight = 0.0f;
		Query.Settings.PeekWeight = 0.0f;
		Query.Settings.StickinessWeight = 0.0f;
		const bool bThreatNear = FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation()) <= Profile.StrafeMoveDistance;
		Query.StraightBackPenalty = bThreatNear ? StraightBackPenalty : 0.0f;
	}
	else if (const AOxiSquad* const Squad = Soldier->GetSquad())
	{
		Squad->TryGetArea(Soldier, Query.AreaCenter, Query.AreaRadius);
	}
	TArray<FOxiCoverSpotScore> Scores;
	const int32 BestIndex = AIManager->FindCoverSpot(Query, Scores);
	const FOxiCoverSpotScore Best = Scores.IsValidIndex(BestIndex) ? Scores[BestIndex] : FOxiCoverSpotScore();

	// This search supersedes the cover component's better spot until the component's next check, even when it finds no spot.
	CoverComp->ClearBetterSpot();

	if (Best.Spot == nullptr || Best.Cover == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const bool bSameCover = Best.Cover == Soldier->GetCurrentCover();
	if (Best.Spot != Soldier->GetCurrentCoverSpot() && Soldier->TryAcquireCoverSpot(Best.Cover, Best.Spot) == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.TargetSpot = Best.Spot;
	const FVector SpotLocation = Best.Spot->GetComponentLocation();
	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), SpotLocation);
	if (SpotDistance <= SpotArrivalDistance)
	{
		SettleAtSpot(Data.AIController, Soldier, Threat);
		return EStateTreeRunStatus::Succeeded;
	}

	Data.bSameCover = bSameCover;
	const float WalkTime = SpotDistance / FMath::Max(Soldier->GetCharacterMovement()->MaxWalkSpeed, 1.0f);
	const bool bWantsCoverDash = Data.bFlee || Best.HiddenPath < CoverDashPathHiddenShare || WalkTime > Profile.CoverDashMinWalkTime
		|| UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::CoverDash;
	const bool bCoverDash = SpotDistance > SideStepDistance && GetReadyDash(Soldier) != nullptr && bWantsCoverDash && TryStartDashChain(Soldier);
	if (Data.bFlee)
	{
		Soldier->ReportToSquad(EOxiSquadReport::FallingBack);
	}
	if (bCoverDash)
	{
		Data.DashLegsLeft = Profile.CoverDashLegs;
		Data.NextDashTime = Profile.DashTelegraphTime;
		BeginDashChainPose(Data.AIController, Soldier, Threat);
		return EStateTreeRunStatus::Running;
	}

	return TryStartMoveToSpot(Data, Soldier, Threat, SpotLocation) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

bool FOxiMoveToCoverTask::TryStartMoveToSpot(FInstanceDataType& OutData, AOxiAICharacter* Soldier, APawn* Threat, const FVector& SpotLocation)
{
	OutData.DashLegsLeft = 0;
	Soldier->EndDashTelegraph();
	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), SpotLocation);
	const bool bSideStep = OutData.bSameCover && Threat != nullptr && SpotDistance <= SideStepDistance;
	const bool bStrafeMove = Threat != nullptr
		&& FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation()) <= Profile.StrafeMoveDistance;
	if (bSideStep || bStrafeMove)
	{
		OutData.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
	}
	else
	{
		OutData.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	const float AcceptanceRadius = SpotArrivalDistance * AcceptanceRadiusShare;
	if (OutData.AIController->MoveToLocation(SpotLocation, AcceptanceRadius, bMoveStopsOnOverlap) == EPathFollowingRequestResult::Failed)
	{
		return false;
	}

	if ((bSideStep || bStrafeMove) && OutData.bStrafe == false)
	{
		OutData.bStrafe = true;
		OutData.bFireWhileMoving = bStrafeMove && bSideStep == false && Profile.bFireWhileStrafing;
		OutData.NextShotTime = OutData.ElapsedTime + Profile.BurstRaiseTime;
		OutData.SavedMaxWalkSpeed = Soldier->GetCharacterMovement()->MaxWalkSpeed;
		Soldier->GetCharacterMovement()->MaxWalkSpeed = bSideStep ? SideStepSpeed : Profile.StrafeMoveSpeed;
	}
	Soldier->SetSoldierRunBlend(0.0f);
	Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return true;
}

EStateTreeRunStatus FOxiMoveToCoverTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiEnemyProfile* const Profile = (Soldier != nullptr) ? Soldier->GetProfile() : nullptr;
	const UOxiCoverSpotComponent* const Spot = Data.TargetSpot.Get();
	if (Profile == nullptr || Spot == nullptr || Soldier->GetCurrentCoverSpot() != Spot)
	{
		return EStateTreeRunStatus::Failed;
	}

	APawn* const Threat = GetThreat(Data.AIController);
	const FVector SpotLocation = Spot->GetComponentLocation();
	if (Data.DashLegsLeft > 0)
	{
		if (Data.ElapsedTime < Data.NextDashTime)
		{
			return EStateTreeRunStatus::Running;
		}

		const FVector ToSpot = SpotLocation - Soldier->GetActorLocation();
		FOxiDashLegQuery Leg;
		Leg.Direction = ToSpot;
		Leg.Length = ToSpot.Size2D();
		Leg.Threat = Threat;
		Leg.MinThreatDistance = DashMinThreatDistance;
		Leg.MaxTurn = CoverDashMaxTurn;
		UOxiDashAbility* const Dash = GetReadyDash(Soldier);
		const bool bDashed = Dash != nullptr && TryDashLeg(Soldier, Dash, Leg);
		Data.DashLegsLeft = bDashed ? Data.DashLegsLeft - 1 : 0;
		Data.NextDashTime = Data.ElapsedTime + Profile->DashLegGap;
		if (Soldier->IsAtCoverSpot())
		{
			Data.DashLegsLeft = 0;
			SettleAtSpot(Data.AIController, Soldier, Threat);
			return EStateTreeRunStatus::Succeeded;
		}
		if (Data.DashLegsLeft > 0)
		{
			return EStateTreeRunStatus::Running;
		}
		return TryStartMoveToSpot(Data, Soldier, Threat, SpotLocation) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
	}

	if (Data.bStrafe)
	{
		UpdateRunBlend(Soldier);
	}

	if (Data.bFireWhileMoving && Data.ElapsedTime >= Data.NextShotTime)
	{
		Data.NextShotTime = Data.ElapsedTime + Profile->StrafeShotInterval;
		const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
		AOxiWeapon* const Weapon = Soldier->GetWeapon();
		const bool bCanFire = ThreatComp != nullptr && ThreatComp->GetSnapshot().bHasLineOfSight && Weapon != nullptr
			&& Weapon->NeedsReload() == false && Threat != nullptr;
		if (bCanFire)
		{
			FireAtThreat(Weapon, ThreatComp, Profile, Threat);
		}
	}

	const float SpotDistance = FVector::Dist2D(Soldier->GetActorLocation(), SpotLocation);
	const bool bPathEnded = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
	if (SpotDistance <= SpotArrivalDistance || (bPathEnded && Soldier->IsAtCoverSpot()))
	{
		Data.AIController->StopMovement();
		EndStrafe(Data, Soldier);
		SettleAtSpot(Data.AIController, Soldier, Threat);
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
		Soldier->EndDashTelegraph();
		EndStrafe(Data, Soldier);
		if (Soldier->IsAtCoverSpot() == false)
		{
			Soldier->ReleaseCover();
		}
	}
}

EStateTreeRunStatus FOxiFireBurstTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ShotsFired = 0;
	Data.ElapsedTime = 0.0f;
	Data.bHasShootToken = false;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	const AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || ThreatComp == nullptr || Soldier->GetProfile() == nullptr || Weapon->NeedsReload())
	{
		return EStateTreeRunStatus::Failed;
	}

	APawn* const Threat = ThreatComp->GetSnapshot().Threat.Get();
	const UOxiCoverSpotComponent* const Spot = (Data.bPointBlank == false && Soldier->IsAtCoverSpot()) ? Soldier->GetCurrentCoverSpot() : nullptr;
	const bool bCanSeeThreat = Threat != nullptr
		&& (SeesThreatFrom(Soldier, Soldier->GetActorLocation(), Threat) || (Spot != nullptr && Spot->GetPeekVisibilityToTarget() > 0.0f));
	if (bCanSeeThreat == false)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.bNeedsShootToken)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
		if (AIManager == nullptr || AIManager->TryTakeShootToken(Soldier) == false)
		{
			return EStateTreeRunStatus::Failed;
		}
		Data.bHasShootToken = true;
	}

	if (Spot != nullptr)
	{
		const AOxiCover* const Cover = Soldier->GetCurrentCover();
		const bool bCrouch = Cover != nullptr && Cover->IsCrouchCover();
		FaceCoverSpot(Data.AIController, Soldier, Threat, bCrouch ? CrouchFireMaxTurn : LeanMaxTurn);
		Soldier->SetSoldierAnimState(GetPoseAnimState(Soldier, EPose::Fire));
	}
	else
	{
		Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
		Soldier->SetSoldierAnimState(GetOpenPoseAnimState(EPose::Fire));
	}
	const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
	Data.BurstShots = FMath::RandRange(Profile->BurstShotsMin, FMath::Max(Profile->BurstShotsMin, Profile->BurstShotsMax));
	Data.NextShotTime = Profile->BurstRaiseTime;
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
	if (Weapon == nullptr || Profile == nullptr || Threat == nullptr || Weapon->NeedsReload())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FireAtThreat(Weapon, ThreatComp, Profile, Threat);

	Data.ShotsFired++;
	Data.NextShotTime += Profile->ShotInterval;
	return (Data.ShotsFired >= Data.BurstShots) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FOxiFireBurstTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr)
	{
		Data.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	UOxiAIManager* const AIManager = (Data.AIController != nullptr) ? GetOxiAIManager(Data.AIController) : nullptr;
	if (Data.bHasShootToken && AIManager != nullptr)
	{
		AIManager->ReleaseShootToken(GetSoldier(Data.AIController));
	}
	Data.bHasShootToken = false;
}

EStateTreeRunStatus FOxiReloadTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	const AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	if (Weapon == nullptr || Soldier->GetProfile() == nullptr || Weapon->GetCurrentAmmoCount() >= Weapon->GetAmmoPerReload())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FaceCoverSpot(Data.AIController, Soldier, GetThreat(Data.AIController), HideMaxTurn);
	Soldier->SetSoldierAnimState(GetPoseAnimState(Soldier, EPose::Reload));
	Soldier->ReportToSquad(EOxiSquadReport::Reloading);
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
		FaceCoverSpot(Data.AIController, Soldier, GetThreat(Data.AIController), HideMaxTurn);
		return EStateTreeRunStatus::Running;
	}

	Weapon->RefillAmmo();
	return EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FOxiHideTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.Duration = 0.0f;
	if (AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		SettleAtSpot(Data.AIController, Soldier, GetThreat(Data.AIController));
		if (const UOxiEnemyProfile* const Profile = Soldier->GetProfile())
		{
			const float HideScale = AOxiSquad::GetPostureScales(Soldier).Hide;
			Data.Duration = HideScale * FMath::FRandRange(Profile->HideTimeMin, FMath::Max(Profile->HideTimeMin, Profile->HideTimeMax));
		}
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiHideTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;
	if (Data.bTimed && Data.ElapsedTime >= Data.Duration)
	{
		return EStateTreeRunStatus::Succeeded;
	}
	if (const AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		FaceCoverSpot(Data.AIController, Soldier, GetThreat(Data.AIController), HideMaxTurn);
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiRushTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.bHoldsPush = false;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = GetThreat(Data.AIController);
	if (Soldier == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.bPush)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Data.AIController);
		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		if (AIManager == nullptr || Profile == nullptr
			|| AIManager->TryStartPush(Soldier, Soldier->GetPushChance(), Profile->PushCooldown, Profile->PushRetryTime) == false)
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

	Soldier->ReportToSquad(EOxiSquadReport::Rushing);
	Data.DashLegsLeft = 0;
	Data.DashSide = FMath::RandBool() ? 1.0f : -1.0f;
	if (GetReadyDash(Soldier) != nullptr && TryStartDashChain(Soldier))
	{
		Data.DashLegsLeft = Soldier->GetProfile()->RushDashLegs;
		Data.NextDashTime = Soldier->GetProfile()->DashTelegraphTime;
		BeginDashChainPose(Data.AIController, Soldier, Threat);
		return EStateTreeRunStatus::Running;
	}

	return TryStartRun(Data, Soldier, Threat) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

bool FOxiRushTask::TryStartRun(FInstanceDataType& OutData, AOxiAICharacter* Soldier, APawn* Threat)
{
	OutData.DashLegsLeft = 0;
	Soldier->EndDashTelegraph();
	OutData.AIController->ClearFocus(EAIFocusPriority::Gameplay);
	if (OutData.AIController->MoveToActor(Threat, OutData.StopDistance * AcceptanceRadiusShare) == EPathFollowingRequestResult::Failed)
	{
		return false;
	}

	Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
	return true;
}

EStateTreeRunStatus FOxiRushTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = GetThreat(Data.AIController);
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
		UOxiDashAbility* const Dash = GetReadyDash(Soldier);
		if (Dash == nullptr || Remaining <= 0.0f)
		{
			return TryStartRun(Data, Soldier, Threat) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
		}

		// GetReadyDash returns a dash only to a soldier with a profile
		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		const float DashDistance = Dash->GetDashSettings().Distance;
		const bool bLastLeg = Remaining <= DashDistance;
		FOxiDashLegQuery Leg;
		Leg.Direction = bLastLeg ? ToThreat : ToThreat.RotateAngleAxis(Data.DashSide * Profile->RushLegAngle, FVector::UpVector);
		Leg.Length = bLastLeg ? Remaining : DashDistance;
		Leg.Threat = Threat;
		Leg.MinThreatDistance = bLastLeg ? 0.0f : DashMinThreatDistance;
		Leg.MaxTurn = RushMaxTurn;
		Leg.bMustCloseOnThreat = true;
		const bool bDashed = TryDashLeg(Soldier, Dash, Leg);
		const float LandedDistance = FVector::Dist2D(Soldier->GetActorLocation(), Threat->GetActorLocation());
		if (bDashed && LandedDistance <= Data.StopDistance + RushArrivalTolerance)
		{
			Data.DashLegsLeft = 0;
			return EStateTreeRunStatus::Succeeded;
		}

		Data.DashLegsLeft = bDashed ? Data.DashLegsLeft - 1 : 0;
		Data.DashSide = -Data.DashSide;
		Data.NextDashTime = Data.ElapsedTime + Profile->DashLegGap;
		if (Data.DashLegsLeft > 0)
		{
			return EStateTreeRunStatus::Running;
		}
		return TryStartRun(Data, Soldier, Threat) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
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
	if (Data.bHoldsPush && AIManager != nullptr)
	{
		AIManager->EndPush(Soldier);
	}
	Data.bHoldsPush = false;
	if (Soldier != nullptr)
	{
		Soldier->EndDashTelegraph();
	}
}

EStateTreeRunStatus FOxiEvadeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = GetThreat(Data.AIController);
	UOxiDashAbility* const Dash = (Soldier != nullptr) ? GetReadyDash(Soldier) : nullptr;
	if (Dash == nullptr || Threat == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FVector Start = Soldier->GetActorLocation();
	const FVector Side = FVector::CrossProduct(Threat->GetActorLocation() - Start, FVector::UpVector).GetSafeNormal2D();
	FOxiDashLegQuery Leg;
	Leg.Length = Dash->GetDashSettings().Distance;
	Leg.Threat = Threat;
	Leg.MinThreatDistance = DashMinThreatDistance;
	Leg.MaxTurn = SideLegMaxTurn;
	FVector BestLanding = FVector::ZeroVector;
	float BestRoom = 0.0f;
	for (const float Sign : { 1.0f, -1.0f })
	{
		Leg.Direction = Side * Sign;
		FVector Landing;
		const bool bFound = UOxiDashPlanner::TryFindDashLeg(Soldier, Leg, Landing);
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
	if (Dash->TryDashToLocation(BestLanding) != EOxiAbilityFailReason::Succeeded)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
	Soldier->SetSoldierAnimState(GetOpenPoseAnimState(EPose::Hide));
	return EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FOxiPopOutTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = GetThreat(Data.AIController);
	const UOxiCoverSpotComponent* const Spot = (Soldier != nullptr) ? Soldier->GetCurrentCoverSpot() : nullptr;
	if (Spot == nullptr || Threat == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FVector Start = Soldier->GetActorLocation();
	const FVector SpotLocation = Spot->GetComponentLocation();
	UOxiDashAbility* const Dash = GetReadyDash(Soldier);
	if (Data.bBack)
	{
		if (FVector::Dist2D(Start, SpotLocation) <= SpotArrivalDistance)
		{
			SettleAtSpot(Data.AIController, Soldier, Threat);
			return EStateTreeRunStatus::Succeeded;
		}

		// Spots lie at floor height. CheckDashLeg takes capsule centers.
		const FVector SpotCenter = SpotLocation + FVector(0.0f, 0.0f, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		FVector Landing;
		const EOxiDashLegReject Reject = UOxiDashPlanner::CheckDashLeg(Soldier, Start, SpotCenter, nullptr, 0.0f, Landing);
		const bool bClear = Dash != nullptr && Reject == EOxiDashLegReject::None;
		UE_CVLOG_UELOG(bClear == false, Soldier, LogOxiAI, Verbose, TEXT("%s pop back walks: dash %d, leg %s"), *Soldier->GetName(),
			Dash != nullptr, *UEnum::GetValueAsString(Reject));
		if (bClear && Dash->TryDashToLocation(Landing) == EOxiAbilityFailReason::Succeeded)
		{
			SettleAtSpot(Data.AIController, Soldier, Threat);
			return EStateTreeRunStatus::Succeeded;
		}

		const float AcceptanceRadius = SpotArrivalDistance * AcceptanceRadiusShare;
		if (Data.AIController->MoveToLocation(SpotLocation, AcceptanceRadius, bMoveStopsOnOverlap) == EPathFollowingRequestResult::Failed)
		{
			return EStateTreeRunStatus::Failed;
		}
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
		return EStateTreeRunStatus::Running;
	}

	const UOxiEnemyProfile& Profile = *Soldier->GetProfile();
	const bool bAtSpot = Soldier->IsAtCoverSpot();
	const float Charges = (Dash != nullptr) ? Dash->GetChargeLevel() : 0.0f;
	const float Chance = (UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::PopOut) ? 1.0f : Profile.PopOutChance;
	if (bAtSpot == false || Charges < PopOutCharges || FMath::FRand() >= Chance)
	{
		UE_VLOG_UELOG(Soldier, LogOxiAI, Verbose, TEXT("%s pop out skipped: at spot %d, charges %.1f, chance %.2f"), *Soldier->GetName(),
			bAtSpot, Charges, Chance);
		return EStateTreeRunStatus::Failed;
	}

	const FVector Side = FVector::CrossProduct(Threat->GetActorLocation() - Start, FVector::UpVector).GetSafeNormal2D();
	const float FirstSign = FMath::RandBool() ? 1.0f : -1.0f;
	FOxiDashLegQuery Leg;
	Leg.Length = FMath::Min(Profile.PopOutDistance, Dash->GetDashSettings().Distance);
	Leg.Threat = Threat;
	Leg.MinThreatDistance = DashMinThreatDistance;
	Leg.MaxTurn = SideLegMaxTurn;
	for (const float Sign : { FirstSign, -FirstSign })
	{
		Leg.Direction = Side * Sign;
		FVector Landing;
		if (UOxiDashPlanner::TryFindDashLeg(Soldier, Leg, Landing) && SeesThreatFrom(Soldier, Landing, Threat))
		{
			if (TryStartDashChain(Soldier) == false)
			{
				return EStateTreeRunStatus::Failed;
			}
			Data.Landing = Landing;
			BeginDashChainPose(Data.AIController, Soldier, Threat);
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
			SettleAtSpot(Data.AIController, Soldier, GetThreat(Data.AIController));
			return EStateTreeRunStatus::Succeeded;
		}
		const bool bStopped = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
		return (bStopped || Data.ElapsedTime > PopBackWalkTime) ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Running;
	}

	if (Data.ElapsedTime < Soldier->GetProfile()->DashTelegraphTime)
	{
		return EStateTreeRunStatus::Running;
	}

	Soldier->EndDashTelegraph();
	UOxiDashAbility* const Dash = GetReadyDash(Soldier);
	const bool bDashed = Dash != nullptr && Dash->TryDashToLocation(Data.Landing) == EOxiAbilityFailReason::Succeeded;
	return bDashed ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void FOxiPopOutTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController != nullptr && Data.AIController->GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		Data.AIController->StopMovement();
	}
	if (AOxiAICharacter* const Soldier = GetSoldier(Data.AIController))
	{
		Soldier->EndDashTelegraph();
	}
}

namespace
{
	// Picks the next open strafe point for Soldier and starts the walk there. Tries OutData.Side first, then the other side.
	// Returns true when the walk started.
	bool TryStartStrafeMove(FOxiStrafeTaskInstanceData& OutData, AOxiAICharacter* Soldier, const APawn* Threat,
		const UOxiEnemyProfile* Profile)
	{
		const UNavigationSystemV1* const NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Soldier->GetWorld());
		if (NavSys == nullptr)
		{
			return false;
		}

		const FVector Location = Soldier->GetActorLocation();
		const FVector ToThreat = (Threat->GetActorLocation() - Location) * FVector(1.0f, 1.0f, 0.0f);
		const FVector Forward = ToThreat.GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		const float RangeError = ToThreat.Size() - Profile->CoverSettings.PreferredRange;
		const FVector Radial = Forward * FMath::Clamp(RangeError, -StrafeRangeStep, StrafeRangeStep);
		if (FMath::FRand() < StrafeSwitchChance)
		{
			OutData.Side = -OutData.Side;
		}

		for (const float Sign : { OutData.Side, -OutData.Side })
		{
			FVector Target = Location + Right * Sign * FMath::FRandRange(StrafeStepMin, StrafeStepMax) + Radial;
			const FVector FromAnchor = (Target - OutData.Anchor) * FVector(1.0f, 1.0f, 0.0f);
			if (FromAnchor.Size() > Profile->OpenStrafeRadius)
			{
				Target = OutData.Anchor + FromAnchor.GetSafeNormal() * Profile->OpenStrafeRadius;
			}

			FNavLocation NavTarget;
			if (NavSys->ProjectPointToNavigation(Target, NavTarget, StrafeProjectExtent) == false)
			{
				continue;
			}
			if (OutData.AIController->MoveToLocation(NavTarget.Location, SpotArrivalDistance, bMoveStopsOnOverlap)
				!= EPathFollowingRequestResult::Failed)
			{
				OutData.Side = Sign;
				return true;
			}
		}
		return false;
	}
}

EStateTreeRunStatus FOxiStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime = 0.0f;
	Data.NextMoveTime = 0.0f;
	Data.NextShotTime = 0.0f;
	Data.Side = FMath::RandBool() ? 1.0f : -1.0f;
	Data.SavedMaxWalkSpeed = 0.0f;
	Data.bStarted = false;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	if (Soldier == nullptr || Soldier->GetProfile() == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	APawn* const Threat = GetThreat(Data.AIController);
	if (Threat == nullptr)
	{
		Soldier->SetSoldierAnimState(GetOpenPoseAnimState(EPose::Hide));
		return EStateTreeRunStatus::Running;
	}
	StartStrafe(Data, Soldier, Threat);
	return EStateTreeRunStatus::Running;
}

void FOxiStrafeTask::StartStrafe(FInstanceDataType& OutData, AOxiAICharacter* Soldier, APawn* Threat)
{
	OutData.bStarted = true;
	OutData.ElapsedTime = 0.0f;
	OutData.NextShotTime = Soldier->GetProfile()->BurstRaiseTime;
	OutData.Anchor = Soldier->GetActorLocation();
	OutData.SavedMaxWalkSpeed = Soldier->GetCharacterMovement()->MaxWalkSpeed;
	Soldier->GetCharacterMovement()->MaxWalkSpeed = Soldier->GetProfile()->StrafeMoveSpeed;
	OutData.AIController->SetFocus(Threat, EAIFocusPriority::Gameplay);
	Soldier->SetSoldierRunBlend(0.0f);
	const bool bHoldPosition = Soldier->GetProfile()->OpenStrafeRadius <= 0.0f;
	Soldier->SetSoldierAnimState(bHoldPosition ? GetOpenPoseAnimState(EPose::Fire) : EOxiSoldierAnimState::RunStraight);
}

EStateTreeRunStatus FOxiStrafeTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedTime += DeltaTime;

	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	APawn* const Threat = GetThreat(Data.AIController);
	const UOxiThreatComponent* const ThreatComp = GetControllerComponent<UOxiThreatComponent>(Data.AIController);
	AOxiWeapon* const Weapon = (Soldier != nullptr) ? Soldier->GetWeapon() : nullptr;
	const UOxiEnemyProfile* const Profile = (Soldier != nullptr) ? Soldier->GetProfile() : nullptr;
	if (ThreatComp == nullptr || Weapon == nullptr || Profile == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}
	if (Threat == nullptr)
	{
		return Data.bStarted ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
	}
	if (Data.bStarted == false)
	{
		StartStrafe(Data, Soldier, Threat);
	}

	if (Data.ElapsedTime >= Profile->OpenStrafeTime || Weapon->NeedsReload())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	const bool bHoldPosition = Profile->OpenStrafeRadius <= 0.0f;
	const bool bIdle = Data.AIController->GetMoveStatus() == EPathFollowingStatus::Idle;
	if (bHoldPosition == false && (bIdle || Data.ElapsedTime >= Data.NextMoveTime))
	{
		Data.NextMoveTime = Data.ElapsedTime + StrafePointTime;
		TryStartStrafeMove(Data, Soldier, Threat, Profile);
	}
	UpdateRunBlend(Soldier);

	if (Data.ElapsedTime >= Data.NextShotTime && ThreatComp->GetSnapshot().bHasLineOfSight)
	{
		Data.NextShotTime = Data.ElapsedTime + Profile->StrafeShotInterval;
		FireAtThreat(Weapon, ThreatComp, Profile, Threat);
	}
	return EStateTreeRunStatus::Running;
}

void FOxiStrafeTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	AOxiAICharacter* const Soldier = GetSoldier(Data.AIController);
	if (Soldier == nullptr)
	{
		return;
	}

	Data.AIController->StopMovement();
	if (Data.SavedMaxWalkSpeed > 0.0f)
	{
		Soldier->GetCharacterMovement()->MaxWalkSpeed = Data.SavedMaxWalkSpeed;
	}
	Soldier->SetSoldierRunBlend(0.0f);
}
