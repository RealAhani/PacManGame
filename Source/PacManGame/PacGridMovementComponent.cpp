// Fill out your copyright notice in the Description page of Project Settings.

// clang-format off
#include "PacGridMovementComponent.h"
#include "Logging/PacManLog.h"
#include "PacMaze.h"

#include "Engine/Engine.h"
// clang-format on

UPacGridMovementComponent::UPacGridMovementComponent()
{
    PrimaryComponentTick.bCanEverTick          = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;

    bAutoActivate = true;
}

void UPacGridMovementComponent::ReStartMovementComponent()
{
    CurrentDirection = EPacDirection::None;
    CurrentRotation  = FRotator::ZeroRotator;
    InputQueue.Reset();
    bCrossingTunnel = false;
    ResetSpeedModifiers();
    if (IsValid(Maze))
    {
        TargetGridPosition = CurrentGridPosition = Maze->GetPlayerStart();
        bMovementBlocked                         = false;
    }
    UpdatedComponent->SetWorldRotation(FRotator::ZeroRotator);
}

void UPacGridMovementComponent::RotateTowardMovement()
{
    // change the rotation of the updated body that can use to rotate the pawn
    // mesh if he is child of this updated component
    double const TargetYaw = [&]() -> double
    {
        switch (CurrentDirection)
        {
            case EPacDirection::Up:
                return 180.0;
            case EPacDirection::Left:
                return 270.0;
            case EPacDirection::Right:
                return 90.0;
            case EPacDirection::Down:
            case EPacDirection::None:
            default:
                return 0.0;
        }
    }();

    // // just rotate the updated component if direction is changed from last movement direction
    if (!FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(CurrentRotation.Yaw, TargetYaw),
                             0.01))
    {
        CurrentRotation = FRotator(0.0, TargetYaw, 0.0);
        UpdatedComponent->SetWorldRotation(CurrentRotation);
    }
}

void UPacGridMovementComponent::TickComponent(
    float                        DeltaTime,
    ELevelTick                   TickType,
    FActorComponentTickFunction* ThisTickFunction)
{

    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    ShowSpeedDebug();

    // Not initialised yet (InitializeMaze() has not run). That is a normal
    // state for the first frames, so stay silent instead of spamming per tick.
    if (!bMovementEnabled || Maze == nullptr || UpdatedComponent == nullptr)
    {
        return;
    }
    RotateTowardMovement();
    // Spend this frame's whole movement budget. When a tile is reached with
    // distance left over, start the next tile right away instead of dropping
    // the leftover and waiting for the next frame (that caused a speed hitch
    // at every tile).
    MovementClock += DeltaTime;

    if (bDashing)
    {
        TickDash(DeltaTime);
        return;
    }
    float RemainingDistance = GetCurrentSpeed() * DeltaTime;

    // Blocked or no input: stand still, drop the budget.
    if (RemainingDistance > KINDA_SMALL_NUMBER &&
        !(CurrentGridPosition == TargetGridPosition && !TryStartMovement()))
    {
        RemainingDistance = MoveTowardTarget(RemainingDistance);
    }

    // Every frame, so the door knows while this entity is in the doorway.
    Maze->SetDoorwayOccupant(this,
                             Maze->IsGhostDoorTile(CurrentGridPosition) ||
                                 Maze->IsGhostDoorTile(TargetGridPosition));
}

void UPacGridMovementComponent::BeginDash()
{
    ResetSpeedModifiers();
    InputQueue.Reset();
    bMovementBlocked = false;
    bSkipDashTile    = !(CurrentGridPosition == TargetGridPosition);
    bDashing         = true;
}

