// OXI 2026

#pragma once

#include "CoreMinimal.h"
#include "RenderGraphResources.h"
#include "SceneViewExtension.h"
#include "ScreenPass.h"

#include <atomic>

// Mirrors FOxiOutlineStyle in OxiOutline.usf. The palette is indexed directly by custom stencil value.
struct FOxiOutlineStyleGPU
{
	FVector4f ColorDim = FVector4f::Zero();			// rgb line color, a dim amount
	FVector4f EmissiveFloor = FVector4f::Zero();	// rgb emissive (color * intensity), a minimum brightness when dimmed
	FVector4f Width = FVector4f::Zero();			// x width (px @ reference height), y width at far distance, z interior line scale, w opacity
	FVector4f Misc = FVector4f::Zero();				// x focus influence, yzw unused
	FUintVector4 Flags = FUintVector4(0, 0, 0, 0);	// x EOxiOutlineFlags
};

namespace EOxiOutlineFlags
{
	enum : uint32
	{
		Enabled			= 1 << 0,
		ThroughWalls	= 1 << 1,
		InteriorLines	= 1 << 2,
	};
}

struct FOxiOutlineGlobals
{
	// Width eases from Width to MinWidth between these view depths (cm).
	float NearDistance = 500.f;
	float FarDistance = 4000.f;

	// Widths are authored in pixels at this vertical resolution.
	float ReferenceHeight = 1080.f;

	// Hard cap on authored width (px @ reference height). Bounds the search radius, so it bounds the cost.
	float MaxWidth = 8.f;

	// Depth gap needed before a nearer part of an object draws a line over a farther part (self-overlap / touching styles).
	// Threshold = SelfOverlapDepth + SelfOverlapDepthPerPixel * Depth * PixelDistance.
	float SelfOverlapDepth = 3.f;
	float SelfOverlapDepthPerPixel = 0.01f;

	// Slack when comparing custom depth against scene depth to decide whether an outlined surface is visible.
	float OcclusionBias = 1.f;
	float OcclusionBiasPerDepth = 0.002f;
};

/**
 * One dash trail. A dash is a teleport, so there is no motion for the renderer to find: gameplay says where the
 * object came from and how strong the trail is, and the renderer projects that into screen space per view.
 */
struct FOxiOutlineSmear
{
	FVector Start = FVector::ZeroVector;	// world position the trail runs from
	FVector End = FVector::ZeroVector;		// where the object is now
	float Radius = 0.f;						// object's horizontal world radius: the width of a swept-band trail
	FBox ObjectBounds = FBox(ForceInit);	// object's world bounds now, so the trail's screen rect covers all of it
	float Strength = 1.f;					// fades to 0 as the dash ends, or as a moving object slows down
	float Falloff = 1.5f;					// how fast ink fades along the trail
	float Opacity = 1.f;
	float Taper = 0.4f;						// how much narrower the trail is at its far end
	float MaxLength = 160.f;				// px at the reference height
	float SceneColor = 0.f;					// how much of the object's lit color the trail carries instead of ink
	uint32 Stencil = 0;						// custom stencil value this trail belongs to
};

/**
 * A smear over the whole view. Each pixel smears toward where its surface reprojects when viewed from CameraStart.
 * Reprojection keeps the current view rotation.
 */
struct FOxiScreenSmear
{
	FVector CameraStart = FVector::ZeroVector;	// world position the camera moved from
	float Strength = 0.f;						// 0 to 1. 0 draws nothing.
	float MaxLength = 200.f;					// longest smear (px at the reference height)
	float Falloff = 1.5f;						// how fast a smear fades along its length
	float Opacity = 1.f;						// smear opacity at its head
	float NearDepth = 100.f;					// pixels nearer than this view depth (cm) neither smear nor feed other smears
	float FarDepth = 5000.f;					// pixels beyond this view depth (cm) smear as if they were at it
};

/**
 * Post-process outlines driven by custom depth + custom stencil.
 * Runs before TSR/DOF/motion blur/bloom, so lines get anti-aliased with the scene, emissive lines bloom,
 * and after-DOF translucency (most particles) is composited over them.
 * Also draws the screen smear after TSR and before bloom.
 */
class OXIRENDERING_API FOxiOutlineSceneViewExtension : public FSceneViewExtensionBase
{
public:
	FOxiOutlineSceneViewExtension(const FAutoRegister& AutoRegister);

	/** Game thread. Styles are indexed by stencil value (0 is always "no outline"). */
	void SetPalette_GameThread(TArray<FOxiOutlineStyleGPU> InStyles, const FOxiOutlineGlobals& InGlobals);

	/**
	 * Game thread. Tints styles that opt in (focus influence > 0) toward a color, for things like
	 * weapon-specific highlights while aiming. Amount is usually the aim blend, so it can be driven per frame.
	 */
	void SetFocus_GameThread(const FLinearColor& InColor, float InEmissiveIntensity, float InAmount);

	/** Game thread. Replaces the set of dash trails being drawn. */
	void SetSmears_GameThread(TArray<FOxiOutlineSmear> InSmears);

	/** Game thread. Replaces the screen smear. */
	void SetScreenSmear_GameThread(const FOxiScreenSmear& InScreenSmear);

	virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& InViewFamily) override;
	virtual void PrePostProcessPass_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& View, const FPostProcessingInputs& Inputs) override;
	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled) override;

protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

private:
	/**
	 * Lines are found before post processing, where custom depth, the GBuffer and scene color all line up at
	 * render resolution, but they are composited later. Writing them into scene color any earlier would feed
	 * them to Lumen's screen traces next frame, and emissive outlines would light the scene like GI.
	 */
	struct FPendingOutline
	{
		const FSceneView* View = nullptr;
		FRDGTextureRef Texture = nullptr;
		FIntRect ViewRect;
	};

	FScreenPassTexture Composite_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& View, const struct FPostProcessMaterialInputs& Inputs);

	/** True when the screen smear is on and the view is a perspective game view. Captures return false. */
	bool ShouldDrawScreenSmear_RenderThread(const FSceneView& View) const;
	FScreenPassTexture AddScreenSmearPass_RenderThread(
		FRDGBuilder& GraphBuilder, const FSceneView& View, const struct FPostProcessMaterialInputs& Inputs);

	TArray<FPendingOutline, TInlineAllocator<2>> PendingOutlines_RenderThread;

	std::atomic<bool> bHasStyles = false;
	std::atomic<bool> bScreenSmearActive = false;

	FVector4f FocusColor_GameThread = FVector4f::Zero();
	float FocusAmount_GameThread = 0.f;

	TArray<FOxiOutlineStyleGPU> Styles_RenderThread;
	FOxiOutlineGlobals Globals_RenderThread;
	float MaxStyleWidth_RenderThread = 0.f;
	TArray<FOxiOutlineSmear> Smears_RenderThread;
	FOxiScreenSmear ScreenSmear_RenderThread;

	FVector4f FocusColor_RenderThread = FVector4f::Zero();	// rgb focus color, a emissive intensity
	float FocusAmount_RenderThread = 0.f;
};
