// ELP 2020

#include "OxiCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/InputSettings.h"
#include "Kismet/GameplayStatics.h"
#include "SGameplayInterface.h"
#include "OxiAIManager.h"
#include "OxiCheatManager.h"
#include "OxiGameMode.h"
#include "Components/OxiHumanDamageComponent.h"
#include "OxiWeapon.h"
#include <KismetTraceUtils.h>

DEFINE_LOG_CATEGORY_STATIC(LogFPChar, Warning, All);

// TEMP: ADS first-aim blip investigation. Remove once fixed.
static TAutoConsoleVariable<int32> CVarOxiDebugADS(
	TEXT("oxi.DebugADS"),
	2,
	TEXT("Log the hands, spring arm, sight and FOV every frame (LogFPChar), to debug aim-down-sights pops.\n")
	TEXT("0: off. 1: always. 2: from the start of play until 1 second after the first aim ends (and 1 second after each later release)."),
	ECVF_Cheat);

TAutoConsoleVariable<bool> CVarAutoAim(
	TEXT("oxi.autoaim.enable"),
	true,
	TEXT(""),
	ECVF_Default
);

TAutoConsoleVariable<float> CVarAutoAimInterpSpeed(
	TEXT("oxi.autoaim.interpspeed"),
	2.0,
	TEXT(""),
	ECVF_Default
);

TAutoConsoleVariable<float> CVarAutoAimCheckDistance(
	TEXT("oxi.autoaim.checkdistance"),
	2000.,
	TEXT(""),
	ECVF_Default
);

// Copied from ConfigureCollisionParams
FCollisionQueryParams Oxi_ConfigureCollisionParams(FName TraceTag, bool bTraceComplex, const TArray<AActor*>& ActorsToIgnore, bool bIgnoreSelf, const UObject* WorldContextObject)
{
	FCollisionQueryParams Params(TraceTag, SCENE_QUERY_STAT_ONLY(KismetTraceUtils), bTraceComplex);
	Params.bReturnPhysicalMaterial = true;
	Params.bReturnFaceIndex = false;
	Params.AddIgnoredActors(ActorsToIgnore);
	if (bIgnoreSelf)
	{
		const AActor* IgnoreActor = Cast<AActor>(WorldContextObject);
		if (IgnoreActor)
		{
			Params.AddIgnoredActor(IgnoreActor);
		}
		else
		{
			// find owner
			const UObject* CurrentObject = WorldContextObject;
			while (CurrentObject)
			{
				CurrentObject = CurrentObject->GetOuter();
				IgnoreActor = Cast<AActor>(CurrentObject);
				if (IgnoreActor)
				{
					Params.AddIgnoredActor(IgnoreActor);
					break;
				}
			}
		}
	}

	return Params;
}

FCollisionObjectQueryParams Oxi_ConfigureCollisionObjectParams(const TArray<TEnumAsByte<EObjectTypeQuery> >& ObjectTypes)
{
	TArray<TEnumAsByte<ECollisionChannel>> CollisionObjectTraces;
	CollisionObjectTraces.AddUninitialized(ObjectTypes.Num());

	for (auto Iter = ObjectTypes.CreateConstIterator(); Iter; ++Iter)
	{
		CollisionObjectTraces[Iter.GetIndex()] = UEngineTypes::ConvertToCollisionChannel(*Iter);
	}

	FCollisionObjectQueryParams ObjectParams;
	for (auto Iter = CollisionObjectTraces.CreateConstIterator(); Iter; ++Iter)
	{
		const ECollisionChannel& Channel = (*Iter);
		if (FCollisionObjectQueryParams::IsValidObjectQuery(Channel))
		{
			ObjectParams.AddObjectTypesToQuery(Channel);
		}
		else
		{
			UE_LOG(LogBlueprintUserMessages, Warning, TEXT("%d isn't valid object type"), (int32)Channel);
		}
	}

	return ObjectParams;
}

