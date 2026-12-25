#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include <atomic>

/** Shared between the game thread and the Slate loading thread. Atomics only, no UObjects. */
struct FLoadingScreenState
{
    std::atomic<float> Progress {0.f};
    std::atomic<int32> Phase {0};  // 0 = assets, 1 = level, 2 = shaders
};
using FLoadingScreenStatePtr = TSharedPtr<FLoadingScreenState, ESPMode::ThreadSafe>;
using FLoadingBrushPtr = TSharedPtr<FSlateBrush, ESPMode::ThreadSafe>;  // above the widget class

class SLevelLoadingScreen : public SCompoundWidget
{
public:

    SLATE_BEGIN_ARGS(SLevelLoadingScreen) :
    _TitleFontSize(26),
    _SubtitleFontSize(14),
    _BarWidth(240.f),
    _BarHeight(8.f),
    _TitleGap(12.f),
    _SubtitleGap(10.f),
    _BarColor(FLinearColor(1.f, 0.85f, 0.f)),
    _DesignWidth(1280.f),
    _ContentHAlign(HAlign_Center),
    _ContentVAlign(VAlign_Center),
    _ScreenMargin(FMargin(0.f)),
    _BackgroundDim(0.f)
    {
    }
    SLATE_ARGUMENT(FLoadingBrushPtr, BackgroundBrush)
    SLATE_ARGUMENT(FLoadingScreenStatePtr, State)
    SLATE_ARGUMENT(int32, TitleFontSize)
    SLATE_ARGUMENT(int32, SubtitleFontSize)
    SLATE_ARGUMENT(float, BarWidth)
    SLATE_ARGUMENT(float, BarHeight)
    SLATE_ARGUMENT(float, TitleGap)
    SLATE_ARGUMENT(float, SubtitleGap)
    SLATE_ARGUMENT(FLinearColor, BarColor)
    SLATE_ARGUMENT(float, DesignWidth)
    SLATE_ARGUMENT(EHorizontalAlignment, ContentHAlign)
    SLATE_ARGUMENT(EVerticalAlignment, ContentVAlign)
    SLATE_ARGUMENT(FMargin, ScreenMargin)
    SLATE_ARGUMENT(float, BackgroundDim)
    SLATE_END_ARGS()

    static constexpr float DesignHeight = 720.f;
    void                   Construct(FArguments const & InArgs);

private:

    FSlateColorBrush BackgroundBrush = FSlateColorBrush(FLinearColor::Black);
    FSlateColorBrush TrackBrush = FSlateColorBrush(FLinearColor(0.1f, 0.1f, 0.1f));
    FSlateColorBrush FillBrush = FSlateColorBrush(FLinearColor(1.f, 0.85f, 0.f));
    FProgressBarStyle BarStyle;
    FLoadingBrushPtr BackgroundImageBrush;  // keeps the brush alive as long as the widget lives
    FSlateColorBrush DimBrush = FSlateColorBrush(FLinearColor(0.f, 0.f, 0.f, 0.f));
};