// Like the normal tick, but in small steps and across several tiles per frame.
void UPacGridMovementComponent::TickDash(float const DeltaTime)
{
    float TimeLeft = DeltaTime;

    // The cap only guards against bad data.
    for (int32 Step = 0; Step < 128; ++Step)
    {
        float const Speed = GetCurrentSpeed();

        // Stops on death, level won, or the end of the dash.
        if (!bDashing || !bMovementEnabled || TimeLeft <= KINDA_SMALL_NUMBER ||
            Speed <= KINDA_SMALL_NUMBER)
        {
            break;
        }

        if (CurrentGridPosition == TargetGridPosition && !TryStartMovement())
        {
            OnDashBlocked.Broadcast();
            break;
        }

        RotateTowardMovement();

        FPacGridPosition const Before = CurrentGridPosition;

        float const Distance = FMath::Min(Speed * TimeLeft,
                                          Maze->GetTileSize() * 0.25f);
        TimeLeft -= (Distance - MoveTowardTarget(Distance)) / Speed;

        Maze->SetDoorwayOccupant(this,
                                 Maze->IsGhostDoorTile(CurrentGridPosition) ||
                                     Maze->IsGhostDoorTile(TargetGridPosition));

        // Contacts first, so the last tile is still checked in its own phase.
        OnDashStep.Broadcast();

        if (!(Before == CurrentGridPosition) && bDashing && bMovementEnabled)
        {
            if (bSkipDashTile)
            {
                bSkipDashTile = false;
            }
            else
            {
                OnDashTile.Broadcast();
            }
        }
    }
}

// desired set the current input that user send
void UPacGridMovementComponent::SetDesiredDirection(EPacDirection const Direction)
{

    if (Direction == EPacDirection::None || bDashing)
    {
        return;
    }

    // If Pac-Man is actually stopped by a wall,
    // a new input starts a completely new command sequence.
    if (bMovementBlocked)
    {
        InputQueue.Reset();
        bMovementBlocked = false;
    }

    InputQueue.Add(Direction);
    // The controller does not resubmit a held direction, so this is the press.
    InputPressTime[static_cast<uint8>(Direction)] = MovementClock;

    UE_LOG(LogPacMan,
           Verbose,
           TEXT("PAC: Input received. Direction=%d, QueueSize=%d"),
           static_cast<uint8>(Direction),
           InputQueue.Num());
}

FPacGridPosition UPacGridMovementComponent::GetCurrentGridPosition() const
{
    return CurrentGridPosition;
}

bool UPacGridMovementComponent::GetMovementBlocked() const
{
    return bMovementBlocked;
}


EPacDirection UPacGridMovementComponent::GetCurrentDirection() const
{
    return CurrentDirection;
}

// Only the way out: going in, or turning back from the door, is never blocked.
bool UPacGridMovementComponent::IsBlockedHouseExit(FPacGridPosition const & To) const
{
    return bHouseExitBlocked && Maze->IsGhostHouseTile(CurrentGridPosition) &&
           Maze->IsGhostDoorTile(To);
}


bool UPacGridMovementComponent::TryStartMovement()
{

    // -------------------------------------------------
    // 1. Try the oldest requested direction first.
    // -------------------------------------------------

    if (!InputQueue.IsEmpty())
    {

        EPacDirection const RequestedDirection = InputQueue[0];

        FPacGridPosition RequestedNextPosition;

        if (Maze->TryGetNeighborWrapping(CurrentGridPosition,
                                         RequestedDirection,
                                         RequestedNextPosition) &&
            Maze->IsWalkable(RequestedNextPosition) &&
            !IsBlockedHouseExit(RequestedNextPosition))
        {
            RegisterTurn(CurrentDirection, RequestedDirection);


            // Requested direction is available.
            CurrentDirection   = RequestedDirection;
            TargetGridPosition = RequestedNextPosition;
            bCrossingTunnel    = FPacGrid::IsWrapStep(CurrentGridPosition,
                                                      TargetGridPosition);


            // Remove only after successfully starting movement.
            InputQueue.RemoveAt(0);

            bMovementBlocked = false;

            return true;
        }

        // IMPORTANT:
        // Requested direction is blocked RIGHT NOW.
        //
        // Do NOT remove it.
        // Do NOT set bMovementBlocked.
        //
        // We continue below and try CurrentDirection.
    }


    // -------------------------------------------------
    // 2. No usable requested direction.
    //    Continue in the current direction.
    // -------------------------------------------------

    if (CurrentDirection == EPacDirection::None)
    {
        bMovementBlocked = !InputQueue.IsEmpty();

        return false;
    }

    FPacGridPosition CurrentNextPosition;

    if (!Maze->TryGetNeighborWrapping(CurrentGridPosition,
                                      CurrentDirection,
                                      CurrentNextPosition))
    {

        bMovementBlocked = true;
        return false;
    }

    if (!Maze->IsWalkable(CurrentNextPosition) ||
        IsBlockedHouseExit(CurrentNextPosition))
    {

        bMovementBlocked = true;
        return false;
    }

    // Current direction is still available.
    TargetGridPosition = CurrentNextPosition;
    bCrossingTunnel = FPacGrid::IsWrapStep(CurrentGridPosition, TargetGridPosition);

    bMovementBlocked = false;

    return true;
}

