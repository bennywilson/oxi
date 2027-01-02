// ELP 2026

#include "OxiTakedownAbility.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "BrainComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/OxiDamageComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "OxiAIManager.h"
#include "OxiCharacter.h"
#include "OxiWeapon.h"
#include "Rendering/OxiOutlineSubsystem.h"

/** Bool on the hands AnimBP that lowers the held weapon while true. */
static const TCHAR* const HandsLoweredVariable = TEXT("LowerWeapon_0");

/**
 *
 */
UOxiTakedownAbility::UOxiTakedownAbility()
{
	DamageScale = 0.0f;

	BehindHeadshotSettings.TimeDilation = 0.5f;

	RetreatSnipeSettings.MaxRange = 3000.0f;
	RetreatSnipeSettings.MoveDistance = 600.0f;
	RetreatSnipeSettings.MoveDuration = 0.3f;
	RetreatSnipeSettings.SwapTime = 0.1f;
	RetreatSnipeSettings.AimStartTime = 0.2f;
	RetreatSnipeSettings.AimDuration = 0.1f;
	RetreatSnipeSettings.FireTime = 0.4f;
	RetreatSnipeSettings.BurstShots = 3;
	RetreatSnipeSettings.Duration = 0.9f;
	RetreatSnipeSettings.TimeDilation = 0.4f;
	RetreatSnipeSettings.HandsAnimRate = 4.0f;
	RetreatSnipeSettings.RaiseAnimRate = 2.0f;

	SnipeWeaponClass = TSoftClassPtr<AOxiWeapon>(FSoftObjectPath(TEXT("/Game/Oxi/Weapons/EL_Rifle/BP_EL_Rifle.BP_EL_Rifle_C")));
}

/**
 *
 */
const FOxiTakedownSettings& UOxiTakedownAbility::GetSettings(const EOxiTakedownType Type) const
{
	return (Type == EOxiTakedownType::RetreatSnipe) ? RetreatSnipeSettings : BehindHeadshotSettings;
}

/**
 *
 */
AOxiFirstPersonCharacter* UOxiTakedownAbility::GetPlayer() const
{
	return Cast<AOxiFirstPersonCharacter>(GetOwner());
}

/**
 *
 */
bool UOxiTakedownAbility::IsEnemyAlive(const AActor* const Enemy)
{
	const UOxiDamageComponent* const DamageComp = (Enemy != nullptr) ? Enemy->FindComponentByClass<UOxiDamageComponent>() : nullptr;
	return DamageComp != nullptr && DamageComp->IsAlive();
}

/**
 *
 */
EOxiAbilityFailReason UOxiTakedownAbility::TryTakedown(const EOxiTakedownType Type)
{
	// Changing TakedownType mid-takedown would swap the running takedown's settings.
	if (IsRunning())
	{
		return EOxiAbilityFailReason::AlreadyRunning;
	}

	TakedownType = Type;
	PendingTarget = FindTargetAndSpot(Type, PendingBehindSpot);
	const EOxiAbilityFailReason Result = StartAbility();
	PendingTarget = nullptr;
	return Result;
}

/**
 *
 */
AOxiAICharacter* UOxiTakedownAbility::FindTarget(const EOxiTakedownType Type) const
{
	FVector BehindSpot;
	return FindTargetAndSpot(Type, BehindSpot);
}

/**
 *
 */
AOxiAICharacter* UOxiTakedownAbility::FindTargetAndSpot(const EOxiTakedownType Type, FVector& OutBehindSpot) const
{
	const AOxiFirstPersonCharacter* const Player = GetPlayer();
	if (Player == nullptr)
	{
		return nullptr;
	}

	const UCameraComponent* const Camera = Player->GetFirstPersonCameraComponent();
	const FVector Eye = Camera->GetComponentLocation();
	const FVector ViewDirection = Camera->GetForwardVector();
	const float MaxRange = GetSettings(Type).MaxRange;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(OxiTakedownSight), false, Player);
	QueryParams.AddIgnoredActor(Player->GetEquippedItem());

	AOxiAICharacter* BestEnemy = nullptr;
	float BestCos = FMath::Cos(FMath::DegreesToRadians(TargetConeHalfAngle));
	for (TActorIterator<AOxiAICharacter> It(GetWorld()); It; ++It)
	{
		AOxiAICharacter* const Enemy = *It;
		if (!IsEnemyAlive(Enemy))
		{
			continue;
		}

		const FVector ToHead = GetHeadLocation(Enemy) - Eye;
		const float Distance = ToHead.Size();
		if (Distance > MaxRange || Distance < UE_KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const float Cos = FVector::DotProduct(ViewDirection, ToHead / Distance);
		if (Cos <= BestCos)
		{
			continue;
		}

		FCollisionQueryParams EnemyQueryParams = QueryParams;
		EnemyQueryParams.AddIgnoredActor(Enemy);
		EnemyQueryParams.AddIgnoredActor(Enemy->GetWeapon());
		if (GetWorld()->LineTraceTestByChannel(Eye, Eye + ToHead, ECC_Visibility, EnemyQueryParams))
		{
			continue;
		}

		FVector BehindSpot = FVector::ZeroVector;
		if (Type == EOxiTakedownType::BehindHeadshot && !FindBehindSpot(Enemy, BehindSpot))
		{
			continue;
		}

		BestEnemy = Enemy;
		BestCos = Cos;
		OutBehindSpot = BehindSpot;
	}

	return BestEnemy;
}

