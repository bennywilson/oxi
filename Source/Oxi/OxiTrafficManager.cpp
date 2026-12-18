// OXI 2026

#include "OxiTrafficManager.h"

#include "Components/ChildActorComponent.h"

AOxiTrafficManager::AOxiTrafficManager()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOxiTrafficManager::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	Populate(Seed);
}

void AOxiTrafficManager::BeginPlay()
{
	Super::BeginPlay();

	Populate(FMath::Rand());
}

void AOxiTrafficManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	for (FOxiTrafficCar& Car : Cars)
	{
		Car.Distance = FMath::Fmod(Car.Distance + DeltaSeconds * Car.Speed, RoadLength);
		Car.Car->SetWorldLocation(Car.LaneStart + Car.LaneDirection * Car.Distance);
	}
}

void AOxiTrafficManager::Populate(int32 InSeed)
{
	TInlineComponentArray<UChildActorComponent*> OldCars(this);
	for (UChildActorComponent* OldCar : OldCars)
	{
		OldCar->DestroyComponent();
	}
	Cars.Reset();

	const float LastSpeed = LaneSpeeds.IsEmpty() ? 0.f : LaneSpeeds.Last();
	while (LaneSpeeds.Num() < LanesPerDirection)
	{
		LaneSpeeds.Add(LastSpeed);
	}
	LaneSpeeds.SetNum(LanesPerDirection);

	if (Road == nullptr || CarClasses.IsEmpty())
	{
		return;
	}

	const FBox Bounds = Road->CalculateComponentsBoundingBoxInLocalSpace(true);
	if (!Bounds.IsValid)
	{
		return;
	}

	const FTransform RoadTransform = Road->GetActorTransform();
	const FVector Forward = RoadTransform.TransformVectorNoScale(FVector::YAxisVector);
	const FVector Up = RoadTransform.TransformVectorNoScale(FVector::ZAxisVector);

	RoadLength = Bounds.GetSize().Y * RoadTransform.GetScale3D().Y;

	const int32 NumLanes = LanesPerDirection * (bBidirectional ? 2 : 1);
	const float LaneWidth = Bounds.GetSize().X / NumLanes;
	const int32 CarsPerLane = FMath::Max(1, FMath::FloorToInt(RoadLength / CarSpacing));
	const float LaneCarSpacing = RoadLength / CarsPerLane;

	FRandomStream Random(InSeed);

	for (int32 Lane = 0; Lane < NumLanes; ++Lane)
	{
		const bool bForward = Lane < LanesPerDirection;
		const int32 RightToLeftIndex = bForward ? Lane : NumLanes - 1 - Lane;
		const float LaneX = Bounds.Min.X + (Lane + 0.5f) * LaneWidth;
		const float StartY = bForward ? Bounds.Min.Y : Bounds.Max.Y;

		const FVector LaneStart = RoadTransform.TransformPosition(FVector(LaneX, StartY, Bounds.Max.Z));
		const FVector LaneDirection = bForward ? Forward : -Forward;
		const FQuat Rotation = FRotationMatrix::MakeFromXZ(LaneDirection, Up).ToQuat();
		const float Speed = LaneSpeeds[RightToLeftIndex];
		const float Offset = Random.FRandRange(0.f, LaneCarSpacing);

		for (int32 Index = 0; Index < CarsPerLane; ++Index)
		{
			const TSubclassOf<AActor> CarClass = CarClasses[Random.RandHelper(CarClasses.Num())];
			if (CarClass == nullptr)
			{
				continue;
			}

			FOxiTrafficCar& Car = Cars.AddDefaulted_GetRef();
			Car.LaneStart = LaneStart;
			Car.LaneDirection = LaneDirection;
			Car.Distance = FMath::Fmod(Offset + (Index + Random.FRand() * SpacingJitter) * LaneCarSpacing, RoadLength);
			Car.Speed = Speed;

			Car.Car = NewObject<UChildActorComponent>(this);
			Car.Car->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Car.Car->SetChildActorClass(CarClass);
			Car.Car->SetupAttachment(RootComponent);
			Car.Car->SetWorldTransform(FTransform(Rotation, LaneStart + LaneDirection * Car.Distance, FVector(Random.FRandRange(CarScale.Min, CarScale.Max))));
			Car.Car->RegisterComponent();
		}
	}
}