void UOxiCharacterMovementComponent::RequestDirectMove(const FVector& MoveVelocity, bool bForceMaxSpeed)
{
	Super::RequestDirectMove(MoveVelocity, bForceMaxSpeed);
}

/**
 *
 */
AOxiCharacter::AOxiCharacter()
{
}

/**
 *
 */
AOxiCharacter::AOxiCharacter(const FObjectInitializer& ObjectInitializer) :
	Super(ObjectInitializer.SetDefaultSubobjectClass<UOxiCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
}

/**
 * 
 */
void AOxiCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	UOxiDamageComponent* const DamageComp = Cast<UOxiDamageComponent>(GetComponentByClass(UOxiDamageComponent::StaticClass()));
	if (DamageComp != nullptr)
	{
		DamageComp->OnDeath.AddUObject(this, &AOxiCharacter::OnDeath);
	}
}

/**x
 *
 */
void AOxiCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	UOxiHumanDamageComponent* const DamageComp = Cast<UOxiHumanDamageComponent>(GetComponentByClass(UOxiHumanDamageComponent::StaticClass()));
	if (DamageComp != nullptr)
	{
		DamageComp->OnDeath.RemoveAll(this);
	}

	ReleaseCover();
}


/**
 *
 */
void AOxiCharacter::OnDeath(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel)
{
	OnDeath_Internal(Cast<UOxiHumanDamageComponent>(DamageComp), Victim, Killer);

	check(DamageComp);
	DamageComp->OnDeath.RemoveAll(this);

	ReleaseCover();

	FTimerHandle TearDownTimerHandle;
	GetOwner()->GetWorldTimerManager().SetTimer(TearDownTimerHandle, this, &AOxiCharacter::DestroyCharacter, 10.0f, false);
}

/**
 *
 */
void AOxiCharacter::DestroyCharacter()
{

}

/**
 *
 */
bool AOxiCharacter::AcquireCover(AOxiCover* const cover, const FVector threatLocation)
{
	if (cover->AddUser(this))
	{
		CurrentCover = cover;

		check(CurrentCover);

		CurrentCoverSpot = cover->GetBestCoverSpot(threatLocation);
		return true;
	}

	return false;
}

/**
 * 
 */
void AOxiCharacter::ReleaseCover()
{
	if (CurrentCover == nullptr)
	{
		return;
	}

	CurrentCover->RemoveUser(this);
	CurrentCover = nullptr;
}

/**
 * 
 */
AOxiFirstPersonCharacter::AOxiFirstPersonCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);

	// set our turn rates for input
	BaseTurnRate = 45.f;
	BaseLookUpRate = 45.f;

	// Create a CameraComponent	
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetCapsuleComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-39.56f, 1.75f, 64.f)); // Position the camera
	FirstPersonCameraComponent->bUsePawnControlRotation = true;

	SpringArmComponent = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArmComponent->SetupAttachment(FirstPersonCameraComponent);
	SpringArmComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f)); // Position the camera
	SpringArmComponent->bUsePawnControlRotation = true;

	// Create a mesh component that will be used when being viewed from a '1st person' view (when controlling this pawn)
	Mesh1P = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CharacterMesh1P"));
	Mesh1P->SetOnlyOwnerSee(true);
	Mesh1P->SetupAttachment(SpringArmComponent);
	Mesh1P->bCastDynamicShadow = false;
	Mesh1P->CastShadow = false;
	Mesh1P->SetRelativeRotation(FRotator(1.9f, -19.19f, 5.2f));
	Mesh1P->SetRelativeLocation(FVector(-0.5f, -4.4f, -155.7f));

	// Default offset from the character location for projectiles to spawn
	GunOffset = FVector(100.0f, 0.0f, 10.0f);

	PlayerState = OxiPlayerState::Normal;
}

/**
 *
 */
