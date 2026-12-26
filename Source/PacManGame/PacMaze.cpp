// Fill out your copyright notice in the Description page of Project Settings.

// clang-format off
#include "PacMaze.h"

#include "DrawDebugHelpers.h"
#include "Components/SceneComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/AssetManager.h"
#include "NiagaraFunctionLibrary.h"

#include "Logging/PacManLog.h"
#include "PacMazeDataAsset.h"
#include "PacWallBuilderComponent.h"
#include "PacPlayerPawn.h"
#include "PacGameMode.h"
// clang-format on

#if WITH_EDITOR
void APacMaze::PreviewMaze()
{
    bRuntimeInitialized = false;
    InitializeRuntime();
}

void APacMaze::ClearMazePreview()
{
    if (WallBuilder != nullptr)
    {
        WallBuilder->ClearWalls();
    }

    Grid                = FPacGrid();
    GridSize            = FIntPoint::ZeroValue;
    bRuntimeInitialized = false;
}
#endif


// Sets default values
APacMaze::APacMaze()
{
    PrimaryActorTick.bCanEverTick = true;

    // The camera follows Pac-Man, so it must move AFTER Pac-Man and the ghosts
    // have moved this frame. In the default group the order is undefined, and
    // when the camera runs first it follows last frame's position: the picture
    // shakes (looks like tearing) whenever both move.
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    BaseComponent = CreateDefaultSubobject<USceneComponent>(
        TEXT("RootComponent"));

    SetRootComponent(BaseComponent);
    WallBuilder = CreateDefaultSubobject<UPacWallBuilderComponent>(
        TEXT("WallBuilder"));
    WallBuilder->SetupAttachment(GetRootComponent());

    SpringArmComponent = CreateDefaultSubobject<USpringArmComponent>(
        TEXT("SpringArm"));
    SpringArmComponent->SetupAttachment(GetRootComponent());
    SpringArmComponent->bUsePawnControlRotation = false;


    CameraComponent = CreateDefaultSubobject<UCameraComponent>(
        TEXT("CameraComponent"));

    CameraComponent->SetupAttachment(SpringArmComponent,
                                     USpringArmComponent::SocketName);

    // CameraComponent->ProjectionMode = ECameraPrioectionMode::Orthographic;

    // CameraComponent->OrthoWidth = 3200.0f;

    // CameraComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 2000.0f));

    // CameraComponent->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
}

// Called when the game starts or when spawned
void APacMaze::BeginPlay()
{
    Super::BeginPlay();

    InitializeRuntime();

    // Stop here with the real reason. Carrying on would only hit an unrelated
    // looking assert later. (Not in InitializeRuntime: that also runs in the
    // editor, outside Play.)
    if (!bRuntimeInitialized)
    {
        UE_LOG(LogPacMan, Fatal, TEXT("PAC: Maze failed to load. %s"), *LoadError);
    }

    DrawDebugMaze();

    TargetPlayer = Cast<APacPlayerPawn>(
        UGameplayStatics::GetPlayerPawn(GetWorld(), 0));

    if (MazeData.Get() != nullptr)
    {
        auto const sz = MazeData.Get()->GridSize;
        FPacGridPosition const pt = FPacGridPosition((sz.X / 2) - 1, (sz.Y / 2) - 1);
        auto const tmp  = GridToWorld(pt);
        CenterOfMazeMap = FVector(tmp.X, tmp.Y, 0.f);
        // its now initilized so we can have the size of the map to get the range
        GridRangeY = FVector2D(-1 * GridSize.Y / 2.f, GridSize.Y / 2.f);
        GridRangeY *= TileSize;
        GridRangeX = FVector2D(-1 * GridSize.X / 2.f, GridSize.X / 2.f);
        GridRangeX *= TileSize;
    }

    if (APacGameMode* GM = GetWorld()->GetAuthGameMode<APacGameMode>())
    {
        GM->OnGameStarted.AddUObject(this, &APacMaze::GameStart);
    }
}

void APacMaze::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    if (MazeData == nullptr)
    {
        return;
    }

    InitializeRuntime();
}

