// ELP 2026

#include "AI/OxiAIController.h"
#include "AI/OxiCoverComponent.h"
#include "AI/OxiEnemyProfile.h"
#include "AI/OxiThreatComponent.h"
#include "Components/OxiDamageComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "OxiAIManager.h"
#include "OxiSquad.h"
#include "VisualLogger/VisualLogger.h"

#if WITH_GAMEPLAY_DEBUGGER
static TAutoConsoleVariable<int32> CVarAIDebug(
	TEXT("oxi.ai.debug"),
	0,
	TEXT("Draws AI debug text above each enemy. 0 is off. 1 shows the State Tree state path, profile and squad."),
	ECVF_Cheat
);

// Height of the debug text above the top of the enemy's collision (cm)
static constexpr float DebugOverlayHeightAboveHead = 60.0f;
#endif

AOxiAIController::AOxiAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	StateTreeComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeComponent"));
	StateTreeComponent->SetStartLogicAutomatically(false);

	ThreatComponent = CreateDefaultSubobject<UOxiThreatComponent>(TEXT("ThreatComponent"));
	CoverComponent = CreateDefaultSubobject<UOxiCoverComponent>(TEXT("CoverComponent"));
}

#if WITH_GAMEPLAY_DEBUGGER
void AOxiAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (CVarAIDebug.GetValueOnGameThread() > 0)
	{
		DrawDebugOverlay();
	}
}
#endif

void AOxiAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	APawn* const PossessedPawn = GetPawn();
	if (PossessedPawn == nullptr)
	{
		return;
	}

	AOxiAICharacter* const OxiCharacter = Cast<AOxiAICharacter>(PossessedPawn);
	const UOxiEnemyProfile* const Profile = (OxiCharacter != nullptr) ? OxiCharacter->GetProfile() : nullptr;
	if (Profile == nullptr || Profile->StateTreeRef.IsValid() == false)
	{
		UE_VLOG_UELOG(this, LogOxiAI, Warning, TEXT("%s has no enemy profile with a State Tree. Its AI won't start."),
			*PossessedPawn->GetName());
		return;
	}

	if (UOxiDamageComponent* const DamageComp = PossessedPawn->FindComponentByClass<UOxiDamageComponent>())
	{
		DamageComp->OnDeath.AddUObject(this, &AOxiAIController::OnPawnDeath);
	}

	ThreatComponent->StartChecks(OxiCharacter, Profile);
	if (Profile->bTakesCover)
	{
		CoverComponent->StartChecks(OxiCharacter, Profile, ThreatComponent);
	}

	StateTreeComponent->SetStateTreeReference(Profile->StateTreeRef);
	StateTreeComponent->StartLogic();
}

void AOxiAIController::OnUnPossess()
{
	// Unbinds before Super clears the pawn
	if (const APawn* const PossessedPawn = GetPawn())
	{
		if (UOxiDamageComponent* const DamageComp = PossessedPawn->FindComponentByClass<UOxiDamageComponent>())
		{
			DamageComp->OnDeath.RemoveAll(this);
		}
	}

	ThreatComponent->StopChecks();
	CoverComponent->StopChecks();
	StateTreeComponent->StopLogic(TEXT("Unpossessed"));

	Super::OnUnPossess();
}

void AOxiAIController::OnPawnDeath(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer,
	const EWoundLevel WoundLevel)
{
	DamageComp->OnDeath.RemoveAll(this);
	ThreatComponent->StopChecks();
	CoverComponent->StopChecks();
	StateTreeComponent->StopLogic(TEXT("Death"));
}

#if WITH_GAMEPLAY_DEBUGGER
void AOxiAIController::DrawDebugOverlay() const
{
	AOxiAICharacter* const OxiCharacter = Cast<AOxiAICharacter>(GetPawn());
	if (OxiCharacter == nullptr)
	{
		return;
	}

	const FString StatePath = FString::JoinBy(StateTreeComponent->GetActiveStateNames(), TEXT("/"),
		[](const FName ActiveStateName) { return ActiveStateName.ToString(); });
	const AOxiSquad* const Squad = OxiCharacter->GetSquad();
	const FString SquadText = (Squad != nullptr)
		? FString::Printf(TEXT("%s %s%s"), *Squad->GetActorNameOrLabel(), *UEnum::GetDisplayValueAsText(Squad->GetPosture()).ToString(),
			Squad->IsCovering(OxiCharacter) ? TEXT(" covering") : TEXT(""))
		: FString(TEXT("No squad"));
	const FString Text = FString::Printf(TEXT("%s\n%s\n%s"),
		StatePath.IsEmpty() ? TEXT("Not running") : *StatePath,
		*GetNameSafe(OxiCharacter->GetProfile()),
		*SquadText);

	const FVector TextOffset(0.0f, 0.0f, OxiCharacter->GetSimpleCollisionHalfHeight() + DebugOverlayHeightAboveHead);
	DrawDebugString(GetWorld(), TextOffset, Text, OxiCharacter, FColor::White, 0.0f, true);
}
#endif
