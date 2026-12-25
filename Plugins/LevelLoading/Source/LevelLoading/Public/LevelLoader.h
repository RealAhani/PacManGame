#pragma once

#include "CoreMinimal.h"
// clang-format off
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Engine/StreamableManager.h"
#include "LevelLoadingScreen.h"
#include "LevelLoader.generated.h"
// clang-format on

class UWorld;
class UGameViewportClient;
class SLevelLoadingScreen;
class UTexture2D;

UENUM(BlueprintType)
enum class ELevelLoaderState : uint8
{
    Idle,
    LoadingDefinition,
    LoadingEntities,
    WaitingForFadeIn,  // assets ready, waiting for the fade-in to finish before OpenLevel
    Opening,            // OpenLevel called, hard load in progress
    WaitingForShaders,  // new level is up, game paused, waiting for PSO precaching
    FadingOut           // everything ready, overlay is fading away
};


DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLevelReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLevelLoadFailed);

UCLASS()
class ULevelLoader : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()

public:

    virtual void Initialize(FSubsystemCollectionBase & Collection) override;
    virtual void Deinitialize() override;

    UFUNCTION(BlueprintPure)
    bool IsTransitioning() const
    {
        return State != ELevelLoaderState::Idle;
    }

    UFUNCTION(BlueprintCallable)
    void SetGlobalAssetIds(TArray<FPrimaryAssetId> const & InIds)
    {
        GlobalIds = InIds;
    }

    /** Show the loading screen, load the level's assets, open the level, wait for PSOs, start the game. */
    UFUNCTION(BlueprintCallable)
    void PrepareLevel(FPrimaryAssetId LevelId);

    UFUNCTION(BlueprintPure)
    float GetProgress() const
    {
        return LoadState.IsValid() ? LoadState->Progress.load() : 0.f;
    }

    UFUNCTION(BlueprintPure)
    ELevelLoaderState GetState() const
    {
        return State;
    }

    /** Fired after the loading screen is hidden and the game is unpaused. Start intro SFX, spawns etc. here. */
    UPROPERTY(BlueprintAssignable)
    FOnLevelReady OnLevelReady;

    UPROPERTY(BlueprintAssignable)
    FOnLevelLoadFailed OnLoadFailed;

    // FTickableGameObject
    virtual void    Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override
    {
        RETURN_QUICK_DECLARE_CYCLE_STAT(ULevelLoader, STATGROUP_Tickables);
    }
    virtual bool IsTickable() const override
    {
        return !IsTemplate() && State != ELevelLoaderState::Idle;
    }
    virtual bool IsTickableWhenPaused() const override
    {
        return true;
    }

private:

    void OnDefinitionLoaded();
    void OnEntitiesLoaded();
    void OnPostLoadMap(UWorld* LoadedWorld);
    void TickShaderWait();
    void FinishLoading();
    void Abort(const TCHAR* Reason);

    float GetAssetProgress() const;
    void  PushProgress(float P);

    void HideOverlay();
    void SetupMoviePlayer();
    void SetWorldHeld(bool bHeld);

    void ShowOverlay(float InitialOpacity);
    void SetOverlayOpacity(float Opacity);
    void TickFadeIn();
    void TickFadeOut();
    void OpenNow();
    void StartGame();
    void BeginLoadingScreen();
    void ReleaseBackground(
        FPrimaryAssetId const & LevelIdToRelease = FPrimaryAssetId());

    double FadeInStart  = 0.0;
    double FadeOutStart = 0.0;
    bool   bFadeInDone  = false;
    bool   bGameStarted = false;

    ELevelLoaderState State = ELevelLoaderState::Idle;

    // Asset bookkeeping (same as before)
    FPrimaryAssetId               CurrentLevelId;
    TArray<FPrimaryAssetId>       CurrentIds;
    FPrimaryAssetId               PendingLevelId;
    TSoftObjectPtr<UWorld>        PendingMap;
    TArray<FPrimaryAssetId>       NextIds;
    TArray<FPrimaryAssetId>       GlobalIds;
    TSharedPtr<FStreamableHandle> DefinitionHandle;
    TSharedPtr<FStreamableHandle> EntitiesHandle;

    // Loading screen
    FLoadingBrushPtr BackgroundBrushPtr;
    UPROPERTY()  // keeps the texture alive through garbage collection
    TObjectPtr<UTexture2D>              BackgroundTexture;
    FLoadingScreenStatePtr              LoadState;
    TSharedPtr<SLevelLoadingScreen>     OverlayWidget;
    TWeakObjectPtr<UGameViewportClient> OverlayViewport;
    FDelegateHandle                     PostLoadMapHandle;


    // PSO wait
    double ShaderWaitStart = 0.0;
    double ZeroSince       = -1.0;
    int32  PeakPSOCount    = 0;
};