void APacMaze::Tick(float const DeltaTime)
{
    Super::Tick(DeltaTime);

    AActor const* Player = TargetPlayer.Get();
    if (Player == nullptr || SpringArmComponent == nullptr)
    {
        return;
    }

    FVector const Home     = CenterOfMazeMap;
    FVector const ToPlayer = Player->GetActorLocation() - Home;

    // Same axes you used for the working version, plus the perpendicular one.
    FVector const AxisA = FVector::RightVector;    // existing axis (world Y)
    FVector const AxisB = FVector::ForwardVector;  // new axis (world X)

    float const OffsetA = FVector::DotProduct(ToPlayer, AxisA);
    float const OffsetB = FVector::DotProduct(ToPlayer, AxisB);

    float const DesiredA = FMath::GetMappedRangeValueClamped(GridRangeY,
                                                             CameraRangeVertical,
                                                             OffsetA);
    float const DesiredB = FMath::GetMappedRangeValueClamped(GridRangeX,
                                                             CameraRangeHorizental,
                                                             OffsetB);

    FVector const DesiredLoc = Home + AxisA * DesiredA + AxisB * DesiredB;
    if (bDrawDebugWalls)
    {
        DrawDebugLine(GetWorld(), FVector(0, 0, 0), AxisA * 200, FColor::Green);
        DrawDebugLine(GetWorld(), FVector(0, 0, 0), AxisB * 200, FColor::Red);
        DrawDebugLine(GetWorld(), Home, DesiredLoc, FColor::White);
    }

    SpringArmComponent->SetWorldLocation(
        FMath::VInterpTo(SpringArmComponent->GetComponentLocation(),
                         DesiredLoc,
                         DeltaTime,
                         SpringArmTrackSpeed));
}

void APacMaze::GameStart() const
{
    if (MazeData)
    {
        UGameplayStatics::PlaySound2D(GetWorld(), MazeData->IntroSound.Get());
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,
                                                       MazeData->SpawnEffect.Get(),
                                                       FVector(0.f, 0.f, 50000.f),
                                                       FRotator::ZeroRotator,
                                                       FVector::OneVector,
                                                       true,
                                                       true,
                                                       ENCPoolMethod::AutoRelease);
    }
}

void APacMaze::InitializeRuntime()
{
    if (bRuntimeInitialized)
    {
        return;
    }

    LoadError.Reset();

    if (MazeData == nullptr)
    {
        LoadError = TEXT("No MazeData asset is assigned to the maze.");
        return;
    }

    FString ParseError;

    if (!FPacGrid::TryParse(MazeData->Layout, MazeData->GridSize, Grid, ParseError))
    {
        LoadError = FString::Printf(TEXT("Maze '%s': %s"),
                                    *MazeData->GetName(),
                                    *ParseError);
        UE_LOG(LogPacMan, Error, TEXT("%s"), *LoadError);

        return;
    }

    GridSize = Grid.GetSize();

    if (!ValidateStartPositions(LoadError))
    {
        UE_LOG(LogPacMan, Error, TEXT("%s"), *LoadError);


        // Leave the maze in a clean "not initialized" state.
        Grid     = FPacGrid();
        GridSize = FIntPoint::ZeroValue;
        return;
    }

    bRuntimeInitialized = true;

    // Meshes for the walls (does nothing without a Style).
    if (WallBuilder != nullptr)
    {
        WallBuilder->BuildWalls(Grid, TileSize);
    }

    UE_LOG(LogPacMan,
           Warning,
           TEXT("PAC: Maze initialized. Size=(%d,%d), Data=%s"),
           GridSize.X,
           GridSize.Y,
           *GetNameSafe(MazeData));
}

