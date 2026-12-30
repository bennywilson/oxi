// ELP 2022

#include "OxiAIManager.h"
#include "AI/OxiAIController.h"
#include "AI/OxiAITrace.h"
#include "AI/OxiCoverQuery.h"
#include "AI/OxiDashPlanner.h"
#include "AI/OxiEnemyProfile.h"
#include "Animation/AnimInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Components/OxiHumanDamageComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "OxiSquad.h"
#include "OxiWeapon.h"
#include "Rendering/OxiOutlineSubsystem.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"
#include "VisualLogger/VisualLogger.h"

DEFINE_LOG_CATEGORY(LogOxiAI);

// Variable names in the soldier AnimBP
static const TCHAR* const SoldierAnimStateVariable = TEXT("AnimState");
static const TCHAR* const SoldierRunBlendVariable = TEXT("RunBlend");

/** Toggles onscreen AI debugging information */
TAutoConsoleVariable<int32> CVarCoverDebug(
	TEXT("oxi.coverdebug"),

	-1,
	TEXT("Show debug cover info. 0 Shows all.  Otherwise the # indicates a specific cover to display"),
	ECVF_Cheat
);

TAutoConsoleVariable<int32> CVarCoverSpotDebug(
	TEXT("oxi.coverspotdebug"),
	-1,
	TEXT("Show debug cover spot info. 0 Shows all.  Otherwise the # indicates a specific cover spor to display"),
	ECVF_Cheat
);

TAutoConsoleVariable<int32> CVarMaxShooters(
	TEXT("oxi.ai.maxshooters"),
	2,
	TEXT("Most enemies that fire bursts at once. Reactions and shots on the move ignore the limit."),
	ECVF_Cheat
);

TAutoConsoleVariable<float> CVarDashGap(
	TEXT("oxi.ai.dashgap"),
	1.5f,
	TEXT("Shortest time between two enemy dash chains level-wide (s)."));

TAutoConsoleVariable<int32> CVarEnableAI(
	TEXT("oxi.enableai"),
	1,
	TEXT("AI will stop spawning if this flag is enabled"),
	ECVF_Cheat
);

/**
 *
 */
UOxiAIManager* GetOxiAIManager(UObject* const WorldContextObject)
{
	UGameInstance* const GameInst = UGameplayStatics::GetGameInstance(WorldContextObject);
	check(GameInst);

	return GameInst->GetSubsystem<UOxiAIManager>();
}

namespace
{
	// Heights of a hiding user's head and chest above the spot (cm).
	constexpr float CrouchHeadHeight = 90.0f;
	constexpr float CrouchChestHeight = 60.0f;
	constexpr float StandHeadHeight = 160.0f;
	constexpr float StandChestHeight = 120.0f;

	// Horizontal distance from a hiding user's center to each shoulder (cm).
	constexpr float ShoulderHalfWidth = 30.0f;

	// Most navigation path queries one cover search runs.
	constexpr int32 MaxPathQueries = 8;

	// Distance between the points along a path that a cover search traces against the threat's view (cm).
	constexpr float PathSampleSpacing = 100.0f;

	// Length at the start of a path that a cover search doesn't trace (cm).
	constexpr float PathStartSkip = 200.0f;

	// Retreat cone for the straight-back penalty (degrees). The penalty is full for a spot directly away from the threat and 0 at this angle.
	constexpr float StraightBackAngle = 45.0f;

	// Which spots FindBestScore considers.
	enum class EPathFilter : uint8
	{
		AnyPath,
		CheckedPath,
	};

	// Values a cover search computes once and reads for every spot.
	struct FCoverSearchContext
	{
		const FOxiCoverQuery& Query;
		const UWorld* World;
		FVector QuerierLocation;
		FVector ThreatLocation;
		FVector ThreatEyes;
		const UOxiCoverSpotComponent* CurrentSpot;
		TArray<FVector, TInlineAllocator<16>> HeldSpotLocations;
	};

