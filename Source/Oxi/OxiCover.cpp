// ELP 2022

#include "OxiCover.h"
#include "Components/OxiDestructibleComponent.h"
#include "OxiAIManager.h"


/**
 *
 */
void UOxiCoverSpotComponent::BeginPlay()
{
	Super::BeginPlay();

	const FVector ShootHeight(0.0f, 0.0f, 170.0f);
	const float ShootRightDistFromCoverSpot = 55.0f;
	const float ShootForwardDistFromCoverSpot = 55.0f;
	const FVector OverTopShootHeight(0.0f, 0.0f, 120.0f);
	const float OverTopForwardDistFromCoverSpot = 40.0f;

	const FVector CoverSpotLocation = GetComponentLocation();
	const FVector CoverSpotDirection = GetComponentRotation().Vector();
	const FVector CoverSpotPerp = CoverSpotDirection.Cross(FVector(0.0f, 0.0f, 1.0f)).GetSafeNormal();
	// .707105 0.707108 0


	LeanLeftWorldFirePoint = CoverSpotLocation + ShootHeight + CoverSpotPerp * ShootRightDistFromCoverSpot
		+ FVector(CoverSpotDirection.X, CoverSpotDirection.Y, 0.0f) * ShootForwardDistFromCoverSpot;
	LeanRightWorldFirePoint = CoverSpotLocation + ShootHeight + -CoverSpotPerp * ShootRightDistFromCoverSpot
		+ FVector(CoverSpotDirection.X, CoverSpotDirection.Y, 0.0f) * ShootForwardDistFromCoverSpot;
	OverTopWorldFirePoint = CoverSpotLocation + OverTopShootHeight
		+ FVector(CoverSpotDirection.X, CoverSpotDirection.Y, 0.0f) * OverTopForwardDistFromCoverSpot;

	LeftLeanVisibilityToTarget = 0;
	RightLeanVisibilityToTarget = 0;
	OverTopVisibilityToTarget = 0;
}

/**
 *
 */
AOxiCover::AOxiCover()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	//RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("DefaultSceneRoot"));
	//SetRootComponent(NewSceneComponent);

	DestructibleComponent = CreateDefaultSubobject<UOxiDestructibleComponent>(TEXT("DestructibleComponent"));
	//DestructibleComponent->SetupAttachment(NewSceneComponent);
	SetRootComponent(DestructibleComponent);
		
	UndamagedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("UndamagedMesh"));
	UndamagedMesh->SetupAttachment(DestructibleComponent);

	DamagedMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("DamagedMesh"));
	DamagedMesh->SetupAttachment(DestructibleComponent);
	DamagedMesh->SetCollisionProfileName(FName("BlockAllDynamic"));
}

/**
 *
 */
void AOxiCover::BeginPlay()
{
	Super::BeginPlay();
	
	DestructibleComponent->InitDestructibleComponent(UndamagedMesh, DamagedMesh);

	TakeDamageDelegate.BindUFunction(this, FName("OnDestructibleTakeDamage"));
	DestructibleComponent->OnDestructibleKilled.Add(TakeDamageDelegate);

	CoverIndex = GetOxiAIManager(this)->RegisterCover(this);

	for (int i = 0; i < CoverSpotList.Num(); i++)
	{
		UOxiCoverSpotComponent* const CoverSpot = Cast<UOxiCoverSpotComponent>(CoverSpotList[i].GetComponent(this));
		if (CoverSpot == nullptr)
		{
			continue;
		}

		CoverSpots.Add(CoverSpot);
	}
}

/**
 *
 */
void AOxiCover::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	UOxiAIManager* const AIMgr = GetOxiAIManager(this);
	if (AIMgr != nullptr)
	{
		AIMgr->UnregisterCover(this);
	}
	DestructibleComponent->OnDestructibleKilled.RemoveAll(this);
}

/**
 *
 */
void AOxiCover::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateVisTraces();

	DebugDrawCoverInfo();
}

/**
 *
 */
bool AOxiCover::IsCrouchCover() const
{
	return DestructibleComponent != nullptr && DestructibleComponent->GetDestructibleType() == EOxiDestructibleType::Crouching;
}

/**
 *
 */
bool AOxiCover::AddUser(AOxiCharacter* const NewUser, UOxiCoverSpotComponent* const Spot)
{
	if (NewUser == nullptr || Spot == nullptr || Spot->IsTaken() || CoverSpots.Contains(Spot) == false)
	{
		return false;
	}

	Spot->Occupant = NewUser;
	CurrentUsers.Add(NewUser);

	return true;
}

/**
 * 
 */
void AOxiCover::RemoveUser(AOxiCharacter* const UserToRemove)
{
	CurrentUsers.Remove(UserToRemove);

	for (UOxiCoverSpotComponent* const Spot : CoverSpots)
	{
		if (Spot->Occupant.Get() == UserToRemove)
		{
			Spot->Occupant = nullptr;
		}
	}
}

