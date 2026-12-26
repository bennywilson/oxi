// ELP 2026

#pragma once

#include "CoreMinimal.h"
#include "OxiAIManager.h"
#include "Tasks/StateTreeAITask.h"
#include "OxiSetAnimStateTask.generated.h"

USTRUCT()
struct FOxiSetAnimStateTaskInstanceData
{
	GENERATED_BODY()

	/** Soldier whose AnimBP state is set. */
	UPROPERTY(EditAnywhere, Category = Context)
	TObjectPtr<AOxiAICharacter> Character = nullptr;

	/** State the AnimBP enters. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	EOxiSoldierAnimState AnimState = EOxiSoldierAnimState::Idle;
};

/** Sets the soldier's AnimBP state when the state is entered. Runs until the state exits. */
USTRUCT(meta = (DisplayName = "Set Anim State", Category = "Oxi"))
struct FOxiSetAnimStateTask : public FStateTreeAITaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FOxiSetAnimStateTaskInstanceData;

	FOxiSetAnimStateTask();

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
