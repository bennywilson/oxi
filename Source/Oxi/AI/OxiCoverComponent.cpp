// ELP 2026

#include "AI/OxiCoverComponent.h"
#include "AI/OxiAITags.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "Engine/World.h"
#include "OxiAIManager.h"
#include "OxiCharacter.h"
#include "OxiCover.h"
#include "OxiSquad.h"
#include "TimerManager.h"

namespace
{
	// Distance from the held spot within which a soldier counts as at it (cm)
	constexpr float ReachedDistance = 75.0f;
}

UOxiCoverComponent::UOxiCoverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOxiCoverComponent::StartChecks(AOxiCharacter& InEnemy, const UOxiEnemyProfile& InProfile, const UOxiThreatComponent& InThreat)
{
	StopChecks();

	Enemy = &InEnemy;
	Profile = &InProfile;
	Threat = &InThreat;

	// A random first delay keeps enemies that start together from searching on the same frame
	const float FirstDelay = FMath::FRandRange(0.0f, CheckInterval);
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UOxiCoverComponent::RunCheck, CheckInterval, true, FirstDelay);
}

void UOxiCoverComponent::StopChecks()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}

	Enemy = nullptr;
	Profile = nullptr;
	Threat = nullptr;
	ClearResults();
}

void UOxiCoverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChecks();

	Super::EndPlay(EndPlayReason);
}

void UOxiCoverComponent::ClearResults()
{
	CurrentScore = FOxiCoverSpotScore();
	BestScore = FOxiCoverSpotScore();
	bHasBetterSpot = false;
	SearchScores.Reset();
	LastSearchTime = -1.0;
	bWasThreatExposed = false;
}

void UOxiCoverComponent::RunCheck()
{
	const FOxiThreatSnapshot& Snapshot = Threat->GetSnapshot();
	UOxiAIManager* const AIManager = GetOxiAIManager(this);
	if (IsValid(Enemy) == false || Snapshot.Threat == nullptr || AIManager == nullptr)
	{
		ClearResults();
		return;
	}

	FOxiCoverQuery Query;
	Query.Querier = Enemy;
	Query.Threat = Snapshot.Threat;
	Query.Settings = Profile->CoverSettings;
	if (const AOxiSquad* const Squad = Enemy->GetSquad())
	{
		Squad->GetArea(*Enemy, Query.AreaCenter, Query.AreaRadius);
	}

	const bool bWasCompromised = CurrentScore.Spot != nullptr && CurrentScore.Reject != EOxiCoverReject::None;
	AOxiCover* const HeldCover = Enemy->GetCurrentCover();
	UOxiCoverSpotComponent* const HeldSpot = Enemy->GetCurrentCoverSpot();
	CurrentScore = (HeldCover != nullptr && HeldSpot != nullptr) ? AIManager->RateCoverSpot(Query, *HeldCover, *HeldSpot) : FOxiCoverSpotScore();
	const bool bIsCompromised = CurrentScore.Spot != nullptr && CurrentScore.Reject != EOxiCoverReject::None;
	if (bIsCompromised && bWasCompromised == false)
	{
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Cover_Compromised);
		if (AOxiSquad* const Squad = Enemy->GetSquad())
		{
			Squad->Report(*Enemy, EOxiSquadReport::Flanked);
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bIsAtSpot = HeldSpot != nullptr && FVector::Dist2D(Enemy->GetActorLocation(), HeldSpot->GetComponentLocation()) <= ReachedDistance;
	if (bIsAtSpot == false || CurrentScore.Spot != HeldSpot)
	{
		SpotReachedTime = Now;
	}

	const bool bThreatBecameExposed = Snapshot.bIsExposed && bWasThreatExposed == false;
	bWasThreatExposed = Snapshot.bIsExposed;
	if (LastSearchTime < 0.0 || Now - LastSearchTime >= SearchInterval || bThreatBecameExposed)
	{
		LastSearchTime = Now;
		const int32 BestIndex = AIManager->FindCoverSpot(Query, SearchScores);
		BestScore = SearchScores.IsValidIndex(BestIndex) ? SearchScores[BestIndex] : FOxiCoverSpotScore();
	}

	const bool bHadBetterSpot = bHasBetterSpot;
	const bool bHeldLongEnough = Now - SpotReachedTime >= Query.Settings.MinHoldTime;
	const bool bIsClearlyBetter = bHeldLongEnough && BestScore.Score > CurrentScore.Score + Query.Settings.SwitchMargin;
	bHasBetterSpot = BestScore.Spot != nullptr && BestScore.Spot != CurrentScore.Spot
		&& (CurrentScore.Spot == nullptr || bIsCompromised || bIsClearlyBetter);
	if (bHasBetterSpot && bHadBetterSpot == false)
	{
		OxiAITags::SendEvent(*GetOwner(), OxiAITags::Cover_BetterSpot);
	}
}
