// clang-format off
#include "PacWallBuilderComponent.h"
#include "Grid/PacGrid.h"
#include "Logging/PacManLog.h"
#include "PacWallStyle.h"
#include "PacMaze.h"

#include "LevelLoadingUtils.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
// clang-format on

namespace
{
// Where one piece goes, relative to the maze: the tile centre, turned by
// the piece's quarter turns, with the style's scale and offsets applied.
FTransform MakeWallTransform(FPacGridPosition const &     Position,
                             FPacWallPlacement const &    Placement,
                             FPacWallPieceSetting const & Setting,
                             UPacWallStyle const &        Style,
                             float const                  TileSize)
{
    float const TileScale = TileSize / FMath::Max(Style.ReferenceTileSize, 1.0f);

    // One clockwise quarter turn (seen from above) is -90 degrees of yaw.
    float const TurnYaw = -90.0f * static_cast<float>(Placement.QuarterTurns);

    FVector const TileCentre(static_cast<float>(Position.X) * TileSize,
                             static_cast<float>(Position.Y) * TileSize,
                             0.0f);

    // The offset is written for the base orientation, so it turns with the piece
    // (but not with the extra YawOffset, which only fixes the mesh itself).
    FVector const Offset = FRotator(0.0f, TurnYaw, 0.0f)
                               .RotateVector(Setting.Offset * TileScale);

    FRotator const Rotation(0.0f, TurnYaw + Setting.YawOffset, 0.0f);

    FVector const Scale = Style.GlobalScale * Setting.Scale * TileScale;

    return FTransform(Rotation, TileCentre + Offset, Scale);
}

}  // namespace

