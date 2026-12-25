#include "LevelLoader.h"

// clang-format off
#include "LevelData.h"
#include "LevelLoadingSettings.h"
#include "LevelLoadingLog.h"

#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "MoviePlayer.h"
#include "ShaderPipelineCache.h"
// clang-format on


namespace
{
constexpr float AssetPhaseShare = 0.7f;  // bar: 0..0.7 assets, 0.7..1.0 shaders
constexpr int32 OverlayZOrder   = 10000;

FLoadingBrushPtr MakeBackgroundBrush(UTexture2D* Texture)
{
    if (!Texture)
        return nullptr;

    FLoadingBrushPtr Brush = MakeShared<FSlateBrush, ESPMode::ThreadSafe>();
    Brush->DrawAs          = ESlateBrushDrawType::Image;
    Brush->ImageSize       = FVector2f(float(Texture->GetSizeX()),
                                       float(Texture->GetSizeY()));
    Brush->SetResourceObject(Texture);
    return Brush;
}

int32 GetPendingPSOCount()
{
    // in 5.8 (Runtime/RenderCore/Public/ShaderPipelineCache.h). Swap it here if it differs.
    return (int32)FShaderPipelineCache::NumPrecompilesRemaining();
}

TSharedRef<SLevelLoadingScreen> MakeLoadingScreenWidget(
    FLoadingScreenStatePtr const & State,
    FLoadingBrushPtr const &       Brush)
{
    ULevelLoadingSettings const* S = GetDefault<ULevelLoadingSettings>();
    float const                  K = S->UIScale;

    // Anchor -> horizontal / vertical alignment
    int32 const Index = (int32)S->Anchor;
    int32 const Col   = Index % 3;  // 0 left, 1 center, 2 right
    int32 const Row   = Index / 3;  // 0 top, 1 middle, 2 bottom
    EHorizontalAlignment const H = Col == 0
                                       ? HAlign_Left
                                       : (Col == 1 ? HAlign_Center : HAlign_Right);
    EVerticalAlignment const V = Row == 0
                                     ? VAlign_Top
                                     : (Row == 1 ? VAlign_Center : VAlign_Bottom);

    // Make the design canvas the same shape as the real screen
    float DesignWidth = 1280.f;
    if (GEngine && GEngine->GameViewport)
    {
        FVector2D ViewSize = FVector2D::ZeroVector;
        GEngine->GameViewport->GetViewportSize(ViewSize);
        if (ViewSize.X > 0.0 && ViewSize.Y > 0.0)
        {
            DesignWidth = FMath::Clamp(SLevelLoadingScreen::DesignHeight *
                                           float(ViewSize.X / ViewSize.Y),
                                       960.f,
                                       3000.f);
        }
    }

    return SNew(SLevelLoadingScreen)
        .State(State)
        .BackgroundBrush(Brush)
        .BackgroundDim(S->BackgroundDim)
        .TitleFontSize(FMath::Max(1, FMath::RoundToInt(S->TitleFontSize * K)))
        .SubtitleFontSize(FMath::Max(1, FMath::RoundToInt(S->SubtitleFontSize * K)))
        .BarWidth(S->BarWidth * K)
        .BarHeight(S->BarHeight * K)
        .TitleGap(S->TitleGap * K)
        .SubtitleGap(S->SubtitleGap * K)
        .BarColor(S->BarColor)
        .DesignWidth(DesignWidth)
        .ContentHAlign(H)
        .ContentVAlign(V)
        .ScreenMargin(S->ScreenMargin);
}

float ApplyCurve(float Alpha, ELoadingFadeCurve Curve)
{
    Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
    switch (Curve)
    {
        case ELoadingFadeCurve::EaseIn:
            return FMath::InterpEaseIn(0.f, 1.f, Alpha, 2.f);
        case ELoadingFadeCurve::EaseOut:
            return FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f);
        case ELoadingFadeCurve::EaseInOut:
            return FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);
        default:
            return Alpha;
    }
}

}  // namespace

