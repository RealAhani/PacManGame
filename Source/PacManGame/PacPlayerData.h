#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Sound/SoundBase.h"
#include "Animation/AnimInstance.h"

#include "PacPlayerData.generated.h"
// clang-format on

UCLASS(BlueprintType)
class PACMANGAME_API UPacPlayerData : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType(TEXT("PacPlayer")), GetFName());
    }

    UPROPERTY(EditDefaultsOnly, Category = "Player", meta = (AssetBundles = "Game"))
    TSoftObjectPtr<USkeletalMesh> BodyMesh;

    UPROPERTY(EditDefaultsOnly, Category = "Player", meta = (AssetBundles = "Game"))
    TSoftClassPtr<UAnimInstance> AnimClass;

    UPROPERTY(EditDefaultsOnly, Category = "Player", meta = (AssetBundles = "Game"))
    TSoftObjectPtr<UStaticMesh> EyeMesh;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> EatPelletSound;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> EatFruitSound;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> EatGhostSound;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> PowerUpSound;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> DeathSound;

    UPROPERTY(EditDefaultsOnly,
              Category = "Player|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> KillGhostSound;


    // it does not need meta bc bundles only applied to softrefrences
    UPROPERTY(EditDefaultsOnly, Category = "Player")
    FLinearColor EffectColor = FLinearColor::Yellow;
};