	// Returns the search context for Query over Covers. Query must have a querier and a threat.
	FCoverSearchContext MakeSearchContext(const FOxiCoverQuery& Query, const UWorld* World, const TArray<AOxiCover*>& Covers)
	{
		FVector ThreatEyes;
		FRotator ThreatView;
		Query.Threat->GetActorEyesViewPoint(ThreatEyes, ThreatView);

		FCoverSearchContext Context{ Query, World, Query.Querier->GetActorLocation(), Query.Threat->GetActorLocation(), ThreatEyes,
			Query.Querier->GetCurrentCoverSpot() };
		for (const AOxiCover* const Cover : Covers)
		{
			for (const UOxiCoverSpotComponent* const Spot : Cover->GetCoverSpots())
			{
				const AOxiCharacter* const Occupant = Spot->GetOccupant();
				if (Occupant != nullptr && Occupant != Query.Querier.Get())
				{
					Context.HeldSpotLocations.Add(Spot->GetComponentLocation());
				}
			}
		}
		return Context;
	}

	// Returns the first gate Spot fails, or None. Runs the visibility traces last. Cover and Spot must not be null.
	EOxiCoverReject GetCoverSpotReject(const FCoverSearchContext& Context, const AOxiCover* Cover, const UOxiCoverSpotComponent* Spot)
	{
		const FOxiCoverSettings& Settings = Context.Query.Settings;
		const AOxiCharacter* const Occupant = Spot->GetOccupant();
		if (Occupant != nullptr && Occupant != Context.Query.Querier.Get())
		{
			return EOxiCoverReject::Taken;
		}

		if (Cover->GetCoverProtectionLevel() == EOxiCoverProtectionLevel::Broken)
		{
			return EOxiCoverReject::Broken;
		}

		const FVector SpotLocation = Spot->GetComponentLocation();
		if (FVector::Dist(SpotLocation, Context.QuerierLocation) > Settings.SearchDistance)
		{
			return EOxiCoverReject::TooFar;
		}

		// Spots past the threat as seen from the querier, or within MinThreatDistance of the threat, are on the wrong side.
		const FVector ThreatToSpot = SpotLocation - Context.ThreatLocation;
		const FVector ThreatToQuerier = Context.QuerierLocation - Context.ThreatLocation;
		if (FVector2D::DotProduct(FVector2D(ThreatToSpot), FVector2D(ThreatToQuerier)) <= 0.0f
			|| ThreatToSpot.Size() < Settings.MinThreatDistance)
		{
			return EOxiCoverReject::WrongSide;
		}

		const bool bCrouchCover = Cover->IsCrouchCover();
		const FVector Head = SpotLocation + FVector(0.0f, 0.0f, bCrouchCover ? CrouchHeadHeight : StandHeadHeight);
		const FVector Chest = SpotLocation + FVector(0.0f, 0.0f, bCrouchCover ? CrouchChestHeight : StandChestHeight);
		const FVector Shoulder = FVector(-ThreatToSpot.Y, ThreatToSpot.X, 0.0f).GetSafeNormal() * ShoulderHalfWidth;
		const AActor* const Threat = Context.Query.Threat;
		const AActor* const Querier = Context.Query.Querier;
		for (const FVector& Point : { Head, Chest, Chest + Shoulder, Chest - Shoulder })
		{
			if (OxiAITrace::IsTraceClear(Context.World, Context.ThreatEyes, Point, Threat, Querier))
			{
				return EOxiCoverReject::Visible;
			}
		}

		return EOxiCoverReject::None;
	}

	// Returns the weighted sum of Score's terms less Query's straight-back penalty.
	float GetWeightedScore(const FOxiCoverQuery& Query, const FOxiCoverSpotScore& Score)
	{
		const FOxiCoverSettings& Settings = Query.Settings;
		return Settings.ClosenessWeight * Score.Closeness + Settings.RangeFitWeight * Score.RangeFit + Settings.HiddenPathWeight * Score.HiddenPath
			+ Settings.SpacingWeight * Score.Spacing + Settings.AreaWeight * Score.Area
			+ Settings.StickinessWeight * Score.Stickiness + Settings.PeekWeight * Score.Peek
			- Query.StraightBackPenalty * Score.StraightBack;
	}