void AOxiFirstPersonCharacter::BeginPlay()
{
	// Call the base class
	Super::BeginPlay();

	// Start as if an aim ended a full zoom ago. Left at 0, Blueprints timing the zoom out from it
	// (BP_ADS_CameraModifier) treat the first moments of play as mid zoom-out, so the FOV opens near 70.
	AimingDownSightsEndTime = GetWorld()->GetUnpausedTimeSeconds() - ADSZoomTime;
	AimingDownSightsElapsedTime = ADSZoomTime;

	//Attach gun mesh component to Skeleton, doing it here because the skeleton is not yet created in the constructor
	FName PlayerSocketToAttachTo = "RightHandAttachSocket";

//	TrySwitchWeapon();
	Mesh1P->SetHiddenInGame(false, true);

	HandsMaterial = Mesh1P->CreateDynamicMaterialInstance(0);
	HandsMaterial->SetVectorParameterValue("PulseColor", OxiColor);

	for (int i = 0; i < OxiPulseLightList.Num(); i++)
	{
		OxiPulseLightList[i]->SetLightColor(OxiLightColor);
	}
//	HandsMaterial->SetVectorParameterValue("PulseColor2", OxiColor);

	CurrentHealth = BaseHealth;

	OnCharacterDeathEventHandle = UCombatManager::RegisterEventListener(this, FName("OnCharacterDeathEvent"));

	UOxiAIManager* const AIMgr = GetOxiAIManager(this);
	AIMgr->RegisterPlayer(this);

//	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDamageComponentOnTakeDamage, AActor*, damagedActor, FOxiDamageInfo, damageInfo);

	UOxiDamageComponent* const DamageComp = Cast<UOxiDamageComponent>(GetComponentByClass(UOxiDamageComponent::StaticClass()));
	if (DamageComp != nullptr)
	{
		DamageComp->OnTakeDamage.AddDynamic(this, &AOxiFirstPersonCharacter::DamageTakenCB);
	}


	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}
}

/**
 *
 */
void AOxiFirstPersonCharacter::EndPlay(EEndPlayReason::Type Reason)
{
	Super::EndPlay(Reason);
	UCombatManager::UnregisterEventListener(OnCharacterDeathEventHandle);

	UOxiAIManager* const AIMgr = GetOxiAIManager(this);
	AIMgr->UnregisterPlayer(this);
}

/**
 * 
 */
void AOxiFirstPersonCharacter::BeginDestroy()
{
	Super::BeginDestroy();
}

/**
 *
 */