void ULevelLoader::Initialize(FSubsystemCollectionBase & Collection)
{
    Super::Initialize(Collection);
    LoadState         = MakeShared<FLoadingScreenState, ESPMode::ThreadSafe>();
    PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld
                            .AddUObject(this, &ULevelLoader::OnPostLoadMap);
}

void ULevelLoader::Deinitialize()
{
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
    HideOverlay();
    // Deinitialize(): only our own references, don't call the Asset Manager during shutdown
    ReleaseBackground();
    DefinitionHandle.Reset();
    EntitiesHandle.Reset();
    Super::Deinitialize();
}

// ---------------------------------------------------------------- asset phase

void ULevelLoader::PrepareLevel(FPrimaryAssetId LevelId)
{
    UE_LOG(LogLevelLoader, Log, TEXT("PrepareLevel %s"), *LevelId.ToString());
    if (State != ELevelLoaderState::Idle)
    {
        UE_LOG(LogLevelLoader,
               Warning,
               TEXT("PrepareLevel ignored: a transition is already in "
                    "progress."));
        return;
    }
    if (!LevelId.IsValid())
    {
        UE_LOG(LogLevelLoader, Error, TEXT("PrepareLevel: invalid level id."));
        OnLoadFailed.Broadcast();
        return;
    }

    PendingLevelId = LevelId;
    LoadState->Progress.store(0.f);
    LoadState->Phase.store(0);
    State = ELevelLoaderState::LoadingDefinition;

    // Load the definition together with its "LoadingScreen" bundle (the level's picture).
    // The overlay and the fade-in start later, in OnDefinitionLoaded -> BeginLoadingScreen().
    UAssetManager & AM = UAssetManager::Get();
    DefinitionHandle = AM.LoadPrimaryAsset(LevelId,
                                           TArray<FName> {FName(TEXT("LoadingSc"
                                                                     "reen"))},
                                           FStreamableDelegate::CreateUObject(this,
                                                                              &ULevelLoader::OnDefinitionLoaded));

    if (!DefinitionHandle.IsValid() || DefinitionHandle->HasLoadCompleted())
    {
        OnDefinitionLoaded();
    }
}

void ULevelLoader::OnDefinitionLoaded()
{
    if (State != ELevelLoaderState::LoadingDefinition)
        return;

    UAssetManager & AM = UAssetManager::Get();
    ULevelData const* Def = AM.GetPrimaryAssetObject<ULevelData>(PendingLevelId);
    if (!Def)
    {
        Abort(
            TEXT("Level definition did not load (is the type registered in "
                 "Asset Manager?)"));
        return;
    }

    PendingMap = Def->Map;
    if (PendingMap.IsNull())
    {
        Abort(TEXT("Level definition has no Map set."));
        return;
    }
    BackgroundTexture = Def->LoadingScreenImage.Get();
    if (!Def->LoadingScreenImage.IsNull() && !BackgroundTexture)
    {
        UE_LOG(LogLevelLoader,
               Warning,
               TEXT("LoadingScreenImage is set but was not loaded. Re-save the "
                    "level definition after fixing the AssetBundles "
                    "spelling."));
    }
    BackgroundBrushPtr = MakeBackgroundBrush(BackgroundTexture);
    BeginLoadingScreen();

    NextIds.Reset();
    for (FPrimaryAssetId const & Id : GlobalIds)
    {
        if (Id.IsValid())
            NextIds.AddUnique(Id);
    }
    for (FPrimaryAssetId const & Id : Def->Entities)
    {
        if (Id.IsValid())
            NextIds.AddUnique(Id);
    }

    TArray<FPrimaryAssetId> ToLoad;
    for (FPrimaryAssetId const & Id : NextIds)
    {
        if (!CurrentIds.Contains(Id))
            ToLoad.Add(Id);
    }

    for (FPrimaryAssetId const & Id : NextIds)
    {
        FAssetData Data;
        UE_LOG(LogLevelLoader,
               Log,
               TEXT("Entity %s: %s"),
               *Id.ToString(),
               AM.GetPrimaryAssetData(Id, Data)
                   ? TEXT("known to Asset Manager")
                   : TEXT("NOT FOUND (type not "
                          "registered, or wrong "
                          "name)"));
    }

    State = ELevelLoaderState::LoadingEntities;

    if (ToLoad.IsEmpty())
    {
        OnEntitiesLoaded();
        return;
    }

    TArray<FName> const Bundles = {
        GetDefault<ULevelLoadingSettings>()->DefaultBundle};
    EntitiesHandle = AM.LoadPrimaryAssets(ToLoad,
                                          Bundles,
                                          FStreamableDelegate::CreateUObject(this,
                                                                             &ULevelLoader::OnEntitiesLoaded));

    if (!EntitiesHandle.IsValid() || EntitiesHandle->HasLoadCompleted())
    {
        OnEntitiesLoaded();
    }
}