bool APacMaze::ValidateStartPositions(FString & OutError) const
{
    FPacGridPosition const PlayerStart = MazeData->PlayerStart;

    if (!Grid.IsValidPosition(PlayerStart))
    {
        OutError = FString::Printf(TEXT("Maze '%s' has an invalid "
                                        "PlayerStart at (%d, %d)."),
                                   *MazeData->GetName(),
                                   PlayerStart.X,
                                   PlayerStart.Y);

        return false;
    }

    for (int32 Index = 0; Index < MazeData->GhostStarts.Num(); ++Index)
    {
        FPacGridPosition const GhostStart = MazeData->GhostStarts[Index];

        if (!Grid.IsValidPosition(GhostStart))
        {
            OutError = FString::Printf(TEXT("Maze '%s' has invalid "
                                            "GhostStart[%d] at (%d, %d)."),
                                       *MazeData->GetName(),
                                       Index,
                                       GhostStart.X,
                                       GhostStart.Y);

            return false;
        }

        if (!Grid.IsWalkable(GhostStart, true))
        {
            OutError = FString::Printf(TEXT("Maze '%s' has GhostStart[%d] "
                                            "at (%d, %d), "
                                            "but that cell is a wall."),
                                       *MazeData->GetName(),
                                       Index,
                                       GhostStart.X,
                                       GhostStart.Y);

            return false;
        }

        // A ghost that starts inside the house needs a way out.
        if (Grid.IsGhostHouse(GhostStart))
        {
            FPacGridPosition const Exit = MazeData->GhostHouseExit;

            EPacDirection FirstStep = EPacDirection::None;
            if (Grid.IsGhostDoor(Exit))
            {
                OutError = FString::Printf(TEXT("Maze '%s': GhostHouseExit "
                                                "(%d, %d) is the door tile "
                                                "'D'. Set it to the street "
                                                "tile just outside the "
                                                "door."),
                                           *MazeData->GetName(),
                                           Exit.X,
                                           Exit.Y);

                return false;
            }


            if (!Grid.IsWalkable(Exit) || Grid.IsGhostHouse(Exit) ||
                !Grid.FindFirstStep(GhostStart, Exit, EPacDirection::None, FirstStep, true))
            {
                OutError = FString::Printf(TEXT("Maze '%s': GhostStart[%d] "
                                                "is inside the ghost "
                                                "house, but GhostHouseExit "
                                                "(%d, %d) is not a "
                                                "street "
                                                "tile reachable from it."),
                                           *MazeData->GetName(),
                                           Index,
                                           Exit.X,
                                           Exit.Y);

                return false;
            }
        }
    }

    if (!Grid.IsWalkable(PlayerStart) || Grid.IsGhostHouse(PlayerStart))
    {
        OutError = FString::Printf(TEXT("Maze '%s' has PlayerStart at (%d, "
                                        "%d), but that cell is a "
                                        "wall or inside the ghost house."),
                                   *MazeData->GetName(),
                                   PlayerStart.X,
                                   PlayerStart.Y);

        return false;
    }
    return true;
}

void APacMaze::DrawDebugMaze() const
{
    // Nothing to draw if the layout failed to load (the error is already
    // logged); GetPlayerStart() below would also assert.
    if (!bRuntimeInitialized || !bDrawDebugWalls)
    {
        return;
    }
    for (int32 Y = 0; Y < GridSize.Y; ++Y)
    {
        for (int32 X = 0; X < GridSize.X; ++X)
        {
            FPacGridPosition const Position(X, Y);
            EPacTileType const     Tile = GetTile(Position);

            FVector const WorldPosition = GridToWorld(Position);

            FVector const BoxExtent = WallExtent;

            if (Tile == EPacTileType::Wall)
            {

                DrawDebugBox(GetWorld(),
                             WorldPosition,
                             BoxExtent,
                             FColor::Blue,
                             true,
                             -1.0f,
                             0,
                             2.0f);
            }
            else if (Tile == EPacTileType::GhostHouse)
            {
                DrawDebugBox(GetWorld(),
                             WorldPosition,
                             BoxExtent * 0.5,
                             FColor::Magenta,
                             true,
                             -1.0f,
                             0,
                             1.0f);
            }
            else if (Tile == EPacTileType::GhostDoor)
            {
                DrawDebugBox(GetWorld(),
                             WorldPosition,
                             BoxExtent * 0.5,
                             FColor::Orange,
                             true,
                             -1.0f,
                             0,
                             2.0f);
            }
            else if (Tile == EPacTileType::Tunnel)
            {
                DrawDebugBox(GetWorld(),
                             WorldPosition,
                             BoxExtent * 0.5,
                             FColor::Yellow,
                             true,
                             -1.0f,
                             0,
                             1.0f);
            }
            else if (Tile == EPacTileType::Pellet)
            {
                // DrawDebugPoint(GetWorld(), WorldPosition, 10.0f, FColor::Yellow, true, -1.0f);
            }
        }
    }
    FPacGridPosition const PlayerStart = GetPlayerStart();

    DrawDebugSphere(GetWorld(),
                    GridToWorld(PlayerStart),
                    TileSize * 0.2f,
                    16,
                    FColor::Green,
                    true,
                    -1.0f,
                    0,
                    2.0f);
}

bool APacMaze::IsValidGridPosition(FPacGridPosition const & Position) const
{
    return Grid.IsValidPosition(Position);
}

EPacTileType APacMaze::GetTile(FPacGridPosition const & Position) const
{
    return Grid.GetTile(Position);
}

void APacMaze::SetTile(FPacGridPosition const & Position, EPacTileType TileType)
{
    Grid.SetTile(Position, TileType);
}

