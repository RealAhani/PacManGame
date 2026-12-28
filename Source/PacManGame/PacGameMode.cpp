// Fill out your copyright notice in the Description page of Project Settings.

// clang-format off
#include "PacGameMode.h"
#include "PacMaze.h"
#include "PacPelletManager.h"
#include "PacPlayerState.h"
#include "PacGhostManager.h"
#include "PacFruitManager.h"
#include "PacPlayerPawn.h"
#include "PacGridMovementComponent.h"
#include "PacPlayerController.h"
#include "Logging/PacManLog.h"

#include "LevelLoader.h"

#include "Kismet/GameplayStatics.h"
// clang-format on

APacGameMode::APacGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    PlayerStateClass              = APacPlayerState::StaticClass();
}

void APacGameMode::EndPlay(EEndPlayReason::Type const Reason)
{
    if (ULevelLoader* Loader = GetGameInstance()
                                   ? GetGameInstance()->GetSubsystem<ULevelLoader>()
                                   : nullptr)
    {
        Loader->OnLevelReady.RemoveDynamic(this, &APacGameMode::HandleLevelReady);
    }
    Super::EndPlay(Reason);
}

void APacGameMode::BeginPlay()
{
    Super::BeginPlay();

    if (!InitializeLevel())
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: Level initialization failed, the game will not run. "
                    "See the errors above."));
    }

    ULevelLoader* Loader = GetGameInstance()->GetSubsystem<ULevelLoader>();
    if (Loader && Loader->IsTransitioning())
    {
        Loader->OnLevelReady.AddDynamic(this, &APacGameMode::HandleLevelReady);
    }
    else
    {
        BeginGameplay();  // PIE, or a map opened without the loader
    }
}

void APacGameMode::Tick(float const DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (PacManGameState == EPacGameState::Playing)
    {
        CheckGhostCollision();
        CheckFruitContact();
    }
}


// BeginPlay order between different actors (GameMode, PlayerController, Pawn,
// Maze...) is not guaranteed. So only this function wires them together, in an
// order that makes each step's inputs ready:
//   1. find everything, fail loudly if something is missing
//   2. camera -> maze
//   3. player pawn learns the maze (so its grid position is valid)
//   4. pellets (need the maze) and the score / level-complete bindings
//   5. ghosts last, because they read the player's grid position
bool APacGameMode::InitializeLevel()
{
    UWorld* World = GetWorld();

    // ---- 1. find everything ----
    Maze = Cast<APacMaze>(
        UGameplayStatics::GetActorOfClass(World, APacMaze::StaticClass()));
    if (Maze == nullptr)
    {
        UE_LOG(LogPacMan, Error, TEXT("PAC: No APacMaze placed in the level."));
        return false;
    }
    if (!Maze->IsRuntimeInitialized())
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: Maze '%s' is not initialized. Is MazeData assigned "
                    "and valid?"),
               *Maze->GetName());
        return false;
    }

    PelletManager = Cast<APacPelletManager>(
        UGameplayStatics::GetActorOfClass(World, APacPelletManager::StaticClass()));
    if (PelletManager == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: No APacPelletManager placed in the level."));
        return false;
    }

    GhostManager = Cast<APacGhostManager>(
        UGameplayStatics::GetActorOfClass(World, APacGhostManager::StaticClass()));
    if (GhostManager == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: No APacGhostManager placed in the level."));
        return false;
    }

    APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
    if (PlayerController == nullptr)
    {
        UE_LOG(LogPacMan, Error, TEXT("PAC: There is no player controller."));
        return false;
    }

    PlayerPawn = Cast<APacPlayerPawn>(PlayerController->GetPawn());
    if (PlayerPawn == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: Player controller '%s' has no APacPlayerPawn. "
                    "Check "
                    "DefaultPawnClass in the GameMode."),
               *PlayerController->GetName());
        return false;
    }

    UPacGridMovementComponent* PlayerMovement = PlayerPawn->GetGridMovementComponent();
    if (PlayerMovement == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: Player pawn has no grid movement component."));
        return false;
    }

    FruitManager = Cast<APacFruitManager>(
        UGameplayStatics::GetActorOfClass(World, APacFruitManager::StaticClass()));

    if (FruitManager == nullptr)
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: No APacFruitManager placed in the level: no bonus "
                    "fruit."));
        return false;
    }


    // ---- 2. camera ----
    PlayerController->SetViewTarget(Maze);

    // ---- 3. player + GridMovement ----
    PlayerPawn->InitializeMaze(Maze);

    // ---- 4. pellets, score, level complete ----
    PelletManager->Initialize(Maze);  // Spanw pelelts + init Maze ref

    PelletManager->BindToPlayerMovement(
        PlayerMovement);  // player and pellet collision detect i dont do it in
                          // GameMode::Tick bc when player does not move i dont
                          // want to check for this collision so its binded to
                          // movement of player and handled inside PelletManager

    PlayerMovement->OnDashStep.AddUObject(this, &APacGameMode::HandleDashStep);

    PelletManager->OnPelletConsumed.AddDynamic(this, &APacGameMode::AddScoreToPlayer);

    PelletManager->OnPowerPelletConsumed
        .AddDynamic(this, &APacGameMode::HandlePowerPelletConsumed);

    PelletManager->OnAllPelletsConsumed.AddUObject(this, &APacGameMode::HandleLevelWon);

    // ---- 5. ghosts ----
    GhostManager->Initialize(Maze, PlayerMovement);
    GhostManager->OnGhostEaten.AddDynamic(this, &APacGameMode::AddScoreToPlayer);
    GhostManager->OnAllGhostsDestroyed.AddUObject(this, &APacGameMode::HandleLevelWon);

    // ---- 6. Fruits ----
    FruitManager->Initialize(Maze, PelletManager, PlayerMovement);
    FruitManager->OnFruitEaten.AddDynamic(this, &APacGameMode::AddScoreToPlayer);

    // ---- 7. Player State (Player Lives) ----
    if (APacPlayerState* PacPlayerState = PlayerController
                                              ->GetPlayerState<APacPlayerState>())
    {
        PacPlayerState->SetLives(StartingLives);
    }
    else
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: No APacPlayerState, lives will not work."));
        return false;
    }


    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: Level initialized with maze '%s'."),
           *Maze->GetName());

    // ---- 8. Player Need a reference to the Managers ----
    // init manager on the pawn for allowing it to access managers delegates to bind with them
    PlayerPawn->InitializeManager(PelletManager, FruitManager, GhostManager);
    return true;
}