/**
 *
 */
FVector UOxiTakedownAbility::GetHeadLocation(const AOxiAICharacter* const Enemy) const
{
	const USkeletalMeshComponent* const Mesh = Enemy->GetMesh();
	if (Mesh != nullptr && Mesh->GetBoneIndex(HeadBoneName) != INDEX_NONE)
	{
		return Mesh->GetBoneLocation(HeadBoneName);
	}

	return Enemy->GetPawnViewLocation();
}

/**
 *
 */
bool UOxiTakedownAbility::FindBehindSpot(const AOxiAICharacter* const Enemy, FVector& OutSpot) const
{
	const AOxiFirstPersonCharacter* const Player = GetPlayer();
	const FVector EnemyCenter = Enemy->GetActorLocation();
	const float FloorZ = EnemyCenter.Z - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	FVector Spot = EnemyCenter - Enemy->GetActorForwardVector().GetSafeNormal2D() * BehindHeadshotSettings.MoveDistance;
	Spot.Z = FloorZ + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(OxiTakedownSpot), false, Enemy);
	QueryParams.AddIgnoredActor(Player);
	const ECollisionChannel PlayerChannel = Player->GetCapsuleComponent()->GetCollisionObjectType();
	if (GetWorld()->LineTraceTestByChannel(EnemyCenter, Spot, PlayerChannel, QueryParams))
	{
		return false;
	}

	if (!GetWorld()->FindTeleportSpot(Player, Spot, Player->GetActorRotation()))
	{
		return false;
	}

	OutSpot = Spot;
	return true;
}

/**
 *
 */
void UOxiTakedownAbility::SetEnemyFrozen(AOxiAICharacter* const Enemy, const bool bFrozen)
{
	AAIController* const AIController = Cast<AAIController>(Enemy->GetController());
	UBrainComponent* const Brain = (AIController != nullptr) ? AIController->FindComponentByClass<UBrainComponent>() : nullptr;
	if (Brain == nullptr)
	{
		return;
	}

	if (bFrozen)
	{
		AIController->StopMovement();
		AIController->ClearFocus(EAIFocusPriority::Gameplay);
		Enemy->GetCharacterMovement()->StopMovementImmediately();
		Brain->PauseLogic(TEXT("Takedown"));
	}
	else
	{
		Brain->ResumeLogic(TEXT("Takedown"));
	}
}

/**
 *
 */
EOxiAbilityFailReason UOxiTakedownAbility::NativeCanStartAbility() const
{
	return (PendingTarget != nullptr && GetPlayer() != nullptr) ? EOxiAbilityFailReason::Succeeded : EOxiAbilityFailReason::Blocked;
}

/**
 *
 */