/**
 *
 */
void AOxiCover::OnDestructibleTakeDamage(AActor* const DamageCauser, float DamageAmount)
{
	if (ProtectionLevel == EOxiCoverProtectionLevel::Unbreakable)
	{
		return;
	}

	ProtectionLevel = EOxiCoverProtectionLevel::Broken;
}

/**
 *
 */
void AOxiCover::UpdateVisTraces()
{
	const int CoverDebug = CVarCoverDebug.GetValueOnGameThread();
	const int CoverSpotDebug = CVarCoverSpotDebug.GetValueOnGameThread();
	const bool bDebugDraw = CoverDebug == 0 || CoverDebug == CoverIndex;

	UOxiAIManager* const AIMgr = GetOxiAIManager(this);
	const TArray<AOxiFirstPersonCharacter*> PlayerList = AIMgr->GetPlayerList();
	if (PlayerList.Num() == 0)
	{
		return;
	}

	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(PlayerList[0]);

	const bool bCrouchCover = IsCrouchCover();

	// Get Last Frame
	for (int iCoverSpot = 0; iCoverSpot < CoverSpots.Num(); iCoverSpot++)
	{
		UOxiCoverSpotComponent* const CurCoverSpot = CoverSpots[iCoverSpot];
		TArray<FDebugTraceData>& DebugTraceDataList = CurCoverSpot->GetDebugTraceDataList();
		TArray<FTraceHandle>& VisibilityTraces = CurCoverSpot->GetVisibilityHandles();
		if (VisibilityTraces.Num() == 0)
		{
			if (bDebugDraw && (CoverSpotDebug == 0 || CoverSpotDebug - 1 == iCoverSpot))
			{
				for (int iDebugTrace = 0; iDebugTrace < DebugTraceDataList.Num(); iDebugTrace++)
				{
					const FDebugTraceData& DebugTraceData = DebugTraceDataList[iDebugTrace];
					if (DebugTraceData.HitSomething)
					{

						DrawDebugLine(GetWorld(), DebugTraceData.Start, DebugTraceData.End, FColor::Red, false, -1.0f, 0, 0.32f);
					}
					else
					{
						DrawDebugLine(GetWorld(), DebugTraceData.Start, DebugTraceData.End, FColor::Blue, false, -1.0f, 0, 0.32f);
					}
				}
			}

			continue;
		}

		const int32 HalfNumTraces = VisibilityTraces.Num() / 2;

		float LeftLeanVis = 0;
		float RightLeanVis = 0;
		float OverTopVis = 0;
		for (int32 iTrace = 0; iTrace < VisibilityTraces.Num(); iTrace++)
		{
			FTraceDatum TraceData;
			const bool bTraceValid = GetWorld()->QueryTraceData(VisibilityTraces[iTrace], TraceData);
			if (bTraceValid == false)
			{
				continue;
			}

			FDebugTraceData DebugTraceData;
			DebugTraceData.Start = TraceData.Start;

			if (TraceData.OutHits.Num() == 0)
			{
				if (bCrouchCover)
				{
					OverTopVis += 1.0f;
				}
				else if (iTrace < HalfNumTraces)
				{
					LeftLeanVis += 1.0f;
				}
				else
				{
					RightLeanVis += 1.0f;
				}

				DebugTraceData.End = TraceData.End;
				DebugTraceData.HitSomething = false;
			}
			else
			{
				DebugTraceData.HitSomething = true;
				DebugTraceData.End = TraceData.OutHits[0].Location;
			}

			DebugTraceDataList.Add(DebugTraceData);
		}

		if (bCrouchCover)
		{
			CurCoverSpot->SetOverTopVisibilityToTarget(OverTopVis / VisibilityTraces.Num());
		}
		else
		{
			CurCoverSpot->SetLeftLeanVisibilityToTarget(LeftLeanVis / HalfNumTraces);
			CurCoverSpot->SetRightLeanVisibilityToTarget(RightLeanVis / HalfNumTraces);
		}
		VisibilityTraces.Empty();
	}

	if (CoverIndex != AIMgr->GetCurrentCoverVisTest())
	{
		return;
	}

	// Draw Player Cells
	FVector BasePos = PlayerList[0]->GetActorLocation();

	const int32 VisTileWidth = UOxiAIManager::VisCellWidth;
	const int32 HalfNumCellsAcross = UOxiAIManager::HalfVisCellWidth;

	// Queue up async line traces
	for (int iCoverSpot = 0; iCoverSpot < CoverSpots.Num(); iCoverSpot++)
	{
		UOxiCoverSpotComponent* const CurCoverSpot = CoverSpots[iCoverSpot];
		TArray<FDebugTraceData>& DebugTraceDataList = CurCoverSpot->GetDebugTraceDataList();
		DebugTraceDataList.Empty();

		float LeftLeanVis = 0;
		float RightLeanVis = 0;

		TArray<FVector, TInlineAllocator<2>> FirePositions;
		if (bCrouchCover)
		{
			FirePositions.Add(CurCoverSpot->GetOverTopFirePoint());
		}
		else
		{
			FirePositions.Add(CurCoverSpot->GetLeanLeftFirePoint());
			FirePositions.Add(CurCoverSpot->GetLeanRightFirePoint());
		}

		for (const FVector& FirePosition : FirePositions)
		{
			const float StartOffset = -((UOxiAIManager::VisCellWidth * UOxiAIManager::HalfVisCellsAcross) - (UOxiAIManager::VisCellWidth * 0.5f));

			for (int y = 0; y < UOxiAIManager::VisCellsAcross; y++)
			{
				const float YPos = BasePos.Y + StartOffset + (y * UOxiAIManager::VisCellWidth);
				for (int x = 0; x < UOxiAIManager::VisCellsAcross; x++)
				{
					const float XPos = BasePos.X + StartOffset + (x * UOxiAIManager::VisCellWidth);

					FHitResult HitResult;
					FCollisionQueryParams Params = FCollisionQueryParams::DefaultQueryParam;
					Params.AddIgnoredActors(ActorsToIgnore);
					const FVector CellPos = FVector(XPos, YPos, BasePos.Z);

					FTraceHandle TraceHandle = GetWorld()->AsyncLineTraceByChannel(
						EAsyncTraceType::Single, FirePosition, CellPos, ECollisionChannel::ECC_Visibility, Params);
					if (TraceHandle.IsValid() == false)
					{
						continue;
					}

					CurCoverSpot->GetVisibilityHandles().Add(TraceHandle);
				}
			}
		}
	}
}