void APacGameMode::HandleLevelReady()
{
    if (ULevelLoader* Loader = GetGameInstance()->GetSubsystem<ULevelLoader>())
    {
        Loader->OnLevelReady.RemoveDynamic(this, &APacGameMode::HandleLevelReady);
    }
    BeginGameplay();
}

void APacGameMode::BeginGameplay()
{
    if (bGameStarted)
        return;
    bGameStarted = true;

    // light only: play the intro, enable movement, start ghost AI
    OnGameStarted.Broadcast();
    // start the actual game
    GameStart();
}

// READY: everything frozen for a moment, then play starts. Used at level start
// and after every death.
void APacGameMode::GameStart()
{
    // disable movement
    SetGameState(EPacGameState::Ready);
    SetActorsMovementEnabled(false);

    if (PlayerPawn)
    {
        PlayerPawn->Restart();
    }

    APacPlayerController* pc = Cast<APacPlayerController>(
        UGameplayStatics::GetPlayerController(this, 0));

    if (pc != nullptr)
    {
        pc->ResetController();
    }
    else
    {
        UE_LOG(LogPacMan,
               Error,
               TEXT("PAC: GameMode GameStart : PlayerController not "
                    "available LasSubmitDirection not reseted to None"));
    }

    GetWorldTimerManager().SetTimer(ReadyTimerHandle,
                                    this,
                                    &APacGameMode::StartPlaying,
                                    FMath::Max(ReadySeconds, KINDA_SMALL_NUMBER),
                                    false);
}


void APacGameMode::StartPlaying()
{
    SetActorsMovementEnabled(true);
    SetGameState(EPacGameState::Playing);
}

void APacGameMode::HandlePowerPelletConsumed()
{
    if (PacManGameState == EPacGameState::Playing && GhostManager != nullptr)
    {
        GhostManager->StartFrightened();
    }
}

void APacGameMode::AddScoreToPlayer(int32 const ScoreValue)
{
    APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);

    APacPlayerState*
        PacPlayerState = PlayerController != nullptr
                             ? PlayerController->GetPlayerState<APacPlayerState>()
                             : nullptr;

    if (PacPlayerState == nullptr)
    {
        UE_LOG(LogPacMan, Error, TEXT("PAC: Cannot add score. No APacPlayerState."));
        return;
    }

    PacPlayerState->AddScore(ScoreValue);
}

APacMaze* APacGameMode::GetMaze() const
{
    return Maze;
}

APacPelletManager* APacGameMode::GetPelletManager() const
{
    return PelletManager;
}

void APacGameMode::HandleLevelWon()
{
    if (PacManGameState != EPacGameState::Playing)
    {
        return;
    }

    SetGameState(EPacGameState::LevelComplete);
    SetActorsMovementEnabled(false);
    UE_LOG(LogPacMan, Log, TEXT("PAC: Level complete."));
    OnLevelCompelet.Broadcast();

    GoToNextLevel();
}

APacGhostManager* APacGameMode::GetGhostManager() const
{
    return GhostManager;
}

