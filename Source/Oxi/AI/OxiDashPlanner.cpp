// ELP 2026

#include "AI/OxiDashPlanner.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "OxiDashAbility.h"
#include "OxiAIManager.h"
#include "VisualLogger/VisualLogger.h"

namespace
{
	// Largest offset between a target and the navmesh point under it (cm)
	const FVector NavProjectExtent(50.0f, 50.0f, 150.0f);

	// Height of the room check's capsule bottom above the navmesh (cm). Clears floors that sit above the navmesh.
	constexpr float LandingClearance = 10.0f;

	// Depth below the navmesh at which the landing's floor search stops (cm)
	constexpr float FloorSnapDepth = 20.0f;

	// Distance a landing on the navmesh edge moves inside the navmesh (cm)
	constexpr float EdgeInset = 10.0f;

	// Largest 2D offset between a target and the navmesh point under it that counts as on the navmesh (cm)
	constexpr float OnNavmeshTolerance = 1.0f;

	// A navmesh raycast that stops within this 2D distance of the target still counts as a clear path (cm)
	constexpr float PathTolerance = 30.0f;

	// Shortest leg TryFindDashLeg tries (cm)
	constexpr float MinLegLength = 150.0f;

	TAutoConsoleVariable<FString> CVarForcedDash(TEXT("oxi.ai.dash"), TEXT(""),
		TEXT("Forces an enemy dash pattern: off, rush, cover, evade or popout. Empty lets profiles decide."));
}

EOxiForcedDash UOxiDashPlanner::GetForcedDash()
{
	const FString Value = CVarForcedDash.GetValueOnGameThread();
	static const TPair<const TCHAR*, EOxiForcedDash> Names[] = {
		{ TEXT("off"), EOxiForcedDash::Off },
		{ TEXT("rush"), EOxiForcedDash::Rush },
		{ TEXT("cover"), EOxiForcedDash::CoverDash },
		{ TEXT("evade"), EOxiForcedDash::Evade },
		{ TEXT("popout"), EOxiForcedDash::PopOut },
	};
	for (const TPair<const TCHAR*, EOxiForcedDash>& Name : Names)
	{
		if (Value.Equals(Name.Key, ESearchCase::IgnoreCase))
		{
			return Name.Value;
		}
	}
	return EOxiForcedDash::None;
}

bool UOxiDashPlanner::TryFindDashLeg(const ACharacter* Dasher, const FOxiDashLegQuery& Query, FVector& OutLanding)
{
	const FVector Forward = Query.Direction.GetSafeNormal2D();
	if (Dasher == nullptr || Forward.IsNearlyZero())
	{
		return false;
	}

	const FVector Start = Dasher->GetActorLocation();
	static const float Turns[] = { 0.0f, 20.0f, -20.0f, 40.0f, -40.0f, 60.0f, -60.0f, 80.0f, -80.0f };
	static const float Scales[] = { 1.0f, 0.75f, 0.5f };
	for (const float Scale : Scales)
	{
		const float LegLength = Query.Length * Scale;
		if (LegLength < MinLegLength)
		{
			continue;
		}
		for (const float Turn : Turns)
		{
			if (FMath::Abs(Turn) > Query.MaxTurn)
			{
				continue;
			}
			const FVector Target = Start + Forward.RotateAngleAxis(Turn, FVector::UpVector) * LegLength;
			EOxiDashLegReject Reject = CheckDashLeg(Dasher, Start, Target, Query.Threat, Query.MinThreatDistance, OutLanding);
			if (Reject == EOxiDashLegReject::None && Query.bMustCloseOnThreat && Query.Threat != nullptr)
			{
				const FVector ThreatLocation = Query.Threat->GetActorLocation();
				const bool bCloser = FVector::Dist2D(OutLanding, ThreatLocation) < FVector::Dist2D(Start, ThreatLocation);
				Reject = bCloser ? EOxiDashLegReject::None : EOxiDashLegReject::NotCloser;
			}
			if (Reject == EOxiDashLegReject::None)
			{
				UE_VLOG_SEGMENT(Dasher, LogOxiAI, Verbose, Start, OutLanding, FColor::Green, TEXT("dash leg"));
				return true;
			}
			UE_VLOG_SEGMENT(Dasher, LogOxiAI, Verbose, Start, Target, FColor::Red, TEXT("%s"), *UEnum::GetValueAsString(Reject));
			UE_VLOG_UELOG(Dasher, LogOxiAI, Verbose, TEXT("%s dash leg %.0f cm turn %.0f rejected %s"), *Dasher->GetName(), LegLength, Turn,
				*UEnum::GetValueAsString(Reject));
		}
	}
	return false;
}

