// ELP 2026

#include "AI/StateTree/OxiCombatConditions.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiDashPlanner.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "AIController.h"
#include "OxiAIManager.h"
#include "OxiSquad.h"
#include "OxiWeapon.h"
#include "StateTreeExecutionContext.h"

namespace
{
	// Largest angle between his facing and the threat that counts as facing it (degrees)
	constexpr float FacingAngle = 45.0f;

	// Divides raw reaction scores into the 0 to 1 range that State Tree clamps considerations to
	constexpr float ReactionScoreDivisor = 6.0f;

	// Returns true when Snapshot's threat leaves Soldier an opening to push and his profile and the push token allow one.
	bool HasPushOpening(const AOxiAICharacter& Soldier, const FOxiThreatSnapshot& Snapshot)
	{
		const UOxiEnemyProfile* const Profile = Soldier.GetProfile();
		const UOxiAIManager* const AIManager = GetOxiAIManager(const_cast<AOxiAICharacter*>(&Soldier));
		const bool bForced = UOxiDashPlanner::GetForcedDash() == EOxiForcedDash::Rush;
		const float Weight = (Profile != nullptr) ? Profile->PushWeight * AOxiSquad::GetPostureScales(Soldier).Push : 0.0f;
		if (Profile == nullptr || AIManager == nullptr || Snapshot.Threat == nullptr || (Weight <= 0.0f && bForced == false))
		{
			return false;
		}
		if (Snapshot.Distance > Profile->PushDistance || AIManager->CanPush(Soldier) == false)
		{
			return false;
		}
		if (bForced)
		{
			return true;
		}
		return Snapshot.bIsThreatReloading || Snapshot.ThreatDashChargeLevel < 1.0f
			|| Snapshot.ThreatHealthFraction <= Profile->PushHealthFraction || Snapshot.TimeSinceAimedAt >= Profile->PushUnaimedTime;
	}

	// Returns true when Soldier's clip is empty. False without a weapon.
	bool IsClipEmpty(const AOxiAICharacter& Soldier)
	{
		const AOxiWeapon* const Weapon = Soldier.GetWeapon();
		return Weapon != nullptr && Weapon->GetCurrentAmmoCount() <= 0;
	}
}

bool FOxiSoldierCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const AAIController* const AIController = Data.AIController;
	const AOxiAICharacter* const Soldier = (AIController != nullptr) ? Cast<AOxiAICharacter>(AIController->GetPawn()) : nullptr;
	if (Soldier == nullptr)
	{
		return bInvert;
	}

	const UOxiCoverComponent* const CoverComp = AIController->FindComponentByClass<UOxiCoverComponent>();
	const UOxiThreatComponent* const ThreatComp = AIController->FindComponentByClass<UOxiThreatComponent>();
	if (CoverComp == nullptr || ThreatComp == nullptr)
	{
		return bInvert;
	}

	bool bResult = false;
	switch (Check)
	{
	case EOxiSoldierCheck::HoldsSafeSpot:
		bResult = CoverComp->GetCurrentScore().Spot != nullptr && CoverComp->GetCurrentScore().Reject == EOxiCoverReject::None;
		break;
	case EOxiSoldierCheck::HasBetterSpot:
		bResult = CoverComp->HasBetterSpot();
		break;
	case EOxiSoldierCheck::NeedsReload:
		bResult = IsClipEmpty(*Soldier);
		break;
	case EOxiSoldierCheck::HasLineOfSight:
		bResult = ThreatComp->GetSnapshot().bHasLineOfSight;
		break;
	case EOxiSoldierCheck::IsThreatClose:
		bResult = ThreatComp->GetSnapshot().bIsClose;
		break;
	case EOxiSoldierCheck::HasPushOpening:
		bResult = HasPushOpening(*Soldier, ThreatComp->GetSnapshot());
		break;
	case EOxiSoldierCheck::IsAlerted:
		bResult = ThreatComp->IsAlerted();
		break;
	}
	return bResult != bInvert;
}

float FOxiReactionConsideration::GetScore(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const AAIController* const AIController = Data.AIController;
	const AOxiAICharacter* const Soldier = (AIController != nullptr) ? Cast<AOxiAICharacter>(AIController->GetPawn()) : nullptr;
	const UOxiThreatComponent* const ThreatComp = (Soldier != nullptr) ? AIController->FindComponentByClass<UOxiThreatComponent>() : nullptr;
	const UOxiEnemyProfile* const Profile = (Soldier != nullptr) ? Soldier->GetProfile() : nullptr;
	if (ThreatComp == nullptr || Profile == nullptr)
	{
		return 0.0f;
	}

	const FOxiThreatSnapshot& Snapshot = ThreatComp->GetSnapshot();
	const bool bClipEmpty = IsClipEmpty(*Soldier);
	const FOxiPostureScales Scales = AOxiSquad::GetPostureScales(*Soldier);
	float RawScore = 0.0f;
	switch (Reaction)
	{
	case EOxiReaction::SnapFire:
	{
		const FVector SoldierLocation = Soldier->GetActorLocation();
		const FVector ToThreat = (Snapshot.Threat != nullptr)
			? (Snapshot.Threat->GetActorLocation() - SoldierLocation).GetSafeNormal2D() : FVector::ZeroVector;
		const float FacingDot = Soldier->GetActorForwardVector().GetSafeNormal2D() | ToThreat;
		const bool bFacing = FacingDot >= FMath::Cos(FMath::DegreesToRadians(FacingAngle));
		RawScore = Profile->SnapFireWeight * (bClipEmpty ? 0.1f : 1.0f) * (bFacing ? 1.5f : 1.0f) * (Snapshot.bIsAimedAt ? 1.0f : 1.5f);
		break;
	}
	case EOxiReaction::Flee:
		RawScore = Profile->FleeWeight * Scales.Flee
			* (1.0f + (bClipEmpty ? 2.0f : 0.0f) + 2.0f * (1.0f - Snapshot.HealthFraction) + (Snapshot.bIsAimedAt ? 1.0f : 0.0f));
		break;
	case EOxiReaction::Rush:
		RawScore = Profile->RushWeight * Scales.Rush * (1.0f + (Snapshot.bIsThreatReloading ? 2.0f : 0.0f) + (1.0f - Snapshot.ThreatHealthFraction)
			+ (Snapshot.ThreatDashChargeLevel < 1.0f ? 1.0f : 0.0f));
		break;
	}
	return RawScore / ReactionScoreDivisor;
}