bool APacMaze::IsWalkable(FPacGridPosition const & Position,
                          bool const               bAllowGhostHouse) const
{
    return Grid.IsWalkable(Position, bAllowGhostHouse);
}

bool APacMaze::IsGhostHouseTile(FPacGridPosition const & Position) const
{
    return Grid.IsGhostHouse(Position);
}

bool APacMaze::IsTunnelTile(FPacGridPosition const & Position) const
{
    return Grid.IsTunnel(Position);
}

bool APacMaze::IsGhostDoorTile(FPacGridPosition const & Position) const
{
    return Grid.IsGhostDoor(Position);
}

void APacMaze::OpenGhostDoor()
{
    GhostDoorTimeLeft = GhostDoorOpenSeconds;

    if (!bGhostDoorOpen)
    {
        bGhostDoorOpen = true;
        Grid.SetGhostDoorOpen(true);
        OnGhostDoorStateChanged.Broadcast(true);
    }
}

void APacMaze::CloseGhostDoor()
{
    GhostDoorTimeLeft = 0.0f;

    if (bGhostDoorOpen)
    {
        bGhostDoorOpen = false;
        Grid.SetGhostDoorOpen(false);
        OnGhostDoorStateChanged.Broadcast(false);
    }
}

void APacMaze::SetDoorwayOccupant(UObject const* Occupant, bool const bInDoorway)
{
    if (bInDoorway)
    {
        DoorwayOccupants.Add(Occupant);
    }
    else
    {
        DoorwayOccupants.Remove(Occupant);
    }
}


void APacMaze::TickGhostDoor(float const DeltaSeconds)
{
    if (!bGhostDoorOpen)
    {
        return;
    }

    GhostDoorTimeLeft -= DeltaSeconds;

    // Drop occupants that no longer exist.
    for (auto It = DoorwayOccupants.CreateIterator(); It; ++It)
    {
        if (!It->IsValid())
        {
            It.RemoveCurrent();
        }
    }

    // Like a lift door: time is up, but wait until the doorway is clear.
    if (GhostDoorTimeLeft <= 0.0f && DoorwayOccupants.IsEmpty())
    {
        CloseGhostDoor();
    }
}


FVector APacMaze::GridToWorld(FPacGridPosition const & Position) const
{
    check(IsValidGridPosition(Position));
    return GridToWorldUnchecked(Position);
}

FVector APacMaze::GridToWorldUnchecked(FPacGridPosition const & Position) const
{
    FVector const LocalPosition((static_cast<float>(Position.X)) * TileSize,
                                (static_cast<float>(Position.Y)) * TileSize,
                                0.0f);

    return GetActorTransform().TransformPosition(LocalPosition);
}

FPacGridPosition APacMaze::WorldToGrid(FVector const & WorldPosition) const
{
    FVector const LocalPosition = GetActorTransform().InverseTransformPosition(
        WorldPosition);

    int32 const X = FMath::FloorToInt(LocalPosition.X / TileSize);
    int32 const Y = FMath::FloorToInt(LocalPosition.Y / TileSize);

    return FPacGridPosition(X, Y);
}

FIntPoint APacMaze::GetGridSize() const
{
    return Grid.GetSize();
}

float APacMaze::GetTileSize() const
{
    return TileSize;
}

bool APacMaze::TryGetNeighborWrapping(FPacGridPosition const & Position,
                                      EPacDirection const      Direction,
                                      FPacGridPosition & OutNeighbor) const
{
    return Grid.TryGetNeighborWrapping(Position, Direction, OutNeighbor);
}


bool APacMaze::TryGetNeighbor(FPacGridPosition const & Position,
                              EPacDirection const      Direction,
                              FPacGridPosition &       OutNeighbor) const
{
    return Grid.TryGetNeighbor(Position, Direction, OutNeighbor);
}

bool APacMaze::TryGetTile(FPacGridPosition const & Position,
                          EPacTileType &           OutTile) const
{
    return Grid.TryGetTile(Position, OutTile);
}

FPacGridPosition APacMaze::GetPlayerStart() const
{
    check(MazeData);

    return MazeData->PlayerStart;
}

TArray<FPacGridPosition> const & APacMaze::GetGhostStarts() const
{
    check(MazeData);

    return MazeData->GhostStarts;
}

FPacGridPosition APacMaze::GetGhostHouseExit() const
{
    check(MazeData);

    return MazeData->GhostHouseExit;
}


UCameraComponent* APacMaze::GetCameraComponent() const
{
    return CameraComponent;
}
