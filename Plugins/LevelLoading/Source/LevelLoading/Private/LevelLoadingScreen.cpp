#include "LevelLoadingScreen.h"
// clang-format off
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
// clang-format on

// clang-format off
void SLevelLoadingScreen::Construct(const FArguments& InArgs)
{
    FLoadingScreenStatePtr S = InArgs._State;
    BackgroundImageBrush = InArgs._BackgroundBrush;
    const bool bHasImage = BackgroundImageBrush.IsValid();
    const bool bShowDim = bHasImage && InArgs._BackgroundDim > 0.f;
    DimBrush = FSlateColorBrush(FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(InArgs._BackgroundDim, 0.f, 1.f)));

    FillBrush = FSlateColorBrush(InArgs._BarColor);
    BarStyle = FProgressBarStyle()
        .SetBackgroundImage(TrackBrush)
        .SetFillImage(FillBrush)
        .SetMarqueeImage(FillBrush);

    ChildSlot
    [
        SNew(SOverlay)

        // 1) black base, always there
        + SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(&BackgroundBrush).Padding(0)
        ]

        // 2) the level's picture, only if it has one
        + SOverlay::Slot()
        [
            SNew(SScaleBox)
            .Stretch(EStretch::ScaleToFill)
            .Clipping(EWidgetClipping::ClipToBounds)
            .Visibility(bHasImage ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
            [
                SNew(SImage).Image(bHasImage ? BackgroundImageBrush.Get() : nullptr)
            ]
        ]
        
        // 2b) dark layer over the picture so the text stays readable
        + SOverlay::Slot()
        [
            SNew(SBorder)
            .BorderImage(&DimBrush)
            .Padding(0)
            .Visibility(bShowDim ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
        ]

        // 3) title, bar, subtitle (unchanged)
        + SOverlay::Slot()
        [
            SNew(SScaleBox)
            .Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox)
                .WidthOverride(InArgs._DesignWidth)
                .HeightOverride(DesignHeight)
                [
                    SNew(SBox)
                    .HAlign(InArgs._ContentHAlign)
                    .VAlign(InArgs._ContentVAlign)
                    .Padding(InArgs._ScreenMargin)
                    [
                        SNew(SVerticalBox)

                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, InArgs._TitleGap)
                        [
                            SNew(STextBlock)
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", InArgs._TitleFontSize))
                            .ColorAndOpacity(FLinearColor::White)
                            .Text_Lambda([]()
                            {
                                const int32 Dots = int32(FPlatformTime::Seconds() * 2.0) % 4;
                                return FText::FromString(FString(TEXT("Loading")) + FString::ChrN(Dots, TEXT('.')));
                            })
                        ]

                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [
                            SNew(SBox)
                            .WidthOverride(InArgs._BarWidth)
                            .HeightOverride(InArgs._BarHeight)
                            [
                                SNew(SProgressBar)
                                .Style(&BarStyle)
                                .Percent_Lambda([S]() -> TOptional<float>
                                {
                                    return S.IsValid() ? S->Progress.load() : 0.f;
                                })
                            ]
                        ]

                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, InArgs._SubtitleGap, 0, 0)
                        [
                            SNew(STextBlock)
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", InArgs._SubtitleFontSize))
                            .ColorAndOpacity(FLinearColor(0.7f, 0.7f, 0.7f))
                            .Text_Lambda([S]()
                            {
                                switch (S.IsValid() ? S->Phase.load() : 0)
                                {
                                case 0:  return FText::FromString(TEXT("Loading assets"));
                                case 1:  return FText::FromString(TEXT("Loading level"));
                                default: return FText::FromString(TEXT("Preparing shaders"));
                                }
                            })
                        ]
                    ]
                ]
            ]
        ]
    ];
}
// clang-format on