float UPacGridMovementComponent::MoveTowardTarget(float const MaxDistance)
{
    check(Maze);
    check(UpdatedComponent);

    // A tunnel step is two walks: first off the edge of the map to a virtual
    // tile just outside it, then (after popping out on the opposite side) from
    // the virtual tile there into the real target tile.
    FPacGridPosition const ExitTile(CurrentGridPosition.X, CurrentGridPosition.Y);

    FVector const GoalWorldPosition = bCrossingTunnel
                                          ? Maze->GridToWorldUnchecked(ExitTile)
                                          : Maze->GridToWorld(TargetGridPosition);

    FVector const CurrentWorldPosition = UpdatedComponent->GetComponentLocation();

    FVector const ToGoal = GoalWorldPosition - CurrentWorldPosition;

    float const DistanceToGoal = ToGoal.Size();

    if (DistanceToGoal <= KINDA_SMALL_NUMBER || MaxDistance >= DistanceToGoal)
    {
        float const LeftOver = FMath::Max(MaxDistance - DistanceToGoal, 0.0f);

        if (bCrossingTunnel)
        {
            // Left the map. Reappear one tile outside the opposite edge and
            // carry the leftover distance into the walk to the target tile.
            bCrossingTunnel = false;

            FPacGridPosition const EntryTile(TargetGridPosition.X,
                                             TargetGridPosition.Y);

            // UpdatedComponent->SetWorldLocation(
            // Maze->GridToWorldUnchecked(EntryTile));
            // TODO:LOCANDROT
            UpdatedComponent->SetWorldLocation(
                Maze->GridToWorldUnchecked(EntryTile));

            return LeftOver;
        }

        // Arrive exactly on the tile centre and hand back what is left.
        // UpdatedComponent->SetWorldLocation(GoalWorldPosition);

        // TODO:LOCANDROT
        UpdatedComponent->SetWorldLocation(GoalWorldPosition);

        CurrentGridPosition = TargetGridPosition;

        // One more tile done: count the modifiers down.
        PelletSlowTilesLeft = FMath::Max(PelletSlowTilesLeft - 1, 0);
        TurnBoostTilesLeft  = FMath::Max(TurnBoostTilesLeft - 1, 0);

        if (TurnBoostTilesLeft == 0)
        {
            TurnBoostStacks = 0;
        }

        // Checked before the broadcast: the pellet manager empties the tile
        // there and reports a pellet back through NotifyPelletEaten().
        EPacTileType const Tile = Maze->GetTile(CurrentGridPosition);

        if (bEmptyTileEndsPelletSlow && Tile != EPacTileType::Pellet &&
            Tile != EPacTileType::PowerPellet)
        {
            PelletSlowTilesLeft = 0;
        }

        OnGridPositionChanged.Broadcast(CurrentGridPosition);

        return LeftOver;
    }

    FVector const MovementDelta = ToGoal.GetSafeNormal() * MaxDistance;

    MoveUpdatedComponent(MovementDelta, UpdatedComponent->GetComponentQuat(), false);
    return 0.0f;
}

void UPacGridMovementComponent::NotifyPelletEaten()
{
    PelletSlowTilesLeft = PelletSlowTiles;
}

void UPacGridMovementComponent::RegisterTurn(EPacDirection const From,
                                             EPacDirection const To)
{
    auto const IsVertical = [](EPacDirection const Direction)
    {
        return Direction == EPacDirection::Up || Direction == EPacDirection::Down;
    };

    // Only a change of axis is a 90 degree turn: not starting from rest and
    // not turning back.
    if (From == EPacDirection::None || IsVertical(From) == IsVertical(To))
    {
        return;
    }

    double const PressTime = InputPressTime[static_cast<uint8>(To)];

    bool const bChained = TurnBoostStacks > 0 &&
                          PressTime - LastTurnPressTime <= TurnComboWindow;

    TurnBoostStacks    = FMath::Min(bChained ? TurnBoostStacks + 1 : 1,
                                    MaxTurnBoostStacks);
    TurnBoostTilesLeft = TurnBoostTiles;
    LastTurnPressTime  = PressTime;

    if (TurnBoostTilesLeft == 0)
    {
        TurnBoostStacks = 0;
    }
}

