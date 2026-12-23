// OXI 2026

#include "OxiOutlineSmearDebugActor.h"
#include "Oxi.h"
#include "OxiOutlineSubsystem.h"
#include "Components/SceneComponent.h"

AOxiOutlineSmearDebugActor::AOxiOutlineSmearDebugActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOxiOutlineSmearDebugActor::BeginPlay()
{
	Super::BeginPlay();

	for (AActor* Target : Targets)
	{
		if (Target && !UOxiOutlineLibrary::StartOutlineHeldSmear(Target, TrailOffset))
		{
			UE_LOG(LogOxi, Warning, TEXT("OxiOutlineSmearDebugActor: could not hold a smear on '%s'."), *Target->GetName());
		}
	}
}

void AOxiOutlineSmearDebugActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (AActor* Target : Targets)
	{
		if (Target)
		{
			UOxiOutlineLibrary::StopOutlineSmear(Target);
		}
	}

	Super::EndPlay(EndPlayReason);
}
