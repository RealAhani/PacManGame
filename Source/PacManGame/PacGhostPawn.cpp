
#include "PacGhostPawn.h"
// clang-format off
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"

#include "LevelLoadingUtils.h"
#include "Logging/PacManLog.h"

#include "PacGhostAIController.h"
#include "PacGhostDecisionComponent.h"
#include "PacGhostMovementComponent.h"
#include "PacGhostData.h"
#include "PacGhostType.h"
// clang-format on

APacGhostPawn::APacGhostPawn()
{
    PrimaryActorTick.bCanEverTick = false;

    CollisionComponent = CreateDefaultSubobject<USphereComponent>(
        TEXT("CollisionComponent"));

    CollisionComponent->SetSphereRadius(40.0f);
    CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetRootComponent(CollisionComponent);

    GhostMovementComponent = CreateDefaultSubobject<UPacGhostMovementComponent>(
        TEXT("GhostMovementComponent"));
    GhostMovementComponent->SetUpdatedComponent(CollisionComponent);

    GhostDecisionComponent = CreateDefaultSubobject<UPacGhostDecisionComponent>(
        TEXT("GhostDecisionComponent"));

    SkeletalComponent = CreateDefaultSubobject<USkeletalMeshComponent>(
        TEXT("SkeletalComponent"));
    SkeletalComponent->SetupAttachment(CollisionComponent);

    AIControllerClass = APacGhostAIController::StaticClass();
    AutoPossessAI     = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void APacGhostPawn::BeginPlay()
{
    Super::BeginPlay();
    if (IsValid(GhostDecisionComponent))
    {
        UE_LOG(LogPacMan,
               Display,
               TEXT("APacGHostPawn BeginPlay DecitionComponent is full"));
        GhostDecisionComponent->OnModeChanged
            .AddUniqueDynamic(this, &APacGhostPawn::ModeChanged);
    }
}

void APacGhostPawn::ModeChanged(EPacGhostBehaviorMode const NewMode)
{
    switch (NewMode)
    {
        case EPacGhostBehaviorMode::None:
        case EPacGhostBehaviorMode::Scatter:
        case EPacGhostBehaviorMode::Chase:
        {
            UE_LOG(LogPacMan, Error, TEXT("[Mode-Changed] : None/Scatter/Chase"));
            // Unhide Body Bone

            SkeletalComponent->UnHideBoneByName(GhostDataAsset->BodyBoneName);
            HideMouth();
            DynMaterial->SetVectorParameterValue(GhostDataAsset->BodyColorParameterName,
                                                 BodyColor);
            DynMaterial->SetScalarParameterValue(GhostDataAsset->EmisionPowerParameterName,
                                                 20.f);
            break;
        }
        case EPacGhostBehaviorMode::Frightened:
        {
            UE_LOG(LogPacMan, Display, TEXT("[Mode-Changed] : Frightened"));
            SkeletalComponent->UnHideBoneByName(GhostDataAsset->BodyBoneName);
            UnHideMouth();
            DynMaterial->SetVectorParameterValue(GhostDataAsset->BodyColorParameterName,
                                                 GhostDataAsset->FrightenColor);
            DynMaterial->SetScalarParameterValue(GhostDataAsset->EmisionPowerParameterName,
                                                 40.f);
            break;
        }
        case EPacGhostBehaviorMode::Eaten:
        {
            UE_LOG(LogPacMan, Display, TEXT("[Mode-Changed] : Eaten"));
            SkeletalComponent->HideBoneByName(GhostDataAsset->BodyBoneName,
                                              EPhysBodyOp::PBO_None);
            HideMouth();

            UNiagaraComponent* Comp = UNiagaraFunctionLibrary::
                SpawnSystemAtLocation(this,
                                      GhostDataAsset->EatenEffect.Get(),
                                      SkeletalComponent->GetComponentLocation(),
                                      FRotator::ZeroRotator,
                                      FVector(5.f),
                                      true,
                                      true,
                                      ENCPoolMethod::AutoRelease);

            if (Comp)
            {
                Comp->SetVariableLinearColor(FName(TEXT("Particle_Color")),
                                             GhostDataAsset->FrightenColor);
                Comp->SetVariableFloat(FName(TEXT("EmitPower")), 40.f);
            }
            else
            {
                UE_LOG(LogPacMan,
                       Error,
                       TEXT("[Mode-Changed] : Niagara system for Ghost Death "
                            "is null"));
            }

            UGameplayStatics::PlaySound2D(this, GhostDataAsset->DeathSound.Get());
            break;
        }
    }
}


void APacGhostPawn::Init(EPacGhostType _GhostType)
{
    GhostType = _GhostType;
    ApplyData();
    HideMouth();
}

void APacGhostPawn::EndPlay(EEndPlayReason::Type const Reason)
{
    GhostDecisionComponent->OnModeChanged.RemoveDynamic(this, &APacGhostPawn::ModeChanged);
    Super::EndPlay(Reason);
}

void APacGhostPawn::ApplyData()
{
    if (!GhostDataAsset)
    {
        UE_LOG(LogPacMan, Error, TEXT("APacGhostPawn has no DataAsset."));
        return;
    }
    UPacGhostData const* D = GhostDataAsset;

    if (USkeletalMesh* Body = LevelLoading::ResolveLoaded(D->BodyMesh,
                                                          TEXT("BodyMesh")))
    {
        SkeletalComponent->SetSkeletalMesh(Body);
    }
    if (UClass* Anim = LevelLoading::ResolveLoaded(D->AnimClass, TEXT("AnimClass")))
    {
        UE_LOG(LogPacMan, Error, TEXT("[DATA] : Anim class Assigned"));
        SkeletalComponent->SetAnimationMode(EAnimationMode::AnimationBlueprint);
        SkeletalComponent->SetAnimInstanceClass(Anim);
    }
    DynMaterial = SkeletalComponent->CreateAndSetMaterialInstanceDynamic(0);
    if (DynMaterial)
    {
        switch (GhostType)
        {
            case EPacGhostType::Blinky:
            {
                BodyColor = D->BlinkyColor;
                break;
            }
            case EPacGhostType::Clyde:
            {
                BodyColor = D->ClydeColor;
                break;
            }
            case EPacGhostType::Inky:
            {
                BodyColor = D->InkyColor;
                break;
            }
            case EPacGhostType::Pinky:
            {
                BodyColor = D->PinkyColor;
                break;
            }
        }
        DynMaterial->SetVectorParameterValue(D->BodyColorParameterName, BodyColor);
        DynMaterial->SetScalarParameterValue(D->EmisionPowerParameterName, 20.f);
        UE_LOG(LogPacMan, Error, TEXT("[DATA] : Dynamic Material Assigned"));
    }

    // Sounds: resolved once here, so nothing loads in the middle of gameplay
    DeathSoundLoaded = LevelLoading::ResolveLoaded(D->DeathSound, TEXT("DeathSound"));
}

void APacGhostPawn::HideMouth() const
{
    for (uint16 index = 1; index <= 9; ++index)
    {
        FName const CurrentBoneName(GhostDataAsset->MouthBoneName,
                                    index + 1);  // "mouth_1" if index = 1

        UE_LOG(LogPacMan,
               Warning,
               TEXT("[GHOST-Hide-Bone] :the bone name is '%s' "),
               *CurrentBoneName.ToString());

        SkeletalComponent->HideBoneByName(CurrentBoneName, EPhysBodyOp::PBO_None);
    }
}

void APacGhostPawn::UnHideMouth() const
{
    for (uint16 index = 1; index <= 9; ++index)
    {
        FName const CurrentBoneName(GhostDataAsset->MouthBoneName,
                                    index + 1);  // "mouth_1" if index = 1

        UE_LOG(LogPacMan,
               Warning,
               TEXT("[GHOST-UNHide-Bone] :the bone name is '%s' "),
               *CurrentBoneName.ToString());

        SkeletalComponent->UnHideBoneByName(CurrentBoneName);
    }
}

void APacGhostPawn::SetAggression(int32 const Level, float const SpeedBonusPercent)
{
    AggressionLevel = Level;
    OnAggressionChanged(GetAggressionState(), Level, SpeedBonusPercent);
}


void APacGhostPawn::Eliminate()
{
    bEliminated = true;
    OnEliminated();
    SetActorHiddenInGame(true);
    GhostMovementComponent->SetMovementEnabled(false);
}


UPacGhostMovementComponent* APacGhostPawn::GetGhostMovementComponent() const
{
    return GhostMovementComponent;
}

UPacGhostDecisionComponent* APacGhostPawn::GetGhostDecisionComponent() const
{
    return GhostDecisionComponent;
}
