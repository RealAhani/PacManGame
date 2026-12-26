#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/StreamableManager.h"
#include "PacWallBuilderComponent.generated.h"
// clang-format on

struct FPacGrid;
class UCurveFloat;
class UInstancedStaticMeshComponent;
class UPacWallStyle;
class UStaticMesh;
class UStaticMeshComponent;

// Builds the maze walls from the grid. Every wall tile looks at its 8
// neighbours (FPacGrid::TryGetWallPlacement), becomes one wall piece turned by 0
// to 3 quarter turns, and is added as an instance of that piece's mesh.
//
// Only the meshes the maze really uses are loaded, and they load in the
// background (soft references). One instanced static mesh component is made per
// mesh, so the whole maze costs a handful of draw calls.
//
// It is a component of APacMaze, which calls BuildWalls() when the grid is ready.
UCLASS(ClassGroup = (PacMan), meta = (BlueprintSpawnableComponent))
class PACMANGAME_API UPacWallBuilderComponent : public USceneComponent
{
    GENERATED_BODY()

public:

    UPacWallBuilderComponent();

    // Works out where every wall piece goes and starts loading the meshes. The
    // instances appear when the meshes have loaded. Replaces earlier walls.
    void BuildWalls(FPacGrid const & Grid, float TileSize);

    // One hinge per door tile, with the door mesh attached. The hinge sits at
    // the style's DoorHingeOffset with its X axis along the door, so opening is
    // a turn around that local X axis (the closed pose is how it is built).
    TArray<TObjectPtr<USceneComponent>> const & GetDoorHinges() const
    {
        return DoorHinges;
    }
    // Swings the doors open or shut from wherever they are now. Called by
    // itself when the maze's door state changes; this only moves the meshes.
    UFUNCTION(BlueprintCallable, Category = "Door Animation")
    void PlayDoorAnimation(bool bOpen);

    virtual void TickComponent(float      DeltaTime,
                               ELevelTick TickType,
                               FActorComponentTickFunction* ThisTickFunction) override;


    // Removes all wall instances and doors.
    void ClearWalls();

protected:

    virtual void BeginPlay() override;


private:

    UFUNCTION()
    void HandleDoorStateChanged(bool bIsOpen);
    // Turns every hinge to match DoorAlpha.
    void ApplyDoorPose();

    void HandleMeshesLoaded();
    void SpawnDoors(EObjectFlags Flags);

    // -------------------- properties --------------------

    // The open pose, as a turn from the closed pose in the hinge's own axes
    // (X runs along the door). Flip the sign if it swings into the floor.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Door Animation",
              meta     = (AllowPrivateAccess = "true"))
    FRotator DoorOpenRotation = FRotator(0.0f, 0.0f, 90.0f);  // Pitch, Yaw, Roll

    // Seconds to open / close at play rate 1.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Door Animation",
              meta     = (ClampMin = "0.0", AllowPrivateAccess = "true"))
    float DoorOpenDuration = 0.25f;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Door Animation",
              meta     = (ClampMin = "0.0", AllowPrivateAccess = "true"))
    float DoorCloseDuration = 0.25f;

    // Speed multiplier for both directions: 2 = twice as fast.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Door Animation",
              meta     = (ClampMin = "0.01", AllowPrivateAccess = "true"))
    float DoorPlayRate = 1.0f;

    // Optional easing. Time 0..1 = closed to open, value 0 = closed pose,
    // 1 = open pose (values past 1 overshoot). Empty: smooth ease in / out.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Door Animation",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<UCurveFloat> DoorCurve;

    // 0 = closed, 1 = open.
    float DoorAlpha       = 0.0f;
    float DoorTargetAlpha = 0.0f;

    // Same order as DoorHinges.
    TArray<FQuat> DoorClosedRotations;

    UPROPERTY(EditAnywhere,
              BlueprintReadOnly,
              Category = "Walls",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<UPacWallStyle> Style;

    // The tiles just outside the grid count as walls, so the outer wall ring
    // looks like part of a bigger wall instead of a free-standing line.
    UPROPERTY(EditAnywhere,
              BlueprintReadOnly,
              Category = "Walls",
              meta     = (AllowPrivateAccess = "true"))
    bool bOutsideIsWall = true;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> WallComponents;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> DoorHinges;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> DoorMeshes;

    // A door is its own component (not an instance) so that it can be animated.
    struct FPendingDoor
    {
        TSoftObjectPtr<UStaticMesh> Mesh;
        FTransform                  HingeTransform;  // relative to this
        FTransform                  MeshTransform;   // relative to this
    };

    TArray<FPendingDoor> PendingDoors;


    // Instance transforms (relative to this component) for each mesh, waiting
    // for that mesh to load.
    TMap<TSoftObjectPtr<UStaticMesh>, TArray<FTransform>> PendingInstances;
};
