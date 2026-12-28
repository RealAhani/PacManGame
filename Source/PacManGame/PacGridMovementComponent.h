// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "GameFramework/PawnMovementComponent.h"
#include "PacGridTypes.h"
#include "PacGridMovementComponent.generated.h"
// clang-format on

class APacMaze;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnGridPositionChanged, FPacGridPosition const &);
DECLARE_MULTICAST_DELEGATE(FOnPacDashEvent);

UCLASS(ClassGroup = (PacMan), meta = (BlueprintSpawnableComponent))
class PACMANGAME_API UPacGridMovementComponent : public UPawnMovementComponent
{
    GENERATED_BODY()

public:

    // -------------------- functions --------------------
    UPacGridMovementComponent();
    void ReStartMovementComponent();

    void SetDesiredDirection(EPacDirection Direction);

    FPacGridPosition GetCurrentGridPosition() const;
    EPacDirection    GetCurrentDirection() const;
    bool             GetMovementBlocked() const;

    // A pellet was eaten: slow down for the next PelletSlowTiles tiles.
    void NotifyPelletEaten();
    // Speed with all modifiers applied (ignores standing still).
    UFUNCTION(BlueprintPure, Category = "Grid Movement|Speed")
    float GetCurrentSpeed() const;

    // While set, Pac-Man cannot step from the ghost house onto its door, open
    // or not.
    void SetHouseExitBlocked(bool const bBlocked)
    {
        bHouseExitBlocked = bBlocked;
    }


    // A dash: straight ahead, input ignored, speed = base * multiplier.
    void BeginDash();
    void EndDash()
    {
        bDashing = false;
    }
    void SetDashSpeedMultiplier(float const Multiplier)
    {
        DashSpeedMultiplier = Multiplier;
    }
    bool IsDashing() const
    {
        return bDashing;
    }
    bool IsMovementEnabled() const
    {
        return bMovementEnabled;
    }

    // Fired several times per tile, so contacts can not be skipped at speed.
    FOnPacDashEvent OnDashStep;
    // A whole tile of the dash is done.
    FOnPacDashEvent OnDashTile;
    // The dash ran into something it can not enter.
    FOnPacDashEvent OnDashBlocked;

    void InitializeMaze(APacMaze* InMaze);
    // Freezes / unfreezes movement (death pause, level complete, game over).
    void SetMovementEnabled(bool bEnabled);

    bool IsMovementBlocked() const
    {
        return bMovementBlocked;
    }


    // -------------------- properties --------------------
    FOnGridPositionChanged OnGridPositionChanged;

protected:

    virtual void TickComponent(float      DeltaTime,
                               ELevelTick TickType,
                               FActorComponentTickFunction* ThisTickFunction) override;

private:

    // -------------------- functions --------------------
    bool TryStartMovement();
    void TickDash(float DeltaTime);
    bool IsBlockedHouseExit(FPacGridPosition const & To) const;
    // Moves up to MaxDistance toward the target tile. Returns the distance
    // that was NOT used (greater than zero only if the target was reached),
    // so the caller can carry it into the next tile.
    float MoveTowardTarget(float MaxDistance);

    // rotate the updated component toward the movement direction
    void RotateTowardMovement();

    // A requested turn was just taken: add to the corner boost if it was one.
    void RegisterTurn(EPacDirection From, EPacDirection To);
    void ResetSpeedModifiers();
    void ShowSpeedDebug() const;

    // True while the current move is a tunnel step and Pac-Man / the ghost has
    // not yet left the map on its way to the other side.
    bool bCrossingTunnel = false;


    // -------------------- properties --------------------
    UPROPERTY(EditInstanceOnly, Category = "Grid Movement")
    TObjectPtr<APacMaze> Maze;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    FPacGridPosition CurrentGridPosition;

    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              Category = "Grid Movement",
              meta     = (AllowPrivateAccess = "true"))
    EPacDirection CurrentDirection = EPacDirection::None;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    TArray<EPacDirection> InputQueue;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    FPacGridPosition TargetGridPosition;

    UPROPERTY(EditDefaultsOnly, Category = "Grid Movement", meta = (ClampMin = "0.0"))
    float MovementSpeed = 300.0f;

    // -------------------- pellet slow-down --------------------
    // Percent of speed lost after eating a pellet. 1 = 1%.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Pellet",
              meta = (ClampMin = "0", ClampMax = "90", AllowPrivateAccess = "true"))
    float PelletSlowPercent = 1.0f;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Pellet",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    int32 PelletSlowTiles = 1;

    // On: reaching a tile without a pellet ends the slow-down at once.
    // Off: the slow-down always lasts PelletSlowTiles.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Pellet",
              meta     = (AllowPrivateAccess = "true"))
    bool bEmptyTileEndsPelletSlow = true;

    // -------------------- corner boost --------------------
    // Percent gained per stack, compounding: 10 gives x1.1, x1.21, x1.331...
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Corner Boost",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    float TurnBoostPercent = 10.0f;

    // Tiles the boost lasts after the latest 90 degree turn.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Corner Boost",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    int32 TurnBoostTiles = 5;

    // To stack, the next turn's input must come within this many seconds of
    // the previous turn's input.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Corner Boost",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    float TurnComboWindow = 0.5f;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Corner Boost",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    int32 MaxTurnBoostStacks = 5;

    // The boost never takes the speed above this (units per second).
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Speed|Corner Boost",
              meta     = (ClampMin = "0", AllowPrivateAccess = "true"))
    float MaxBoostedSpeed = 450.0f;

    // Prints the speed and its modifiers on screen.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Grid Movement|Debug",
              meta     = (AllowPrivateAccess = "true"))
    bool bShowSpeedDebug = false;

    int32 PelletSlowTilesLeft = 0;
    int32 TurnBoostStacks     = 0;
    int32 TurnBoostTilesLeft  = 0;

    // Seconds of enabled movement, so death and ready pauses do not count.
    double MovementClock = 0.0;
    // When each direction was last pressed, indexed by EPacDirection.
    double InputPressTime[5] = {};
    double LastTurnPressTime = 0.0;


    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              Category = "Grid Movement",
              meta     = (AllowPrivateAccess = "true"))
    bool bMovementBlocked  = false;
    bool bMovementEnabled  = true;

    bool  bDashing            = false;
    // Activated between two tiles: finishing that step is not counted.
    bool  bSkipDashTile       = false;
    float DashSpeedMultiplier = 1.0f;
    bool bHouseExitBlocked = false;

    // the rotation of the pacman mesh
    FRotator CurrentRotation = FRotator::ZeroRotator;
};