	// Fills the terms and score of a spot that passed every gate. Rates distance by the 2D straight line, which never exceeds the
	// navigation path length, and leaves HiddenPath at 1.
	void ScoreCoverSpot(const FCoverSearchContext& Context, FOxiCoverSpotScore& OutScore)
	{
		const FOxiCoverQuery& Query = Context.Query;
		const FOxiCoverSettings& Settings = Query.Settings;
		const FVector SpotLocation = OutScore.Spot->GetComponentLocation();
		const float SearchDistance = FMath::Max(Settings.SearchDistance, 1.0f);
		const float PreferredRange = FMath::Max(Settings.PreferredRange, 1.0f);
		const float SpacingDistance = FMath::Max(Settings.SpacingDistance, 1.0f);

		OutScore.PathLength = FVector::Dist2D(Context.QuerierLocation, SpotLocation);
		OutScore.Closeness = 1.0f - FMath::Clamp(OutScore.PathLength / SearchDistance, 0.0f, 1.0f);

		const float RangeError = FMath::Abs(FVector::Dist(Context.ThreatLocation, SpotLocation) - PreferredRange);
		OutScore.RangeFit = 1.0f - FMath::Clamp(RangeError / PreferredRange, 0.0f, 1.0f);

		OutScore.HiddenPath = 1.0f;

		float NearestHeldDistance = SpacingDistance;
		for (const FVector& HeldLocation : Context.HeldSpotLocations)
		{
			NearestHeldDistance = FMath::Min(NearestHeldDistance, FVector::Dist(HeldLocation, SpotLocation));
		}
		OutScore.Spacing = NearestHeldDistance / SpacingDistance;

		OutScore.Area = 1.0f;
		if (Query.AreaRadius > 0.0f)
		{
			const float AreaOverrun = FVector::Dist(Query.AreaCenter, SpotLocation) - Query.AreaRadius;
			OutScore.Area = 1.0f - FMath::Clamp(AreaOverrun / Query.AreaRadius, 0.0f, 1.0f);
		}

		OutScore.Stickiness = (OutScore.Spot.Get() == Context.CurrentSpot) ? 1.0f : 0.0f;
		OutScore.Peek = OutScore.Spot->GetPeekVisibilityToTarget();

		const FVector AwayFromThreat = (Context.QuerierLocation - Context.ThreatLocation).GetSafeNormal2D();
		const float AwayDot = (SpotLocation - Context.QuerierLocation).GetSafeNormal2D() | AwayFromThreat;
		const float StraightBackCos = FMath::Cos(FMath::DegreesToRadians(StraightBackAngle));
		OutScore.StraightBack = FMath::Clamp((AwayDot - StraightBackCos) / (1.0f - StraightBackCos), 0.0f, 1.0f);

		OutScore.Score = GetWeightedScore(Query, OutScore);
	}

	// Returns the index of the highest-scoring spot that passed every gate and Filter, or INDEX_NONE.
	int32 FindBestScore(const TArray<FOxiCoverSpotScore>& Scores, const EPathFilter Filter)
	{
		int32 BestIndex = INDEX_NONE;
		for (int32 Index = 0; Index < Scores.Num(); Index++)
		{
			const FOxiCoverSpotScore& Score = Scores[Index];
			if (Score.Reject != EOxiCoverReject::None || (Filter == EPathFilter::CheckedPath && Score.bPathChecked == false))
			{
				continue;
			}

			if (BestIndex == INDEX_NONE || Score.Score > Scores[BestIndex].Score)
			{
				BestIndex = Index;
			}
		}
		return BestIndex;
	}

