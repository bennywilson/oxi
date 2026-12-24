// ELP 2023


#include "OxiAbility.h"

static TAutoConsoleVariable<int32> CVarAbilityDebug(
	TEXT("oxi.abilityDebug"),
	0,
	TEXT("Show debug squad indo"),
	ECVF_Cheat
);

/**
 *
 */
UOxiAbility::UOxiAbility()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

/**
 *
 */
void UOxiAbility::BeginPlay()
{
	Super::BeginPlay();
	check(MinCoolDownSec >= 0 && MaxCoolDownSec >= MinCoolDownSec);

	bIsRunning = false;
	NextUseAllowedTimeSec = 0.0;
	SetAvailableUses(GetMaxUses());
	SetActive(false);
}

/**
 *
 */
void UOxiAbility::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}

	Super::EndPlay(EndPlayReason);
}

/**
 *
 */
void UOxiAbility::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

/**
 *
 */
EOxiAbilityFailReason UOxiAbility::CanStartAbility() const
{
	if (bIsRunning)
	{
		return EOxiAbilityFailReason::AlreadyRunning;
	}

	if (AvailableUses <= 0 || GetWorld()->GetTimeSeconds() < NextUseAllowedTimeSec)
	{
		return EOxiAbilityFailReason::CoolDown;
	}

	return NativeCanStartAbility();
}

/**
 *
 */
EOxiAbilityFailReason UOxiAbility::StartAbility()
{
	const EOxiAbilityFailReason failReason = CanStartAbility();
	if (failReason != EOxiAbilityFailReason::Succeeded)
	{
		return failReason;
	}

	bIsRunning = true;
	AbilityStartTimeSec = GetWorld()->GetTimeSeconds();
	AbilityDurationSec = GetRunDuration();

	SetAvailableUses(AvailableUses - 1);
	StartRechargeIfNeeded();

	NativeStartAbility();
	StartAbility_Internal();

	// The start events above may already have stopped it.
	if (bIsRunning)
	{
		if (AbilityDurationSec > 0.0f)
		{
			GetWorld()->GetTimerManager().SetTimer(DurationTimerHandle, this, &UOxiAbility::OnDurationFinished, AbilityDurationSec, false);
		}
		else
		{
			// SetTimer ignores a zero rate.
			StopAbility(EOxiAbilityStopReason::Finished);
		}
	}

	return EOxiAbilityFailReason::Succeeded;
}

/**
 *
 */
void UOxiAbility::OnDurationFinished()
{
	StopAbility(EOxiAbilityStopReason::Finished);
}

/**
 *
 */
void UOxiAbility::StopAbility(const EOxiAbilityStopReason stopReason)
{
	if (!bIsRunning)
	{
		return;
	}

	bIsRunning = false;
	GetWorld()->GetTimerManager().ClearTimer(DurationTimerHandle);
	NextUseAllowedTimeSec = GetWorld()->GetTimeSeconds() + FMath::Max(SecondsBetweenCharges, 0.0f);

	NativeStopAbility(stopReason);
	StopAbility_Internal(stopReason);

	AbilityStartTimeSec = 0;
}

/**
 *
 */
void UOxiAbility::SetAvailableUses(const int32 NewAvailableUses)
{
	AvailableUses = FMath::Clamp(NewAvailableUses, 0, GetMaxUses());
	CurrentNumOfCharges = (MaxNumCharges > 0) ? AvailableUses : 0;
}

/**
 *
 */
void UOxiAbility::StartRechargeIfNeeded()
{
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	if (AvailableUses >= GetMaxUses() || TimerManager.IsTimerActive(RechargeTimerHandle))
	{
		return;
	}

	const float RechargeSec = FMath::RandRange(MinCoolDownSec, MaxCoolDownSec);
	if (RechargeSec <= 0.0f)
	{
		OnRechargeFinished();
		return;
	}

	TimerManager.SetTimer(RechargeTimerHandle, this, &UOxiAbility::OnRechargeFinished, RechargeSec, false);
}

/**
 *
 */
void UOxiAbility::OnRechargeFinished()
{
	const bool bWasEmpty = (AvailableUses == 0);
	SetAvailableUses(AvailableUses + 1);

	if (bWasEmpty)
	{
		CoolDownFinished_Internal();
	}

	StartRechargeIfNeeded();
}

/**
 *
 */
EOxiAbilityState UOxiAbility::GetAbilityState() const
{
	if (bIsRunning)
	{
		return EOxiAbilityState::Running;
	}

	if (AvailableUses <= 0)
	{
		return EOxiAbilityState::CoolDown;
	}

	if (GetWorld()->GetTimeSeconds() < NextUseAllowedTimeSec)
	{
		return EOxiAbilityState::ChargeCoolDown;
	}

	return EOxiAbilityState::Ready;
}

/**
 *
 */
float UOxiAbility::GetNormalizedRunningTime()
{
	if (!bIsRunning || AbilityDurationSec <= 0.0f)
	{
		return bIsRunning ? 1.0f : 0.0f;
	}

	const float curTime = GetWorld()->GetTimeSeconds();
	return FMath::Clamp((curTime - AbilityStartTimeSec) / AbilityDurationSec, 0.0f, 1.0f);
}

/**
 *
 */
UOxiAbilitySystem::UOxiAbilitySystem()
{
	PrimaryComponentTick.bCanEverTick = true;
}

/**
 *
 */
void UOxiAbilitySystem::BeginPlay()
{
	Super::BeginPlay();

}

/**
 *
 */
void UOxiAbilitySystem::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

/**
 *
 */
const UOxiAbility* UOxiAbilitySystem::GetAbilityByType(const EOxiAbilityType abilityType)
{
	for (int i = 0; i < AbilitiesList.Num(); i++)
	{
		const UOxiAbility* const curAbility = AbilitiesList[i];
		if (curAbility->GetAbilityType() == abilityType)
		{
			return curAbility;
		}
	}

	return nullptr;
}

/**
 *
 */
TArray<UOxiAbility*> UOxiAbilitySystem::GetAbilitiesByType(const EOxiAbilityType abilityType)
{
	TArray<UOxiAbility*> returnList;

	for (int i = 0; i < AbilitiesList.Num(); i++)
	{
		UOxiAbility* const curAbility = AbilitiesList[i];
		if (curAbility->GetAbilityType() == abilityType)
		{
			returnList.Add(curAbility);
		}
	}

	return returnList;
}
