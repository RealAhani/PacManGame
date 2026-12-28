// Fill out your copyright notice in the Description page of Project Settings.

// clang-format off
#include "PacPlayerPawn.h"
#include "PacGridMovementComponent.h"
#include "PacBloodThirstyComponent.h"
#include "PacMazeDataAsset.h"
#include "PacGameMode.h"
#include "PacPlayerData.h"
#include "PacMaze.h"
#include "PacPelletManager.h"
#include "PacFruitManager.h"
#include "PacGhostManager.h"
#include "Logging/PacManLog.h"

#include "LevelLoadingUtils.h"

#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"

// clang-format on

APacPlayerPawn::APacPlayerPawn()
{
    // The pawn has no Tick(); movement ticks inside the movement component.
    PrimaryActorTick.bCanEverTick = false;
    CollisionComponent            = CreateDefaultSubobject<USphereComponent>(
        TEXT("CollisionComponent"));

    CollisionComponent->SetSphereRadius(40.0f);
    CollisionComponent->SetWorldRotation(FRotator::ZeroRotator);
    CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetRootComponent(CollisionComponent);

    GridMovementComponent = CreateDefaultSubobject<UPacGridMovementComponent>(
        TEXT("GridMovementComponent"));

    GridMovementComponent->SetUpdatedComponent(CollisionComponent);

    BloodThirstyComponent = CreateDefaultSubobject<UPacBloodThirstyComponent>(
        TEXT("BloodThirstyComponent"));

    SkeletalComponent = CreateDefaultSubobject<USkeletalMeshComponent>(
        TEXT("SkeletalComponent"));
    SkeletalComponent->SetupAttachment(CollisionComponent);

    // Eyes
    RightEyeComponent = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("RightEyeComponent"));
    RightEyeComponent->SetupAttachment(RootComponent);

    LeftEyeComponent = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("LeftEyeComponent"));
    LeftEyeComponent->SetupAttachment(RootComponent);
    // Eyes

    OnDeadPacPlayer.AddDynamic(this, &APacPlayerPawn::OnNotifyPlayerDead);
    OnResetPacPlayer.AddDynamic(this, &APacPlayerPawn::OnNotifyResetPlayer);
}

void APacPlayerPawn::BeginPlay()
{
    Super::BeginPlay();
    ApplyPlayerData();
    BloodThirstyComponent->Initialize(GridMovementComponent);
    RightEyeComponent->SetHiddenInGame(true);
    LeftEyeComponent->SetHiddenInGame(true);
    UE_LOG(LogTemp, Log, TEXT("ORDER: pawn BeginPlay, frame %llu"), GFrameCounter);
}

void APacPlayerPawn::EndPlay(EEndPlayReason::Type const Reason)
{
    if (FruitManager)
    {
        FruitManager->OnFruitEaten.RemoveDynamic(this, &APacPlayerPawn::EatenFruit);
    }
    if (GhostManager)
    {
        GhostManager->OnGhostEaten.RemoveDynamic(this, &APacPlayerPawn::EatenGhost);
        GhostManager->OnGhostDestroyed.RemoveDynamic(this, &APacPlayerPawn::DestroyedGhost);
    }
    if (PelletManager)
    {
        PelletManager->OnPelletConsumed.RemoveDynamic(this, &APacPlayerPawn::EatenPellet);
        PelletManager->OnPowerPelletConsumed
            .RemoveDynamic(this, &APacPlayerPawn::EatenPowerPellet);
    }
    Super::EndPlay(Reason);
}

void APacPlayerPawn::InitializeManager(APacPelletManager* _PelletManager,
                                       APacFruitManager*  _FruitManager,
                                       APacGhostManager*  _GhostManager)
{
    if (!_FruitManager)
    {
        UE_LOG(LogPacMan,
               Warning,
               TEXT("[APacPlayerPawn:"
                    "InitializeManager] FruitManger InParamater is null "));
        return;
    }
    if (!_PelletManager || !_GhostManager)
    {
        UE_LOG(LogPacMan,
               Warning,
               TEXT("[APacPlayerPawn:"
                    "InitializeManager] input paramater are null "
                    "(InManagers) "));

        return;
    }
    if (FruitManager && FruitManager != _FruitManager)
    {
        FruitManager->OnFruitEaten.RemoveDynamic(this, &APacPlayerPawn::EatenFruit);
    }

    FruitManager = _FruitManager;
    FruitManager->OnFruitEaten.AddUniqueDynamic(this, &APacPlayerPawn::EatenFruit);

    if (PelletManager && PelletManager != _PelletManager)
    {
        PelletManager->OnPelletConsumed.RemoveDynamic(this, &APacPlayerPawn::EatenPellet);
        PelletManager->OnPowerPelletConsumed
            .RemoveDynamic(this, &APacPlayerPawn::EatenPowerPellet);
    }

    PelletManager = _PelletManager;
    PelletManager->OnPelletConsumed.AddUniqueDynamic(this, &APacPlayerPawn::EatenPellet);
    PelletManager->OnPowerPelletConsumed
        .AddUniqueDynamic(this, &APacPlayerPawn::EatenPowerPellet);

    if (GhostManager && GhostManager != _GhostManager)
    {
        GhostManager->OnGhostEaten.RemoveDynamic(this, &APacPlayerPawn::EatenGhost);
        GhostManager->OnGhostDestroyed.RemoveDynamic(this, &APacPlayerPawn::DestroyedGhost);
    }

    GhostManager = _GhostManager;
    GhostManager->OnGhostEaten.AddUniqueDynamic(this, &APacPlayerPawn::EatenGhost);
    GhostManager->OnGhostDestroyed.AddUniqueDynamic(this, &APacPlayerPawn::DestroyedGhost);
    PowerUpTimeDuration = GhostManager->GetFrightenSeconds();
    BloodThirstyComponent->SetGhostManager(GhostManager);
}