void ULevelLoader::OnEntitiesLoaded()
{
    if (State != ELevelLoaderState::LoadingEntities)
        return;

    UAssetManager & AM = UAssetManager::Get();

    TArray<FPrimaryAssetId> ToUnload;
    for (FPrimaryAssetId const & Id : CurrentIds)
    {
        if (!NextIds.Contains(Id))
            ToUnload.Add(Id);
    }
    if (!ToUnload.IsEmpty())
        AM.UnloadPrimaryAssets(ToUnload);

    if (CurrentLevelId.IsValid() && CurrentLevelId != PendingLevelId)
    {
        AM.UnloadPrimaryAsset(CurrentLevelId);
    }
    CurrentLevelId = PendingLevelId;
    CurrentIds     = NextIds;
    NextIds.Reset();
    DefinitionHandle.Reset();
    EntitiesHandle.Reset();

    LoadState->Phase.store(1);
    PushProgress(AssetPhaseShare);

    // Tick() calls OpenNow() as soon as the fade-in is complete
    State = ELevelLoaderState::WaitingForFadeIn;
}

void ULevelLoader::OpenNow()
{
    State = ELevelLoaderState::Opening;
    SetupMoviePlayer();  // opaque copy of the screen for the blocking load
    UGameplayStatics::OpenLevel(GetGameInstance(),
                                FName(*PendingMap.GetLongPackageName()));
}

// ---------------------------------------------------------------- shader phase

void ULevelLoader::OnPostLoadMap(UWorld* LoadedWorld)
{
    if (State != ELevelLoaderState::Opening || !LoadedWorld)
        return;
    if (LoadedWorld->GetGameInstance() != GetGameInstance())
        return;

    State = ELevelLoaderState::WaitingForShaders;
    LoadState->Phase.store(2);
    ShaderWaitStart = FPlatformTime::Seconds();
    ZeroSince       = -1.0;
    PeakPSOCount    = 0;

    ShowOverlay(1.f);  // viewport widgets don't survive a map change, so add it again
    SetWorldHeld(true);  // pause + stop rendering the world behind the screen
}

void ULevelLoader::Tick(float DeltaTime)
{
    switch (State)
    {
        case ELevelLoaderState::LoadingDefinition:
            break;
        case ELevelLoaderState::LoadingEntities:
            TickFadeIn();
            PushProgress(AssetPhaseShare * GetAssetProgress());
            break;
        case ELevelLoaderState::WaitingForFadeIn:
            TickFadeIn();
            if (bFadeInDone)
                OpenNow();
            break;
        case ELevelLoaderState::WaitingForShaders:
            TickShaderWait();
            break;
        case ELevelLoaderState::FadingOut:
            TickFadeOut();
            break;
        default:
            break;
    }
}

