#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "LevelData.generated.h"
// clang-format on


UCLASS(BlueprintType)
class ULevelData : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType("Level"), GetFName());
    }

    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UWorld> Map;

    // Everything this level uses (ghosts, fruits, env, ...)
    UPROPERTY(EditDefaultsOnly)
    TArray<FPrimaryAssetId> Entities;

    // Optional picture shown on the loading screen while THIS level loads. Empty = black screen.
    UPROPERTY(EditDefaultsOnly,
              Category = "Loading Screen",
              meta     = (AssetBundles = "LoadingScreen"))
    TSoftObjectPtr<UTexture2D> LoadingScreenImage;
};
