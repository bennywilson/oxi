// ELP 2026

#include "AI/StateTree/OxiFaceThreatTask.h"
#include "AIController.h"
#include "Kismet/GameplayStatics.h"
#include "StateTreeExecutionContext.h"

/** Sets AIController's gameplay focus to the player's pawn. Clears the focus while the player has no pawn. Does nothing for a null AIController. */
static void FocusOnPlayerPawn(AAIController* const AIController)
{
	if (AIController != nullptr)
	{
		AIController->SetFocus(UGameplayStatics::GetPlayerPawn(AIController, 0), EAIFocusPriority::Gameplay);
	}
}

EStateTreeRunStatus FOxiFaceThreatTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FocusOnPlayerPawn(Context.GetInstanceData(*this).AIController);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FOxiFaceThreatTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FocusOnPlayerPawn(Context.GetInstanceData(*this).AIController);
	return EStateTreeRunStatus::Running;
}

void FOxiFaceThreatTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	Context.GetInstanceData(*this).AIController->ClearFocus(EAIFocusPriority::Gameplay);
}
