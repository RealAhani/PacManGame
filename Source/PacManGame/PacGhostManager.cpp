// Fill out your copyright notice in the Description page of Project Settings.

// clang-format off
#include "PacGhostManager.h"
#include "Logging/PacManLog.h"
#include "PacGhostDecisionComponent.h"
#include "PacGhostMovementComponent.h"
#include "PacGhostAIController.h"
#include "PacGhostPawn.h"
#include "PacMaze.h"
#include "PacGridMovementComponent.h"
#include "PacMazeDataAsset.h"

#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"

// clang-format on

APacGhostManager::APacGhostManager()
{
    PrimaryActorTick.bCanEverTick = true;

    // Classic timing: scatter 7, chase 20, scatter 7, chase 20, scatter 5,
    // chase 20, scatter 5, then chase forever.
    auto const AddPhase =
        [this](EPacGhostBehaviorMode const Mode, float const Seconds)
    {
        FPacModePhase Phase;
        Phase.Mode    = Mode;
        Phase.Seconds = Seconds;
        ModeSchedule.Add(Phase);
    };

    AddPhase(EPacGhostBehaviorMode::Scatter, 7.0f);
    AddPhase(EPacGhostBehaviorMode::Chase, 20.0f);
    AddPhase(EPacGhostBehaviorMode::Scatter, 7.0f);
    AddPhase(EPacGhostBehaviorMode::Chase, 20.0f);
    AddPhase(EPacGhostBehaviorMode::Scatter, 5.0f);
    AddPhase(EPacGhostBehaviorMode::Chase, 20.0f);
    AddPhase(EPacGhostBehaviorMode::Scatter, 5.0f);
    AddPhase(EPacGhostBehaviorMode::Chase, 0.0f);
}

void APacGhostManager::Tick(float const DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

#if ENABLE_DRAW_DEBUG
    if (bShowDebugModes)
    {
        DrawDebugModes();
    }
#endif


    if (!bRunning)
    {
        return;
    }

    ReviveArrivedGhosts();
    UpdatePlayerHouseLock();
    Maze->TickGhostDoor(DeltaSeconds);
    TickLockdowns(DeltaSeconds);
    TickReleases(DeltaSeconds);

    if (FrightenedTimeLeft > 0.0f)
    {
        // The Scatter/Chase timer is paused while frightened.
        FrightenedTimeLeft -= DeltaSeconds;

        if (FrightenedTimeLeft <= 0.0f)
        {
            EndFrightened();
        }
        return;
    }

    if (!bUseStateTree)
    {
        AdvanceSchedule(DeltaSeconds);
    }
}


void APacGhostManager::Initialize(APacMaze*                  InMaze,
                                  UPacGridMovementComponent* InPlayerMovement)
{
    check(InMaze);
    check(InPlayerMovement);

    Maze           = InMaze;
    PlayerMovement = InPlayerMovement;

    SpawnGhosts();
}

