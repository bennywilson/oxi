// ELP 2022

#include "OxiAIManager.h"
#include "AI/OxiAIController.h"
#include "Animation/AnimInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Components/OxiHumanDamageComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY(LogOxiAI);

// Variable names in the soldier AnimBP
static const TCHAR* const SoldierAnimStateVariable = TEXT("AnimState");
static const TCHAR* const SoldierRunBlendVariable = TEXT("RunBlend");

/** Toggles onscreen AI debugging information */
TAutoConsoleVariable<int32> CVarCoverDebug(
	TEXT("oxi.coverdebug"),

	-1,
	TEXT("Show debug cover info. 0 Shows all.  Otherwise the # indicates a specific cover to display"),
	ECVF_Cheat
);

TAutoConsoleVariable<int32> CVarCoverSpotDebug(
	TEXT("oxi.coverspotdebug"),
	-1,
	TEXT("Show debug cover spot info. 0 Shows all.  Otherwise the # indicates a specific cover spor to display"),
	ECVF_Cheat
);

TAutoConsoleVariable<int32> CVarEnableAI(
	TEXT("oxi.enableai"),
	1,
	TEXT("AI will stop spawning if this flag is enabled"),
	ECVF_Cheat
);

/**
 *
 */
UOxiAIManager* GetOxiAIManager(UObject* const WorldContextObject)
{
	UGameInstance* const GameInst = UGameplayStatics::GetGameInstance(WorldContextObject);
	check(GameInst);

	return GameInst->GetSubsystem<UOxiAIManager>();
}

/**
 *
 */
AOxiCover* UOxiAIManager::FindNearestUnusedCover(const FVector& testPoint)
{
	const FVector2D testPt2D(testPoint.X, testPoint.Y);
	float closestCoverDistSqr = FLT_MAX;
	int closestCoverIdx = -1;
	for (int iCover = 0; iCover < CoverList.Num(); iCover++)
	{
		AOxiCover* const currentCover = CoverList[iCover];
		if (currentCover->GetNumUsers() > 0)
		{
			continue;
		}

		if (currentCover->GetCoverProtectionLevel() == EOxiCoverProtectionLevel::Broken)
		{
			continue;
		}

		const FVector2D currCoverPt2D(currentCover->GetActorLocation().X, currentCover->GetActorLocation().Y);
		const float coverDistSqr = FVector2D::DistSquared(currCoverPt2D, testPt2D);
		if (coverDistSqr < closestCoverDistSqr)
		{
			closestCoverIdx = iCover;
			closestCoverDistSqr = coverDistSqr;
		}
	}

	if (closestCoverIdx == -1)
	{
		return nullptr;
	}

	return CoverList[closestCoverIdx];
}

/**
 *
 */
void UOxiAIManager::FindCoverWithinRadius(TArray<AOxiCover*>& cover, const FVector& searchCenter, const float radius)
{
	check(cover.Num() == 0);

	const FVector2D searchCenter2D(searchCenter.X, searchCenter.Y);
	const float radiusSqr = radius * radius;

	for (int iCover = 0; iCover < CoverList.Num(); iCover++)
	{
		AOxiCover* const currentCover = CoverList[iCover];
		if (currentCover->GetNumUsers() > 0)
		{
			continue;
		}

		if (currentCover->GetCoverProtectionLevel() == EOxiCoverProtectionLevel::Broken)
		{
			continue;
		}

		const FVector2D actorLocation2D(currentCover->GetActorLocation().X, currentCover->GetActorLocation().Y);
		const float CoverDist = FVector2D::DistSquared(searchCenter2D, actorLocation2D);
		if (CoverDist < radiusSqr)
		{
			cover.Add(currentCover);
		}
	}
}

/**
 *
 */
AOxiAICharacter::AOxiAICharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AIControllerClass = AOxiAIController::StaticClass();
}

/**
 *
 */
void AOxiAICharacter::BeginPlay()
{
	Super::BeginPlay();

	LogSoldierAnimStateMismatch();
}

/** Returns AnimInstance's property named PropertyName, or null if AnimInstance is null or has no such property. */
template <typename PropertyType>
static PropertyType* FindAnimInstanceProperty(const UAnimInstance* const AnimInstance, const TCHAR* const PropertyName)
{
	return (AnimInstance != nullptr) ? FindFProperty<PropertyType>(AnimInstance->GetClass(), PropertyName) : nullptr;
}

/**
 *
 */
void AOxiAICharacter::SetSoldierAnimState(const EOxiSoldierAnimState NewState)
{
	UAnimInstance* const AnimInstance = GetMesh()->GetAnimInstance();
	const FByteProperty* const AnimStateProperty = FindAnimInstanceProperty<FByteProperty>(AnimInstance, SoldierAnimStateVariable);
	if (AnimStateProperty != nullptr)
	{
		AnimStateProperty->SetPropertyValue_InContainer(AnimInstance, static_cast<uint8>(NewState));
	}
}

/**
 *
 */
