#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PacBloodThirstyTypes.h"
#include "PacBloodThirstyComponent.generated.h"
// clang-format on

class UPacGridMovementComponent;
class APacGhostManager;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPacAbilityReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPacAbilityPhaseChanged,
                                            EPacBloodThirstyPhase,
                                            Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPacAbilityStun);

// BloodThirsty-Pac: earned with pellets, then a straight run that can not be
// steered. The movement component does the running, the ghost manager does the
// killing; this component owns the rules.
UCLASS(ClassGroup = (PacMan), meta = (BlueprintSpawnableComponent))
class PACMANGAME_API UPacBloodThirstyComponent : public UActorComponent
{
    GENERATED_BODY()

public:

    UPacBloodThirstyComponent();

    void Initialize(UPacGridMovementComponent* InMovement);
    void SetGhostManager(APacGhostManager* InGhostManager);
    void Configure(FPacBloodThirstySettings const & InSettings);

    void NotifyPelletEaten();
    void NotifyPlayerDied();

    // Call from a key, a UI button, the accelerometer... Returns false if the
    // ability can not be used right now (nothing is used up then).
    UFUNCTION(BlueprintCallable, Category = "BloodThirsty")
    bool TryActivate();

    UFUNCTION(BlueprintPure, Category = "BloodThirsty")
    bool IsAbilityRunning() const
    {
        return Phase != EPacBloodThirstyPhase::None;
    }

    UFUNCTION(BlueprintPure, Category = "BloodThirsty")
    bool HasAbility() const
    {
        return Held > 0;
    }

    UFUNCTION(BlueprintPure, Category = "BloodThirsty")
    int32 GetRangeInTiles() const
    {
        return Settings.DashTiles + Settings.BloodthirstyTiles;
    }

    // Placeholder for an in-level arrow GetRangeInTiles() long.
    UFUNCTION(BlueprintCallable, Category = "BloodThirsty")
    void SetRangePreviewVisible(bool bVisible);

    // Bind sound / UI here.
    UPROPERTY(BlueprintAssignable, Category = "BloodThirsty")
    FOnPacAbilityReady OnAbilityReady;

    UPROPERTY(BlueprintAssignable, Category = "BloodThirsty")
    FOnPacAbilityPhaseChanged OnPhaseChanged;

    // Placeholder: Pac-Man ran into a wall during the ability.
    UPROPERTY(BlueprintAssignable, Category = "BloodThirsty")
    FOnPacAbilityStun OnStun;

private:

    void HandleDashTile();
    void HandleDashBlocked();
    void StartPhase(EPacBloodThirstyPhase NewPhase);
    void EndAbility();
    void Stun();
    int32 GetPelletsNeeded() const;
    bool CanEarn() const;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadWrite, Category = "BloodThirsty",
              meta = (AllowPrivateAccess = "true"))
    FPacBloodThirstySettings Settings;

    UPROPERTY(Transient)
    TObjectPtr<UPacGridMovementComponent> Movement;

    UPROPERTY(Transient)
    TObjectPtr<APacGhostManager> GhostManager;

    EPacBloodThirstyPhase Phase = EPacBloodThirstyPhase::None;

    int32 Held           = 0;
    int32 PelletProgress = 0;
    int32 PhaseTilesLeft = 0;
    // Abilities earned; a level restart resets everything.
    int32 EarnedThisLevel = 0;
    int32 EarnedThisLife  = 0;
};