void APacGhostManager::SpawnGhosts()
{
    check(Maze);

    if (GhostClass == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: GhostManager has no GhostClass assigned."));
        return;
    }

    UPacGridMovementComponent* PlayerMovementComponent = PlayerMovement;


    TArray<FPacGridPosition> const & GhostStarts = Maze->GetGhostStarts();
    GhostStartPositions                          = GhostStarts;


    UPacGhostMovementComponent* BlinkyMovementComponent = nullptr;

    FIntPoint const GridSize = Maze->GetGridSize();

    TArray<FPacGridPosition> const ScatterTargets =
        {FPacGridPosition(1, 1),
         FPacGridPosition(GridSize.X - 2, 1),
         FPacGridPosition(1, GridSize.Y - 2),
         FPacGridPosition(GridSize.X - 2, GridSize.Y - 2)};

    for (int32 Index = 0; Index < GhostStarts.Num(); ++Index)
    {
        FPacGridPosition const StartPosition = GhostStarts[Index];

        FVector const WorldPosition = Maze->GridToWorld(StartPosition);

        FActorSpawnParameters SpawnParameters;
        SpawnParameters.Owner = this;

        APacGhostPawn* Ghost = GetWorld()->SpawnActor<APacGhostPawn>(GhostClass,
                                                                     WorldPosition,
                                                                     FRotator::ZeroRotator,
                                                                     SpawnParameters);

        if (Ghost == nullptr)
        {
            UE_LOG(LogPacMan,
                   Error,
                   TEXT("PAC: Failed to spawn ghost %d at (%d,%d)."),
                   Index,
                   StartPosition.X,
                   StartPosition.Y);

            continue;
        }
        EPacGhostType const Personality = static_cast<EPacGhostType>(Index % 4);
        Ghost->Init(Personality);

        UPacGhostMovementComponent* MovementComponent = Ghost->GetGhostMovementComponent();

        if (MovementComponent == nullptr)
        {
            UE_LOG(LogPacMan,
                   Error,
                   TEXT("PAC: Ghost %d has no movement component."),
                   Index);

            Ghost->Destroy();
            continue;
        }

        MovementComponent->InitializeMaze(Maze, StartPosition);

        UPacGhostDecisionComponent* DecisionComponent = Ghost->GetGhostDecisionComponent();

        if (DecisionComponent == nullptr)
        {
            UE_LOG(LogPacMan,
                   Error,
                   TEXT("PAC: Ghost %d has no decision component."),
                   Index);

            Ghost->Destroy();
            continue;
        }

        // Ghosts whose start tile is inside the ghost house wait there.
        DecisionComponent->ConfigureHouse(Maze->IsGhostHouseTile(StartPosition),
                                          Maze->GetGhostHouseExit());


        DecisionComponent->Initialize(Maze, MovementComponent);

        if (Index == 0)
        {
            BlinkyMovementComponent = MovementComponent;
        }
        DecisionComponent->SetBlinkyMovementComponent(BlinkyMovementComponent);


        DecisionComponent->SetPersonality(Personality);

        DecisionComponent->SetPlayerMovementComponent(PlayerMovementComponent);

        FPacGridPosition ScatterTarget = ScatterTargets[Index % ScatterTargets.Num()];

        if (!Maze->IsWalkable(ScatterTarget))
        {
            UE_LOG(LogPacMan,
                   Warning,
                   TEXT("PAC: Scatter target (%d,%d) is blocked; "
                        "using ghost start position instead."),
                   ScatterTarget.X,
                   ScatterTarget.Y);

            ScatterTarget = StartPosition;
        }

        DecisionComponent->SetScatterTarget(ScatterTarget);
        DecisionComponent->SetHomePosition(FindHouseTile(StartPosition));
        DecisionComponent->OnHomeArrived
            .AddUObject(this, &APacGhostManager::HandleGhostHomeArrived);


        if (bUseStateTree)
        {
            // The StateTree is started when play begins (SetMovementEnabled),
            // so its round timers do not run during the Ready pause. Until
            // then the ghost just waits in the first round's mode.
            if (Cast<APacGhostAIController>(Ghost->GetController()) == nullptr)
            {
                UE_LOG(LogPacMan,
                       Error,
                       TEXT("PAC: Ghost %d has no PacGhostAIController. "
                            "StateTree cannot started."),
                       Index);
            }
        }

        DecisionComponent->SetBehaviorMode(GetBaseMode());
        // The first ghost is the wave clock: it tells the manager when a new
        // Scatter round (a new wave) starts.
        if (Ghosts.IsEmpty())
        {
            DecisionComponent->OnScatterRoundStarted
                .AddUObject(this, &APacGhostManager::HandleScatterRoundStarted);
        }


        Ghosts.Add(Ghost);

        UE_LOG(LogPacMan,
               Log,
               TEXT("PAC: Ghost %d initialized at (%d,%d)."),
               Index,
               StartPosition.X,
               StartPosition.Y);
    }

    RestartSchedule();
    bStateTreesNeedStart = true;

    UE_LOG(LogPacMan, Log, TEXT("PAC: Spawned %d ghosts."), Ghosts.Num());
}