void APacPlayerPawn::ApplyPlayerData()
{
    if (!PlayerDataAsset)
    {
        UE_LOG(LogPacMan, Error, TEXT("APacPlayerPawn has no PlayerDataAsset."));
        return;
    }
    UPacPlayerData const* D = PlayerDataAsset;

    // Meshes
    if (UStaticMesh* Eye = LevelLoading::ResolveLoaded(D->EyeMesh, TEXT("EyeMesh")))
    {
        RightEyeComponent->SetStaticMesh(Eye);
        LeftEyeComponent->SetStaticMesh(Eye);
    }
    if (USkeletalMesh* Body = LevelLoading::ResolveLoaded(D->BodyMesh,
                                                          TEXT("BodyMesh")))
    {
        SkeletalComponent->SetSkeletalMesh(Body);
        // ApplyPlayerData(), right after SetSkeletalMesh(...)
        static FName const REyeSocketName(TEXT("EyeSocket_R"));
        static FName const LEyeSocketName(TEXT("EyeSocket_L"));
        if (SkeletalComponent->DoesSocketExist(REyeSocketName))
        {
            RightEyeComponent->AttachToComponent(SkeletalComponent,
                                                 FAttachmentTransformRules::SnapToTargetNotIncludingScale,
                                                 REyeSocketName);
        }
        else
        {
            UE_LOG(LogTemp,
                   Warning,
                   TEXT("EyeSocket_R not found on the skeletal mesh."));
        }
        if (SkeletalComponent->DoesSocketExist(LEyeSocketName))
        {
            LeftEyeComponent->AttachToComponent(SkeletalComponent,
                                                FAttachmentTransformRules::SnapToTargetNotIncludingScale,
                                                LEyeSocketName);
        }
        else
        {
            UE_LOG(LogTemp,
                   Warning,
                   TEXT("EyeSocket_L not found on the skeletal mesh."));
        }
    }
    if (UClass* Anim = LevelLoading::ResolveLoaded(D->AnimClass, TEXT("AnimClass")))
    {
        SkeletalComponent->SetAnimationMode(EAnimationMode::AnimationBlueprint);
        SkeletalComponent->SetAnimInstanceClass(Anim);
    }

    // Sounds: resolved once here, so nothing loads in the middle of gameplay
    EatPelletSoundLoaded = LevelLoading::ResolveLoaded(D->EatPelletSound,
                                                       TEXT("EatPelletSound"));
    EatFruitSoundLoaded  = LevelLoading::ResolveLoaded(D->EatFruitSound,
                                                       TEXT("EatFruitSound"));
    EatGhostSoundLoaded  = LevelLoading::ResolveLoaded(D->EatGhostSound,
                                                       TEXT("EatGhostSound"));
    PowerUpSoundLoaded   = LevelLoading::ResolveLoaded(D->PowerUpSound,
                                                       TEXT("PowerUpSound"));
    DeathSoundLoaded = LevelLoading::ResolveLoaded(D->DeathSound, TEXT("DeathSound"));
    KillGhostSoundLoaded = LevelLoading::ResolveLoaded(D->KillGhostSound,
                                                       TEXT("KillGhostSound"));

    // // Color: "EffectColor" is an example, use the real parameter name of
    // your material if (UMaterialInstanceDynamic* MID =
    // SkeletalComponent->CreateAndSetMaterialInstanceDynamic(
    //         0))
    // {
    //     MID->SetVectorParameterValue(TEXT("EffectColor"), D->EffectColor);
    // }
}