void AOxiFirstPersonCharacter::TickActor(float DeltaTime, enum ELevelTick TickType, FActorTickFunction& ThisTickFunction)
{
	// TEMP: logged before anything moves this frame, so it shows the previous frame as it was drawn
	// (the spring arm ticks after this actor, in post physics).
	const int32 DebugADSMode = CVarOxiDebugADS.GetValueOnGameThread();
	// BeginPlay leaves AimingDownSightsEndTime at or below 0 until the first aim ends.
	const bool bInDebugADSWindow = DebugADSMode == 1 || (DebugADSMode == 2
		&& (AimingDownSightsEndTime <= 0.0f || GetWorld()->GetUnpausedTimeSeconds() - AimingDownSightsEndTime < 1.0f));
	if (bInDebugADSWindow && FirstPersonCameraComponent != nullptr && SpringArmComponent != nullptr)
	{
		const FTransform CameraWorld = FirstPersonCameraComponent->GetComponentTransform();
		const FVector ArmEndInCamera = CameraWorld.InverseTransformPosition(SpringArmComponent->GetSocketLocation(NAME_None));
		FString SightText = TEXT("none");
		if (USceneComponent* const Sight = FindADSSightComponent())
		{
			const FTransform SightInCamera = Sight->GetSocketTransform(ADSSightSocketName).GetRelativeTransform(CameraWorld);
			const FRotator R = SightInCamera.Rotator();
			SightText = FString::Printf(TEXT("%s P%.2f Y%.2f"), *SightInCamera.GetLocation().ToCompactString(), R.Pitch, R.Yaw);
		}
		const APlayerController* const PC = Cast<APlayerController>(GetController());
		const float FOV = (PC != nullptr && PC->PlayerCameraManager != nullptr) ? PC->PlayerCameraManager->GetFOVAngle() : -1.0f;
		UE_LOG(LogFPChar, Warning, TEXT("ADSDBG f%llu t=%.3f dt=%.4f ads=%d blk=%d align=%.3f zoom=%.3f fov=%.2f lag=%d arm=%s armEnd=%s mesh=%s sight=%s"),
			GFrameCounter, GetWorld()->GetUnpausedTimeSeconds(), DeltaTime, AimingDownSights ? 1 : 0, bADSBlocked ? 1 : 0, ADSAlignAlpha, ADSZoomAlpha, FOV,
			SpringArmComponent->bEnableCameraLag ? 1 : 0,
			*SpringArmComponent->GetRelativeLocation().ToCompactString(), *ArmEndInCamera.ToCompactString(),
			*Mesh1P->GetRelativeLocation().ToCompactString(), *SightText);
	}

	Super::TickActor(DeltaTime, TickType, ThisTickFunction);

	if (PlayerState == OxiPlayerState::Interacting)
	{

		CurT = FMath::Clamp(CurT + DeltaTime, 0.0f, 1.0f);
		if (ShouldMoveTowardsTarget)
		{
			const float MoveT = FMath::Clamp(CurT * 3.0f, 0.0f, 1.0f);
			const FVector CurActorLocation = GetActorLocation();
			const FVector NewActorLocation = FMath::Lerp(StartLocation, TargetLocation, FMath::Clamp(MoveT, 0.0f, 1.0f));
			FirstPersonCameraComponent->SetWorldLocation(NewActorLocation);
		}

		if (ShouldRotateTowardsTarget)
		{
			const float RotT = FMath::Clamp(CurT * 3.0f, 0.0f, 1.0f);
			const FQuat CurActorRot = FQuat(GetActorRotation());
			const FQuat NewActorRot = FMath::Lerp(FQuat(StartRotation), FQuat(TargetRotation), RotT);

			FirstPersonCameraComponent->SetWorldRotation(NewActorRot.Rotator(), false, nullptr, ETeleportType::None);
		}
	}

	if (IsFireDown)
	{
		// Used?
		StartFireWeapon(FirstPersonCameraComponent);
	}

	if (AimingDownSights) {
		AimingDownSightsElapsedTime = GetWorld()->GetUnpausedTimeSeconds() - AimingDownSightsStartTime;
	} else {
		AimingDownSightsElapsedTime = GetWorld()->GetUnpausedTimeSeconds() - AimingDownSightsEndTime;
	}

	// Moves at a constant rate from wherever it is, so releasing aim mid-zoom zooms out from that point.
	const float ZoomRate = (ADSZoomTime > UE_KINDA_SMALL_NUMBER) ? (1.0f / ADSZoomTime) : 0.0f;
	ADSZoomAlpha = FMath::FInterpConstantTo(ADSZoomAlpha, AimingDownSights ? 1.0f : 0.0f, DeltaTime, ZoomRate);

	// After Super::TickActor, so the Blueprint's UpdateADS has already placed the spring arm this frame.
	UpdateADSSightAlignment(DeltaTime);

	//
	FRotator rot = this->GetController()->K2_GetActorRotation();
	rot.Yaw += 0.1;
	const FQuat CurActorRot = FQuat(GetActorRotation());
	const FQuat NewActorRot = FQuat(GetActorRotation() + FRotator(0.0, 1.0, 0.0));
	this->GetController()->K2_SetActorRotation(rot, false);
//	FirstPersonCameraComponent->SetWorldRotation(NewActorRot., false, nullptr, ETeleportType::None);
}

//////////////////////////////////////////////////////////////////////////
// Input