void ULevelLoader::TickShaderWait()
{
    ULevelLoadingSettings const* Settings = GetDefault<ULevelLoadingSettings>();
    double const                 Now      = FPlatformTime::Seconds();
    double const                 Elapsed  = Now - ShaderWaitStart;
    int32 const                  Pending  = GetPendingPSOCount();

    PeakPSOCount         = FMath::Max(PeakPSOCount, Pending);
    float const Fraction = PeakPSOCount > 0
                               ? 1.f - float(Pending) / float(PeakPSOCount)
                               : 1.f;
    PushProgress(AssetPhaseShare + (1.f - AssetPhaseShare) * Fraction);

    if (Pending > 0)
        ZeroSince = -1.0;
    else if (ZeroSince < 0.0)
        ZeroSince = Now;

    bool const bStable  = ZeroSince >= 0.0 &&
                          (Now - ZeroSince) >= Settings->StableSeconds;
    bool const bMinTime = Elapsed >= Settings->MinShaderWait;
    bool const bTimeout = Elapsed >= Settings->MaxShaderWait;

    if (bTimeout)
    {
        UE_LOG(LogLevelLoader,
               Warning,
               TEXT("PSO wait timed out with %d requests still pending."),
               Pending);
    }
    if ((bStable && bMinTime) || bTimeout)
    {
        FinishLoading();
    }
}

void ULevelLoader::FinishLoading()
{
    ULevelLoadingSettings const* S = GetDefault<ULevelLoadingSettings>();
    LoadState->Progress.store(1.f);
    bGameStarted = false;
    FadeOutStart = FPlatformTime::Seconds() + S->FadeOutDelay;
    State        = ELevelLoaderState::FadingOut;
}

void ULevelLoader::TickFadeIn()
{
    if (bFadeInDone)
        return;

    ULevelLoadingSettings const* S     = GetDefault<ULevelLoadingSettings>();
    float const                  Alpha = float(
        (FPlatformTime::Seconds() - FadeInStart) / S->FadeInDuration);
    SetOverlayOpacity(ApplyCurve(Alpha, S->FadeInCurve));

    if (Alpha >= 1.f)
    {
        bFadeInDone = true;
        SetOverlayOpacity(1.f);
    }
}

void ULevelLoader::TickFadeOut()
{
    ULevelLoadingSettings const* S   = GetDefault<ULevelLoadingSettings>();
    double const                 Now = FPlatformTime::Seconds();
    if (Now < FadeOutStart)
        return;  // delay: screen stays fully visible

    if (S->bStartGameAtFadeOutStart && !bGameStarted)
    {
        StartGame();
    }

    float const Alpha = S->FadeOutDuration > 0.f
                            ? float((Now - FadeOutStart) / S->FadeOutDuration)
                            : 1.f;
    SetOverlayOpacity(1.f - ApplyCurve(Alpha, S->FadeOutCurve));

    if (Alpha >= 1.f)
    {
        HideOverlay();
        // TickFadeOut, in the Alpha >= 1.f branch, right after HideOverlay():
        ReleaseBackground(CurrentLevelId);
        State = ELevelLoaderState::Idle;  // before StartGame, so OnLevelReady handlers may call PrepareLevel
        if (!bGameStarted)
            StartGame();
    }
}

void ULevelLoader::StartGame()
{
    bGameStarted = true;
    SetWorldHeld(false);
    OnLevelReady.Broadcast();
}

void ULevelLoader::SetOverlayOpacity(float Opacity)
{
    if (OverlayWidget.IsValid())
    {
        OverlayWidget->SetRenderOpacity(Opacity);
    }
}

// ---------------------------------------------------------------- helpers

float ULevelLoader::GetAssetProgress() const
{
    if (State == ELevelLoaderState::LoadingDefinition)
        return 0.f;
    // 10% for the definition, 90% for the entities
    return 0.1f +
           0.9f * (EntitiesHandle.IsValid() ? EntitiesHandle->GetProgress() : 1.f);
}