	// Returns the share of points along PathPoints that the threat can't see at a standing chest height (0 to 1).
	// Samples every PathSampleSpacing from PathStartSkip to the path's end. A path with no samples counts as hidden.
	float GetPathHiddenShare(const FCoverSearchContext& Context, const TArray<FNavPathPoint>& PathPoints)
	{
		const AActor* const Threat = Context.Query.Threat;
		const AActor* const Querier = Context.Query.Querier;
		const FVector ChestOffset(0.0f, 0.0f, StandChestHeight);
		int32 NumSamples = 0;
		int32 NumHidden = 0;
		float DistanceToNextSample = PathStartSkip;
		for (int32 Index = 1; Index < PathPoints.Num(); Index++)
		{
			const FVector Start = PathPoints[Index - 1].Location;
			const FVector End = PathPoints[Index].Location;
			const float SegmentLength = FVector::Dist(Start, End);
			float DistanceAlongSegment = DistanceToNextSample;
			for (; DistanceAlongSegment < SegmentLength; DistanceAlongSegment += PathSampleSpacing)
			{
				const FVector Sample = FMath::Lerp(Start, End, DistanceAlongSegment / SegmentLength) + ChestOffset;
				NumSamples++;
				if (OxiAITrace::IsTraceClear(Context.World, Context.ThreatEyes, Sample, Threat, Querier) == false)
				{
					NumHidden++;
				}
			}
			DistanceToNextSample = DistanceAlongSegment - SegmentLength;
		}
		return (NumSamples > 0) ? static_cast<float>(NumHidden) / NumSamples : 1.0f;
	}

	// Finds the navigation path to OutScore's spot and re-scores it with the path's length and hidden share.
	// Rejects the spot as Unreachable when no full path exists. NavSys and NavData must not be null.
	void CheckPath(const FCoverSearchContext& Context, UNavigationSystemV1* NavSys, const ANavigationData* NavData,
		FOxiCoverSpotScore& OutScore)
	{
		const FPathFindingQuery PathQuery(Context.Query.Querier.Get(), *NavData, Context.QuerierLocation, OutScore.Spot->GetComponentLocation());
		const FPathFindingResult Result = NavSys->FindPathSync(PathQuery);
		if (Result.IsSuccessful() == false || Result.IsPartial())
		{
			OutScore.Reject = EOxiCoverReject::Unreachable;
			OutScore.Score = 0.0f;
			return;
		}

		const FOxiCoverSettings& Settings = Context.Query.Settings;
		OutScore.bPathChecked = true;
		OutScore.PathLength = Result.Path->GetLength();
		OutScore.Closeness = 1.0f - FMath::Clamp(OutScore.PathLength / FMath::Max(Settings.SearchDistance, 1.0f), 0.0f, 1.0f);
		OutScore.HiddenPath = GetPathHiddenShare(Context, Result.Path->GetPathPoints());
		OutScore.bPathExposed = OutScore.HiddenPath < 1.0f;
		OutScore.Score = GetWeightedScore(Context.Query, OutScore);
	}

	// Finds the best spot whose path still holds up once checked. Scores start from cheap estimates with no path checked.
	// 1. Takes the best spot that passed every gate, checked or not.
	// 2. Returns it if its path is checked. Checking only lowers a score, so no unchecked spot can beat it.
	// 3. Otherwise checks its path, which lowers its score or rejects it as Unreachable, and repeats from 1.
	// After MaxPathQueries checks, returns the best spot with a checked path, or INDEX_NONE. NavSys and NavData must not be null.
	int32 CheckBestPaths(const FCoverSearchContext& Context, UNavigationSystemV1* NavSys, const ANavigationData* NavData,
		TArray<FOxiCoverSpotScore>& OutScores)
	{
		for (int32 NumQueries = 0; NumQueries < MaxPathQueries; NumQueries++)
		{
			const int32 BestIndex = FindBestScore(OutScores, EPathFilter::AnyPath);
			if (BestIndex == INDEX_NONE || OutScores[BestIndex].bPathChecked)
			{
				return BestIndex;
			}

			CheckPath(Context, NavSys, NavData, OutScores[BestIndex]);
		}
		return FindBestScore(OutScores, EPathFilter::CheckedPath);
	}
}

/**
 *
 */
int32 UOxiAIManager::FindCoverSpot(const FOxiCoverQuery& Query, TArray<FOxiCoverSpotScore>& OutScores) const
{
	OutScores.Reset();

	UWorld* const World = GetWorld();
	UNavigationSystemV1* const NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (Query.Querier == nullptr || Query.Threat == nullptr || NavSys == nullptr)
	{
		return INDEX_NONE;
	}

	const ANavigationData* const NavData = NavSys->GetNavDataForProps(Query.Querier->GetNavAgentPropertiesRef(), Query.Querier->GetActorLocation());
	if (NavData == nullptr)
	{
		return INDEX_NONE;
	}

	const FCoverSearchContext Context = MakeSearchContext(Query, World, CoverList);
	for (AOxiCover* const Cover : CoverList)
	{
		for (UOxiCoverSpotComponent* const Spot : Cover->GetCoverSpots())
		{
			FOxiCoverSpotScore& Score = OutScores.AddDefaulted_GetRef();
			Score.Spot = Spot;
			Score.Cover = Cover;
			Score.Reject = GetCoverSpotReject(Context, Cover, Spot);
			if (Score.Reject == EOxiCoverReject::None)
			{
				ScoreCoverSpot(Context, Score);
			}
		}
	}

	return CheckBestPaths(Context, NavSys, NavData, OutScores);
}

