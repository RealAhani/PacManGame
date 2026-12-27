// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "Dev/PacDevConfig.h"

#include "PacGhostPawn.generated.h"
// clang-format on

class UPacGhostData;
class USphereComponent;
class UPacGhostMovementComponent;
class UPacGhostDecisionComponent;
class APacGhostAIController;
class USkeletalMeshComponent;
class USoundBase;

enum class EPacGhostType : uint8;
enum class EPacGhostBehaviorMode : uint8;


UCLASS()
class PACMANGAME_API APacGhostPawn : public APawn
{
    GENERATED_BODY()

public:

    APacGhostPawn();
    virtual void BeginPlay() override;
    void         EndPlay(EEndPlayReason::Type const Reason) override;

    void                        Init(EPacGhostType _GhostType);
    UPacGhostMovementComponent* GetGhostMovementComponent() const;
    UPacGhostDecisionComponent* GetGhostDecisionComponent() const;

    // Out of the level for good: hidden, stopped and untouchable. The actor is
    // kept, because the first ghost is also the wave clock.
    void Eliminate();
    bool IsEliminated() const
    {
        return bEliminated;
    }

    // Set once Pac-Man has stopped touching the eyes, so the bite that ate the
    // ghost cannot also destroy it.
    bool bCanBeDestroyed = false;

    // Hook for effects, called just before the ghost is hidden.
    UFUNCTION(BlueprintImplementableEvent, Category = "Ghost")
    void OnEliminated();


public:

#if PAC_DEV
    void KillGhost()
    {
        Destroy();
    }
#endif

private:

    void ApplyData();
    void HideMouth() const;
    void UnHideMouth() const;

    UFUNCTION()
    void ModeChanged(EPacGhostBehaviorMode const NewMode);

private:

    bool          bEliminated = false;
    EPacGhostType GhostType;
    FLinearColor  BodyColor;

    // Data-Asset
    UPROPERTY(EditAnywhere, Category = "Components")
    TObjectPtr<UPacGhostData> GhostDataAsset;


    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Components",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<USphereComponent> CollisionComponent;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Components",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<UPacGhostMovementComponent> GhostMovementComponent;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Components",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<UPacGhostDecisionComponent> GhostDecisionComponent;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Components",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<USkeletalMeshComponent> SkeletalComponent;

    UPROPERTY(VisibleAnywhere,
              Category = "Components",
              meta     = (AllowPrivateAccess = "true"))
    TObjectPtr<UMaterialInstanceDynamic> DynMaterial;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> DeathSoundLoaded;
};
