// OXI 2026

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "OxiOutlineSettings.generated.h"

class UOxiOutlinePalette;

/** Project Settings > Game > Outlines */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Outlines"))
class OXI_API UOxiOutlineSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Styles available to outlined meshes, keyed by custom stencil value. */
	UPROPERTY(Config, EditAnywhere, Category = "Outlines")
	TSoftObjectPtr<UOxiOutlinePalette> Palette;

	/** View depth (cm) up to which lines use their full Width. */
	UPROPERTY(Config, EditAnywhere, Category = "Width", meta = (ClampMin = 0, ForceUnits = "cm"))
	float NearDistance = 500.f;

	/** View depth (cm) at which lines have thinned to MinWidth. */
	UPROPERTY(Config, EditAnywhere, Category = "Width", meta = (ClampMin = 0, ForceUnits = "cm"))
	float FarDistance = 4000.f;

	/** Style widths are in pixels at this vertical resolution and scale with the actual render height. */
	UPROPERTY(Config, EditAnywhere, Category = "Width", meta = (ClampMin = 1))
	float ReferenceHeight = 1080.f;

	/** Cap on any style's width (px at ReferenceHeight). The search radius, and so the cost, scales with this. */
	UPROPERTY(Config, EditAnywhere, Category = "Width", meta = (ClampMin = 0, ClampMax = 16))
	float MaxWidth = 8.f;

	/** Minimum depth gap (cm) for a nearer part of an object to draw an interior line over a farther part. */
	UPROPERTY(Config, EditAnywhere, Category = "Interior Lines", AdvancedDisplay, meta = (ClampMin = 0, ForceUnits = "cm"))
	float SelfOverlapDepth = 3.f;

	/** Extra depth gap, as a fraction of depth per pixel of distance. Stops lines appearing on surfaces seen at grazing angles. */
	UPROPERTY(Config, EditAnywhere, Category = "Interior Lines", AdvancedDisplay, meta = (ClampMin = 0))
	float SelfOverlapDepthPerPixel = 0.01f;

	/** Slack (cm) when testing whether an outlined surface is hidden behind other geometry. */
	UPROPERTY(Config, EditAnywhere, Category = "Occlusion", AdvancedDisplay, meta = (ClampMin = 0, ForceUnits = "cm"))
	float OcclusionBias = 1.f;

	/** Additional occlusion slack as a fraction of depth. */
	UPROPERTY(Config, EditAnywhere, Category = "Occlusion", AdvancedDisplay, meta = (ClampMin = 0))
	float OcclusionBiasPerDepth = 0.002f;

	/** The screen smear runs from where the camera was this long ago. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 0.01, ForceUnits = "s"))
	float ScreenSmearTrailSeconds = 0.05f;

	/** Longest screen smear streak (px at ReferenceHeight). */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 0))
	float ScreenSmearMaxLength = 200.f;

	/** How fast a streak fades along its length. Higher fades sooner. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 0.01))
	float ScreenSmearFalloff = 1.5f;

	/** Streak opacity at its head. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 0, ClampMax = 1))
	float ScreenSmearOpacity = 1.f;

	/** View depth (cm) inside which pixels neither smear nor feed streaks. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 0, ForceUnits = "cm"))
	float ScreenSmearNearDepth = 100.f;

	/** Pixels beyond this view depth (cm) streak as if they were at it. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen Smear", meta = (ClampMin = 1, ForceUnits = "cm"))
	float ScreenSmearFarDepth = 5000.f;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