/**
 *
 */
bool UOxiAIManager::TryTakeShootToken(const AActor* Shooter)
{
	if (Shooter == nullptr)
	{
		return false;
	}

	// Drops holders that are destroyed or have no controller.
	ShootTokenHolders.RemoveAll([](const TWeakObjectPtr<const AActor>& Holder)
	{
		const APawn* const Pawn = Cast<APawn>(Holder.Get());
		return Pawn == nullptr || Pawn->GetController() == nullptr;
	});
	if (ShootTokenHolders.Contains(Shooter))
	{
		return true;
	}
	if (ShootTokenHolders.Num() >= CVarMaxShooters.GetValueOnGameThread())
	{
		return false;
	}
	ShootTokenHolders.Add(Shooter);
	UE_VLOG_UELOG(Shooter, LogOxiAI, Verbose, TEXT("%s takes a shoot token"), *Shooter->GetName());
	return true;
}

bool UOxiAIManager::TryStartDashChain(const AActor* Dasher)
{
	if (Dasher == nullptr)
	{
		return false;
	}

	const double Now = Dasher->GetWorld()->GetTimeSeconds();
	if (Now < NextDashChainTime)
	{
		return false;
	}
	NextDashChainTime = Now + CVarDashGap.GetValueOnGameThread();
	UE_VLOG_UELOG(Dasher, LogOxiAI, Verbose, TEXT("%s takes the dash token"), *Dasher->GetName());
	return true;
}

void UOxiAIManager::ReleaseShootToken(const AActor* Shooter)
{
	if (Shooter != nullptr)
	{
		ShootTokenHolders.Remove(Shooter);
	}
}

bool UOxiAIManager::CanPush(const AActor* InPusher) const
{
	if (InPusher == nullptr)
	{
		return false;
	}

	const APawn* const CurrentPusher = Cast<APawn>(Pusher.Get());
	const bool bOtherPushing = CurrentPusher != nullptr && CurrentPusher != InPusher && CurrentPusher->GetController() != nullptr;
	const double* const NextTime = NextPushTimes.Find(InPusher);
	return bOtherPushing == false && (NextTime == nullptr || InPusher->GetWorld()->GetTimeSeconds() >= *NextTime);
}

bool UOxiAIManager::TryStartPush(const AActor* InPusher, const float Weight, const float Cooldown, const float RetryTime)
{
	if (CanPush(InPusher) == false)
	{
		return false;
	}

	// Enemies that were destroyed drop their cooldown.
	for (auto It = NextPushTimes.CreateIterator(); It; ++It)
	{
		if (It->Key.IsValid() == false)
		{
			It.RemoveCurrent();
		}
	}

	const double Now = InPusher->GetWorld()->GetTimeSeconds();
	if (FMath::FRand() >= Weight)
	{
		NextPushTimes.Add(InPusher, Now + RetryTime);
		return false;
	}

	Pusher = InPusher;
	NextPushTimes.Add(InPusher, Now + Cooldown);
	UE_VLOG_UELOG(InPusher, LogOxiAI, Verbose, TEXT("%s takes the push token"), *InPusher->GetName());
	return true;
}

void UOxiAIManager::EndPush(const AActor* InPusher)
{
	if (InPusher != nullptr && Pusher.Get() == InPusher)
	{
		Pusher = nullptr;
	}
}

