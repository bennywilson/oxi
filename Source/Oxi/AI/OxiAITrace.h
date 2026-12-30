// ELP 2026

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace OxiAITrace
{
	/**
	 * Returns true when nothing blocks a visibility trace from Start to End.
	 * The trace ignores Threat, Soldier and all actors attached to them.
	 * Threat and Soldier may be null. Returns false for a null World.
	 */
	bool IsTraceClear(const UWorld* World, const FVector& Start, const FVector& End, const AActor* Threat, const AActor* Soldier);
}