void AOxiFirstPersonCharacter::SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent)
{
	// Set up action bindingsequipped
	if (UEnhancedInputComponent* const EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AOxiFirstPersonCharacter::Move);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AOxiFirstPersonCharacter::Look);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &AOxiFirstPersonCharacter::OnStartFire);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &AOxiFirstPersonCharacter::OnStopFire);
		EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Triggered, this, &AOxiFirstPersonCharacter::TryReload);
		EnhancedInputComponent->BindAction(SwapWeaponAction, ETriggerEvent::Triggered, this, &AOxiFirstPersonCharacter::TrySwitchWeapon);
		EnhancedInputComponent->BindAction(AimDownSightsAction, ETriggerEvent::Ongoing, this, &AOxiFirstPersonCharacter::StartADS);
		EnhancedInputComponent->BindAction(AimDownSightsAction, ETriggerEvent::Completed, this, &AOxiFirstPersonCharacter::EndADS);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("AOxiFirstPersonCharacter::SetupPlayerInputComponent() - Failed to create input"));
	}
}

void AOxiFirstPersonCharacter::OnStartFire(const FInputActionValue& Value)
{
	StartFireWeapon(FirstPersonCameraComponent);
	IsFireDown = true;
}

void AOxiFirstPersonCharacter::OnStopFire(const FInputActionValue& Value)
{
	IsFireDown = false;
}

void AOxiFirstPersonCharacter::OnInteraction(const FInputActionValue& Value)
{
	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);

	AActor* MyOwner = GetOwner();

	FVector EyeLocation;
	FRotator EyeRotation;

	MyOwner->GetActorEyesViewPoint(EyeLocation, EyeRotation);

	FVector End = EyeLocation + (EyeRotation.Vector() * 300);

	TArray<FHitResult> Hits;
	float Radius = 30.0f;
	FCollisionShape Shape;
	Shape.SetSphere(Radius);
	bool bBlockingHit = GetWorld()->SweepMultiByObjectType(Hits, EyeLocation, End, FQuat::Identity, ObjectQueryParams, Shape); //Don't forget to comment out the line trace
	FColor LineColor = bBlockingHit ? FColor::Green : FColor::Red;
	for (FHitResult Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor)
		{
			if (HitActor->Implements<USGameplayInterface>())//Include interface
			{
				APawn* MyPawn = Cast<APawn>(MyOwner); //Cast as Pawn because Execute_Interact needs a Pawn and not an Actor
				ISGameplayInterface::Execute_Interact(HitActor, MyPawn);
				break;//Break out of for loop instead of returning
			}
		}
		//Debugging
		DrawDebugSphere(GetWorld(), Hit.ImpactPoint, Radius, 32, LineColor, false, 2.0f);
		GetWorld()->LineTraceSingleByObjectType(Hit, EyeLocation, End, ObjectQueryParams);
	}
}

void AOxiFirstPersonCharacter::MoveForward(float Value)
{
	if (Value != 0.0f)
	{
		AddMovementInput(GetActorForwardVector(), Value);
	}
}

void AOxiFirstPersonCharacter::MoveRight(float Value)
{
	if (Value != 0.0f)
	{
		AddMovementInput(GetActorRightVector(), Value);
	}
}

void AOxiFirstPersonCharacter::OnDeath(class UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel)
{
	//Super::OnDeath(DamageComp, Victim, Killer);
	Super::OnDeath_Internal(DamageComp, Victim, Killer);
	GetCharacterMovement()->SetActive(false);
	GetController()->SetIgnoreMoveInput(true);
	GetController()->SetIgnoreLookInput(true);

	OnDeath_Internal(Cast<UOxiHumanDamageComponent>(DamageComp), Victim, Killer);

}

void AOxiFirstPersonCharacter::OnCharacterDeathEvent(UOxiDamageComponent* Victim, UOxiDamageComponent* Killer)
{
	if (EnemyKilledVO.Num() > 0)
	{
//		const int idx = FMath::Rand() % EnemyKilledVO.Num();
		static int curIdx = 0;
		UGameplayStatics::PlaySoundAtLocation(this, EnemyKilledVO[curIdx], FirstPersonCameraComponent->GetComponentToWorld().GetLocation());
		curIdx++;
		if (curIdx >= EnemyKilledVO.Num())
		{
			curIdx = 0;
		}
	}
}

