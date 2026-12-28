// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PacGridTypes.h"
#include "Dev/PacDevConfig.h"

#include "PacPlayerPawn.generated.h"
// clang-format on


DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeadPacPlayer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnResetPacPlayer);

class USphereComponent;
class UPacGridMovementComponent;
class UPacBloodThirstyComponent;
class APacMaze;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UPacPlayerData;
class USoundBase;
class APacGhostManager;
class APacPelletManager;
class APacFruitManager;

UCLASS()
class PACMANGAME_API APacPlayerPawn : public APawn
{
    GENERATED_BODY()

public:

    // Sets default values for this pawn's properties
    APacPlayerPawn();
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type const Reason) override;

    void Restart();

    void SetDesiredDirection(EPacDirection Direction);
    void InitializeMaze(APacMaze* Maze);

    void InitializeManager(APacPelletManager* _PelletManager,
                           APacFruitManager*  _FruitManager,
                           APacGhostManager*  _GhostManager);
    bool IsMovementBlocked() const;
    void SetMovementEnabled(bool bEnabled);
    UPacGridMovementComponent* GetGridMovementComponent() const;

    UFUNCTION(BlueprintCallable, Category = "BloodThirsty")
    void ActivateBloodThirsty();
    bool IsAbilityActive() const;

    UFUNCTION(BlueprintCallable, Category = "PacAnimation")
    bool IsPlayerDead() const;

    UPROPERTY(BlueprintAssignable, Category = "Dead")
    FOnDeadPacPlayer OnDeadPacPlayer;

    UPROPERTY(BlueprintAssignable, Category = "Dead")
    FOnResetPacPlayer OnResetPacPlayer;

    UFUNCTION(BlueprintCallable, Category = "Dead")
    void OnNotifyPlayerDead();

    UFUNCTION(BlueprintCallable, Category = "Reset")
    void OnNotifyResetPlayer();

#if PAC_DEV
    void SetGodMode(bool bEnabled)
    {
        bGodMode = bEnabled;
    }
    bool GetGodMode() const
    {
        return bGodMode;
    }
#endif

private:


    void ApplyPlayerData();
    void PlayCachedSound(USoundBase* Sound) const;

    UFUNCTION()
    void EatenPowerPellet();

    UFUNCTION()
    void EatenPellet(int32 score);

    UFUNCTION()
    void EatenGhost(int32 score);

    UFUNCTION()
    void DestroyedGhost();

    UFUNCTION()
    void EatenFruit(int32 score);

    void PowerUpStart();
    void PowerUpEnd();

    FTimerHandle PowerUpDelayTimerHandle;

    // Data-Asset
    UPROPERTY(EditAnywhere, Category = "Components")
    TObjectPtr<UPacPlayerData> PlayerDataAsset;

    // Collision
    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<USphereComponent> CollisionComponent;

    // Body-Mesh
    UPROPERTY(VisibleDefaultsOnly,
              BlueprintReadOnly,
              meta     = (AllowPrivateAccess = "true"),
              Category = "Components")
    TObjectPtr<USkeletalMeshComponent> SkeletalComponent;

    // Eye-Meshs
    UPROPERTY(VisibleDefaultsOnly,
              BlueprintReadOnly,
              meta     = (AllowPrivateAccess = "true"),
              Category = "Components")
    TObjectPtr<UStaticMeshComponent> RightEyeComponent;
    UPROPERTY(VisibleDefaultsOnly,
              BlueprintReadOnly,
              meta     = (AllowPrivateAccess = "true"),
              Category = "Components")
    TObjectPtr<UStaticMeshComponent> LeftEyeComponent;

    // Custome-Movement-component
    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              meta     = (AllowPrivateAccess = "true"),
              Category = "Components")
    TObjectPtr<UPacGridMovementComponent> GridMovementComponent;

    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              meta     = (AllowPrivateAccess = "true"),
              Category = "Components")
    TObjectPtr<UPacBloodThirstyComponent> BloodThirstyComponent;

    // Mesh-Scale
    UPROPERTY(EditAnywhere, Category = "Components")
    float PlayerScale = 1.f;
    UPROPERTY(EditAnywhere, Category = "Components")
    float PowerUpScalar = 2.5f;

    // Resolved copies. Hard references keep the loaded sounds alive while
    // the pawn exists.
    //
    // Sound fx
    UPROPERTY(Transient)
    TObjectPtr<USoundBase> EatPelletSoundLoaded;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> EatFruitSoundLoaded;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> EatGhostSoundLoaded;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> PowerUpSoundLoaded;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> DeathSoundLoaded;

    UPROPERTY(Transient)
    TObjectPtr<USoundBase> KillGhostSoundLoaded;

    // Mangaers but Transient
    UPROPERTY(Transient)
    TObjectPtr<APacFruitManager> FruitManager;
    UPROPERTY(Transient)
    TObjectPtr<APacPelletManager> PelletManager;
    UPROPERTY(Transient)
    TObjectPtr<APacGhostManager> GhostManager;

    UPROPERTY(VisibleAnywhere,
              BlueprintReadOnly,
              Category = "Dead",
              meta     = (AllowPrivateAccess = "true"))
    bool bIsPlayerDead = false;

    float PowerUpTimeDuration = 5.f;

    // Cheat
#if PAC_DEV
    bool bGodMode = false;
#endif
};