void UOxiTakedownAbility::NativeStartAbility()
{
	AOxiFirstPersonCharacter* const Player = GetPlayer();
	AOxiAICharacter* const Enemy = PendingTarget;
	const FOxiTakedownSettings& Settings = GetSettings(TakedownType);

	Target = Enemy;
	PlannedEyeLocation.Reset();
	PreviousWeaponClass = nullptr;
	bSwapPending = false;
	bAimStarted = false;
	bAimingDownSights = false;
	ShotsFired = 0;

	SetEnemyFrozen(Enemy, true);
	Player->MoveIgnoreActorAdd(Enemy);

	if (AController* const Controller = Player->GetController())
	{
		Controller->SetIgnoreMoveInput(true);
		Controller->SetIgnoreLookInput(true);
	}

	PreviousTimeDilation = UGameplayStatics::GetGlobalTimeDilation(this);
	UGameplayStatics::SetGlobalTimeDilation(this, Settings.TimeDilation);

	USkeletalMeshComponent* const Hands = Player->GetMesh1P();
	PreviousHandsAnimRate = Hands->GlobalAnimRateScale;
	Hands->GlobalAnimRateScale = Settings.HandsAnimRate;

	if (TakedownType == EOxiTakedownType::BehindHeadshot)
	{
		const float EyeHeight = Player->GetFirstPersonCameraComponent()->GetComponentLocation().Z - Player->GetActorLocation().Z;
		PlannedEyeLocation = PendingBehindSpot + FVector(0.0f, 0.0f, EyeHeight);
		StartDash(PendingBehindSpot);
	}
	else
	{
		const FVector Away = (Player->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
		StartDash(Player->GetActorLocation() + Away * Settings.MoveDistance);

		const AOxiWeapon* const Equipped = Player->GetEquippedItem();
		UClass* const SnipeClass = SnipeWeaponClass.LoadSynchronous();
		const bool bCanSwap = Player->GetClass()->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(AOxiFirstPersonCharacter, EquipWeaponNow));
		if (bCanSwap && Equipped != nullptr && SnipeClass != nullptr && !Equipped->IsA(SnipeClass))
		{
			PreviousWeaponClass = Equipped->GetClass();
			bSwapPending = true;
			Player->EndADS();
			SetHandsLowered(true);
		}
	}

	SetComponentTickEnabled(true);
}

/**
 *
 */
void UOxiTakedownAbility::SetHandsLowered(const bool bLowered) const
{
	UAnimInstance* const HandsAnim = GetPlayer()->GetMesh1P()->GetAnimInstance();
	if (HandsAnim == nullptr)
	{
		return;
	}

	const FBoolProperty* const LoweredProperty = FindFProperty<FBoolProperty>(HandsAnim->GetClass(), HandsLoweredVariable);
	if (LoweredProperty != nullptr)
	{
		LoweredProperty->SetPropertyValue_InContainer(HandsAnim, bLowered);
	}
}

/**
 *
 */
void UOxiTakedownAbility::StartDash(const FVector& Destination)
{
	AOxiFirstPersonCharacter* const Player = GetPlayer();
	const float Duration = GetSettings(TakedownType).MoveDuration;

	TSharedPtr<FRootMotionSource_MoveToForce> Move = MakeShared<FRootMotionSource_MoveToForce>();
	Move->InstanceName = TEXT("OxiTakedownDash");
	Move->StartLocation = Player->GetActorLocation();
	Move->TargetLocation = Destination;
	Move->Duration = Duration;
	Move->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Move->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	RootMotionSourceID = Player->GetCharacterMovement()->ApplyRootMotionSource(Move);

	UOxiOutlineLibrary::StartScreenSmear(Cast<APlayerController>(Player->GetController()), Duration);
}

/**
 *
 */
void UOxiTakedownAbility::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Target.IsValid())
	{
		StopAbility(EOxiAbilityStopReason::Cancelled);
		return;
	}

	AOxiFirstPersonCharacter* const Player = GetPlayer();
	const FOxiTakedownSettings& Settings = GetSettings(TakedownType);
	const float Elapsed = GetWorld()->GetTimeSeconds() - AbilityStartTimeSec;

	if (bSwapPending && Elapsed >= Settings.SwapTime)
	{
		bSwapPending = false;
		Player->GetMesh1P()->GlobalAnimRateScale = Settings.RaiseAnimRate;
		Player->EquipWeaponNow(SnipeWeaponClass.Get());
	}

	if (Elapsed >= Settings.AimStartTime)
	{
		UpdateAim(Elapsed);
	}

	const float NextShotTime = (ShotsFired == 0) ? Settings.FireTime : LastShotTime + Settings.BurstInterval;
	if (ShotsFired < Settings.BurstShots && Elapsed >= NextShotTime)
	{
		++ShotsFired;
		LastShotTime = Elapsed;
		Fire();
	}

	// UpdateADSSightAlignment restores a stale hand placement when the weapon swaps mid-blend.
	// Aiming ends ADSAlignBlendTime before the swap back at Duration.
	constexpr float SightsSettleMargin = 0.05f;
	if (bAimingDownSights && Elapsed >= Settings.Duration - Player->ADSAlignBlendTime - SightsSettleMargin)
	{
		bAimingDownSights = false;
		Player->EndADS();

		if (PreviousWeaponClass != nullptr)
		{
			SetHandsLowered(true);
		}
	}
}