UPacWallBuilderComponent::UPacWallBuilderComponent()
{
    // Ticks only while a door is moving.
    PrimaryComponentTick.bCanEverTick          = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UPacWallBuilderComponent::BeginPlay()
{
    Super::BeginPlay();

    if (APacMaze* const Maze = Cast<APacMaze>(GetOwner()))
    {
        Maze->OnGhostDoorStateChanged
            .AddUniqueDynamic(this,
                              &UPacWallBuilderComponent::HandleDoorStateChanged);
    }
}

void UPacWallBuilderComponent::HandleDoorStateChanged(bool const bIsOpen)
{
    PlayDoorAnimation(bIsOpen);
}

void UPacWallBuilderComponent::PlayDoorAnimation(bool const bOpen)
{
    DoorTargetAlpha = bOpen ? 1.0f : 0.0f;
    SetComponentTickEnabled(true);
}

void UPacWallBuilderComponent::TickComponent(
    float const                  DeltaTime,
    ELevelTick const             TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    float const Duration = DoorTargetAlpha > DoorAlpha ? DoorOpenDuration
                                                       : DoorCloseDuration;

    // Moving the alpha (not restarting) lets a half open door turn back cleanly.
    DoorAlpha = Duration > 0.0f
                    ? FMath::FInterpConstantTo(DoorAlpha,
                                               DoorTargetAlpha,
                                               DeltaTime,
                                               DoorPlayRate / Duration)
                    : DoorTargetAlpha;

    ApplyDoorPose();

    if (DoorAlpha == DoorTargetAlpha)
    {
        SetComponentTickEnabled(false);
    }
}

void UPacWallBuilderComponent::ApplyDoorPose()
{
    float const Value = DoorCurve != nullptr
                            ? DoorCurve->GetFloatValue(DoorAlpha)
                            : FMath::InterpEaseInOut(0.0f, 1.0f, DoorAlpha, 2.0f);

    FQuat const Turn = (DoorOpenRotation * Value).Quaternion();

    for (int32 Index = 0; Index < DoorHinges.Num(); ++Index)
    {
        if (IsValid(DoorHinges[Index]) && DoorClosedRotations.IsValidIndex(Index))
        {
            // Closed * Turn: the turn is around the hinge's own axes.
            DoorHinges[Index]->SetRelativeRotation(DoorClosedRotations[Index] * Turn);
        }
    }
}

void UPacWallBuilderComponent::BuildWalls(FPacGrid const & Grid, float const TileSize)
{
    ClearWalls();

    if (Style == nullptr)
    {
        UE_LOG(LogPacMan,
               Log,
               TEXT("PAC: WallBuilder has no Style: no wall meshes are "
                    "built."));
        return;
    }

    FIntPoint const Size = Grid.GetSize();

    int32 WallCount  = 0;
    int32 Unresolved = 0;

    // 1. Decide the piece and transform of every wall tile (cheap, no loading).
    for (int32 Y = 0; Y < Size.Y; ++Y)
    {
        for (int32 X = 0; X < Size.X; ++X)
        {
            FPacGridPosition const Position(X, Y);
            FPacWallPlacement      Placement;
            if (Grid.TryGetDoorPlacement(Position, Placement))
            {
                FPacWallPieceSetting DoorSetting;

                if (!Style->TryResolve(EPacWallPiece::Door, DoorSetting))
                {
                    UE_LOG(LogPacMan,
                           Warning,
                           TEXT("PAC: The wall style has no mesh for the Door "
                                "piece."));
                    continue;
                }

                FRotator const Turn(0.0f,
                                    -90.0f * static_cast<float>(Placement.QuarterTurns),
                                    0.0f);

                FVector const TileCentre(static_cast<float>(X) * TileSize,
                                         static_cast<float>(Y) * TileSize,
                                         0.0f);

                float const TileScale = TileSize /
                                        FMath::Max(Style->ReferenceTileSize, 1.0f);

                FVector const Hinge = TileCentre +
                                      Turn.RotateVector(
                                          Style->DoorHingeOffset * TileScale);

                PendingDoors.Add(
                    {DoorSetting.Mesh,
                     FTransform(Turn, Hinge),
                     MakeWallTransform(Position, Placement, DoorSetting, *Style, TileSize)});
                continue;
            }

            if (!Grid.TryGetWallPlacement(Position, bOutsideIsWall, Placement))
            {
                continue;  // not a wall
            }

            ++WallCount;

            FPacWallPieceSetting Setting;

            if (!Style->TryResolve(Placement.Piece, Setting))
            {
                ++Unresolved;
                continue;
            }

            PendingInstances.FindOrAdd(Setting.Mesh)
                .Add(MakeWallTransform(Position, Placement, Setting, *Style, TileSize));
        }
    }

    if (Unresolved > 0)
    {
        UE_LOG(LogPacMan,
               Warning,
               TEXT("PAC: %d of %d wall tiles have no mesh (set a mesh for the "
                    "piece "
                    "or the style's DefaultPiece)."),
               Unresolved,
               WallCount);
    }

    if (PendingInstances.IsEmpty() && PendingDoors.IsEmpty())
    {
        return;
    }

    // kir
    // 2. Load only the meshes that are needed, in the background.
    // TArray<FSoftObjectPath> Paths;
    // PendingInstances.GetKeys(Paths);

    // LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
    //     Paths,
    //     FStreamableDelegate::CreateUObject(this,
    //                                        &UPacWallBuilderComponent::HandleMeshesLoaded));

    HandleMeshesLoaded();
}


void UPacWallBuilderComponent::HandleMeshesLoaded()
{
    AActor* const Owner = GetOwner();

    if (Owner == nullptr)
    {
        return;
    }

    int32 InstanceCount = 0;

    // 3. One instanced mesh component per mesh.
    for (TPair<TSoftObjectPtr<UStaticMesh>, TArray<FTransform>> const & Pair :
         PendingInstances)
    {
        UStaticMesh* const Mesh = LevelLoading::ResolveLoaded(Pair.Key, TEXT("Mesh"));

        if (Mesh == nullptr)
        {
            UE_LOG(LogPacMan,
                   Error,
                   TEXT("PAC: Wall mesh '%s' could not be loaded: %d tiles "
                        "left empty."),
                   *Pair.Key.ToString(),
                   Pair.Value.Num());
            continue;
        }

        // In the editor (no Play) the walls are only a preview: transient, so
        // they are never saved into the level.
        UWorld const* const World = GetWorld();

        EObjectFlags const Flags = (World != nullptr && !World->IsGameWorld())
                                       ? RF_Transient
                                       : RF_NoFlags;

        UInstancedStaticMeshComponent* const Instances = NewObject<
            UInstancedStaticMeshComponent>(Owner, NAME_None, Flags);

        Instances->SetStaticMesh(Mesh);
        Instances->SetCollisionEnabled(
            ECollisionEnabled::NoCollision);  // movement uses the grid
        Instances->SetCastShadow(Style != nullptr && Style->bCastShadow);
        Instances->SetupAttachment(this);
        Instances->RegisterComponent();

        Instances->AddInstances(Pair.Value, false, false);

        WallComponents.Add(Instances);
        InstanceCount += Pair.Value.Num();
    }

    PendingInstances.Reset();

    UWorld const* const DoorWorld = GetWorld();
    SpawnDoors((DoorWorld != nullptr && !DoorWorld->IsGameWorld()) ? RF_Transient
                                                                   : RF_NoFlags);


    UE_LOG(LogPacMan,
           Log,
           TEXT("PAC: Walls built: %d instances in %d mesh component(s)."),
           InstanceCount,
           WallComponents.Num());
}

void UPacWallBuilderComponent::SpawnDoors(EObjectFlags const Flags)
{
    AActor* const Owner = GetOwner();

    for (FPendingDoor const & Door : PendingDoors)
    {
        UStaticMesh* const Mesh = LevelLoading::ResolveLoaded(Door.Mesh,
                                                              TEXT("DoorMesh"));

        if (Mesh == nullptr)
        {
            UE_LOG(LogPacMan,
                   Error,
                   TEXT("PAC: Door mesh '%s' could not be loaded."),
                   *Door.Mesh.ToString());
            continue;
        }

        USceneComponent* const Hinge = NewObject<USceneComponent>(Owner, NAME_None, Flags);
        Hinge->SetupAttachment(this);
        Hinge->SetRelativeTransform(Door.HingeTransform);
        Hinge->RegisterComponent();

        UStaticMeshComponent* const
            DoorMesh = NewObject<UStaticMeshComponent>(Owner, NAME_None, Flags);
        DoorMesh->SetStaticMesh(Mesh);
        DoorMesh->SetCollisionEnabled(
            ECollisionEnabled::NoCollision);  // movement uses the grid
        DoorMesh->SetCastShadow(Style != nullptr && Style->bCastShadow);
        DoorMesh->SetupAttachment(Hinge);
        DoorMesh->SetRelativeTransform(
            Door.MeshTransform.GetRelativeTransform(Door.HingeTransform));
        DoorMesh->RegisterComponent();

        DoorHinges.Add(Hinge);
        DoorClosedRotations.Add(Door.HingeTransform.GetRotation());
        DoorMeshes.Add(DoorMesh);
    }

    PendingDoors.Reset();
    ApplyDoorPose();  // rebuilt doors keep the current open amount
}


void UPacWallBuilderComponent::ClearWalls()
{
    // Dropping the handle cancels a load that is still running.
    // LoadHandle.Reset();
    PendingInstances.Reset();

    PendingDoors.Reset();
    DoorClosedRotations.Reset();

    for (UStaticMeshComponent* DoorMesh : DoorMeshes)
    {
        if (IsValid(DoorMesh))
        {
            DoorMesh->DestroyComponent();
        }
    }

    for (USceneComponent* Hinge : DoorHinges)
    {
        if (IsValid(Hinge))
        {
            Hinge->DestroyComponent();
        }
    }

    DoorMeshes.Reset();
    DoorHinges.Reset();

    for (UInstancedStaticMeshComponent* Instances : WallComponents)
    {
        if (IsValid(Instances))
        {
            Instances->DestroyComponent();
        }
    }

    WallComponents.Reset();
}
