// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "OxiAIController.generated.h"

class UOxiCoverComponent;
class UOxiDamageComponent;
class UOxiThreatComponent;
class UStateTreeAIComponent;
enum EWoundLevel : uint8;

/** Runs the State Tree, threat checks and cover checks from the possessed enemy's profile. All stop when the enemy dies or is unpossessed. */
UCLASS()
class OXI_API AOxiAIController : public AAIController
{
	GENERATED_BODY()

public:
	AOxiAIController(const FObjectInitializer& ObjectInitializer);

#if WITH_GAMEPLAY_DEBUGGER
	virtual void Tick(float DeltaSeconds) override;
#endif

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	void OnPawnDeath(UOxiDamageComponent* const DamageComp, AActor* const Victim, AActor* const Killer, const EWoundLevel WoundLevel);

#if WITH_GAMEPLAY_DEBUGGER
	/** Draws the enemy's State Tree state path, profile and squad above his head for one frame. */
	void DrawDebugOverlay() const;
#endif

	/** Runs the profile's State Tree. Starts only on possess. */
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UStateTreeAIComponent> StateTreeComponent;

	/** Measures the threat to the possessed enemy. Starts only on possess. */
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UOxiThreatComponent> ThreatComponent;

	/** Keeps the possessed enemy's cover choice current. Starts only on possess. */
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UOxiCoverComponent> CoverComponent;
};