// ---------------------------------------------------------------------------
// Mode schedule
// ---------------------------------------------------------------------------

EPacGhostBehaviorMode APacGhostManager::GetBaseMode() const
{
    return ModeSchedule.IsValidIndex(PhaseIndex) ? ModeSchedule[PhaseIndex].Mode
                                                 : EPacGhostBehaviorMode::Chase;
}

// Tells every ghost the current Scatter / Chase mode. Frightened or Eaten
// ghosts only remember it; they use it once released.
void APacGhostManager::ApplyBaseMode()
{
    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (IsValid(Ghost) && Ghost->GetGhostDecisionComponent() != nullptr)
        {
            Ghost->GetGhostDecisionComponent()->SetBehaviorMode(GetBaseMode());
        }
    }
}

// The code schedule starts at the first phase of the given wave (its Scatter).
void APacGhostManager::RestartSchedule(int32 const StartWave)
{
    PhaseIndex         = FindSchedulePhaseForWave(StartWave);
    PhaseTimeLeft      = ModeSchedule.IsValidIndex(PhaseIndex)
                             ? ModeSchedule[PhaseIndex].Seconds
                             : 0.0f;
    FrightenedTimeLeft = 0.0f;
    GhostsEatenInChain = 0;
}

// Wave N is the N-th Scatter phase of ModeSchedule. Past the last one, the
// last Scatter phase is used.
int32 APacGhostManager::FindSchedulePhaseForWave(int32 const Wave) const
{
    int32 Found       = 0;
    int32 ScatterSeen = 0;

    for (int32 Index = 0; Index < ModeSchedule.Num(); ++Index)
    {
        if (ModeSchedule[Index].Mode != EPacGhostBehaviorMode::Scatter)
        {
            continue;
        }

        Found = Index;

        if (++ScatterSeen >= Wave)
        {
            break;
        }
    }

    return Found;
}


void APacGhostManager::AdvanceSchedule(float const DeltaSeconds)
{
    if (!ModeSchedule.IsValidIndex(PhaseIndex) ||
        ModeSchedule[PhaseIndex].Seconds <= 0.0f ||  // "forever" phase
        !ModeSchedule.IsValidIndex(PhaseIndex + 1))
    {
        return;
    }

    PhaseTimeLeft -= DeltaSeconds;

    if (PhaseTimeLeft > 0.0f)
    {
        return;
    }

    ++PhaseIndex;
    PhaseTimeLeft = ModeSchedule[PhaseIndex].Seconds;

    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: Ghost phase %d -> %s"),
           PhaseIndex,
           *UEnum::GetValueAsString(GetBaseMode()));

    ApplyBaseMode();
}


void APacGhostManager::StartFrightened()
{
    FrightenedTimeLeft = FrightenedSeconds;
    GhostsEatenInChain = 0;

    for (APacGhostPawn* Ghost : Ghosts)
    {
        UPacGhostDecisionComponent* Decision = IsValid(Ghost)
                                                   ? Ghost->GetGhostDecisionComponent()
                                                   : nullptr;

        // An eaten ghost keeps running home.
        if (Decision != nullptr &&
            Decision->GetBehaviorMode() != EPacGhostBehaviorMode::Eaten)
        {
            Decision->SetBehaviorMode(EPacGhostBehaviorMode::Frightened);
        }
    }

    // Classic: the round timers stand still while ghosts are frightened.
    SetStateTreesPaused(true);
    UE_LOG(LogPacMan, Log, TEXT("PAC: Ghosts frightened for %.1fs."), FrightenedSeconds);
}