/**
 *
 */
void AOxiCover::DebugDrawCoverInfo()
{
	const int CoverDebug = CVarCoverDebug.GetValueOnGameThread();
	const int CoverSpotDebug = CVarCoverSpotDebug.GetValueOnGameThread();
	const bool bDebugDraw = CoverDebug == 0 || CoverDebug == CoverIndex;
	if (bDebugDraw == false)
	{
		return;
	}

	const float DebugSphereRadius = 10.0f;
	const float DebugArrowLength = 20;
	const float DebugArrowThickness = 2.0f;
	const float DebugArrowSize = 15.0f;

	for (int i = 0; i < CoverSpotList.Num(); i++)
	{
		if (CoverSpotDebug != 0 && CoverSpotDebug != i + 1)
		{
			continue;
		}

		UOxiCoverSpotComponent* const CoverSpot = Cast<UOxiCoverSpotComponent>(CoverSpotList[i].GetComponent(this));
		if (CoverSpot == nullptr)
		{
			continue;
		}

		const FVector CoverSpotLocation = CoverSpot->GetComponentLocation();
		const FVector CoverSpotDirection = CoverSpot->GetComponentRotation().Vector();

		DrawDebugSphere(GetWorld(), CoverSpotLocation, DebugSphereRadius, 16, FColor::Green);
		DrawDebugDirectionalArrow(GetWorld(), CoverSpotLocation, CoverSpotLocation + CoverSpotDirection * DebugArrowLength, DebugArrowSize,
			FColor::Red, false, -1.0f, 0, DebugArrowThickness);

		if (CoverDebug == 0)
		{
			continue;
		}

		if (IsCrouchCover())
		{
			const float OverTopVisibility = CoverSpot->GetOverTopVisibilityToTarget();
			const FColor OverTopColor = FMath::Lerp(FLinearColor::Red, FLinearColor::Green, OverTopVisibility).ToFColor(false);
			DrawDebugSphere(GetWorld(), CoverSpot->GetOverTopFirePoint(), DebugSphereRadius, 16, OverTopColor);
			continue;
		}

		FColor SphereColor = FMath::Lerp(FLinearColor::Red, FLinearColor::Green, CoverSpot->GetLeftLeanVisibilityToTarget()).ToFColor(false);
		DrawDebugSphere(GetWorld(), CoverSpot->GetLeanLeftFirePoint(), DebugSphereRadius, 16, SphereColor);

		SphereColor = FMath::Lerp(FLinearColor::Red, FLinearColor::Green, CoverSpot->GetRightLeanVisibilityToTarget()).ToFColor(false);
		DrawDebugSphere(GetWorld(), CoverSpot->GetLeanRightFirePoint(), DebugSphereRadius, 16, SphereColor);
	}
}

/**
 *
 */
UOxiCoverSpotComponent::UOxiCoverSpotComponent(FObjectInitializer const& objecttInitializer)
	: UArrowComponent(objecttInitializer)
{

}
