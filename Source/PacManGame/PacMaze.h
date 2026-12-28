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

// The ghost house door opened (true) or closed (false).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnGhostDoorStateChanged, bool, bIsOpen);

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

    //  See FPacGrid::IsWalkable (follows the door's open / closed state).
    bool IsWalkable(FPacGridPosition const & Position,
                    bool                     bAllowGhostHouse = false) const;
    bool IsGhostHouseTile(FPacGridPosition const & Position) const;
    bool IsTunnelTile(FPacGridPosition const & Position) const;
    bool IsGhostDoorTile(FPacGridPosition const & Position) const;
    bool HasGhostDoor() const
    {
        return Grid.HasGhostDoor();
    }

    // -------------------- ghost house door --------------------
    // Opens the door for GhostDoorOpenSeconds (restarts the time if open).
    void OpenGhostDoor();
    void CloseGhostDoor();
    // Called by the ghost manager while play is running. The door does not
    // close while someone is in the doorway.
    void TickGhostDoor(float DeltaSeconds);
    // Movement components report whether they are on, or moving onto, the door
    // tile.
    void SetDoorwayOccupant(UObject const* Occupant, bool bInDoorway);

    UFUNCTION(BlueprintPure, Category = "Maze|Door")
    bool IsGhostDoorOpen() const
    {
        return bGhostDoorOpen;
    }

    UPROPERTY(BlueprintAssignable, Category = "Maze|Door")
    FOnGhostDoorStateChanged OnGhostDoorStateChanged;
    FVector GridToWorld(FPacGridPosition const & Position) const;
    // Also accepts positions outside the grid (the tile just beyond a tunnel).
    FVector GridToWorldUnchecked(FPacGridPosition const & Position) const;
    FPacGridPosition WorldToGrid(FVector const & WorldPosition) const;
    FIntPoint        GetGridSize() const;
    float            GetTileSize() const;
    UPacMazeDataAsset const* GetMazeData() const
    {
        return MazeData;
    }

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
    bool ValidateStartPositions(FString & OutError) const;
    void GameStart() const;

    // -------------------- properties --------------------
    bool bRuntimeInitialized = false;
    // Why the last InitializeRuntime() failed.
    FString LoadError;


    bool  bGhostDoorOpen    = false;
    float GhostDoorTimeLeft = 0.0f;
    // Weak: a fruit destroyed in the doorway must not hold the door forever.
    TSet<TWeakObjectPtr<UObject const>> DoorwayOccupants;

    // How long the door stays open after a ghost last used it.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Maze|Door",
              meta     = (ClampMin = "0.1", AllowPrivateAccess = "true"))
    float GhostDoorOpenSeconds = 1.5f;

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
