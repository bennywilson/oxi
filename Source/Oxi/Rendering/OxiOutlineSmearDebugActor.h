// OXI 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OxiOutlineSmearDebugActor.generated.h"

/**
 * Debug helper for tuning outline smears: holds a full-strength trail on each target for as long as play runs,
 * so the smear can be looked at on characters that stand still. Place one in a test map and pick the targets.
 */
UCLASS(NotBlueprintable, HideCategories = (Rendering, Physics, Collision, Input, HLOD, Cooking, Replication, Networking))
class OXI_API AOxiOutlineSmearDebugActor : public AActor
{
	GENERATED_BODY()

public:
	AOxiOutlineSmearDebugActor();

	/** Actors to smear. Each needs an outlined component (custom depth with a palette stencil value). */
	UPROPERTY(EditInstanceOnly, Category = "Smear")
	TArray<TObjectPtr<AActor>> Targets;

	/** Where each trail starts, in the target's local space, measured from the middle of its outlined mesh. */
	UPROPERTY(EditAnywhere, Category = "Smear")
	FVector TrailOffset = FVector(0.f, -200.f, 0.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
