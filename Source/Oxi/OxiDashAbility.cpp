// ELP 2026

#include "OxiDashAbility.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Components/OxiHumanDamageComponent.h"
#include "Rendering/OxiOutlineSubsystem.h"

/**
 *
 */
UOxiDashAbility::UOxiDashAbility()
{
	AbilityType = EOxiAbilityType::Dash;
	MaxNumCharges = 2;
	MinCoolDownSec = 1.5f;
	MaxCoolDownSec = 1.5f;
	SecondsBetweenCharges = 0.2f;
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
EOxiAbilityFailReason UOxiDashAbility::TryDash(FVector Direction)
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
EOxiAbilityFailReason UOxiDashAbility::NativeCanStartAbility() const
{
	if (PendingDirection.IsZero() || GetOwnerMovement() == nullptr)
	{
		return EOxiAbilityFailReason::Blocked;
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
	const FVector TargetEndLocation = StartLocation + Direction * DashSettings.Distance;

	if (Owner->IsPlayerControlled())
	{
		TSharedPtr<FRootMotionSource_ConstantForce> Force = MakeShared<FRootMotionSource_ConstantForce>();
		Force->Force = Direction * (DashSettings.Distance / Duration);
		Force->Duration = Duration;
		Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
		RootMotionSourceID = Movement->ApplyRootMotionSource(Force);
	}
	else if (Owner->TeleportTo(TargetEndLocation, Owner->GetActorRotation()))
	{
		UOxiOutlineLibrary::StartOutlineSmear(Owner, StartLocation, Duration);
	}

	if (UOxiPlayerDamageComponent* const DamageComp = Owner->FindComponentByClass<UOxiPlayerDamageComponent>())
	{
		DamageComp->DamageScale = DashSettings.DamageMultiplier;
	}

	OnDashStarted.Broadcast(this, StartLocation, TargetEndLocation);
}

/**
 *
 */
void UOxiDashAbility::NativeStopAbility(const EOxiAbilityStopReason stopReason)
{
	// A dash that runs its full time is ended by the movement component itself. Only cut it short when cancelled.
	if (stopReason != EOxiAbilityStopReason::Finished && RootMotionSourceID != (uint16)ERootMotionSourceID::Invalid)
	{
		if (UCharacterMovementComponent* const Movement = GetOwnerMovement())
		{
			Movement->RemoveRootMotionSourceByID(RootMotionSourceID);
		}
	}

	RootMotionSourceID = (uint16)ERootMotionSourceID::Invalid;

	if (const AActor* const Owner = GetOwner())
	{
		if (UOxiPlayerDamageComponent* const DamageComp = Owner->FindComponentByClass<UOxiPlayerDamageComponent>())
		{
			DamageComp->DamageScale = 1.0f;
		}
	}
}
