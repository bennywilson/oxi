// ELP 2026

#include "AI/OxiCoverComponent.h"
#include "AI/OxiCoverQuery.h"
#include "AI/OxiDashPlanner.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/OxiDamageComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "OxiAIManager.h"
#include "OxiCover.h"
#include "OxiDashAbility.h"
#include "Rendering/OxiOutlineSubsystem.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Yaw speed of the rusher's turn toward the player during the rush (degrees/s)
	constexpr float RushTurnRate = 720.0f;

	// Largest angle between the rusher's facing and the player at which the rush's first leg can start (degrees)
	constexpr float RushFacingTolerance = 10.0f;

	// Distance from the player at which the rush ends (cm)
	constexpr float RushStopDistance = 150.0f;

	// Time from the rusher's death to the retreat's dash telegraph (s)
	constexpr float RetreatStartDelay = 0.4f;

	// Least extra distance from the player that a retreat spot has over the retreating soldier (cm)
	constexpr float RetreatMinGain = 300.0f;

	// Farthest retreat spot from the retreating soldier (cm)
	constexpr float RetreatSearchDistance = 3500.0f;

	// Largest angle between a retreat spot's facing and the direction from the spot to the player (degrees)
	constexpr float RetreatMaxFacingAngle = 30.0f;

	// Heights above a retreat spot that world geometry must hide from the player's eyes (cm)
	constexpr float RetreatHiddenHeights[] = { 160.0f, 120.0f };

	// Profile the retreating soldier fights with from cover
	const TCHAR* const CoverProfilePath = TEXT("/Game/Oxi/Characters/HiddenHand/Soldier1/AI/DA_Soldier_Standard.DA_Soldier_Standard");

	// Closest a leg other than the rush's last leg lands to the player (cm)
	constexpr float LegMinThreatDistance = 200.0f;

	// Largest turn from a leg's zig-zag direction (degrees)
	constexpr float LegMaxTurn = 20.0f;

	// Largest turn from the path direction for a leg after both zig-zag sides fail (degrees)
	constexpr float FallbackLegMaxTurn = 60.0f;

	// Turns from a leg's direction to try, smallest first (degrees)
	constexpr float LegTurns[] = { 0.0f, 20.0f, -20.0f, 40.0f, -40.0f, 60.0f, -60.0f };

	// Fractions of a leg's length to try, longest first
	constexpr float LegScales[] = { 1.0f, 0.75f, 0.5f };

	// Shortest leg tried (cm). A chain this close to its goal has arrived.
	constexpr float MinLegLength = 150.0f;

	// Least a leg shortens the navigation path to the chain's goal (cm)
	constexpr float MinLegProgress = 150.0f;

	// Most legs in one chain
	constexpr int32 MaxChainLegs = 10;

	// Spacing of the points tested along a navigation path (cm)
	constexpr float PathSampleStep = 25.0f;

	// Farthest a soldier stands from the retreat spot and still counts as on it (cm)
	constexpr float SpotSettleDistance = 30.0f;

	// Distance of the focal point ahead of a soldier at a cover spot (cm)
	constexpr float SpotFacingDistance = 1000.0f;

	// Time from settling at the retreat spot to restarting the State Tree (s). Exceeds the cover component's first check delay.
	constexpr float CoverCheckWait = 0.4f;

	// Interval between script updates (s)
	constexpr float UpdateInterval = 1.0f / 60.0f;

	enum class EStep : uint8
	{
		WaitForSoldiers,
		WaitForAlert,
		TurnToPlayer,
		Rush,
		WaitForRusherDeath,
		WaitToRetreat,
		Retreat,
		WalkToSpot,
		WaitForCoverCheck,
	};

	enum class EChainResult : uint8
	{
		Running,
		Arrived,
		Stopped,
	};

	/** One soldier's run of alternating dash legs toward Goal. */
	struct FZigZag
	{
		/** Capsule center the chain heads for. */
		FVector Goal = FVector::ZeroVector;

		/** The chain arrives within this 2D distance of Goal (cm). */
		float StopDistance = 0.0f;

		/** 1 turns the next leg left of Goal, -1 right. */
		float Side = 1.0f;

		int32 LegsLeft = 0;

		/** World time of the next leg (s). */
		double NextLegTime = 0.0;

		/** Goal follows the player and every leg closes on the player. */
		bool bRush = false;
	};

	/** State of one oxi.video.redline run. */
	struct FVideoScript
	{
		TWeakObjectPtr<UWorld> World;
		FTimerHandle TimerHandle;
		bool bSwapRoles = false;
		EStep Step = EStep::WaitForSoldiers;

		/** World time the current step started (s). */
		double StepTime = 0.0;

		TWeakObjectPtr<AOxiAICharacter> Rusher;
		TWeakObjectPtr<AOxiAICharacter> Retreater;
		TWeakObjectPtr<UOxiCoverSpotComponent> RetreatSpot;

		/** Profile the retreater fights with once in cover. */
		TStrongObjectPtr<UOxiEnemyProfile> CoverProfile;
		FZigZag Chain;
	};

	TSharedPtr<FVideoScript> ActiveScript;

	bool IsAlive(const AOxiAICharacter* Soldier)
	{
		const UOxiDamageComponent* const DamageComp = (Soldier != nullptr) ? Soldier->FindComponentByClass<UOxiDamageComponent>() : nullptr;
		return DamageComp != nullptr && DamageComp->IsAlive();
	}

	AAIController* GetAIController(const AOxiAICharacter* Soldier)
	{
		return Cast<AAIController>(Soldier->GetController());
	}

	UStateTreeAIComponent* GetStateTree(const AOxiAICharacter* Soldier)
	{
		const AAIController* const AIController = GetAIController(Soldier);
		return (AIController != nullptr) ? AIController->FindComponentByClass<UStateTreeAIComponent>() : nullptr;
	}

	// Fills the rusher and the retreater with the two living State Tree soldiers nearest Player. Returns false with fewer than two.
	bool TryPickSoldiers(FVideoScript& Script, UWorld* World, const APawn* Player)
	{
		TArray<AOxiAICharacter*> Soldiers;
		for (TActorIterator<AOxiAICharacter> It(World); It; ++It)
		{
			if (It->GetProfile() != nullptr && IsAlive(*It) && GetStateTree(*It) != nullptr)
			{
				Soldiers.Add(*It);
			}
		}
		if (Soldiers.Num() < 2)
		{
			return false;
		}

		const FVector PlayerLocation = Player->GetActorLocation();
		Soldiers.Sort([&PlayerLocation](const AOxiAICharacter& A, const AOxiAICharacter& B)
		{
			return FVector::DistSquared2D(A.GetActorLocation(), PlayerLocation) < FVector::DistSquared2D(B.GetActorLocation(), PlayerLocation);
		});
		Script.Rusher = Soldiers[Script.bSwapRoles ? 1 : 0];
		Script.Retreater = Soldiers[Script.bSwapRoles ? 0 : 1];
		return true;
	}

	// Returns true once Soldier's threat component has noticed the threat.
	bool IsAlerted(const AOxiAICharacter* Soldier)
	{
		const AAIController* const AIController = GetAIController(Soldier);
		const UOxiThreatComponent* const ThreatComp = (AIController != nullptr) ? AIController->FindComponentByClass<UOxiThreatComponent>() : nullptr;
		return ThreatComp != nullptr && ThreatComp->IsAlerted();
	}

	// Stops Soldier's State Tree, starts the dash telegraph and holds the standing aim pose facing Player.
	void BeginChain(FZigZag& Chain, AOxiAICharacter* Soldier, APawn* Player, const double Now)
	{
		if (UStateTreeAIComponent* const StateTree = GetStateTree(Soldier))
		{
			StateTree->StopLogic(TEXT("oxi.video.redline"));
		}

		AAIController* const AIController = GetAIController(Soldier);
		AIController->StopMovement();
		AIController->SetFocus(Player, EAIFocusPriority::Gameplay);
		Soldier->SetSoldierAnimState(EOxiSoldierAnimState::HoldPositionStanding);
		Soldier->StartDashTelegraph();

		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		Chain.Side = FMath::RandBool() ? 1.0f : -1.0f;
		Chain.LegsLeft = MaxChainLegs;
		Chain.NextLegTime = Now + Profile->DashTelegraphTime;
	}

	// Turns Soldier's yaw toward Target by at most MaxStep (degrees). Returns true when Soldier then faces Target within RushFacingTolerance.
	bool TurnTowards(AOxiAICharacter* Soldier, const AActor* Target, const float MaxStep)
	{
		const float TargetYaw = (Target->GetActorLocation() - Soldier->GetActorLocation()).Rotation().Yaw;
		FRotator Rotation = Soldier->GetActorRotation();
		Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, TargetYaw, MaxStep);
		Soldier->SetActorRotation(Rotation);
		return FMath::Abs(FRotator::NormalizeAxis(TargetYaw - Rotation.Yaw)) <= RushFacingTolerance;
	}

	// Teleports Soldier's capsule center to Landing and smears its outline from where it stood. Skips dash charges and cooldowns.
	bool TryTeleport(AOxiAICharacter* Soldier, const UOxiDashAbility* Dash, const FVector& Landing)
	{
		const FVector Start = Soldier->GetActorLocation();
		constexpr bool bIsATest = false;
		constexpr bool bNoCheck = true;
		if (Soldier->TeleportTo(Landing, Soldier->GetActorRotation(), bIsATest, bNoCheck) == false)
		{
			return false;
		}
		UOxiOutlineLibrary::StartOutlineSmear(Soldier, Start, Dash->GetTeleportSmearDuration());
		return true;
	}

	// Returns Soldier's navigation path from From to Goal, or null without one.
	const UNavigationPath* FindPath(AOxiAICharacter* Soldier, const FVector& From, const FVector& Goal)
	{
		const UNavigationPath* const Path = UNavigationSystemV1::FindPathToLocationSynchronously(Soldier, From, Goal, Soldier);
		return (Path != nullptr && Path->IsValid() && Path->PathPoints.Num() >= 2) ? Path : nullptr;
	}

	// Returns the length of Soldier's navigation path from From to Goal (cm). Max float without a path.
	float GetPathLength(AOxiAICharacter* Soldier, const FVector& From, const FVector& Goal)
	{
		const UNavigationPath* const Path = FindPath(Soldier, From, Goal);
		return (Path != nullptr) ? static_cast<float>(Path->GetPathLength()) : TNumericLimits<float>::Max();
	}

	// Returns the farthest point along Soldier's navigation path to Goal that lies within Reach of Soldier in 2D (cm) and that a
	// navigation raycast from Soldier reaches. Points on the path's first segment count as reached. Returns Goal without a path.
	FVector GetFarthestClearPathPoint(AOxiAICharacter* Soldier, const FVector& Goal, const float Reach)
	{
		const UNavigationPath* const Path = FindPath(Soldier, Soldier->GetActorLocation(), Goal);
		if (Path == nullptr || Path->PathPoints.Num() < 2)
		{
			return Goal;
		}

		const FVector Start = Path->PathPoints[0];
		FVector Farthest = Start;
		for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
		{
			const FVector& From = Path->PathPoints[Index - 1];
			const FVector& To = Path->PathPoints[Index];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(From, To) / PathSampleStep));
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const FVector Sample = FMath::Lerp(From, To, static_cast<float>(Step) / Steps);
				if (FVector::Dist2D(Start, Sample) > Reach)
				{
					return Farthest;
				}
				FVector HitLocation;
				if (Index == 1
					|| UNavigationSystemV1::NavigationRaycast(Soldier->GetWorld(), Start, Sample, HitLocation, nullptr, Soldier->GetController()) == false)
				{
					Farthest = Sample;
				}
			}
		}
		return Farthest;
	}

	// Returns true when a dash leg from Landing, a capsule center, reaches Goal, a point at floor height.
	bool HasClearFinish(AOxiAICharacter* Soldier, const FVector& Landing, const FVector& Goal)
	{
		const FVector GoalCenter = Goal + FVector(0.0f, 0.0f, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		FVector FinishLanding;
		return UOxiDashPlanner::CheckDashLeg(Soldier, Landing, GoalCenter, nullptr, 0.0f, FinishLanding) == EOxiDashLegReject::None;
	}

	// Tries legs along Direction up to Length long (cm), turned by at most MaxTurn degrees, longest first and then smallest turn first.
	// Teleports Soldier to the first landing that passes CheckDashLeg against Player and shortens the navigation path to Goal by
	// MinLegProgress. With bNeedsClearFinish, a landing within dash range of Goal also needs HasClearFinish. Returns true when Soldier dashed.
	bool TryDashLeg(AOxiAICharacter* Soldier, const UOxiDashAbility* Dash, const APawn* Player, const FVector& Goal, const FVector& Direction,
		const float Length, const float MaxTurn, const float MinThreatDistance, const bool bNeedsClearFinish)
	{
		const FVector Start = Soldier->GetActorLocation();
		const FVector Forward = Direction.GetSafeNormal2D();
		const float StartPathLength = GetPathLength(Soldier, Start, Goal);
		for (const float Scale : LegScales)
		{
			const float LegLength = Length * Scale;
			if (LegLength < MinLegLength)
			{
				continue;
			}
			for (const float Turn : LegTurns)
			{
				if (FMath::Abs(Turn) > MaxTurn)
				{
					continue;
				}
				const FVector Target = Start + Forward.RotateAngleAxis(Turn, FVector::UpVector) * LegLength;
				FVector Landing;
				if (UOxiDashPlanner::CheckDashLeg(Soldier, Start, Target, Player, MinThreatDistance, Landing) != EOxiDashLegReject::None)
				{
					continue;
				}
				if (GetPathLength(Soldier, Landing, Goal) > StartPathLength - MinLegProgress)
				{
					continue;
				}
				if (bNeedsClearFinish && FVector::Dist2D(Landing, Goal) <= Dash->GetDashSettings().Distance
					&& HasClearFinish(Soldier, Landing, Goal) == false)
				{
					continue;
				}
				return TryTeleport(Soldier, Dash, Landing);
			}
		}
		return false;
	}

	// Dashes Soldier's next leg once its time comes. A leg within dash range of Goal first tries straight for it.
	// Other legs aim along the navigation path and alternate sides of it by the profile's RushLegAngle.
	// Outside a rush, legs first try for a landing with a clear dash to Goal.
	EChainResult TickChain(FZigZag& Chain, AOxiAICharacter* Soldier, const APawn* Player, const double Now)
	{
		if (Now < Chain.NextLegTime)
		{
			return EChainResult::Running;
		}

		const UOxiDashAbility* const Dash = Soldier->FindComponentByClass<UOxiDashAbility>();
		const UOxiEnemyProfile* const Profile = Soldier->GetProfile();
		if (Chain.bRush)
		{
			Chain.Goal = Player->GetActorLocation();
		}
		const FVector ToGoal = Chain.Goal - Soldier->GetActorLocation();
		const float Remaining = ToGoal.Size2D() - Chain.StopDistance;
		if (Remaining <= MinLegLength)
		{
			return EChainResult::Arrived;
		}
		if (Dash == nullptr || Chain.LegsLeft <= 0)
		{
			return EChainResult::Stopped;
		}

		const float DashDistance = Dash->GetDashSettings().Distance;
		Soldier->EndDashTelegraph();
		bool bDashed = false;
		if (Remaining <= DashDistance)
		{
			const float LastLegMinThreatDistance = Chain.bRush ? 0.0f : LegMinThreatDistance;
			bDashed = TryDashLeg(Soldier, Dash, Player, Chain.Goal, ToGoal, Remaining, LegMaxTurn, LastLegMinThreatDistance, Chain.bRush == false);
		}

		const FVector PathDirection = GetFarthestClearPathPoint(Soldier, Chain.Goal, DashDistance) - Soldier->GetActorLocation();
		const float Length = FMath::Min(PathDirection.Size2D(), DashDistance);
		for (const bool bNeedsClearFinish : { Chain.bRush == false, false })
		{
			for (int32 Attempt = 0; Attempt < 2 && bDashed == false; ++Attempt)
			{
				const FVector Direction = PathDirection.RotateAngleAxis(Chain.Side * Profile->RushLegAngle, FVector::UpVector);
				bDashed = TryDashLeg(Soldier, Dash, Player, Chain.Goal, Direction, Length, LegMaxTurn, LegMinThreatDistance, bNeedsClearFinish);
				Chain.Side = -Chain.Side;
			}
			if (bDashed == false)
			{
				bDashed = TryDashLeg(Soldier, Dash, Player, Chain.Goal, PathDirection, Length, FallbackLegMaxTurn, LegMinThreatDistance,
					bNeedsClearFinish);
			}
		}

		Chain.LegsLeft--;
		Chain.NextLegTime = Now + Profile->DashLegGap;
		if (bDashed == false)
		{
			return EChainResult::Stopped;
		}
		return (FVector::Dist2D(Chain.Goal, Soldier->GetActorLocation()) - Chain.StopDistance <= MinLegLength)
			? EChainResult::Arrived : EChainResult::Running;
	}

	// Returns true when world geometry blocks the view from Player's eyes to every RetreatHiddenHeights point above Spot.
	// Characters and bodies don't block the view.
	bool IsHiddenByWorld(const APawn* Player, const UOxiCoverSpotComponent* Spot)
	{
		FVector EyeLocation;
		FRotator EyeRotation;
		Player->GetActorEyesViewPoint(EyeLocation, EyeRotation);

		FCollisionObjectQueryParams ObjectParams;
		ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiVideoRetreat), false, Player);
		TArray<AActor*> AttachedActors;
		Player->GetAttachedActors(AttachedActors, true, true);
		Params.AddIgnoredActors(AttachedActors);
		for (const float Height : RetreatHiddenHeights)
		{
			const FVector Point = Spot->GetComponentLocation() + FVector(0.0f, 0.0f, Height);
			if (Spot->GetWorld()->LineTraceTestByObjectType(EyeLocation, Point, ObjectParams, Params) == false)
			{
				return false;
			}
		}
		return true;
	}

	// Returns the best spot by Profile's cover scoring at full-height cover that hides the retreater from Player, also by IsHiddenByWorld,
	// faces Player within RetreatMaxFacingAngle and lies at least RetreatMinGain farther from Player than the retreater.
	// Null when none qualifies.
	UOxiCoverSpotComponent* FindRetreatSpot(AOxiAICharacter* Retreater, APawn* Player, const UOxiEnemyProfile& Profile, AOxiCover*& OutCover)
	{
		UOxiAIManager* const AIManager = GetOxiAIManager(Retreater);
		if (AIManager == nullptr)
		{
			return nullptr;
		}

		FOxiCoverQuery Query;
		Query.Querier = Retreater;
		Query.Threat = Player;
		Query.Settings = Profile.CoverSettings;
		Query.Settings.SearchDistance = RetreatSearchDistance;
		TArray<FOxiCoverSpotScore> Scores;
		AIManager->FindCoverSpot(Query, Scores);

		const FVector PlayerLocation = Player->GetActorLocation();
		const float MinPlayerDistance = FVector::Dist2D(Retreater->GetActorLocation(), PlayerLocation) + RetreatMinGain;
		const float MinFacingDot = FMath::Cos(FMath::DegreesToRadians(RetreatMaxFacingAngle));
		const FOxiCoverSpotScore* Best = nullptr;
		for (const FOxiCoverSpotScore& Score : Scores)
		{
			if (Score.Reject != EOxiCoverReject::None || (Best != nullptr && Score.Score <= Best->Score) || Score.Cover->IsCrouchCover())
			{
				continue;
			}
			const FVector SpotLocation = Score.Spot->GetComponentLocation();
			const float FacingDot = Score.Spot->GetForwardVector().GetSafeNormal2D() | (PlayerLocation - SpotLocation).GetSafeNormal2D();
			if (FVector::Dist2D(SpotLocation, PlayerLocation) >= MinPlayerDistance && FacingDot >= MinFacingDot
				&& IsHiddenByWorld(Player, Score.Spot))
			{
				Best = &Score;
			}
		}
		if (Best == nullptr)
		{
			return nullptr;
		}
		OutCover = Best->Cover;
		return Best->Spot;
	}

	// Gives Soldier CoverProfile and restarts the State Tree, which fights from the held spot.
	void StartCoverFight(AOxiAICharacter* Soldier, UOxiEnemyProfile* CoverProfile)
	{
		Soldier->SetProfile(CoverProfile);
		GetStateTree(Soldier)->StartLogic();
	}

	// Faces the held spot's cover and sets the cover hide pose.
	void HideAtSpot(AOxiAICharacter* Soldier, const UOxiCoverSpotComponent* Spot)
	{
		AAIController* const AIController = GetAIController(Soldier);
		AIController->StopMovement();
		AIController->SetFocalPoint(Soldier->GetActorLocation() + Spot->GetForwardVector() * SpotFacingDistance, EAIFocusPriority::Gameplay);
		const AOxiCover* const Cover = Soldier->GetCurrentCover();
		const bool bCrouch = Cover != nullptr && Cover->IsCrouchCover();
		Soldier->SetSoldierAnimState(bCrouch ? EOxiSoldierAnimState::TakeCoverCrouching : EOxiSoldierAnimState::TakeCoverStanding);
	}

	void SetStep(FVideoScript& Script, const EStep Step, const double Now)
	{
		Script.Step = Step;
		Script.StepTime = Now;
	}

	void StopScript(FVideoScript& Script)
	{
		if (UWorld* const World = Script.World.Get())
		{
			World->GetTimerManager().ClearTimer(Script.TimerHandle);
		}
	}

	void StartRetreat(FVideoScript& Script, AOxiAICharacter* Retreater, APawn* Player, const double Now)
	{
		UOxiEnemyProfile* const CoverProfile = LoadObject<UOxiEnemyProfile>(nullptr, CoverProfilePath);
		AAIController* const AIController = GetAIController(Retreater);
		UOxiCoverComponent* const CoverComp = AIController->FindComponentByClass<UOxiCoverComponent>();
		const UOxiThreatComponent* const ThreatComp = AIController->FindComponentByClass<UOxiThreatComponent>();
		AOxiCover* Cover = nullptr;
		UOxiCoverSpotComponent* const Spot = (CoverProfile != nullptr) ? FindRetreatSpot(Retreater, Player, *CoverProfile, Cover) : nullptr;
		if (CoverComp == nullptr || ThreatComp == nullptr || Spot == nullptr || Retreater->TryAcquireCoverSpot(Cover, Spot) == false)
		{
			UE_LOG(LogOxiAI, Warning, TEXT("oxi.video.redline: no cover spot behind %s, so it holds its ground."), *Retreater->GetName());
			StopScript(Script);
			return;
		}

		Script.CoverProfile.Reset(CoverProfile);
		Script.RetreatSpot = Spot;
		Script.Chain.Goal = Spot->GetComponentLocation();
		Script.Chain.StopDistance = 0.0f;
		Script.Chain.bRush = false;
		BeginChain(Script.Chain, Retreater, Player, Now);
		SetStep(Script, EStep::Retreat, Now);
	}

	// Holds the hide pose at Spot and starts the retreater's cover checks, which the State Tree reads once it restarts.
	void SettleAtRetreatSpot(FVideoScript& Script, AOxiAICharacter* Retreater, const UOxiCoverSpotComponent* Spot, const double Now)
	{
		HideAtSpot(Retreater, Spot);
		const AAIController* const AIController = GetAIController(Retreater);
		UOxiCoverComponent* const CoverComp = AIController->FindComponentByClass<UOxiCoverComponent>();
		const UOxiThreatComponent* const ThreatComp = AIController->FindComponentByClass<UOxiThreatComponent>();
		CoverComp->StartChecks(Retreater, Script.CoverProfile.Get(), ThreatComp);
		SetStep(Script, EStep::WaitForCoverCheck, Now);
	}

	void UpdateScript(FVideoScript& Script)
	{
		UWorld* const World = Script.World.Get();
		APawn* const Player = UGameplayStatics::GetPlayerPawn(World, 0);
		if (World == nullptr || Player == nullptr)
		{
			return;
		}

		const double Now = World->GetTimeSeconds();
		AOxiAICharacter* const Rusher = Script.Rusher.Get();
		AOxiAICharacter* const Retreater = Script.Retreater.Get();
		const bool bRusherDown = Script.Step != EStep::WaitForSoldiers && IsAlive(Rusher) == false;
		if (bRusherDown && Script.Step < EStep::WaitToRetreat)
		{
			if (Rusher != nullptr)
			{
				Rusher->EndDashTelegraph();
			}
			// AOxiAIController::OnPawnDeath doesn't run for spawned soldiers, so the State Tree would keep firing.
			if (UStateTreeAIComponent* const StateTree = (Rusher != nullptr) ? GetStateTree(Rusher) : nullptr)
			{
				StateTree->StopLogic(TEXT("oxi.video.redline"));
			}
			SetStep(Script, EStep::WaitToRetreat, Now);
		}
		if (Script.Step >= EStep::WaitToRetreat && IsAlive(Retreater) == false)
		{
			StopScript(Script);
			return;
		}

		switch (Script.Step)
		{
		case EStep::WaitForSoldiers:
			if (TryPickSoldiers(Script, World, Player))
			{
				SetStep(Script, EStep::WaitForAlert, Now);
			}
			break;

		case EStep::WaitForAlert:
			// The State Tree stops before it reacts to the alert, so the rusher never fires before the rush.
			if (IsAlerted(Rusher))
			{
				Script.Chain.StopDistance = RushStopDistance;
				Script.Chain.bRush = true;
				BeginChain(Script.Chain, Rusher, Player, Now);
				SetStep(Script, EStep::TurnToPlayer, Now);
			}
			break;

		case EStep::TurnToPlayer:
			if (TurnTowards(Rusher, Player, RushTurnRate * UpdateInterval))
			{
				SetStep(Script, EStep::Rush, Now);
			}
			break;

		case EStep::Rush:
			TurnTowards(Rusher, Player, RushTurnRate * UpdateInterval);
			if (TickChain(Script.Chain, Rusher, Player, Now) != EChainResult::Running)
			{
				Rusher->EndDashTelegraph();
				GetStateTree(Rusher)->StartLogic();
				SetStep(Script, EStep::WaitForRusherDeath, Now);
			}
			break;

		case EStep::WaitForRusherDeath:
			break;

		case EStep::WaitToRetreat:
			if (Now - Script.StepTime >= RetreatStartDelay)
			{
				StartRetreat(Script, Retreater, Player, Now);
			}
			break;

		case EStep::Retreat:
		{
			const UOxiCoverSpotComponent* const Spot = Script.RetreatSpot.Get();
			const EChainResult Result = TickChain(Script.Chain, Retreater, Player, Now);
			if (Spot == nullptr || Result == EChainResult::Running)
			{
				break;
			}
			Retreater->EndDashTelegraph();
			if (FVector::Dist2D(Retreater->GetActorLocation(), Spot->GetComponentLocation()) <= SpotSettleDistance)
			{
				SettleAtRetreatSpot(Script, Retreater, Spot, Now);
				break;
			}
			GetAIController(Retreater)->MoveToLocation(Spot->GetComponentLocation(), 10.0f, false);
			Retreater->SetSoldierAnimState(EOxiSoldierAnimState::RunStraight);
			SetStep(Script, EStep::WalkToSpot, Now);
			break;
		}

		case EStep::WalkToSpot:
		{
			const UOxiCoverSpotComponent* const Spot = Script.RetreatSpot.Get();
			const bool bMoveEnded = GetAIController(Retreater)->GetMoveStatus() == EPathFollowingStatus::Idle;
			if (Spot != nullptr && bMoveEnded)
			{
				SettleAtRetreatSpot(Script, Retreater, Spot, Now);
			}
			break;
		}

		case EStep::WaitForCoverCheck:
			if (Now - Script.StepTime >= CoverCheckWait)
			{
				StartCoverFight(Retreater, Script.CoverProfile.Get());
				StopScript(Script);
			}
			break;
		}
	}

	void StartVideoScript(const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr)
		{
			return;
		}
		if (ActiveScript.IsValid())
		{
			StopScript(*ActiveScript);
		}

		ActiveScript = MakeShared<FVideoScript>();
		ActiveScript->World = World;
		ActiveScript->bSwapRoles = Args.Contains(TEXT("swap"));
		TWeakPtr<FVideoScript> WeakScript = ActiveScript;
		World->GetTimerManager().SetTimer(ActiveScript->TimerHandle, FTimerDelegate::CreateLambda([WeakScript]()
		{
			if (const TSharedPtr<FVideoScript> Script = WeakScript.Pin())
			{
				UpdateScript(*Script);
			}
		}), UpdateInterval, true);
	}

	FAutoConsoleCommandWithWorldAndArgs VideoRedLineCommand(
		TEXT("oxi.video.redline"),
		TEXT("Scripts the two soldiers nearest the player for a video, once at least two have spawned. Once alerted, the nearer one turns ")
		TEXT("to the player and zig-zag dashes into the player's face without firing, then fights. After it dies, the other zig-zag ")
		TEXT("dashes back to cover and fights from it. Pass swap to trade roles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartVideoScript),
		ECVF_Cheat);
}
