// OXI 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OxiTrafficManager.generated.h"

class UChildActorComponent;

USTRUCT()
struct FOxiTrafficCar
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UChildActorComponent> Car;

	/** World-space start of the car's lane. */
	FVector LaneStart = FVector::ZeroVector;

	/** World-space direction of travel. */
	FVector LaneDirection = FVector::ForwardVector;

	/** Distance travelled from LaneStart, wrapped to the road length. */
	float Distance = 0.f;

	float Speed = 0.f;
};

/**
 * Fills a road with looping traffic.
 *
 * The road runs along the Road actor's local Y axis, with lanes laid side by side across its local X axis.
 * Traffic keeps right: +Y traffic occupies the -X half of the road and -Y traffic the +X half.
 * Cars face their direction of travel along +X and wrap to the start of their lane when they pass its end.
 * The layout is rebuilt in the editor from Seed and randomized again on BeginPlay.
 */
UCLASS()
class OXI_API AOxiTrafficManager : public AActor
{
	GENERATED_BODY()

public:
	AOxiTrafficManager();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	/** Actor whose local bounds define the road surface. */
	UPROPERTY(EditAnywhere, Category = "Traffic")
	TObjectPtr<AActor> Road;

	/** Classes picked at random for each car. */
	UPROPERTY(EditAnywhere, Category = "Traffic")
	TArray<TSubclassOf<AActor>> CarClasses;

	/** Adds an equal set of lanes travelling in the opposite direction. */
	UPROPERTY(EditAnywhere, Category = "Traffic")
	bool bBidirectional = true;

	UPROPERTY(EditAnywhere, Category = "Traffic", meta = (ClampMin = 1))
	int32 LanesPerDirection = 2;

	/** Approximate distance in cm between consecutive cars in a lane. */
	UPROPERTY(EditAnywhere, Category = "Traffic", meta = (ClampMin = 100))
	float CarSpacing = 2000.f;

	/**
	 * Speed in cm/s of each lane in a direction, ordered from the rightmost lane to the leftmost.
	 * Both directions share these speeds. Sized to LanesPerDirection.
	 */
	UPROPERTY(EditAnywhere, Category = "Traffic", EditFixedSize)
	TArray<float> LaneSpeeds = { 1000.f, 1500.f };

	/** Fraction of its even slot by which each car is randomly offset. 0 keeps cars evenly spaced. */
	UPROPERTY(EditAnywhere, Category = "Traffic", meta = (ClampMin = 0, ClampMax = 1))
	float SpacingJitter = 0.f;

	/** Uniform scale range picked at random for each car. */
	UPROPERTY(EditAnywhere, Category = "Traffic")
	FFloatInterval CarScale = FFloatInterval(1.f, 1.f);

	/** Seed for the editor layout. */
	UPROPERTY(EditAnywhere, Category = "Traffic")
	int32 Seed = 0;

private:
	void Populate(int32 InSeed);

	UPROPERTY(Transient)
	TArray<FOxiTrafficCar> Cars;

	float RoadLength = 0.f;
};