void APacGhostManager::EndFrightened()
{
    FrightenedTimeLeft = 0.0f;
    GhostsEatenInChain = 0;

    for (APacGhostPawn* Ghost : Ghosts)
    {
        UPacGhostDecisionComponent* Decision = IsValid(Ghost)
                                                   ? Ghost->GetGhostDecisionComponent()
                                                   : nullptr;
        // Eaten ghosts are left alone: they still have to get home and serve
        // their lockdown.
        if (Decision != nullptr &&
            Decision->GetBehaviorMode() == EPacGhostBehaviorMode::Frightened)
        {

            // Back to whatever round the schedule / StateTree is in now.
            Decision->ReleaseOverride();
        }
    }
    SetStateTreesPaused(false);
}

// Only for mazes without a ghost house: an eaten ghost that got back to its
// start tile comes back to life. With a house, OnHomeArrived handles it.
void APacGhostManager::ReviveArrivedGhosts()
{
    if (Maze->GetGrid().CountTiles(EPacTileType::GhostHouse) > 0)
    {
        return;
    }

    for (int32 Index = 0; Index < Ghosts.Num(); ++Index)
    {
        APacGhostPawn* Ghost = Ghosts[Index];

        if (!IsValid(Ghost) || Ghost->IsEliminated() ||
            Ghost->GetGhostMovementComponent() == nullptr ||
            Ghost->GetGhostDecisionComponent() == nullptr)

        {
            continue;
        }

        UPacGhostDecisionComponent* Decision = Ghost->GetGhostDecisionComponent();

        if (Decision->GetBehaviorMode() == EPacGhostBehaviorMode::Eaten &&
            Ghost->GetGhostMovementComponent()->GetCurrentGridPosition() ==
                GhostStartPositions[Index])
        {
            Decision->ReleaseOverride();
        }
    }
}

// ---------------------------------------------------------------------------
// Eaten ghosts: home and lockdown
// ---------------------------------------------------------------------------

void APacGhostManager::HandleGhostHomeArrived(UPacGhostDecisionComponent* Decision)
{
    if (IsValid(Decision) &&
        Decision->GetBehaviorMode() == EPacGhostBehaviorMode::Eaten)
    {
        Decision->StartLockdown(EatenLockdownSeconds, LockdownSpeedMultiplier);
    }
}

void APacGhostManager::TickLockdowns(float const DeltaSeconds)
{
    for (APacGhostPawn* Ghost : Ghosts)
    {
        UPacGhostDecisionComponent* Decision = IsValid(Ghost) &&
                                                       !Ghost->IsEliminated()
                                                   ? Ghost->GetGhostDecisionComponent()
                                                   : nullptr;

        if (Decision == nullptr || !Decision->TickLockdown(DeltaSeconds))
        {
            continue;
        }

        // Open the way out before the mode changes, or the ghost would be
        // inside a closed house.
        Decision->StartLeavingHouse();

        // Join the others: Frightened if a power pellet is active (it then
        // waits inside until that ends), else the current Scatter / Chase
        // round.
        if (FrightenedTimeLeft > 0.0f)
        {
            Decision->SetBehaviorMode(EPacGhostBehaviorMode::Frightened);
        }
        else
        {
            Decision->ReleaseOverride();
        }
    }
}

// The start tile if it is in the house, else the house tile nearest the door.
FPacGridPosition APacGhostManager::FindHouseTile(FPacGridPosition const & StartPosition) const
{
    if (Maze->IsGhostHouseTile(StartPosition))
    {
        return StartPosition;
    }

    FPacGridPosition const Exit = Maze->GetGhostHouseExit();
    FIntPoint const        Size = Maze->GetGridSize();

    FPacGridPosition Best         = StartPosition;  // kept if there is no house
    int32            BestDistance = MAX_int32;

    for (int32 Y = 0; Y < Size.Y; ++Y)
    {
        for (int32 X = 0; X < Size.X; ++X)
        {
            FPacGridPosition const Tile(X, Y);
            int32 const Distance = FMath::Abs(X - Exit.X) + FMath::Abs(Y - Exit.Y);

            if (Distance < BestDistance && Maze->IsGhostHouseTile(Tile))
            {
                Best         = Tile;
                BestDistance = Distance;
            }
        }
    }

    return Best;
}
// ---------------------------------------------------------------------------
// Contact, enable, reset
// ---------------------------------------------------------------------------

