// ELP 2022

#pragma once

#include "CoreMinimal.h"
#include "OxiCharacter.h"
#include "OxiCover.h"

#include "OxiAIManager.generated.h"

class UOxiEnemyProfile;
struct FOxiCoverQuery;
struct FOxiCoverSpotScore;

DECLARE_LOG_CATEGORY_EXTERN(LogOxiAI, Warning, All);

extern TAutoConsoleVariable<int32> CVarCoverDebug;
extern TAutoConsoleVariable<int32> CVarCoverSpotDebug;
extern TAutoConsoleVariable<int32> CVarEnableAI;

/** States of the soldier AnimBP. Values and names match the Blueprint enum HH_Soldier_AnimState. */
UENUM()
enum class EOxiSoldierAnimState : uint8
{
	Idle,
	Dead,
	RunStraight,
	TakeCoverCrouching,
	ShootOverCoverCrouching,
	ReloadCrouching,
	TakeCoverStanding,
	LeanRightStanding,
	LeanLeftStanding,
	ReloadStanding,
	HoldPositionStanding,
	HoldPositionCrouching,
	StandingAimNoShooting,
};

/**
 *
 */
UCLASS(BlueprintType)
class OXI_API AOxiAICharacter : public AOxiCharacter
{
	GENERATED_BODY()

public:
	AOxiAICharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;

	/** Returns this enemy's profile, or null if it has none. */
	UOxiEnemyProfile* GetProfile() const { return Profile; }

	/** Returns the first weapon attached to this enemy, or null without one. */
	class AOxiWeapon* GetWeapon() const;

	/** Returns true when this enemy's latest move reached its goal. False without an AI controller. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "AI")
	bool HasReachedDestination() const;

	/**
	 * Returns the chance (0 to 1) that this enemy starts a push on an opening: the profile's PushWeight scaled by the squad's posture.
	 * 1 while oxi.ai.dash forces rushes. 0 without a profile.
	 */
	float GetPushChance() const;

	/** Sets this enemy's profile. Null clears it. */
	void SetProfile(UOxiEnemyProfile* const NewProfile) { Profile = NewProfile; }

	/** Sets the AnimBP's AnimState variable. Does nothing if the AnimBP has no AnimState variable. */
	void SetSoldierAnimState(const EOxiSoldierAnimState NewState);

	/**
	 * Sets the AnimBP's RunBlend variable (clamped to -1..1). -1 blends fully to strafing left, 0 runs straight and
	 * 1 blends fully to strafing right. Does nothing if the AnimBP has no RunBlend variable.
	 */
	void SetSoldierRunBlend(const float NewRunBlend);

	/** Plays the profile's dash cue sound and outlines this enemy with the profile's cue style until EndDashCue. Does nothing while a cue runs. */
	void StartDashCue();

	/** Restores the outline StartDashCue replaced. Does nothing without a running cue. */
	void EndDashCue();

	/** Returns the distance within which this enemy notices a visible threat (cm). 0 alerts this enemy when the AI starts. */
	float GetAlertRadius() const { return AlertRadius; }

	/** Returns the time this enemy waits after a squadmate's alert before joining in (s). */
	float GetAlertDelay() const { return AlertDelay; }

	/** Sets AlertRadius (cm) and AlertDelay (s), both clamped to 0. Takes effect when the AI starts. */
	void SetAlertSettings(const float InAlertRadius, const float InAlertDelay);

	/** Called when this enemy notices the threat, takes a hit, or a squadmate's alert arrives. */
	UFUNCTION(BlueprintImplementableEvent, Category = "AI")
	void OnAlerted();

private:
	/** Logs an error if the AnimBP's AnimState enum doesn't match EOxiSoldierAnimState by value and name. */
	void LogSoldierAnimStateMismatch() const;

	/** Outlined components and their stencil values before the dash cue. Empty without a running cue. */
	TArray<TPair<TWeakObjectPtr<UPrimitiveComponent>, int32>> DashCueSavedStencils;

	/** A dash cue is running. */
	bool bDashCueActive = false;

	/** Behavior and tuning for this enemy. */
	UPROPERTY(EditAnywhere, Category = "AI")
	TObjectPtr<UOxiEnemyProfile> Profile;

	/** Distance within which this enemy notices a visible threat (cm). 0 alerts this enemy when the AI starts. */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (ClampMin = "0", Units = "cm"))
	float AlertRadius = 0.0f;

	/** Time this enemy waits after a squadmate's alert before joining in (s). */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (ClampMin = "0", Units = "s"))
	float AlertDelay = 0.0f;
};

