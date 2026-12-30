// ELP 2026

#include "AI/StateTree/OxiSetAnimStateTask.h"
#include "StateTreeExecutionContext.h"

FOxiSetAnimStateTask::FOxiSetAnimStateTask()
{
	bShouldCallTick = false;
}

EStateTreeRunStatus FOxiSetAnimStateTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.Character->SetSoldierAnimState(InstanceData.AnimState);
	return EStateTreeRunStatus::Running;
}