FOxiCoverSpotScore UOxiAIManager::RateCoverSpot(const FOxiCoverQuery& Query, AOxiCover* Cover, UOxiCoverSpotComponent* Spot) const
{
	const UWorld* const World = GetWorld();
	check(Query.Querier != nullptr && Query.Threat != nullptr && World != nullptr);

	FOxiCoverSpotScore Score;
	if (Cover == nullptr || Spot == nullptr)
	{
		return Score;
	}

	const FCoverSearchContext Context = MakeSearchContext(Query, World, CoverList);
	Score.Spot = Spot;
	Score.Cover = Cover;
	Score.Reject = GetCoverSpotReject(Context, Cover, Spot);
	if (Score.Reject == EOxiCoverReject::None)
	{
		ScoreCoverSpot(Context, Score);
	}
	return Score;
}

namespace
{
	// Prints every spot's result from a cover search for each AI character against player 0.
	void PrintCoverSearches(const TArray<FString>& Args, UWorld* const World, FOutputDevice& Ar)
	{
		APawn* const Threat = UGameplayStatics::GetPlayerPawn(World, 0);
		if (Threat == nullptr)
		{
			Ar.Log(TEXT("No player pawn to search against."));
			return;
		}

		const UEnum* const RejectEnum = StaticEnum<EOxiCoverReject>();
		for (TActorIterator<AOxiAICharacter> It(World); It; ++It)
		{
			FOxiCoverQuery Query;
			Query.Querier = *It;
			Query.Threat = Threat;
			if (const UOxiEnemyProfile* const Profile = It->GetProfile())
			{
				Query.Settings = Profile->CoverSettings;
			}

			TArray<FOxiCoverSpotScore> Scores;
			const int32 BestIndex = GetOxiAIManager(World)->FindCoverSpot(Query, Scores);
			const FString BestName = Scores.IsValidIndex(BestIndex)
				? FString::Printf(TEXT("%s.%s"), *GetNameSafe(Scores[BestIndex].Cover), *GetNameSafe(Scores[BestIndex].Spot))
				: FString(TEXT("none"));
			Ar.Logf(TEXT("Cover search for %s: best %s"), *It->GetName(), *BestName);

			for (const FOxiCoverSpotScore& Score : Scores)
			{
				Ar.Logf(TEXT("  %s.%s %s score %.2f close %.2f rangefit %.2f hidden %.2f spacing %.2f area %.2f stick %.2f peek %.2f back %.2f")
					TEXT(" length %.0f%s%s"),
					*GetNameSafe(Score.Cover), *GetNameSafe(Score.Spot), *RejectEnum->GetNameStringByValue(static_cast<int64>(Score.Reject)),
					Score.Score, Score.Closeness, Score.RangeFit, Score.HiddenPath, Score.Spacing, Score.Area, Score.Stickiness, Score.Peek,
					Score.StraightBack, Score.PathLength,
					Score.bPathChecked ? TEXT(" checked") : TEXT(""), Score.bPathExposed ? TEXT(" exposed") : TEXT(""));
			}
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CoverSearchCommand(
		TEXT("oxi.coversearch"),
		TEXT("Prints a cover search for each AI character against player 0."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&PrintCoverSearches),
		ECVF_Cheat);
}

/**
 *
 */
AOxiAICharacter::AOxiAICharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AIControllerClass = AOxiAIController::StaticClass();
}

/**
 *
 */
bool AOxiAICharacter::HasReachedDestination() const
{
	const AAIController* const AIController = Cast<AAIController>(GetController());
	const UPathFollowingComponent* const PathComponent = (AIController != nullptr) ? AIController->GetPathFollowingComponent() : nullptr;
	return PathComponent != nullptr && PathComponent->DidMoveReachGoal();
}

/**
 *
 */
float AOxiAICharacter::GetPushChance() const
{
	if (UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::Rush)
	{
		return 1.0f;
	}
	return (Profile != nullptr) ? FMath::Min(Profile->PushWeight * AOxiSquad::GetPostureScales(this).Push, 1.0f) : 0.0f;
}

/**
 *
 */
void AOxiAICharacter::StartDashTelegraph()
{
	if (bDashTelegraphActive || Profile == nullptr)
	{
		return;
	}

	bDashTelegraphActive = true;
	if (Profile->DashTelegraphSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Profile->DashTelegraphSound, GetActorLocation());
	}

