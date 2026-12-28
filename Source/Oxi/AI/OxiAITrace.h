// ELP 2026

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace OxiAITrace
{
	/**
	 * Returns true when a visibility trace from Start to End hits nothing besides Threat, Enemy and the actors attached to them.
	 * A null Threat or Enemy ignores nothing for it. Returns false for a null World.
	 */
	bool IsTraceClear(const UWorld* World, const FVector& Start, const FVector& End, const AActor* Threat, const AActor* Enemy);
}