void AOxiFirstPersonCharacter::ChangeOxiPlayerState(OxiPlayerState InPlayerState, FVector InteractionPos, bool bMovePlayer, FRotator InteractionRot, bool bRotatePlayer)
{
	PlayerState = InPlayerState;
	ShouldMoveTowardsTarget = bMovePlayer;
	if (ShouldMoveTowardsTarget)
	{
		TargetLocation = InteractionPos;
	}

	ShouldRotateTowardsTarget = bRotatePlayer;
	if (ShouldRotateTowardsTarget)
	{
		TargetRotation = InteractionRot;
	}

	if (PlayerState == OxiPlayerState::Interacting)
	{
		GetCharacterMovement()->SetActive(false);
		GetController()->SetIgnoreMoveInput(true);
		GetController()->SetIgnoreLookInput(true);

		StartLocation = FirstPersonCameraComponent->GetComponentLocation();
		StartRotation = FirstPersonCameraComponent->GetComponentRotation();
		FirstPersonCameraComponent->bUsePawnControlRotation = false;
		CurT = 0;
	}
	else
	{

		GetCharacterMovement()->SetActive(true);
		GetController()->SetIgnoreMoveInput(false);
		GetController()->SetIgnoreLookInput(false);
		FirstPersonCameraComponent->bUsePawnControlRotation = true;
	}
}

void AOxiFirstPersonCharacter::Move(const FInputActionValue& Value)
{
	const float SpeedMult = (AimingDownSights)?(0.5f):(1.0f);
	const FVector2D MovementVector = Value.Get<FVector2D>() * SpeedMult;
	if (Controller != nullptr)
	{
		AddMovementInput(GetActorForwardVector(), MovementVector.Y);
		AddMovementInput(GetActorRightVector(), MovementVector.X);
	}
}

void AOxiFirstPersonCharacter::Look(const struct FInputActionValue& Value)
{
	const float SpeedMult = (AimingDownSights) ? (0.5f) : (1.0f);
	const FVector2D LookAxisVector = Value.Get<FVector2D>() * SpeedMult;
	if (Controller != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(LookAxisVector.X);
		AddControllerPitchInput(LookAxisVector.Y);
	}
}

void AOxiFirstPersonCharacter::GamePadLook(const struct FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();
	if (Controller != nullptr)
	{
		float X = pow(LookAxisVector.X * 2.5, 3.0);
		float Y = pow(LookAxisVector.Y * 2.5, 3.0);

		// add yaw and pitch input to controller
		AddControllerYawInput(X);
		AddControllerPitchInput(Y);
	}
}

void AOxiFirstPersonCharacter::StartADS_Implementation()
{
	if (AimingDownSights || bADSBlocked)
	{
		return;
	}

	// Backdate the start by the zoom already done, so Blueprints that zoom by elapsed time / ADSZoomTime
	// (BP_ADS_CameraModifier) continue from the current zoom instead of restarting from none.
	AimingDownSights = true;
	AimingDownSightsElapsedTime = ADSZoomAlpha * ADSZoomTime;
	AimingDownSightsStartTime = this->GetWorld()->GetUnpausedTimeSeconds() - AimingDownSightsElapsedTime;
}

void AOxiFirstPersonCharacter::EndADS_Implementation()
{
	if (!AimingDownSights)
	{
		return;
	}

	// As in StartADS: a release before the zoom finished has that much less zooming out to do.
	AimingDownSights = false;
	AimingDownSightsElapsedTime = (1.0f - ADSZoomAlpha) * ADSZoomTime;
	AimingDownSightsEndTime = this->GetWorld()->GetUnpausedTimeSeconds() - AimingDownSightsElapsedTime;
}

void AOxiFirstPersonCharacter::SetADSBlocked(const bool bBlocked)
{
	bADSBlocked = bBlocked;
	if (bADSBlocked && AimingDownSights)
	{
		EndADS();
	}
}