EOxiDashLegReject UOxiDashPlanner::CheckDashLeg(const ACharacter* Dasher, FVector Start, FVector Target, const AActor* Threat,
	float MinThreatDistance, FVector& OutLanding)
{
	OutLanding = Target;
	UWorld* const World = (Dasher != nullptr) ? Dasher->GetWorld() : nullptr;
	UNavigationSystemV1* const NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const UCapsuleComponent* const Capsule = (Dasher != nullptr) ? Dasher->GetCapsuleComponent() : nullptr;
	if (NavSys == nullptr || Capsule == nullptr)
	{
		return EOxiDashLegReject::OffNavmesh;
	}

	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	FNavLocation StartNav;
	FNavLocation TargetNav;
	const FVector Down(0.0f, 0.0f, HalfHeight);
	if (NavSys->ProjectPointToNavigation(Start - Down, StartNav, NavProjectExtent) == false
		|| NavSys->ProjectPointToNavigation(Target - Down, TargetNav, NavProjectExtent) == false)
	{
		return EOxiDashLegReject::OffNavmesh;
	}

	// A landing on the navmesh edge makes the next leg's raycast stop at its start. A target off the navmesh projects onto the edge.
	FVector LandingNav = TargetNav.Location;
	const FVector EdgeToTarget(Target.X - LandingNav.X, Target.Y - LandingNav.Y, 0.0f);
	if (EdgeToTarget.Size() > OnNavmeshTolerance)
	{
		LandingNav -= EdgeToTarget.GetSafeNormal() * EdgeInset;
	}

	FVector HitLocation;
	if (UNavigationSystemV1::NavigationRaycast(World, StartNav.Location, LandingNav, HitLocation, nullptr, Dasher->GetController()))
	{
		if (FVector::Dist2D(HitLocation, LandingNav) > PathTolerance)
		{
			return EOxiDashLegReject::PathBlocked;
		}
		LandingNav = HitLocation - (HitLocation - StartNav.Location).GetSafeNormal2D() * EdgeInset;
	}

	OutLanding = LandingNav + FVector(0.0f, 0.0f, HalfHeight + LandingClearance);
	const UOxiDashAbility* const Dash = Dasher->FindComponentByClass<UOxiDashAbility>();
	if (Dash != nullptr && Dash->IsInTeleportRange(Start, OutLanding) == false)
	{
		return EOxiDashLegReject::TooFar;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OxiDashLeg), false, Dasher);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight);
	if (World->OverlapBlockingTestByChannel(OutLanding, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Params))
	{
		return EOxiDashLegReject::NoRoom;
	}

	// Rests the landing capsule on the floor so the dasher lands walking instead of falling.
	FHitResult FloorHit;
	const FVector FloorSearchEnd = OutLanding - FVector(0.0f, 0.0f, LandingClearance + FloorSnapDepth);
	if (World->SweepSingleByChannel(FloorHit, OutLanding, FloorSearchEnd, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Params)
		&& FloorHit.bStartPenetrating == false)
	{
		const float FloorGap = (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST) * 0.5f;
		OutLanding = FloorHit.Location + FVector(0.0f, 0.0f, FloorGap);
	}

	if (Threat != nullptr && FVector::Dist2D(OutLanding, Threat->GetActorLocation()) < MinThreatDistance)
	{
		return EOxiDashLegReject::TooCloseToThreat;
	}

	return EOxiDashLegReject::None;
}
