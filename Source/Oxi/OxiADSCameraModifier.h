// ELP 2020

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "OxiADSCameraModifier.generated.h"

class AOxiFirstPersonCharacter;
class UMaterialInterface;

/**
 * Aim-down-sights zoom: narrows the view toward the equipped weapon's ADSFieldOfView and blends in a depth of
 * field material, both following the character's GetADSZoomAlpha.
 */
UCLASS(Blueprintable)
class OXI_API UOxiADSCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	using Super::ModifyCamera;

	/** Post-process material blended in while aiming, at the zoom's weight. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS")
	TObjectPtr<UMaterialInterface> ADSPostProcessMaterial;

	/** The material only blends in while something lies within this distance down the view, so aiming at the sky leaves it off. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS", meta = (ClampMin = "0.0"))
	float PostProcessTraceDistance = 55555.0f;

protected:
	virtual void ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	AOxiFirstPersonCharacter* GetADSCharacter() const;
};