	if (Profile->DashTelegraphOutlineStyle.IsNone())
	{
		return;
	}
	ForEachComponent<UPrimitiveComponent>(false, [this](UPrimitiveComponent* const Component)
	{
		if (Component->bRenderCustomDepth)
		{
			const int32 SavedStencil = Component->CustomDepthStencilValue;
			if (UOxiOutlineLibrary::SetOutlineStyle(Component, Profile->DashTelegraphOutlineStyle))
			{
				DashTelegraphSavedStencils.Emplace(Component, SavedStencil);
			}
		}
	});
}

/**
 *
 */
void AOxiAICharacter::EndDashTelegraph()
{
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, int32>& Saved : DashTelegraphSavedStencils)
	{
		if (UPrimitiveComponent* const Component = Saved.Key.Get())
		{
			Component->SetCustomDepthStencilValue(Saved.Value);
		}
	}
	DashTelegraphSavedStencils.Reset();
	bDashTelegraphActive = false;
}

/**
 *
 */
void AOxiAICharacter::SetAlertSettings(const float InAlertRadius, const float InAlertDelay)
{
	AlertRadius = FMath::Max(InAlertRadius, 0.0f);
	AlertDelay = FMath::Max(InAlertDelay, 0.0f);
}

/**
 *
 */
AOxiWeapon* AOxiAICharacter::GetWeapon() const
{
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, true, true);
	for (AActor* const Actor : AttachedActors)
	{
		if (AOxiWeapon* const Weapon = Cast<AOxiWeapon>(Actor))
		{
			return Weapon;
		}
	}
	return nullptr;
}

/**
 *
 */
void AOxiAICharacter::BeginPlay()
{
	Super::BeginPlay();

	LogSoldierAnimStateMismatch();
}

/** Returns AnimInstance's property named PropertyName, or null if AnimInstance is null or has no such property. */
template <typename PropertyType>
static PropertyType* FindAnimInstanceProperty(const UAnimInstance* const AnimInstance, const TCHAR* const PropertyName)
{
	return (AnimInstance != nullptr) ? FindFProperty<PropertyType>(AnimInstance->GetClass(), PropertyName) : nullptr;
}

/**
 *
 */
void AOxiAICharacter::SetSoldierAnimState(const EOxiSoldierAnimState NewState)
{
	UAnimInstance* const AnimInstance = GetMesh()->GetAnimInstance();
	const FByteProperty* const AnimStateProperty = FindAnimInstanceProperty<FByteProperty>(AnimInstance, SoldierAnimStateVariable);
	if (AnimStateProperty != nullptr)
	{
		AnimStateProperty->SetPropertyValue_InContainer(AnimInstance, static_cast<uint8>(NewState));
	}
}

/**
 *
 */
void AOxiAICharacter::SetSoldierRunBlend(const float NewRunBlend)
{
	UAnimInstance* const AnimInstance = GetMesh()->GetAnimInstance();
	const FDoubleProperty* const RunBlendProperty = FindAnimInstanceProperty<FDoubleProperty>(AnimInstance, SoldierRunBlendVariable);
	if (RunBlendProperty != nullptr)
	{
		RunBlendProperty->SetPropertyValue_InContainer(AnimInstance, FMath::Clamp(NewRunBlend, -1.0f, 1.0f));
	}
}

/** Returns Name with every character that isn't a letter or digit removed. */
static FString StripToAlphanumeric(const FString& Name)
{
	FString Result;
	for (const TCHAR Character : Name)
	{
		if (FChar::IsAlnum(Character))
		{
			Result.AppendChar(Character);
		}
	}
	return Result;
}

/**
 *
 */
