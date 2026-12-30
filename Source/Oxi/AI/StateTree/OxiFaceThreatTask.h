// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "Tasks/StateTreeAITask.h"
#include "OxiFaceThreatTask.generated.h"

class AAIController;

USTRUCT()
struct FOxiFaceThreatTaskInstanceData
{
	GENERATED_BODY()

	/** Controller whose gameplay focus follows the player's pawn. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AAIController> AIController = nullptr;
};

/**
 * Keeps the controller's gameplay focus on the player's pawn while the state is active and clears it on exit. Runs until the state exits.
 * Turning the pawn requires bUseControllerDesiredRotation or bUseControllerRotationYaw.
 */
USTRUCT(meta = (DisplayName = "Face Threat", Category = "Oxi"))
struct FOxiFaceThreatTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiFaceThreatTaskInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