void APacPlayerPawn::PlayCachedSound(USoundBase* Sound) const
{
    UE_LOG(LogPacMan, Warning, TEXT("[APacPlayerPawn:PlayeCachedSound] called."));
    if (!Sound)
    {
        UE_LOG(LogTemp, Warning, TEXT("PlayCachedSound: sound is null"));
        return;
    }
    UE_LOG(LogTemp, Log, TEXT("PlayCachedSound: %s"), *Sound->GetName());
    UGameplayStatics::PlaySound2D(this, Sound);
}


void APacPlayerPawn::Restart()
{
    GridMovementComponent->ReStartMovementComponent();
}

void APacPlayerPawn::OnNotifyPlayerDead()
{
    bIsPlayerDead = true;
    BloodThirstyComponent->NotifyPlayerDied();
    PlayCachedSound(DeathSoundLoaded);
}
void APacPlayerPawn::OnNotifyResetPlayer()
{
    bIsPlayerDead = false;
}

void APacPlayerPawn::SetDesiredDirection(EPacDirection const Direction)
{
    check(GridMovementComponent);

    GridMovementComponent->SetDesiredDirection(Direction);
}

void APacPlayerPawn::InitializeMaze(APacMaze* Maze)
{
    check(GridMovementComponent);

    GridMovementComponent->InitializeMaze(
        Maze);  // correct player spawn locatoin + empty player tile + setup internal state of gridmovement

    if (UPacMazeDataAsset const* Data = Maze->GetMazeData())
    {
        BloodThirstyComponent->Configure(Data->BloodThirsty);
    }
}

bool APacPlayerPawn::IsMovementBlocked() const
{
    check(GridMovementComponent);

    return GridMovementComponent->IsMovementBlocked();
}

UPacGridMovementComponent* APacPlayerPawn::GetGridMovementComponent() const
{
    return GridMovementComponent;
}


void APacPlayerPawn::SetMovementEnabled(bool const bEnabled)
{
    check(GridMovementComponent);

    GridMovementComponent->SetMovementEnabled(bEnabled);
}

void APacPlayerPawn::ActivateBloodThirsty()
{
    BloodThirstyComponent->TryActivate();
}

bool APacPlayerPawn::IsAbilityActive() const
{
    return BloodThirstyComponent->IsAbilityRunning();
}

bool APacPlayerPawn::IsPlayerDead() const
{
    return bIsPlayerDead;
}

void APacPlayerPawn::EatenPowerPellet()
{
    UE_LOG(LogPacMan, Warning, TEXT("[APacPlayerPawn:EatenPowerPellet] called."));
    PlayCachedSound(PowerUpSoundLoaded);
    PowerUpStart();
}

void APacPlayerPawn::PowerUpStart()
{
    RightEyeComponent->SetHiddenInGame(false);
    LeftEyeComponent->SetHiddenInGame(false);
    SkeletalComponent->SetWorldScale3D(FVector(PlayerScale * PowerUpScalar));

    FTimerManager & TimerManager = GetWorldTimerManager();

    if (TimerManager.IsTimerActive(PowerUpDelayTimerHandle))
    {
        // Already running: restart it with a longer duration
        TimerManager.ClearTimer(PowerUpDelayTimerHandle);
        TimerManager.SetTimer(PowerUpDelayTimerHandle,
                              this,
                              &APacPlayerPawn::PowerUpEnd,
                              PowerUpTimeDuration,
                              false);
    }
    else
    {
        TimerManager.SetTimer(PowerUpDelayTimerHandle,
                              this,
                              &APacPlayerPawn::PowerUpEnd,
                              PowerUpTimeDuration,
                              false);
    }
}
void APacPlayerPawn::PowerUpEnd()
{
    RightEyeComponent->SetHiddenInGame(true);
    LeftEyeComponent->SetHiddenInGame(true);
    SkeletalComponent->SetWorldScale3D(FVector(PlayerScale));
}

void APacPlayerPawn::EatenPellet(int32 score)
{
    UE_LOG(LogPacMan, Warning, TEXT("[APacPlayerPawn:EatenPellet] called."));
    check(GridMovementComponent);
    GridMovementComponent->NotifyPelletEaten();
    BloodThirstyComponent->NotifyPelletEaten();
    PlayCachedSound(EatPelletSoundLoaded);
}

void APacPlayerPawn::EatenGhost(int32 score)
{
    UE_LOG(LogPacMan, Warning, TEXT("[APacPlayerPawn:EatenGhost] called."));
    PlayCachedSound(EatGhostSoundLoaded);
}

void APacPlayerPawn::DestroyedGhost()
{
    PlayCachedSound(KillGhostSoundLoaded);
}

void APacPlayerPawn::EatenFruit(int32 score)
{
    UE_LOG(LogPacMan, Warning, TEXT("[APacPlayerPawn:EatenFruit] called."));
    PlayCachedSound(EatFruitSoundLoaded);
}