void ULevelLoader::PushProgress(float P)
{
    // Never move backwards, so the bar looks smooth across the handovers
    float const Old = LoadState->Progress.load();
    LoadState->Progress.store(FMath::Max(Old, FMath::Clamp(P, 0.f, 1.f)));
}

void ULevelLoader::HideOverlay()
{
    if (OverlayWidget.IsValid())
    {
        if (UGameViewportClient* VC = OverlayViewport.Get())
        {
            VC->RemoveViewportWidgetContent(OverlayWidget.ToSharedRef());
        }
        OverlayWidget.Reset();
    }
}

void ULevelLoader::ShowOverlay(float InitialOpacity)
{
    UGameInstance*       GI = GetGameInstance();
    UGameViewportClient* VC = GI ? GI->GetGameViewportClient() : nullptr;
    if (!VC)
        return;

    HideOverlay();
    OverlayWidget = MakeLoadingScreenWidget(LoadState, BackgroundBrushPtr);
    OverlayWidget->SetRenderOpacity(InitialOpacity);
    VC->AddViewportWidgetContent(OverlayWidget.ToSharedRef(), OverlayZOrder);
    OverlayViewport = VC;
}

void ULevelLoader::SetupMoviePlayer()
{
    IGameMoviePlayer* MP = GetMoviePlayer();
    if (!MP)
        return;

    ULevelLoadingSettings const* Settings = GetDefault<ULevelLoadingSettings>();
    FLoadingScreenAttributes     Attr;
    Attr.bAutoCompleteWhenLoadingCompletes = true;  // ends when the map is loaded; our overlay takes over
    Attr.bMoviesAreSkippable             = false;
    Attr.bWaitForManualStop              = false;
    Attr.MinimumLoadingScreenDisplayTime = Settings->MinLoadingScreenTime;
    // A second widget instance: one widget can't live in two places at once.
    Attr.WidgetLoadingScreen = MakeLoadingScreenWidget(LoadState, BackgroundBrushPtr);
    MP->SetupLoadingScreen(Attr);
}

void ULevelLoader::SetWorldHeld(bool bHeld)
{
    UGameInstance* GI = GetGameInstance();
    if (!GI)
        return;

    if (UWorld* World = GI->GetWorld())
    {
        UGameplayStatics::SetGamePaused(World, bHeld);
    }
}

void ULevelLoader::Abort(const TCHAR* Reason)
{
    UE_LOG(LogLevelLoader, Error, TEXT("Level load aborted: %s"), Reason);
    DefinitionHandle.Reset();
    EntitiesHandle.Reset();
    NextIds.Reset();
    State = ELevelLoaderState::Idle;
    HideOverlay();
    // Abort(): the failed transition's level was never committed to CurrentLevelId
    ReleaseBackground(PendingLevelId);
    OnLoadFailed.Broadcast();
}

void ULevelLoader::BeginLoadingScreen()
{
    ULevelLoadingSettings const* Settings = GetDefault<ULevelLoadingSettings>();
    bFadeInDone                           = Settings->FadeInDuration <= 0.f;
    bGameStarted                          = false;
    FadeInStart                           = FPlatformTime::Seconds();
    ShowOverlay(bFadeInDone ? 1.f : 0.f);
}

void ULevelLoader::ReleaseBackground(FPrimaryAssetId const & LevelIdToRelease)
{
    // Our own references first
    BackgroundBrushPtr.Reset();
    BackgroundTexture = nullptr;

    // Then the Asset Manager's reference: the "LoadingScreen" bundle of that level definition.
    // The definition itself stays loaded, only the picture is released.
    if (LevelIdToRelease.IsValid())
    {
        UAssetManager::Get()
            .ChangeBundleStateForPrimaryAssets(TArray<FPrimaryAssetId> {LevelIdToRelease},
                                               TArray<FName>(),  // bundles to add
                                               TArray<FName> {FName(TEXT(
                                                   "Loadi"
                                                   "ngScr"
                                                   "ee"
                                                   "n"))});  // bundles to remove
    }
}