void AOxiAICharacter::LogSoldierAnimStateMismatch() const
{
	const FByteProperty* const AnimStateProperty =
		FindAnimInstanceProperty<FByteProperty>(GetMesh()->GetAnimInstance(), SoldierAnimStateVariable);
	if (AnimStateProperty == nullptr || AnimStateProperty->Enum == nullptr)
	{
		return;
	}

	const UEnum* const BlueprintEnum = AnimStateProperty->Enum;
	const UEnum* const NativeEnum = StaticEnum<EOxiSoldierAnimState>();
	bool bMatches = (BlueprintEnum->NumEnums() == NativeEnum->NumEnums());

	// NumEnums counts the _MAX entry
	for (int32 NativeIndex = 0; bMatches && NativeIndex < NativeEnum->NumEnums() - 1; NativeIndex++)
	{
		const int32 BlueprintIndex = BlueprintEnum->GetIndexByValue(NativeEnum->GetValueByIndex(NativeIndex));
		bMatches = (BlueprintIndex != INDEX_NONE)
			&& StripToAlphanumeric(BlueprintEnum->GetDisplayNameTextByIndex(BlueprintIndex).ToString())
				.Equals(NativeEnum->GetNameStringByIndex(NativeIndex), ESearchCase::IgnoreCase);
	}

	UE_CLOG(bMatches == false, LogOxiAI, Error, TEXT("%s doesn't match EOxiSoldierAnimState. Update the C++ enum to match it."),
		*BlueprintEnum->GetName());
}

/**
 *
 */
void UOxiAIManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentCoverToTrace = 0;
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UOxiAIManager::OnPostLoadMap);
}

/**
 *
 */
void UOxiAIManager::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	Super::Deinitialize();
}

/**
 *
 */
void UOxiAIManager::OnPostLoadMap(UWorld* LoadedWorld)
{
	if (LoadedWorld == nullptr || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// Token times are world times, which restart with each map
	ShootTokenHolders.Reset();
	Pusher = nullptr;
	NextPushTimes.Reset();
	NextDashChainTime = 0.0;
}

/**
 * 
 */
void UOxiAIManager::RegisterSquad(AOxiSquad* const Squad)
{
	SquadList.Add(Squad);
}

/**
 * 
 */
void UOxiAIManager::UnregisterSquad(AOxiSquad* const Squad)
{
	SquadList.Remove(Squad);
}

/**
 *
 */
uint32 UOxiAIManager::RegisterCover(AOxiCover* const Squad)
{
	CoverList.Add(Squad);
	
	uint32 CoverIdx = NextCoverIndex;
	NextCoverIndex++;
	return CoverIdx;
}

/**
 *
 */
void UOxiAIManager::UnregisterCover(AOxiCover* const Squad)
{
	CoverList.Remove(Squad);
}

/**
 *
 */
void UOxiAIManager::RegisterPlayer(AOxiFirstPersonCharacter* const Player)
{
	PlayerList.Add(Player);
}

/**
 *
 */
void UOxiAIManager::UnregisterPlayer(AOxiFirstPersonCharacter* const Player)
{
	PlayerList.Remove(Player);
}

/**
 *
 */
void UOxiAIManager::Tick(float DeltaTime)
{
	if (PlayerList.Num() == 0)
	{
		return;
	}

	CurrentCoverVisTest++;
	if (CurrentCoverVisTest > CoverList.Num())
	{
		CurrentCoverVisTest = 1;
	}

	// Debug Drawing
	DrawDebugInfo();

	DebugDrawPlayerCells();
}

/**
 *
 */
TStatId UOxiAIManager::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOxiAIManager, STATGROUP_Tickables);
}

/**
 *
 */
void UOxiAIManager::DrawDebugInfo()
{
}

/**
 *
 */
void UOxiAIManager::DebugDrawPlayerCells()
{
	if (CVarCoverDebug.GetValueOnGameThread() < 0)
	{
		return;
	}

	if (PlayerList.Num() == 0)
	{
		return;
	}

	// Draw Player Cells
	const FVector BasePos = PlayerList[0]->GetActorLocation();

	const float StartOffset = -((VisCellWidth * HalfVisCellsAcross) - (VisCellWidth * 0.5f));
	
	for (int y = 0; y < VisCellsAcross; y++)
	{
		const float YPos = BasePos.Y + StartOffset + (y * VisCellWidth);
		for (int x = 0; x < VisCellsAcross; x++)
		{
			const float XPos = BasePos.X + StartOffset + (x * VisCellWidth);

			DrawDebugBox(GetWorld(), FVector(XPos, YPos, BasePos.Z), FVector(HalfVisCellWidth, HalfVisCellWidth, 0), FColor::Green, false, -1.0f, 0,
				0.35f);
		}
	}
}