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

UOxiCoverComponent::UOxiCoverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOxiCoverComponent::StartChecks(AOxiAICharacter* InSoldier, const UOxiEnemyProfile* InProfile, const UOxiThreatComponent* InThreat)
{
	StopChecks();
	if (InSoldier == nullptr || InProfile == nullptr || InThreat == nullptr)
	{
		return;
	}

	Soldier = InSoldier;
	Profile = InProfile;
	Threat = InThreat;

	// A random first delay keeps soldiers that start together from searching on the same frame
	const float FirstDelay = FMath::FRandRange(0.0f, CheckInterval);
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UOxiCoverComponent::RunCheck, CheckInterval, true, FirstDelay);
}

void UOxiCoverComponent::StopChecks()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}

	Soldier = nullptr;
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
	ReachedSpot.Reset();
	SearchScores.Reset();
	LastSearchTime = -1.0;
	bWasThreatExposed = false;
}

void UOxiCoverComponent::RunCheck()
{
	const FOxiThreatSnapshot& Snapshot = Threat->GetSnapshot();
	UOxiAIManager* const AIManager = GetOxiAIManager(this);
	if (IsValid(Soldier) == false || Snapshot.Threat == nullptr || AIManager == nullptr)
	{
		ClearResults();
		return;
	}

	FOxiCoverQuery Query;
	Query.Querier = Soldier;
	Query.Threat = Snapshot.Threat;
	Query.Settings = Profile->CoverSettings;
	if (const AOxiSquad* const Squad = Soldier->GetSquad())
	{
		Squad->TryGetArea(Soldier, Query.AreaCenter, Query.AreaRadius);
	}

	const bool bWasCompromised = CurrentScore.Spot != nullptr && CurrentScore.Reject != EOxiCoverReject::None;
	AOxiCover* const HeldCover = Soldier->GetCurrentCover();
	UOxiCoverSpotComponent* const HeldSpot = Soldier->GetCurrentCoverSpot();
	CurrentScore = AIManager->RateCoverSpot(Query, HeldCover, HeldSpot);
	const bool bIsCompromised = CurrentScore.Spot != nullptr && CurrentScore.Reject != EOxiCoverReject::None;
	if (bIsCompromised && bWasCompromised == false)
	{
		OxiAITags::SendEvent(GetOwner(), OxiAITags::Cover_Compromised);
		Soldier->ReportToSquad(EOxiSquadReport::Flanked);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Soldier->IsAtCoverSpot() == false || ReachedSpot != HeldSpot)
	{
		SpotReachedTime = Now;
		ReachedSpot = HeldSpot;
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
		OxiAITags::SendEvent(GetOwner(), OxiAITags::Cover_BetterSpot);
	}
}
