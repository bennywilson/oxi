// ELP 2020

#include "OxiADSCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "OxiCharacter.h"

AOxiFirstPersonCharacter* UOxiADSCameraModifier::GetADSCharacter() const
{
	return Cast<AOxiFirstPersonCharacter>(GetViewTarget());
}

void UOxiADSCameraModifier::ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV)
{
	if (const AOxiFirstPersonCharacter* const Character = GetADSCharacter())
	{
		NewFOV = Character->GetADSFieldOfView(FOV);
	}
}

void UOxiADSCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	const AOxiFirstPersonCharacter* const Character = GetADSCharacter();
	if (Character == nullptr || ADSPostProcessMaterial == nullptr || CameraOwner == nullptr)
	{
		return;
	}

	const float ZoomAlpha = Character->GetADSZoomAlpha();
	if (ZoomAlpha <= 0.0f)
	{
		return;
	}

	const FVector TraceStart = CameraOwner->GetCameraLocation();
	const FVector TraceEnd = TraceStart + CameraOwner->GetCameraRotation().Vector() * PostProcessTraceDistance;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(OxiADSPostProcessTrace), false, Character);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		return;
	}

	PostProcessBlendWeight = ZoomAlpha;
	PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, ADSPostProcessMaterial));
}
