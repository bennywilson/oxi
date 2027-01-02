// ELP 2026

#include "OxiDashAbility.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/OxiOutlineSubsystem.h"

/**
 *
 */
UOxiDashAbility::UOxiDashAbility()
{
	MaxNumCharges = 3;
	MinCoolDownSec = 1.5f;
	MaxCoolDownSec = 1.5f;
	SecondsBetweenCharges = 0.2f;
	DamageScale = 0.0f;
}

/**
 *
 */
UCharacterMovementComponent* UOxiDashAbility::GetOwnerMovement() const
{
	const ACharacter* const Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetCharacterMovement() : nullptr;
}

/**
 *
 */
EOxiAbilityFailReason UOxiDashAbility::TryDashInDirection(FVector Direction)
{
	Direction.Z = 0.0f;
	if (!Direction.Normalize())
	{
		Direction = FVector::ZeroVector;
	}

	PendingDirection = Direction;
	const EOxiAbilityFailReason Result = StartAbility();
	PendingDirection = FVector::ZeroVector;
	return Result;
}

/**
 *
 */
EOxiAbilityFailReason UOxiDashAbility::TryDashToLocation(FVector Location)
{
	const ACharacter* const Owner = Cast<ACharacter>(GetOwner());
	if (Owner == nullptr || Owner->IsPlayerControlled())
	{
		return EOxiAbilityFailReason::Blocked;
	}

	if (IsInTeleportRange(Owner->GetActorLocation(), Location) == false)
	{
		return EOxiAbilityFailReason::Blocked;
	}

	PendingLocation = Location;
	const EOxiAbilityFailReason Result = TryDashInDirection(Location - Owner->GetActorLocation());
	PendingLocation.Reset();
	return Result;
}

/**
 *
 */
bool UOxiDashAbility::IsInTeleportRange(const FVector& From, const FVector& Location) const
{
	// Slack on the dash distance for landings planned at full length (cm)
	constexpr float DistanceTolerance = 1.0f;

	return FVector::Dist2D(From, Location) <= DashSettings.Distance + DistanceTolerance;
}

/**
 *
 */
EOxiAbilityFailReason UOxiDashAbility::NativeCanStartAbility() const
{
	if (PendingDirection.IsZero() || GetOwnerMovement() == nullptr)
	{
		return EOxiAbilityFailReason::Blocked;
	}

	const ACharacter* const Owner = CastChecked<ACharacter>(GetOwner());
	if (!Owner->IsPlayerControlled() && !PendingLocation.IsSet())
	{
		FVector TeleportSpot = Owner->GetActorLocation() + PendingDirection * DashSettings.Distance;
		if (!GetWorld()->FindTeleportSpot(Owner, TeleportSpot, Owner->GetActorRotation()))
		{
			return EOxiAbilityFailReason::Blocked;
		}
	}

	return EOxiAbilityFailReason::Succeeded;
}

/**
 *
 */
void UOxiDashAbility::NativeStartAbility()
{
	UCharacterMovementComponent* const Movement = GetOwnerMovement();
	ACharacter* const Owner = Cast<ACharacter>(GetOwner());
	if (Movement == nullptr || Owner == nullptr)
	{
		return;
	}

	const FVector Direction = PendingDirection;
	const float Duration = FMath::Max(DashSettings.Duration, 0.01f);
	const FVector StartLocation = Owner->GetActorLocation();
	const FVector TargetEndLocation = PendingLocation.IsSet() ? PendingLocation.GetValue() : StartLocation + Direction * DashSettings.Distance;

	if (Owner->IsPlayerControlled())
	{
		TSharedPtr<FRootMotionSource_ConstantForce> Force = MakeShared<FRootMotionSource_ConstantForce>();
		Force->Force = Direction * (DashSettings.Distance / Duration);
		Force->Duration = Duration;
		Force->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
		// ClampVelocity limits horizontal speed and only upward vertical speed, so a fall keeps its speed.
		Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
		Force->FinishVelocityParams.ClampVelocity = Movement->GetMaxSpeed();
		RootMotionSourceID = Movement->ApplyRootMotionSource(Force);

		UOxiOutlineLibrary::StartScreenSmear(Cast<APlayerController>(Owner->GetController()), Duration);
	}
	else if (Owner->TeleportTo(TargetEndLocation, Owner->GetActorRotation(), false, PendingLocation.IsSet()))
	{
		UOxiOutlineLibrary::StartOutlineSmear(Owner, StartLocation, Duration);
	}
	else
	{
		StopAbility(EOxiAbilityStopReason::Cancelled);
		return;
	}

	if (DashSound != nullptr)
	{
		UGameplayStatics::SpawnSoundAttached(DashSound, Owner->GetRootComponent());
	}

	OnDashStarted.Broadcast(this, StartLocation, TargetEndLocation);
}

/**
 *
 */
void UOxiDashAbility::NativeStopAbility(const EOxiAbilityStopReason StopReason)
{
	// A dash that runs its full time is ended by the movement component itself.
	if (!HasDurationElapsed() && RootMotionSourceID != (uint16)ERootMotionSourceID::Invalid)
	{
		if (UCharacterMovementComponent* const Movement = GetOwnerMovement())
		{
			Movement->RemoveRootMotionSourceByID(RootMotionSourceID);
		}
	}

	RootMotionSourceID = (uint16)ERootMotionSourceID::Invalid;
}
