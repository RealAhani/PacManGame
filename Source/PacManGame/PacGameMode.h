// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Dev/PacDevConfig.h"
#include "PacGameMode.generated.h"
// clang-format on

class APacMaze;
class APacPlayerPawn;
class APacPelletManager;
class APacPlayerState;
class APacGhostManager;
class APacFruitManager;

UENUM()
enum class EPacGameState : uint8
{
    Initializing,  // before InitializeLevel() succeeded
    Ready,         // "READY!" pause, everything frozen, then play starts
    Playing,
    Dying,         // short freeze after Pac-Man was caught
    GameOver,
    LevelComplete
};

DECLARE_MULTICAST_DELEGATE(FOnPacGameOver);
DECLARE_MULTICAST_DELEGATE(FOnPacLevelCompelet);
DECLARE_MULTICAST_DELEGATE(FOnPacGameStarted);  // Specific to the game start

UCLASS()
class PACMANGAME_API APacGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:

    FOnPacGameStarted OnGameStarted;
    bool              IsGameStarted() const
    {
        return bGameStarted;
    }

    APacGameMode();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(EEndPlayReason::Type const Reason) override;

    APacMaze*          GetMaze() const;
    APacPelletManager* GetPelletManager() const;
    APacGhostManager*  GetGhostManager() const;
    APacFruitManager*  GetFruitManager() const;
    EPacGameState      GetGameState() const
    {
        return PacManGameState;
    }
    void                RestartLevel() const;
    void                GoToNextLevel();
    FOnPacGameOver      OnGameOver;
    FOnPacLevelCompelet OnLevelCompelet;
#if PAC_DEV
    void PacLose()
    {
        GameOver();
    }
    void PacWin()
    {
        HandleLevelWon();
    }
#endif

private:

    UFUNCTION()
    void HandleLevelReady();
    void PrepareGame();    // heavy work, runs behind the loading screen
    void BeginGameplay();  // light work, runs when the screen is gone

    // All pellets eaten, or all ghosts destroyed.
    void HandleLevelWon();
    // Wires the whole level together in ONE fixed order (see the .cpp).
    // Nothing else may depend on BeginPlay order between actors.
    bool InitializeLevel();

    UFUNCTION()
    void AddScoreToPlayer(int32 Amount);

    UFUNCTION()
    void HandlePowerPelletConsumed();
    // -------------------- collision / lives --------------------
    void GameStart();
    void StartPlaying();
    void CheckGhostCollision();
    void CheckFruitContact();
    // Contact checks between the small steps of a dash.
    void HandleDashStep();
    void HandlePlayerCaught();
    void FinishDeath();
    void SetActorsMovementEnabled(bool bEnabled);
    void SetGameState(EPacGameState NewState);
    void GameOver();

private:

    bool bGameStarted = false;
    // Number of lives at the start of a game.
    UPROPERTY(EditDefaultsOnly, Category = "Rules", meta = (ClampMin = "1"))
    int32 StartingLives = 3;

    // The pause before play starts, at level start and after each death.
    UPROPERTY(EditDefaultsOnly, Category = "Rules", meta = (ClampMin = "0.0"))
    float ReadySeconds = 2.0f;


    // How long everything stays frozen after Pac-Man is caught.
    UPROPERTY(EditDefaultsOnly, Category = "Rules", meta = (ClampMin = "0.0"))
    float DeathPauseSeconds = 1.5f;

    // Pac-Man and a ghost touch when closer than this many tiles.
    UPROPERTY(EditDefaultsOnly, Category = "Rules", meta = (ClampMin = "0.1"))
    float HitDistanceInTiles = 0.5f;

    UPROPERTY(VisibleInstanceOnly, Category = "Rules")
    EPacGameState PacManGameState = EPacGameState::Initializing;

    UPROPERTY()
    TObjectPtr<APacPlayerPawn> PlayerPawn;

    FTimerHandle DeathTimerHandle;
    FTimerHandle ReadyTimerHandle;


    UPROPERTY()
    TObjectPtr<APacMaze> Maze;

    UPROPERTY(VisibleAnyWhere,
              BlueprintReadWrite,
              Category = "Manager",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<APacPelletManager> PelletManager;

    UPROPERTY(VisibleAnyWhere,
              BlueprintReadWrite,
              Category = "Manager",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<APacGhostManager> GhostManager;

    // Optional: a level without a fruit manager simply has no fruit.
    UPROPERTY(VisibleAnyWhere,
              BlueprintReadWrite,
              Category = "Manager",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<APacFruitManager> FruitManager;
};
