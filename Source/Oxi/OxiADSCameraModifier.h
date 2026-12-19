// ELP 2020

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "OxiADSCameraModifier.generated.h"

class AOxiFirstPersonCharacter;
class UMaterialInterface;

/**
 * Aim-down-sights zoom that moves the FOV to the equipped weapon's ADSFieldOfView and blends in a post-process
 * material (e.g. depth of field).
 */
UCLASS(Blueprintable)
class OXI_API UOxiADSCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	using Super::ModifyCamera;

	/** Post-process material to blend in while aiming. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS")
	TObjectPtr<UMaterialInterface> ADSPostProcessMaterial;

	/**
	 * The material only blends in while something lies within this distance down the view (a Visibility trace).
	 * This avoids blurring while aiming at the sky or anything else the trace can't hit.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ADS", meta = (ClampMin = "0.0"))
	float PostProcessTraceDistance = 55555.0f;

protected:
	virtual void ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	AOxiFirstPersonCharacter* GetADSCharacter() const;
};
