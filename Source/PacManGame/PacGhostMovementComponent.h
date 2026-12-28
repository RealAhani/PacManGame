#pragma once

// clang-format off
#include "PacGridTypes.h"

#include "CoreMinimal.h"
#include "GameFramework/PawnMovementComponent.h"
#include "PacGhostMovementComponent.generated.h"
// clang-format on

class APacMaze;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnGhostGridPositionChanged,
                                    FPacGridPosition const &);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnGhostDirectionChanged,
                                            EPacDirection const,
                                            TravelDirection);

UCLASS(ClassGroup = (PacMan), meta = (BlueprintSpawnableComponent))
class PACMANGAME_API UPacGhostMovementComponent : public UPawnMovementComponent
{
    GENERATED_BODY()

public:

    UPacGhostMovementComponent();
    void InitializeMaze(APacMaze* InMaze, FPacGridPosition const & StartPosition);
    void SetDirection(EPacDirection Direction);
    // Freezes / unfreezes movement (death pause, level complete, game over).
    void SetMovementEnabled(bool bEnabled);
    // 1 = normal. Frightened ghosts are slower, eaten ghosts faster.
    void SetSpeedMultiplier(float Multiplier);

    // Extra speed on top of every mode. Kept through mode changes and deaths.
    void SetAggressionMultiplier(float const Multiplier)
    {
        AggressionMultiplier = Multiplier;
    }


    // Set by the decision component: true while the ghost may walk on ghost
    // house tiles (inside / leaving / eaten and heading home).
    void SetCanEnterGhostHouse(bool bCanEnter);
    // bMayOpen: this ghost opens a closed door to pass. bForbidden: it may not
    // go into the door tile even while it is open.
    void SetDoorRules(bool bMayOpen, bool bForbidden)
    {
        bMayOpenDoor   = bMayOpen;
        bDoorForbidden = bForbidden;
    }
    FPacGridPosition GetCurrentGridPosition() const;
    EPacDirection    GetTravelDirection() const;
    // The tile being walked to (the current tile when standing still).
    FPacGridPosition GetTargetGridPosition() const
    {
        return TargetGridPosition;
    }
    // True while the tile nearest to the ghost is a tunnel ('T') tile.
    bool IsInTunnel() const;
    bool IsMoving() const
    {
        return CurrentGridPosition != TargetGridPosition;
    }


    FOnGhostGridPositionChanged OnGridPositionChanged;

    UPROPERTY(VisibleAnywhere, BlueprintAssignable, Category = "Grid Movement")
    FOnGhostDirectionChanged OnDirectionChanged;

protected:

    virtual void TickComponent(float      DeltaTime,
                               ELevelTick TickType,
                               FActorComponentTickFunction* ThisTickFunction) override;

    virtual void BeginPlay() override;

private:

    bool TryStartMovement();
    // Moves up to MaxDistance toward the target tile. Returns the distance
    // that was NOT used (greater than zero only if the target was reached),
    // so the caller can carry it into the next tile.
    float MoveTowardTarget(float MaxDistance);

    // True while the current move is a tunnel step and Pac-Man / the ghost has
    // not yet left the map on its way to the other side.
    bool bCrossingTunnel = false;


    UPROPERTY(EditInstanceOnly, Category = "Grid Movement")
    TObjectPtr<APacMaze> Maze;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    FPacGridPosition CurrentGridPosition;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    FPacGridPosition TargetGridPosition;

    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              Category = "Grid Movement",
              meta     = (AllowPrivateAccess = "true"))
    EPacDirection TravelDirection = EPacDirection::None;

    UPROPERTY(VisibleInstanceOnly, Category = "Grid Movement")
    EPacDirection NextDirection = EPacDirection::None;

    UPROPERTY(EditDefaultsOnly, Category = "Grid Movement", meta = (ClampMin = "0.0"))
    float MovementSpeed = 250.0f;

    // Applied on top of the mode's speed while in a tunnel. 0.5 = half speed.
    UPROPERTY(EditDefaultsOnly, Category = "Grid Movement", meta = (ClampMin = "0.1"))
    float TunnelSpeedMultiplier = 0.5f;


    bool bMovementEnabled = true;

    float SpeedMultiplier      = 1.0f;
    float AggressionMultiplier = 1.0f;

    bool bCanEnterGhostHouse = false;
    bool bMayOpenDoor        = false;
    bool bDoorForbidden      = false;
};