/**
 *
 */
void UOxiTakedownAbility::UpdateAim(const float Elapsed)
{
	AOxiFirstPersonCharacter* const Player = GetPlayer();
	AController* const Controller = Player->GetController();
	if (Controller == nullptr)
	{
		return;
	}

	const FOxiTakedownSettings& Settings = GetSettings(TakedownType);
	if (!bAimStarted)
	{
		bAimStarted = true;
		AimStartRotation = Controller->GetControlRotation();

		if (TakedownType == EOxiTakedownType::RetreatSnipe)
		{
			bAimingDownSights = true;
			Player->StartADS();
		}
	}

	const bool bDashing = Elapsed < Settings.MoveDuration;
	const FVector CameraLocation = Player->GetFirstPersonCameraComponent()->GetComponentLocation();
	const FVector Eye = (bDashing && PlannedEyeLocation.IsSet()) ? PlannedEyeLocation.GetValue() : CameraLocation;
	const FRotator GoalRotation = (GetHeadLocation(Target.Get()) - Eye).Rotation();

	const float Alpha = (Settings.AimDuration > 0.0f) ? FMath::Clamp((Elapsed - Settings.AimStartTime) / Settings.AimDuration, 0.0f, 1.0f) : 1.0f;
	const FRotator Turn = (GoalRotation - AimStartRotation).GetNormalized();
	Controller->SetControlRotation(AimStartRotation + Turn * FMath::SmoothStep(0.0f, 1.0f, Alpha));
}

/**
 *
 */
void UOxiTakedownAbility::Fire()
{
	AOxiFirstPersonCharacter* const Player = GetPlayer();
	AOxiAICharacter* const Enemy = Target.Get();
	UCameraComponent* const Camera = Player->GetFirstPersonCameraComponent();
	Player->StartFireWeapon(Camera);

	if (!IsEnemyAlive(Enemy))
	{
		return;
	}

	// Kills any enemy at any health and hit bone multiplier.
	constexpr float LethalDamage = 1.0e6f;

	FOxiDamageInfo DamageInfo;
	DamageInfo.DamageAmount = LethalDamage;
	DamageInfo.DamageLocation = GetHeadLocation(Enemy);
	DamageInfo.ImpactNormal = (Camera->GetComponentLocation() - DamageInfo.DamageLocation).GetSafeNormal();
	DamageInfo.DamageCauser = Player;
	DamageInfo.DamageWeapon = Player->GetEquippedItem();
	DamageInfo.HitBoneName = HeadBoneName;
	Enemy->FindComponentByClass<UOxiDamageComponent>()->TakeDamage(DamageInfo);
}

/**
 *
 */
void UOxiTakedownAbility::NativeStopAbility(const EOxiAbilityStopReason StopReason)
{
	SetComponentTickEnabled(false);
	UGameplayStatics::SetGlobalTimeDilation(this, PreviousTimeDilation);

	AOxiFirstPersonCharacter* const Player = GetPlayer();
	AOxiAICharacter* const Enemy = Target.Get();
	Target.Reset();

	if (RootMotionSourceID != (uint16)ERootMotionSourceID::Invalid)
	{
		Player->GetCharacterMovement()->RemoveRootMotionSourceByID(RootMotionSourceID);
		RootMotionSourceID = (uint16)ERootMotionSourceID::Invalid;
	}

	if (AController* const Controller = Player->GetController())
	{
		Controller->SetIgnoreMoveInput(false);
		Controller->SetIgnoreLookInput(false);
	}

	if (Enemy != nullptr)
	{
		Player->MoveIgnoreActorRemove(Enemy);
		if (IsEnemyAlive(Enemy))
		{
			SetEnemyFrozen(Enemy, false);
		}
	}

	Player->GetMesh1P()->GlobalAnimRateScale = PreviousHandsAnimRate;

	const bool bSwapWasPending = bSwapPending;
	bSwapPending = false;

	// EquipWeaponNow spawns a weapon and EndADS updates the HUD. Neither may run during teardown.
	if (GetWorld()->bIsTearingDown || Player->IsActorBeingDestroyed())
	{
		PreviousWeaponClass = nullptr;
		return;
	}

	if (bAimingDownSights)
	{
		bAimingDownSights = false;
		Player->EndADS();
	}

	if (bSwapWasPending)
	{
		SetHandsLowered(false);
	}
	else if (PreviousWeaponClass != nullptr)
	{
		Player->EquipWeaponNow(PreviousWeaponClass);
	}

	PreviousWeaponClass = nullptr;
}