USceneComponent* AOxiFirstPersonCharacter::FindADSSightComponent() const
{
	if (ADSSightSocketName.IsNone())
	{
		return nullptr;
	}

	TArray<AActor*> Candidates;
	if (EquippedItem != nullptr)
	{
		Candidates.Add(EquippedItem);
	}
	else
	{
		GetAttachedActors(Candidates);
	}

	for (const AActor* const Candidate : Candidates)
	{
		if (Candidate == nullptr || Candidate->IsHidden())
		{
			continue;
		}

		TInlineComponentArray<USceneComponent*> Components(Candidate);
		for (USceneComponent* const Component : Components)
		{
			if (Component->IsVisible() && Component->DoesSocketExist(ADSSightSocketName))
			{
				return Component;
			}
		}
	}

	return nullptr;
}

/**
 * Moves the hands so the weapon's sight socket lies on the camera's forward axis, replacing hand-tuned ADS
 * offsets with an exact placement. The first-person FOV and scale only stretch the hands around that axis,
 * so a sight on it stays at the center of the screen.
 */
void AOxiFirstPersonCharacter::UpdateADSSightAlignment(const float DeltaTime)
{
	USceneComponent* const SightComponent = FindADSSightComponent();
	const USceneComponent* const HandsParent = Mesh1P->GetAttachParent();
	const bool bCanAlign = SightComponent != nullptr && HandsParent != nullptr && FirstPersonCameraComponent != nullptr;

	const float PrevAlpha = ADSAlignAlpha;
	if (PrevAlpha <= 0.0f)
	{
		// Nothing applied yet, so this is the hands' own placement: restore exactly this when the blend ends.
		Mesh1PBaseRelativeTransform = Mesh1P->GetRelativeTransform();
	}

	if (bCanAlign)
	{
		const float BlendRate = (ADSAlignBlendTime > UE_KINDA_SMALL_NUMBER) ? (1.0f / ADSAlignBlendTime) : 0.0f;
		// Also checks the block itself, in case a Blueprint override of StartADS skips the parent call.
		const bool bWantAlign = AimingDownSights && !bADSBlocked;
		ADSAlignAlpha = FMath::FInterpConstantTo(ADSAlignAlpha, bWantAlign ? 1.0f : 0.0f, DeltaTime, BlendRate);
	}
	else
	{
		// No sight to blend toward, such as after switching to the knife: drop the correction at once.
		ADSAlignAlpha = 0.0f;
	}

	if (ADSAlignAlpha <= 0.0f)
	{
		if (PrevAlpha > 0.0f)
		{
			Mesh1P->SetRelativeTransform(Mesh1PBaseRelativeTransform);
		}
		return;
	}

	const FTransform ParentWorld = HandsParent->GetSocketTransform(Mesh1P->GetAttachSocketName());
	const FTransform CameraWorld = FirstPersonCameraComponent->GetComponentTransform();

	// The weapon hangs off a hand bone, so the sight is fixed relative to the hands for the current pose,
	// wherever the hands are placed. That gives where the sight would be without any correction.
	const FTransform SightInHands = SightComponent->GetSocketTransform(ADSSightSocketName).GetRelativeTransform(Mesh1P->GetComponentTransform());
	const FTransform BaseSightInCamera = (SightInHands * (Mesh1PBaseRelativeTransform * ParentWorld)).GetRelativeTransform(CameraWorld);

	// Keep the depth the weapon Blueprint's ADS location gives; remove only the sideways and vertical offset.
	const FQuat SightTargetRotation = bADSAlignRotation ? FQuat::Identity : BaseSightInCamera.GetRotation();
	const FTransform TargetSightInCamera(SightTargetRotation, FVector(BaseSightInCamera.GetLocation().X, 0.0, 0.0), BaseSightInCamera.GetScale3D());

	// Blend the sight, then place the hands around it. Blending the hands' own transform would turn them about
	// their origin, far from the sight, and swing the sight sideways in an arc during the blend.
	FTransform BlendedSightInCamera;
	BlendedSightInCamera.Blend(BaseSightInCamera, TargetSightInCamera, FMath::SmoothStep(0.0f, 1.0f, ADSAlignAlpha));

	const FTransform HandsWorld = SightInHands.Inverse() * (BlendedSightInCamera * CameraWorld);
	Mesh1P->SetRelativeTransform(HandsWorld.GetRelativeTransform(ParentWorld));
}

