// LevelLoadingSettings.h
#pragma once
#include "Engine/DeveloperSettings.h"
#include "LevelLoadingSettings.generated.h"

UENUM(BlueprintType)
enum class ELoadingScreenAnchor : uint8
{
    TopLeft,
    TopCenter,
    TopRight,
    MiddleLeft,
    Center,
    MiddleRight,
    BottomLeft,
    BottomCenter,
    BottomRight
};

UENUM(BlueprintType)
enum class ELoadingFadeCurve : uint8
{
    Linear,
    EaseIn,
    EaseOut,
    EaseInOut
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Level Loading"))
class ULevelLoadingSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:

    UPROPERTY(Config, EditAnywhere, Category = "Loading", meta = (ClampMin = "1"))
    float MinLoadingScreenTime = 2.0f;

    UPROPERTY(Config, EditAnywhere, Category = "Loading|Assets")
    FName DefaultBundle = FName("Game");

    UPROPERTY(Config, EditAnywhere, Category = "Loading|Shaders", meta = (ClampMin = "0"))
    float MinShaderWait = 0.75f;

    UPROPERTY(Config, EditAnywhere, Category = "Loading|Shaders", meta = (ClampMin = "0"))
    float StableSeconds = 0.5f;

    UPROPERTY(Config, EditAnywhere, Category = "Loading|Shaders", meta = (ClampMin = "1"))
    float MaxShaderWait = 15.f;

    UPROPERTY(Config,
              EditAnywhere,
              Category = "Loading Screen",
              meta     = (ClampMin = "0.1"))
    float UIScale = 1.0f;  // multiplies everything below (0.5 = half size)

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen", meta = (ClampMin = "1"))
    int32 TitleFontSize = 26;

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen", meta = (ClampMin = "1"))
    int32 SubtitleFontSize = 14;

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen", meta = (ClampMin = "1"))
    float BarWidth = 240.f;

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen", meta = (ClampMin = "1"))
    float BarHeight = 8.f;

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen")
    float TitleGap = 12.f;     // space between title and bar

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen")
    float SubtitleGap = 10.f;  // space between bar and subtitle

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen")
    FLinearColor BarColor = FLinearColor(1.f, 0.85f, 0.f);

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen|Position")
    ELoadingScreenAnchor Anchor = ELoadingScreenAnchor::Center;

    // Distance from the screen edges, in design units (not affected by UIScale).
    // Only the sides next to the anchor matter, e.g. Bottom/Right for BottomRight.
    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen|Position")
    FMargin ScreenMargin = FMargin(40.f);

    UPROPERTY(Config,
              EditAnywhere,
              Category = "Loading Screen|Fade",
              meta     = (ClampMin = "0"))
    float FadeInDuration = 0.35f;  // seconds, 0 = instant

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen|Fade")
    ELoadingFadeCurve FadeInCurve = ELoadingFadeCurve::EaseInOut;

    UPROPERTY(Config,
              EditAnywhere,
              Category = "Loading Screen|Fade",
              meta     = (ClampMin = "0"))
    float FadeOutDuration = 0.5f;  // seconds, 0 = instant

    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen|Fade")
    ELoadingFadeCurve FadeOutCurve = ELoadingFadeCurve::EaseInOut;

    // Wait this long with the finished screen fully visible before the fade-out starts
    UPROPERTY(Config,
              EditAnywhere,
              Category = "Loading Screen|Fade",
              meta     = (ClampMin = "0"))
    float FadeOutDelay = 0.f;

    // false: world stays paused until the fade-out is finished (you see it
    // appear, then it starts) true:  game starts the moment the fade-out begins
    UPROPERTY(Config, EditAnywhere, Category = "Loading Screen|Fade")
    bool bStartGameAtFadeOutStart = false;

    // 0 = picture unchanged, 1 = fully black. Only used when the level has a picture.
    UPROPERTY(Config,
              EditAnywhere,
              Category = "Loading Screen|Background",
              meta     = (ClampMin = "0", ClampMax = "1"))
    float BackgroundDim = 0.35f;
};
