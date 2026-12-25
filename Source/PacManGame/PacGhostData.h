#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "Engine/SkeletalMesh.h"
#include "Sound/SoundBase.h"
#include "Animation/AnimInstance.h"
#include "NiagaraSystem.h"

#include "PacGhostData.generated.h"
// clang-format on

UCLASS(BlueprintType)
class PACMANGAME_API UPacGhostData : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType(TEXT("PacGhost")), GetFName());
    }

    UPROPERTY(EditDefaultsOnly, Category = "Ghost", meta = (AssetBundles = "Game"))
    TSoftObjectPtr<USkeletalMesh> BodyMesh;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost", meta = (AssetBundles = "Game"))
    TSoftClassPtr<UAnimInstance> AnimClass;


    UPROPERTY(EditDefaultsOnly,
              Category = "Ghost|Sound",
              meta     = (AssetBundles = "Game"))
    TSoftObjectPtr<USoundBase> DeathSound;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost")
    FLinearColor PinkyColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost")
    FLinearColor InkyColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost")
    FLinearColor BlinkyColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost")
    FLinearColor ClydeColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category = "Ghost")
    FLinearColor FrightenColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category = "Bone")
    FName BodyBoneName = TEXT("body");

    UPROPERTY(EditDefaultsOnly, Category = "Bone")
    FName MouthBoneName = TEXT("mouth");

    UPROPERTY(EditDefaultsOnly, Category = "MaterialParameter")
    FName EmisionPowerParameterName = TEXT("Emision_Power");

    UPROPERTY(EditDefaultsOnly, Category = "MaterialParameter")
    FName BodyColorParameterName = TEXT("Base_Color");

    UPROPERTY(EditDefaultsOnly, meta = (AssetBundles = "Game"))
    TSoftObjectPtr<UNiagaraSystem> EatenEffect;
};