APacFruitManager* APacGameMode::GetFruitManager() const
{
    return FruitManager;
}


// Collision is a distance test on the maze plane, not a physics overlap. Both
// sides move continuously between tile centres, so this also catches the
// "swap" case (Pac-Man and a ghost passing through each other on one edge)
// that a same-tile check would miss.
void APacGameMode::CheckGhostCollision()
{
    if (PlayerPawn == nullptr || GhostManager == nullptr || Maze == nullptr)
    {
        return;
    }
#if PAC_DEV
    // true is invincible so we come back (UE_DEV)
    if (PlayerPawn->GetGodMode())
        return;
#endif

    float const HitDistance = Maze->GetTileSize() * HitDistanceInTiles;

    // Also eats frightened ghosts; returns true only if Pac-Man was caught.
    if (GhostManager->UpdateContacts(PlayerPawn->GetActorLocation(), HitDistance))
    {
        HandlePlayerCaught();
    }
}

// Eating the fruit: same distance test as the ghosts. Fires the fruit
// manager's OnFruitEaten, which adds the score.
void APacGameMode::CheckFruitContact()
{
    if (PlayerPawn == nullptr || FruitManager == nullptr || Maze == nullptr)
    {
        return;
    }

    FruitManager->UpdateContacts(PlayerPawn->GetActorLocation(),
                                 Maze->GetTileSize() * HitDistanceInTiles);
}


void APacGameMode::HandleDashStep()
{
    if (PacManGameState == EPacGameState::Playing)
    {
        CheckGhostCollision();
    }
    if (PacManGameState == EPacGameState::Playing)
    {
        CheckFruitContact();
    }
}


void APacGameMode::HandlePlayerCaught()
{
    SetGameState(EPacGameState::Dying);
    SetActorsMovementEnabled(false);

    APacPlayerState* PacPlayerState = PlayerPawn->GetPlayerState<APacPlayerState>();

    if (PacPlayerState == nullptr)
    {
        UE_LOG(LogPacMan, Error, TEXT("PAC: Player pawn has no APacPlayerState."));
    }
    else
    {
        PacPlayerState->LoseLife();
    }
    PlayerPawn->OnDeadPacPlayer.Broadcast();

    GetWorldTimerManager().SetTimer(DeathTimerHandle,
                                    this,
                                    &APacGameMode::FinishDeath,
                                    FMath::Max(DeathPauseSeconds, KINDA_SMALL_NUMBER),
                                    false);
}

void APacGameMode::FinishDeath()
{
    APacPlayerState* PacPlayerState = PlayerPawn != nullptr
                                          ? PlayerPawn->GetPlayerState<APacPlayerState>()
                                          : nullptr;

    if (PacPlayerState == nullptr || PacPlayerState->GetLives() <= 0)
    {
        GameOver();
        return;
    }

    // Back to the start tiles, then everyone moves again.
    PlayerPawn->InitializeMaze(Maze);
    GhostManager->ResetGhosts();

    GameStart();
    PlayerPawn->OnResetPacPlayer.Broadcast();
}

void APacGameMode::SetActorsMovementEnabled(bool const bEnabled)
{
    if (PlayerPawn != nullptr)
    {
        PlayerPawn->SetMovementEnabled(bEnabled);
    }

    if (GhostManager != nullptr)
    {
        GhostManager->SetMovementEnabled(bEnabled);
    }

    if (FruitManager != nullptr)
    {
        FruitManager->SetMovementEnabled(bEnabled);
    }
}

void APacGameMode::SetGameState(EPacGameState const NewState)
{
    if (PacManGameState == NewState)
    {
        return;
    }

    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: Game state %s -> %s"),
           *UEnum::GetValueAsString(PacManGameState),
           *UEnum::GetValueAsString(NewState));

    PacManGameState = NewState;
}

void APacGameMode::RestartLevel() const
{
    FString const LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
    UGameplayStatics::OpenLevel(this, FName(*LevelName));
}

void APacGameMode::GameOver()
{
    SetGameState(EPacGameState::GameOver);

    UE_LOG(LogPacMan, Log, TEXT("PAC: Game over."));

    OnGameOver.Broadcast();
    GetWorldTimerManager().SetTimer(DeathTimerHandle,
                                    this,
                                    &APacGameMode::RestartLevel,
                                    FMath::Max(DeathPauseSeconds, KINDA_SMALL_NUMBER),
                                    false);
    GameStart();
}

void APacGameMode::GoToNextLevel()
{
    // TODO: FIX-Me (Need to goto next level after win)
    // Its Win now restart the level
    GetWorldTimerManager().SetTimer(DeathTimerHandle,
                                    this,
                                    &APacGameMode::RestartLevel,
                                    FMath::Max(DeathPauseSeconds, KINDA_SMALL_NUMBER),
                                    false);
}