void AOxiAICharacter::SetSoldierRunBlend(const float NewRunBlend)
{
	UAnimInstance* const AnimInstance = GetMesh()->GetAnimInstance();
	const FDoubleProperty* const RunBlendProperty = FindAnimInstanceProperty<FDoubleProperty>(AnimInstance, SoldierRunBlendVariable);
	if (RunBlendProperty != nullptr)
	{
		RunBlendProperty->SetPropertyValue_InContainer(AnimInstance, FMath::Clamp(NewRunBlend, -1.0f, 1.0f));
	}
}

/** Returns Name with every character that isn't a letter or digit removed. */
static FString StripToAlphanumeric(const FString& Name)
{
	FString Result;
	for (const TCHAR Character : Name)
	{
		if (FChar::IsAlnum(Character))
		{
			Result.AppendChar(Character);
		}
	}
	return Result;
}

/**
 *
 */
void AOxiAICharacter::LogSoldierAnimStateMismatch() const
{
	const FByteProperty* const AnimStateProperty =
		FindAnimInstanceProperty<FByteProperty>(GetMesh()->GetAnimInstance(), SoldierAnimStateVariable);
	if (AnimStateProperty == nullptr || AnimStateProperty->Enum == nullptr)
	{
		return;
	}

	const UEnum* const BlueprintEnum = AnimStateProperty->Enum;
	const UEnum* const NativeEnum = StaticEnum<EOxiSoldierAnimState>();
	bool bMatches = (BlueprintEnum->NumEnums() == NativeEnum->NumEnums());

	// NumEnums counts the _MAX entry
	for (int32 NativeIndex = 0; bMatches && NativeIndex < NativeEnum->NumEnums() - 1; NativeIndex++)
	{
		const int32 BlueprintIndex = BlueprintEnum->GetIndexByValue(NativeEnum->GetValueByIndex(NativeIndex));
		bMatches = (BlueprintIndex != INDEX_NONE)
			&& StripToAlphanumeric(BlueprintEnum->GetDisplayNameTextByIndex(BlueprintIndex).ToString())
				.Equals(NativeEnum->GetNameStringByIndex(NativeIndex), ESearchCase::IgnoreCase);
	}

	UE_CLOG(bMatches == false, LogOxiAI, Error, TEXT("%s doesn't match EOxiSoldierAnimState. Update the C++ enum to match it."),
		*BlueprintEnum->GetName());
}

/**
 *
 */
void UOxiAIManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentCoverToTrace = 0;
}

/**
 * 
 */
void UOxiAIManager::RegisterSquad(AOxiSquad* const Squad)
{
	SquadList.Add(Squad);
}

/**
 * 
 */
void UOxiAIManager::UnregisterSquad(AOxiSquad* const Squad)
{
	SquadList.Remove(Squad);
}

/**
 *
 */
uint32 UOxiAIManager::RegisterCover(AOxiCover* const Squad)
{
	CoverList.Add(Squad);
	
	uint32 coverIdx = NextCoverIndex;
	NextCoverIndex++;
	return coverIdx;
}

/**
 *
 */
void UOxiAIManager::UnregisterCover(AOxiCover* const Squad)
{
	CoverList.Remove(Squad);
}

/**
 *
 */
void UOxiAIManager::RegisterPlayer(AOxiFirstPersonCharacter* const Player)
{
	PlayerList.Add(Player);
}

/**
 *
 */
void UOxiAIManager::UnregisterPlayer(AOxiFirstPersonCharacter* const Player)
{
	PlayerList.Remove(Player);
}

/**
 *
 */
void UOxiAIManager::Tick(float DeltaTime)
{
	if (PlayerList.Num() == 0)
	{
		return;
	}

	CurrentCoverVisTest++;
	if (CurrentCoverVisTest > CoverList.Num())
	{
		CurrentCoverVisTest = 1;
	}

	// Debug Drawing
	DrawDebugInfo();

	DebugDrawPlayerCells();
}

/**
 *
 */
TStatId UOxiAIManager::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOxiAIManager, STATGROUP_Tickables);
}

/**
 *
 */
void UOxiAIManager::DrawDebugInfo()
{
}

/**
 *
 */
void UOxiAIManager::DebugDrawPlayerCells()
{
	if (CVarCoverDebug.GetValueOnGameThread() < 0)
	{
		return;
	}

	if (PlayerList.Num() == 0)
	{
		return;
	}

	// Draw Player Cells
	const FVector basePos = PlayerList[0]->GetActorLocation();
	const int xIdx = ((int)basePos.X);
	const int yIdx = ((int)basePos.Y);

	const float startOffset = -((VisCellWidth * HalfVisCellsAcross) - (VisCellWidth * 0.5f));
	
	for (int y = 0; y < VisCellsAcross; y++)
	{
		const float yPos = basePos.Y + startOffset + (y * VisCellWidth);
		for (int x = 0; x < VisCellsAcross; x++)
		{
			const float xPos = basePos.X + startOffset + (x * VisCellWidth);

			DrawDebugBox(GetWorld(), FVector(xPos, yPos, basePos.Z), FVector(HalfVisCellWidth, HalfVisCellWidth, 0), FColor::Green, false, -1.0f, 0, 0.35f);
		}
	}
}