float UPacGridMovementComponent::GetCurrentSpeed() const
{
    if (bDashing)
    {
        return MovementSpeed * DashSpeedMultiplier;
    }

    float Speed = MovementSpeed;

    if (TurnBoostStacks > 0)
    {
        float const Boosted = MovementSpeed *
                              FMath::Pow(1.0f + TurnBoostPercent / 100.0f,
                                         static_cast<float>(TurnBoostStacks));

        // A cap set below the base speed must not slow Pac-Man down.
        Speed = FMath::Min(Boosted, FMath::Max(MaxBoostedSpeed, MovementSpeed));
    }

    if (PelletSlowTilesLeft > 0)
    {
        Speed *= 1.0f - PelletSlowPercent / 100.0f;
    }

    return Speed;
}

void UPacGridMovementComponent::ResetSpeedModifiers()
{
    PelletSlowTilesLeft = 0;
    TurnBoostStacks     = 0;
    TurnBoostTilesLeft  = 0;
    bDashing            = false;
}

void UPacGridMovementComponent::ShowSpeedDebug() const
{
    if (!bShowSpeedDebug || GEngine == nullptr)
    {
        return;
    }

    bool const bStanding = !bMovementEnabled || bMovementBlocked ||
                           CurrentDirection == EPacDirection::None;

    FString const Text = FString::Printf(TEXT("Pac speed: %.1f (base %.1f, max "
                                              "%.1f)%s\n"
                                              "corner boost: x%d of %d, %d "
                                              "tiles left   pellet slow: %d "
                                              "tiles"),
                                         bStanding ? 0.0f : GetCurrentSpeed(),
                                         MovementSpeed,
                                         MaxBoostedSpeed,
                                         bStanding ? TEXT(" [standing]") : TEXT(""),
                                         TurnBoostStacks,
                                         MaxTurnBoostStacks,
                                         TurnBoostTilesLeft,
                                         PelletSlowTilesLeft);

    // A fixed key replaces the message each frame instead of stacking them.
    GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()),
                                     0.0f,
                                     FColor::Yellow,
                                     Text);
}


void UPacGridMovementComponent::InitializeMaze(APacMaze* InMaze)
{
    check(InMaze);

    Maze = InMaze;

    APawn* OwnerPawn = GetPawnOwner();

    check(OwnerPawn);

    CurrentGridPosition = Maze->GetPlayerStart();
    // Set the Player Spawn Point to an Empty tile for visual but can create bug
    // if player neighbors tile were walls (FIX Me , FIX_ME ,FIX-Me ) this only
    // works bc player init befor pelletmanger init so the spanw of pellets
    // happen after we set the tile that player spawns to empty but it create
    // bug if pellet init befor player right now its works because i hand coded
    // the init order : 1. pawn 2.pellet
    Maze->SetTile(CurrentGridPosition, EPacTileType::Empty);
    TargetGridPosition = CurrentGridPosition;
    bCrossingTunnel    = false;
    ResetSpeedModifiers();

    InputQueue.Reset();
    CurrentDirection = EPacDirection::None;
    bMovementBlocked = false;

    FVector const StartWorldPosition = Maze->GridToWorld(CurrentGridPosition);

    OwnerPawn->SetActorLocation(StartWorldPosition);

    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: Movement initialized. "
                "Grid=(%d,%d), Tick=%s, Maze=%s"),
           CurrentGridPosition.X,
           CurrentGridPosition.Y,
           IsComponentTickEnabled() ? TEXT("Enabled") : TEXT("Disabled"),
           *GetNameSafe(Maze));
}

void UPacGridMovementComponent::SetMovementEnabled(bool const bEnabled)
{
    bMovementEnabled = bEnabled;
}