/**
 *
 */
UCLASS()
class OXI_API UOxiAIManager : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void RegisterSquad(class AOxiSquad* const Squad);
	void UnregisterSquad(AOxiSquad* const Squad);

	uint32 RegisterCover(AOxiCover* const Cover);
	void UnregisterCover(AOxiCover* const Cover);

	void RegisterPlayer(AOxiFirstPersonCharacter* const Player);
	void UnregisterPlayer(AOxiFirstPersonCharacter* const Player);

	const TArray<AOxiFirstPersonCharacter*> GetPlayerList() const { return PlayerList; }

	/**
	 * Rates every registered cover spot for Query and fills OutScores with one result per spot.
	 * Returns the index in OutScores of the best spot with a checked navigation path.
	 * Returns INDEX_NONE without a querier, threat or navigation data, or when no spot passes every gate.
	 */
	int32 FindCoverSpot(const FOxiCoverQuery& Query, TArray<FOxiCoverSpotScore>& OutScores) const;

	/**
	 * Rates Spot on Cover for Query with every gate and term except the path check. Query must have a querier and a threat.
	 * Returns a result with a null Spot when Cover or Spot is null.
	 */
	FOxiCoverSpotScore RateCoverSpot(const FOxiCoverQuery& Query, AOxiCover* Cover, UOxiCoverSpotComponent* Spot) const;

	/** Gives Shooter a shoot token. Returns true when Shooter holds one, false when oxi.ai.maxshooters others hold them or Shooter is null. */
	bool TryTakeShootToken(const AActor* Shooter);

	/** Returns Shooter's shoot token. Does nothing when Shooter holds none or is null. */
	void ReleaseShootToken(const AActor* Shooter);

	/** Returns true when no other enemy is pushing and Pusher's push cooldown has passed. False for a null Pusher. */
	bool CanPush(const AActor* Pusher) const;

	/**
	 * Rolls Weight for Pusher to start a push when CanPush allows one. On success Pusher holds the push and waits Cooldown seconds
	 * before the next. On a failed roll Pusher waits RetryTime seconds before rolling again. Returns true when the push starts.
	 */
	bool TryStartPush(const AActor* Pusher, const float Weight, const float Cooldown, const float RetryTime);

	/** Ends Pusher's push. Does nothing when Pusher isn't pushing or is null. */
	void EndPush(const AActor* Pusher);

	/** Lets Dasher start a dash chain when none started level-wide within oxi.ai.dashgap seconds. Returns true when granted. */
	bool TryStartDashChain(const AActor* Dasher);

	TArray<AOxiCover*>& GetCoverList() { return CoverList; }

	uint32 GetNextCoverIndex() const { return NextCoverIndex; }

	uint32 GetCurrentCoverVisTest() const { return CurrentCoverVisTest; }

protected:
	UPROPERTY(Transient)
	TArray<AOxiFirstPersonCharacter*> PlayerList;

	UPROPERTY(Transient)
	TArray<AOxiSquad*> SquadList;

	/** World time after which the next dash chain may start (s). */
	double NextDashChainTime = 0.0;

	UPROPERTY(Transient, BlueprintReadOnly)
	TArray<AOxiCover*> CoverList;

	int32 CurrentCoverToTrace;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** Frees every shoot, push and dash token when a map loads for this game instance. */
	void OnPostLoadMap(UWorld* LoadedWorld);

	void DrawDebugInfo();

	void DebugDrawPlayerCells();

	int32 NextCoverIndex = 1;
	int32 CurrentCoverVisTest = 1;

	/** Enemies holding a shoot token. */
	TArray<TWeakObjectPtr<const AActor>> ShootTokenHolders;

	/** Enemy pushing. Null when no one is. */
	TWeakObjectPtr<const AActor> Pusher;

	/** World time before which each enemy may not start a push (s). */
	TMap<TWeakObjectPtr<const AActor>, double> NextPushTimes;

public:
	const static int VisCellWidth = 16 * 3;
	const static int HalfVisCellWidth = VisCellWidth / 2;
	const static int VisCellsAcross = 4;
	const static int HalfVisCellsAcross = VisCellsAcross / 2;
};

extern UOxiAIManager * GetOxiAIManager(UObject* const WorldContextObject);