bool APacGhostManager::UpdateContacts(FVector const & PlayerLocation,
                                      float const     HitDistance)
{
    float const HitDistanceSquared = HitDistance * HitDistance;
    bool        bPlayerCaught      = false;

    for (APacGhostPawn* Ghost : Ghosts)
    {
        UPacGhostDecisionComponent* Decision = IsValid(Ghost)
                                                   ? Ghost->GetGhostDecisionComponent()
                                                   : nullptr;

        if (Decision == nullptr || Ghost->IsEliminated())
        {
            continue;
        }

        bool const bEaten = Decision->GetBehaviorMode() ==
                            EPacGhostBehaviorMode::Eaten;

        if (FVector::DistSquared2D(Ghost->GetActorLocation(), PlayerLocation) >
            HitDistanceSquared)
        {
            // Apart: the next touch of these eyes counts.
            Ghost->bCanBeDestroyed = bEaten;
            continue;
        }

        if (bPlayerBloodthirsty)
        {
            // Eyes were already scored when they were eaten.
            if (!bEaten)
            {
                int32 const Score = GhostScoreBase
                                    << FMath::Min(BloodthirstyKills, 3);
                ++BloodthirstyKills;
                OnGhostEaten.Broadcast(Score);
            }
            DestroyGhost(Ghost);
            continue;
        }

        if (Decision->GetBehaviorMode() == EPacGhostBehaviorMode::Frightened)
        {
            Decision->SetBehaviorMode(EPacGhostBehaviorMode::Eaten);
            Ghost->bCanBeDestroyed = false;

            // 200, 400, 800, 1600 for ghosts eaten with one power pellet.
            int32 const Score = GhostScoreBase << FMath::Min(GhostsEatenInChain, 3);
            ++GhostsEatenInChain;

            UE_LOG(LogPacMan, Log, TEXT("PAC: Ghost eaten. Score=%d"), Score);
            OnGhostEaten.Broadcast(Score);
        }
        else if (bEaten && Ghost->bCanBeDestroyed &&
                 (!bDestroyOnlyInPowerMode || FrightenedTimeLeft > 0.0f))
        {
            DestroyGhost(Ghost);
        }
        else if (Decision->IsDangerous())
        {
            bPlayerCaught = true;
        }
    }

    return bPlayerCaught;
}

void APacGhostManager::SetPlayerBloodthirsty(bool const bBloodthirsty)
{
    bPlayerBloodthirsty = bBloodthirsty;
    BloodthirstyKills   = 0;
}

void APacGhostManager::EnrageGhosts()
{
    float Percent = 0.0f;

    if (!AggressionSpeedPercents.IsEmpty())
    {
        int32 const Index = FMath::Min(DestroyedGhostCount,
                                       AggressionSpeedPercents.Num()) -
                            1;
        Percent           = AggressionSpeedPercents[Index];
    }

    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (IsValid(Ghost) && !Ghost->IsEliminated() &&
            Ghost->GetGhostMovementComponent() != nullptr)
        {
            Ghost->GetGhostMovementComponent()->SetAggressionMultiplier(
                1.0f + Percent / 100.0f);
            Ghost->SetAggression(DestroyedGhostCount, Percent);
        }
    }

    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: %d ghosts destroyed, the rest are %.0f%% faster."),
           DestroyedGhostCount,
           Percent);
    OnGhostsEnraged.Broadcast(DestroyedGhostCount, Percent);
}


void APacGhostManager::DestroyGhost(APacGhostPawn* Ghost)
{
    Ghost->Eliminate();
    // It may have died in the doorway: do not let it hold the door open.
    Maze->SetDoorwayOccupant(Ghost->GetGhostMovementComponent(), false);

    UE_LOG(LogPacMan, Log, TEXT("PAC: Ghost %s destroyed."), *Ghost->GetName());
    OnGhostDestroyed.Broadcast();

    ++DestroyedGhostCount;
    EnrageGhosts();

    for (APacGhostPawn const* Other : Ghosts)
    {
        if (IsValid(Other) && !Other->IsEliminated())
        {
            return;
        }
    }

    OnAllGhostsDestroyed.Broadcast();
}


