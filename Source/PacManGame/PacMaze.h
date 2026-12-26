// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/StreamableManager.h"
#include "PacGridTypes.h"
#include "Grid/PacGrid.h"
#include "PacMaze.generated.h"
// clang-format on

class UPacMazeDataAsset;
class USceneComponent;
class UCameraComponent;
class USpringArmComponent;
class APacPlayerPawn;
class UPacWallBuilderComponent;

/**
 * The Unreal side of the maze: world positions, camera and debug drawing.
 * All tile data and grid rules live in FPacGrid (see Grid/PacGrid.h); the
 * functions below simply forward to it.
 */
UCLASS()
class PACMANGAME_API APacMaze : public AActor
{
    GENERATED_BODY()

public:

    // Sets default values for this actor's properties
    APacMaze();
    // -------------------- functions --------------------

    void InitializeRuntime();
    // True once the layout parsed and the start positions validated.
    bool IsRuntimeInitialized() const
    {
        return bRuntimeInitialized;
    }

    EPacTileType GetTile(FPacGridPosition const & Position) const;
    void SetTile(FPacGridPosition const & Position, EPacTileType TileType);

    bool IsValidGridPosition(FPacGridPosition const & Position) const;

    // Walkable = not a wall and not the ghost house; pass true to allow the house.
    bool    IsWalkable(FPacGridPosition const & Position,
                       bool                     bAllowGhostHouse = false) const;
    bool    IsGhostHouseTile(FPacGridPosition const & Position) const;
    bool    IsTunnelTile(FPacGridPosition const & Position) const;
    FVector GridToWorld(FPacGridPosition const & Position) const;
    // Also accepts positions outside the grid (the tile just beyond a tunnel).
    FVector GridToWorldUnchecked(FPacGridPosition const & Position) const;
    FPacGridPosition WorldToGrid(FVector const & WorldPosition) const;
    FIntPoint        GetGridSize() const;
    float            GetTileSize() const;

    bool TryGetNeighbor(FPacGridPosition const & Position,
                        EPacDirection            Direction,
                        FPacGridPosition &       OutNeighbor) const;

    // Same as TryGetNeighbor, plus the tunnel (see FPacGrid).
    bool TryGetNeighborWrapping(FPacGridPosition const & Position,
                                EPacDirection            Direction,
                                FPacGridPosition &       OutNeighbor) const;
    bool TryGetTile(FPacGridPosition const & Position, EPacTileType & OutTile) const;

    void DrawDebugMaze() const;  // DEBUG_DRAW

    FPacGridPosition                 GetPlayerStart() const;
    TArray<FPacGridPosition> const & GetGhostStarts() const;
    FPacGridPosition                 GetGhostHouseExit() const;
    UCameraComponent*                GetCameraComponent() const;

    FPacGrid const & GetGrid() const
    {
        return Grid;
    }


#if WITH_EDITOR
    // Editor buttons (maze Details panel): show the walls without pressing
    // Play. The preview parts are transient, so they are not saved in the level.
    UFUNCTION(CallInEditor, Category = "Maze|Preview")
    void PreviewMaze();

    UFUNCTION(CallInEditor, Category = "Maze|Preview")
    void ClearMazePreview();
#endif

protected:

    // Called when the game starts or when spawned
    virtual void BeginPlay() override;
    virtual void PostInitializeComponents() override;
    virtual void Tick(float const DeltaTime) override;

private:

    // -------------------- functions --------------------
    bool ValidateStartPositions() const;
    void GameStart() const;

    // -------------------- properties --------------------
    bool bRuntimeInitialized = false;

    FPacGrid Grid;

    UPROPERTY(EditDefaultsOnly, Category = "Maze")
    TObjectPtr<UPacMazeDataAsset> MazeData;

    UPROPERTY(VisibleAnywhere, Category = "Maze|Grid")
    FIntPoint GridSize = FIntPoint::ZeroValue;

    //   TileSize is the width/height of one logical cell in Unreal units.
    UPROPERTY(EditDefaultsOnly, Category = "Maze|Grid", meta = (ClampMin = "1.0"))
    float TileSize = 100.0f;

    UPROPERTY(EditAnywhere, Category = "Components")
    TObjectPtr<USceneComponent> BaseComponent;

    // Builds the wall meshes. Pick its Style (a PacWallStyle asset) in the maze
    // Blueprint; with no Style the maze has no wall meshes.
    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<UPacWallBuilderComponent> WallBuilder;

    // -------------------- camera --------------------
    UPROPERTY(EditAnywhere, Category = "Components")
    TObjectPtr<USpringArmComponent> SpringArmComponent;

    // it used for interpolation of the spring arm in tick
    FVector2D GridRangeY = FVector2D::ZeroVector;
    FVector2D GridRangeX = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Components")
    FVector2D CameraRangeVertical = FVector2D(-950, 1000);

    UPROPERTY(EditAnywhere, Category = "Components")
    FVector2D CameraRangeHorizental = FVector2D(-300, 450);

    UPROPERTY(EditAnywhere, Category = "Components")
    float SpringArmTrackSpeed = 1000.f;

    UPROPERTY(EditAnywhere, Category = "Components")
    TObjectPtr<UCameraComponent> CameraComponent;

    TWeakObjectPtr<APacPlayerPawn> TargetPlayer;

    UPROPERTY(EditAnywhere, Category = "Components")
    FVector CenterOfMazeMap;

    // -------------------- Debug --------------------
    // The blue wireframe boxes. Turn off once the wall meshes are set up.
    UPROPERTY(EditDefaultsOnly, Category = "Maze|Debug")
    bool bDrawDebugWalls = true;

public:

    // -------------------- Debug --------------------
    FVector const WallExtent = FVector(50.0, 50.0, 10.0);
};