AOxiPlayerController::AOxiPlayerController()
{
	CheatClass = UOxiCheatManager::StaticClass();
}

void AOxiPlayerController::TickActor(float DeltaTime, enum ELevelTick TickType, FActorTickFunction& ThisTickFunction) {
	Super::TickActor(DeltaTime, TickType, ThisTickFunction);

	UpdateAutoAim(DeltaTime);
}

void AOxiPlayerController::UpdateAutoAim(const float DT)
{
	if (CVarAutoAim.GetValueOnGameThread() == false) {
		return;
	}

	if (((AOxiFirstPersonCharacter*)GetPawn())->AimingDownSights) {
		return;
	}

	const double InterpSpeed = CVarAutoAimInterpSpeed.GetValueOnGameThread();
	const double AutoAimCheckDist = CVarAutoAimCheckDistance.GetValueOnGameThread();

	static const FName LineTraceSingleName(TEXT("OxiAutoAimTrace_1"));
	const FCollisionObjectQueryParams ObjectQueryParams = Oxi_ConfigureCollisionObjectParams({ EObjectTypeQuery::ObjectTypeQuery1, EObjectTypeQuery::ObjectTypeQuery7 });
	const FCollisionQueryParams QueryParams = Oxi_ConfigureCollisionParams(LineTraceSingleName, false, { this->GetPawn() }, true, GetWorld());

	const FVector TraceStart = PlayerCameraManager->GetCameraLocation();
	const FVector TraceDir = PlayerCameraManager->GetCameraRotation().Vector();
	const FVector TraceEnd = TraceStart + TraceDir * AutoAimCheckDist;

	// Trace for auto aim collision
	FHitResult HitResult;
	GetWorld()->LineTraceSingleByObjectType(HitResult, TraceStart, TraceEnd, ObjectQueryParams, QueryParams);
	if (!HitResult.bBlockingHit) {
		return;
	}

	const AOxiAICharacter* const Enemy = Cast<AOxiAICharacter>(HitResult.GetActor());
	if (Enemy == nullptr) {
		return;
	}

	/*HitResult.Init();
	GetWorld()->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams);
	if (HitResult.bBlockingHit && HitResult.BoneName != NAME_None) {
		// Stop auto-aiming if aiming at enemies physics body
		return;
	}
*/
	static const AOxiAICharacter* PrevEnemy = Enemy;
	
	const FName TargetBones[] = { "Spine_001", "Spine_006" };
	double ClosestAngle = 99999.0;
	FVector ClosestBoneVec;
	static int target = 0;
//	for (auto Bone : TargetBones)
	{
		auto Bone = TargetBones[target%2];

		if (PrevEnemy != Enemy) {
			PrevEnemy = Enemy;
			target++;
		}
		const FVector HitPos = Enemy->GetMesh()->GetBoneLocation(Bone);
		const FVector EyeToHit = (HitPos - TraceStart).GetSafeNormal();
		const double AngleBetween = acos(TraceDir.Dot(EyeToHit));
		if (AngleBetween < ClosestAngle)
		{
			ClosestAngle = AngleBetween;
			ClosestBoneVec = EyeToHit;
		}
	}

	FRotator CameraRot = ((AOxiFirstPersonCharacter*)GetPawn())->GetFirstPersonCameraComponent()->GetComponentRotation();
	FRotator FinalLerp = FMath::RInterpConstantTo(CameraRot, ClosestBoneVec.ToOrientationRotator(), DT, InterpSpeed);
	SetControlRotation(FinalLerp);

}