void APacGhostManager::SetMovementEnabled(bool const bEnabled)
{
    bRunning = bEnabled;

    // Play begins: (re)start the StateTrees now, at their Root (first round).
    if (bEnabled && bStateTreesNeedStart)
    {
        bStateTreesNeedStart = false;

        // From now on every new Scatter round (wave) lets one ghost out.
        ArmWaveClock();

        if (bUseStateTree)
        {
            RestartStateTrees();
        }
        else
        {
            ApplyBaseMode();  // the first Scatter round starts right now
        }
    }

    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (IsValid(Ghost) && !Ghost->IsEliminated() &&
            Ghost->GetGhostMovementComponent() != nullptr)
        {
            Ghost->GetGhostMovementComponent()->SetMovementEnabled(bEnabled);
        }
    }
}

void APacGhostManager::ResetGhosts()
{
    check(Maze);
    check(Ghosts.Num() == GhostStartPositions.Num());

    // The wave is kept. The new life starts at the beginning of that wave.
    int32 const StartWave = FMath::Max(1, WaveCount);

    RestartSchedule(StartWave);
    Maze->CloseGhostDoor();

    // Ignore rounds until play begins.
    bWaveClockArmed = false;
    bResumingWave   = WaveCount > 0;
    PendingReleases.Reset();
    ReleaseCooldown = 0.0f;


    for (int32 Index = 0; Index < Ghosts.Num(); ++Index)
    {
        APacGhostPawn* Ghost = Ghosts[Index];

        if (!IsValid(Ghost))
        {
            continue;
        }

        UPacGhostMovementComponent* Movement = Ghost->GetGhostMovementComponent();
        UPacGhostDecisionComponent* Decision = Ghost->GetGhostDecisionComponent();

        if (Movement == nullptr || Decision == nullptr)
        {
            continue;
        }

        // Destroyed ghosts stay gone after Pac-Man dies. The wave tracking
        // below still runs for them: ghost 0 is the wave clock.
        if (Ghost->IsEliminated())
        {
            Decision->ResetWaveTracking();
            Decision->SetStartWave(StartWave);
            continue;
        }

        Movement->InitializeMaze(Maze, GhostStartPositions[Index]);

        // Back into the house (if it started there), waiting for its wave.
        Decision->ConfigureHouse(Maze->IsGhostHouseTile(GhostStartPositions[Index]),
                                 Maze->GetGhostHouseExit());
        Decision->ResetWaveTracking();
        Decision->SetStartWave(StartWave);

        // A new life starts at the first round (Scatter). Remember it as the
        // base mode, then leave Frightened / Eaten if the ghost was in them.
        Decision->SetBehaviorMode(
            bUseStateTree ? EPacGhostBehaviorMode::Scatter : GetBaseMode());
        Decision->ReleaseOverride();
        Decision->Respawn();
    }

    // Stop the trees now; they start again at their Root (Scatter1) when the
    // Ready pause ends and play begins.
    StopStateTrees();
    bStateTreesNeedStart = true;
}

void APacGhostManager::SetStateTreesPaused(bool const bPaused)
{
    if (!bUseStateTree)
    {
        return;
    }

    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (!IsValid(Ghost))
        {
            continue;
        }

        if (APacGhostAIController* AIController = Cast<APacGhostAIController>(
                Ghost->GetController()))
        {
            AIController->SetStateTreePaused(bPaused);
        }
    }
}

void APacGhostManager::StopStateTrees()
{
    if (!bUseStateTree)
    {
        return;
    }

    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (!IsValid(Ghost))
        {
            continue;
        }

        if (APacGhostAIController* AIController = Cast<APacGhostAIController>(
                Ghost->GetController()))
        {
            AIController->StopStateTree();
        }
    }
}


void APacGhostManager::RestartStateTrees()
{
    if (!bUseStateTree)
    {
        return;
    }

    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (!IsValid(Ghost))
        {
            continue;
        }

        if (APacGhostAIController* AIController = Cast<APacGhostAIController>(
                Ghost->GetController()))
        {
            AIController->RestartStateTree();
        }
    }
}

void APacGhostManager::DrawDebugModes() const
{
#if ENABLE_DRAW_DEBUG
    if (GEngine != nullptr)
    {
        // Fixed key: the message is replaced every frame, not stacked.
        GEngine->AddOnScreenDebugMessage(static_cast<uint64>(0x5041'5701),
                                         0.0f,
                                         FColor::Yellow,
                                         FString::Printf(TEXT("Wave %d"),
                                                         FMath::Max(1, WaveCount)));
    }

    UEnum const* const ModeEnum = StaticEnum<EPacGhostBehaviorMode>();

    for (APacGhostPawn const* Ghost : Ghosts)
    {
        UPacGhostDecisionComponent const*
            Decision = IsValid(Ghost) ? Ghost->GetGhostDecisionComponent() : nullptr;

        if (Decision == nullptr || Ghost->IsEliminated())
        {
            continue;
        }

        EPacGhostBehaviorMode const Mode = Decision->GetBehaviorMode();

        FString Text = ModeEnum->GetNameStringByValue(static_cast<int64>(Mode));

        if (Decision->GetHouseState() == EPacGhostHouseState::InHouse)
        {
            Text += TEXT(" [house]");
        }
        else if (Decision->GetHouseState() == EPacGhostHouseState::Leaving)
        {
            Text += TEXT(" [leaving]");
        }
        else if (Decision->GetHouseState() == EPacGhostHouseState::LockedDown)
        {
            Text += FString::Printf(TEXT(" [locked %.1f]"),
                                    Decision->GetLockdownTimeLeft());
        }

        UPacGhostMovementComponent const* Movement = Ghost->GetGhostMovementComponent();
        if (Movement != nullptr && Movement->IsInTunnel())
        {
            Text += TEXT(" [tunnel]");
        }


        FColor Color = FColor::White;
        switch (Mode)
        {
            case EPacGhostBehaviorMode::Scatter:
                Color = FColor::Cyan;
                break;
            case EPacGhostBehaviorMode::Chase:
                Color = FColor::Red;
                break;
            case EPacGhostBehaviorMode::Frightened:
                Color = FColor::Blue;
                Text += FString::Printf(TEXT(" %.1f"), FrightenedTimeLeft);
                break;
            case EPacGhostBehaviorMode::Eaten:
                Color = FColor::Silver;
                break;
            default:
                break;
        }

        DrawDebugString(GetWorld(),
                        Ghost->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f),
                        Text,
                        nullptr,
                        Color,
                        0.0f,
                        true,
                        1.2f);
    }
#endif
}


// ---------------------------------------------------------------------------
// Ghost house waves
// ---------------------------------------------------------------------------

void APacGhostManager::ArmWaveClock()
{
    for (APacGhostPawn* Ghost : Ghosts)
    {
        if (IsValid(Ghost) && Ghost->GetGhostDecisionComponent() != nullptr)
        {
            Ghost->GetGhostDecisionComponent()->ResetWaveTracking();
        }
    }

    bWaveClockArmed = true;

    // Resuming after a death: the ghosts that already had their turn would be
    // out by now, so those still alive leave again, one after another.
    PendingReleases.Reset();
    ReleaseCooldown = 0.0f;

    for (int32 Index = 0; Index < NextReleaseIndex; ++Index)
    {
        if (Ghosts.IsValidIndex(Index) && IsValid(Ghosts[Index]) &&
            !Ghosts[Index]->IsEliminated())
        {
            PendingReleases.Add(Index);
        }
    }

    if (WaveCount > 0)
    {
        UE_LOG(LogPacMan,
               Log,
               TEXT("PAC: Resuming wave %d, releasing %d ghost(s)."),
               WaveCount,
               PendingReleases.Num());
    }
}

// Wave 1 lets ghost 0 out, wave 2 ghost 1, and so on.
// Every wave lets the next ghost in line out.
void APacGhostManager::HandleScatterRoundStarted()
{
    if (!bWaveClockArmed)
    {
        return;
    }

    // First round after a death: the same wave starts again. Its ghosts are
    // already queued by ArmWaveClock().
    if (bResumingWave)
    {
        bResumingWave = false;

        UE_LOG(LogPacMan, Log, TEXT("PAC: Wave %d starts again."), WaveCount);
        return;
    }

    ++WaveCount;

    UE_LOG(LogPacMan, Log, TEXT("PAC: Wave %d starts."), WaveCount);

    ReleaseNextGhost();
}

// Ghosts take turns in index order. A turn is not wasted on a ghost that was
// destroyed, or that already got out of the house some other way.
void APacGhostManager::ReleaseNextGhost()
{
    while (NextReleaseIndex < Ghosts.Num())
    {
        int32 const    Index = NextReleaseIndex++;
        APacGhostPawn* Ghost = Ghosts[Index];

        if (!IsValid(Ghost) || Ghost->IsEliminated() ||
            Ghost->GetGhostDecisionComponent() == nullptr)
        {
            continue;
        }

        // A ghost that starts outside (ghost 0) still uses up its turn.
        if (Maze->IsGhostHouseTile(GhostStartPositions[Index]) &&
            !Ghost->GetGhostDecisionComponent()->IsInHouse())
        {
            continue;
        }

        ReleaseGhost(Index);
        return;
    }
}

void APacGhostManager::TickReleases(float const DeltaSeconds)
{
    if (PendingReleases.IsEmpty())
    {
        return;
    }

    ReleaseCooldown -= DeltaSeconds;

    if (ReleaseCooldown > 0.0f)
    {
        return;
    }

    ReleaseGhost(PendingReleases[0]);
    PendingReleases.RemoveAt(0);
    ReleaseCooldown = ReleaseStaggerSeconds;
}


void APacGhostManager::ReleaseGhost(int32 const GhostIndex)
{
    if (!Ghosts.IsValidIndex(GhostIndex) || !IsValid(Ghosts[GhostIndex]) ||
        Ghosts[GhostIndex]->IsEliminated())
    {
        return;
    }

    UPacGhostDecisionComponent* Decision = Ghosts[GhostIndex]->GetGhostDecisionComponent();

    // A ghost that already started outside, or is out, is left alone.
    if (Decision != nullptr && Decision->IsInHouse())
    {
        UE_LOG(LogPacMan,
               Log,
               TEXT("PAC: Releasing ghost %d from the house."),
               GhostIndex);

        Decision->StartLeavingHouse();
    }
}

void APacGhostManager::UpdatePlayerHouseLock()
{
    if (PlayerMovement == nullptr)
    {
        return;
    }

    auto const IsInside = [this](FPacGridPosition const & Position)
    {
        return Maze->IsGhostHouseTile(Position) || Maze->IsGhostDoorTile(Position);
    };

    bool bGhostInside = false;
    for (APacGhostPawn const* Ghost : Ghosts)
    {
        if (IsValid(Ghost) && !Ghost->IsEliminated() &&
            Ghost->GetGhostMovementComponent() != nullptr &&
            IsInside(Ghost->GetGhostMovementComponent()->GetCurrentGridPosition()))
        {
            bGhostInside = true;
            break;
        }
    }
    PlayerMovement->SetHouseExitBlocked(bGhostInside);


    // Opens a closed door too, and keeps restarting its timer. Once Pac-Man
    // is out, it closes by itself.
    if (!bGhostInside && IsInside(PlayerMovement->GetCurrentGridPosition()))
    {
        Maze->OpenGhostDoor();
    }
}
