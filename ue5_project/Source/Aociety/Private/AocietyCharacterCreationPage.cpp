#include "AocietyPlayerCharacter.h"
// Copyright Aociety. All rights reserved.

#include "AocietyPauseMenuWidget.h"
#include "SAocietyCharacterPreview.h"

#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AocietyCharacterCreation"

namespace CharacterStudio
{
    static const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(251, 252, 255));
    static const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(39, 47, 67));
    static const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(79, 101, 166));
    static const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(93, 105, 130));
    static const FLinearColor Panel = FLinearColor::FromSRGBColor(FColor(235, 239, 248));

    static FSlateVectorImageBrush Art(const TCHAR* File, float Width = 40, float Height = 40)
    {
        return FSlateVectorImageBrush(FPaths::ProjectContentDir() /
            TEXT("Aociety/UI/CharacterCreation") / File, FVector2f(Width, Height));
    }

    static TSharedRef<STextBlock> Label(const FText& Text, int32 Size, FLinearColor Color)
    {
        return SNew(STextBlock).Text(Text).ColorAndOpacity(Color)
            .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Size));
    }

    static const FButtonStyle* ButtonStyle()
    {
        static const FButtonStyle Style = FButtonStyle()
            .SetNormal(FSlateRoundedBoxBrush(FLinearColor::White, 16.f))
            .SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.83f, 0.86f, 0.96f), 16.f))
            .SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.7f, 0.74f, 0.85f), 16.f))
            .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0, 2, 0, 0));
        return &Style;
    }

    static TSharedRef<SWidget> Preset(const TSharedRef<SAocietyCharacterPreview>& Preview,
        int32 Index, const FText& Text, const FSlateBrush* Icon, FReply (SAocietyCharacterPreview::*Action)())
    {
        const auto Active = [Preview, Index] { return Preview->GetPreset() == Index; };
        const auto Foreground = [Active] { return FSlateColor(Active() ? Paper : Ink); };
        return SNew(SBox).HeightOverride(134)
        [
            SNew(SButton).ButtonStyle(ButtonStyle())
            .ButtonColorAndOpacity_Lambda([Active] { return FSlateColor(Active() ? Accent : Panel); })
            .OnClicked(FOnClicked::CreateSP(Preview, Action))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [ SNew(SImage).Image(Icon).ColorAndOpacity_Lambda(Foreground) ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)
                [
                    SNew(STextBlock).Text(Text).ColorAndOpacity_Lambda(Foreground)
                    .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 20))
                ]
            ]
        ];
    }

    static const FSliderStyle* SliderStyle()
    {
        static const FSliderStyle ZoomStyle = [] {
            FSlateRoundedBoxBrush Thumb(FLinearColor::White, 12.f);
            Thumb.SetImageSize(FVector2f(24, 24));
            return FSliderStyle()
                .SetNormalBarImage(FSlateColorBrush(FLinearColor(0.78f, 0.78f, 0.86f)))
                .SetHoveredBarImage(FSlateColorBrush(FLinearColor::White))
                .SetBarThickness(5)
                .SetNormalThumbImage(Thumb)
                .SetHoveredThumbImage(Thumb);
        }();
        return &ZoomStyle;
    }

    static TSharedRef<SWidget> Controls(const TSharedRef<SAocietyCharacterPreview>& Preview)
    {
        static const auto Face = Art(TEXT("Face.svg"));
        static const auto Bust = Art(TEXT("Bust.svg"));
        static const auto Body = Art(TEXT("Body.svg"));
        static const auto Reset = Art(TEXT("Reset.svg"), 30, 30);
        return SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
            [ Label(LOCTEXT("Views", "选择视角"), 18, Muted) ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                [ Preset(Preview, 0, LOCTEXT("Face", "面部"), &Face, &SAocietyCharacterPreview::ShowFace) ]
                + SHorizontalBox::Slot().FillWidth(1.16f).Padding(12, 0)
                [ Preset(Preview, 1, LOCTEXT("Bust", "半身"), &Bust, &SAocietyCharacterPreview::ShowBust) ]
                + SHorizontalBox::Slot()
                [ Preset(Preview, 2, LOCTEXT("Body", "全身"), &Body, &SAocietyCharacterPreview::ShowFullBody) ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 64, 0, 12)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()[ Label(LOCTEXT("Zoom", "缩放"), 18, Muted) ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(STextBlock).ColorAndOpacity(Accent)
                    .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18))
                    .Text_Lambda([Preview] { return FText::FromString(FString::Printf(
                        TEXT("%.2f ×"), Preview->GetZoom())); })
                ]
            ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)
                [
                    SNew(SSlider).Style(SliderStyle()).SliderBarColor(FLinearColor(0.78f, 0.81f, 0.93f)).SliderHandleColor(Accent)
                    .Value(Preview, &SAocietyCharacterPreview::GetZoomFraction)
                    .OnValueChanged(FOnFloatValueChanged::CreateSP(Preview, &SAocietyCharacterPreview::SetZoomFraction))
                ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 32, 0, 0)
            [
                SNew(SButton).ButtonStyle(ButtonStyle()).ButtonColorAndOpacity(Panel)
                .HAlign(HAlign_Center).ContentPadding(FMargin(0, 14))
                .OnClicked(FOnClicked::CreateSP(Preview, &SAocietyCharacterPreview::ResetView))
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [ SNew(SImage).Image(&Reset).ColorAndOpacity(Muted) ]
                    + SHorizontalBox::Slot().AutoWidth().Padding(10, 0)
                    [ Label(LOCTEXT("Reset", "重置视角"), 18, Ink) ]
                ]
            ];
    }

    static TSharedRef<SWidget> FaceTools(const TSharedRef<SAocietyCharacterPreview>& Preview)
    {
        const FText Labels[] = {
            LOCTEXT("Width", "脸部宽度"), LOCTEXT("Chin", "下巴长度"),
            LOCTEXT("Eyes", "眼睛大小"), LOCTEXT("Spacing", "眼间距"),
            LOCTEXT("Nose", "鼻尖高度"), LOCTEXT("Mouth", "嘴巴宽度")
        };
        TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
        for (int32 I = 0; I < UE_ARRAY_COUNT(Labels); ++I)
        {
            Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()[ Label(Labels[I], 19, Ink) ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(STextBlock).ColorAndOpacity(Accent)
                    .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18))
                    .Text_Lambda([Preview, I] {
                        return FText::AsNumber(FMath::RoundToInt(Preview->GetFeature(I) * 100.f));
                    })
                ]
            ];
            Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 17)
            [
                SNew(SBox).HeightOverride(32).VAlign(VAlign_Center)
                [
                    SNew(SSlider).Style(SliderStyle()).SliderHandleColor(Accent)
                    .SliderBarColor(FLinearColor(0.78f, 0.81f, 0.93f))
                    .Value_Lambda([Preview, I] { return 0.5f + 0.5f * Preview->GetFeature(I); })
                    .OnValueChanged_Lambda([Preview, I](float Value) {
                        Preview->SetFeature(I, FMath::RoundToFloat(Value * 200.f - 100.f) / 100.f);
                    })
                ]
            ];
        }
        Rows->AddSlot().AutoHeight()
        [
            SNew(SButton).ButtonStyle(ButtonStyle()).ButtonColorAndOpacity(Panel)
            .HAlign(HAlign_Center).ContentPadding(FMargin(0, 12))
            .OnClicked(FOnClicked::CreateSP(Preview, &SAocietyCharacterPreview::ResetFace))
            [ Label(LOCTEXT("ResetFace", "还原五官"), 18, Ink) ]
        ];
        return Rows;
    }

    static TSharedRef<SWidget> EditorTools(const TSharedRef<SAocietyCharacterPreview>& Preview)
    {
        TSharedRef<SVerticalBox> Styles = SNew(SVerticalBox);
        const FText Titles[] = { LOCTEXT("Set", "整体预设"), LOCTEXT("Hair","发型"),
            LOCTEXT("Shape","基础脸型"), LOCTEXT("EyeColor","瞳色"), LOCTEXT("Clothing","服装") };
        const FText Choices[][2] = {
            { LOCTEXT("Ivory","初雪"), LOCTEXT("Rose","蔷薇") },
            { LOCTEXT("Pony","低马尾"), LOCTEXT("Bun","花饰盘发") },
            { LOCTEXT("Oval","鹅蛋脸"), LOCTEXT("Round","圆脸") },
            { LOCTEXT("Gold","琥珀眸"), LOCTEXT("Blue","蓝眸") },
            { LOCTEXT("IvoryDress","雾蓝百褶裙"), LOCTEXT("RoseDress","蔷薇花边裙") }
        };
        for (int32 Row=0; Row<5; ++Row)
        {
            Styles->AddSlot().AutoHeight().Padding(0,0,0,8)[ Label(Titles[Row],18,Muted) ];
            TSharedRef<SHorizontalBox> Options = SNew(SHorizontalBox);
            for (int32 Col=0; Col<2; ++Col)
            {
                const auto Active = [Preview, Row, Col] {
                    for (int32 I=0; I<4; ++I)
                        if ((Row==0 || Row==I+1) && Preview->IsAlternate(I) != bool(Col)) return false;
                    return true;
                };
                Options->AddSlot().Padding(Col*6,0,(1-Col)*6,0)
                [
                    SNew(SButton).ButtonStyle(ButtonStyle()).HAlign(HAlign_Center)
                    .ContentPadding(FMargin(0,12))
                    .ButtonColorAndOpacity_Lambda([Active] { return FSlateColor(Active() ? Accent : Panel); })
                    .OnClicked_Lambda([Preview, Row, Col] { return Preview->SelectStyle(Row-1,Col!=0); })
                    [
                        SNew(STextBlock).Text(Choices[Row][Col])
                        .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"),19))
                        .ColorAndOpacity_Lambda([Active] { return FSlateColor(Active() ? Paper : Ink); })
                    ]
                ];
            }
            Styles->AddSlot().AutoHeight().Padding(0,0,0,22)[ Options ];
        }

        const TSharedRef<SWidgetSwitcher> Tabs = SNew(SWidgetSwitcher)
            + SWidgetSwitcher::Slot()[ Styles ]
            + SWidgetSwitcher::Slot()[ FaceTools(Preview) ]
            + SWidgetSwitcher::Slot()[ Controls(Preview) ];
        const auto Tab = [Preview, Tabs](int32 Index, FText Caption)
        {
            const auto Active = [Tabs, Index] { return Tabs->GetActiveWidgetIndex() == Index; };
            return SNew(SButton).ButtonStyle(ButtonStyle())
                .ButtonColorAndOpacity_Lambda([Active] { return FSlateColor(Active() ? Accent : Panel); })
                .HAlign(HAlign_Center).ContentPadding(FMargin(0, 13))
                .OnClicked_Lambda([Tabs, Index, Preview] {
                    Tabs->SetActiveWidgetIndex(Index);
                    if (Index == 1) Preview->ShowFace();
                    if (Index == 0) Preview->ShowFullBody();
                    return FReply::Handled();
                })
                [
                    SNew(STextBlock).Text(Caption)
                    .ColorAndOpacity_Lambda([Active] { return FSlateColor(Active() ? Paper : Ink); })
                    .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 20))
                ];
        };
        return SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 26)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().Padding(0, 0, 6, 0)[ Tab(0, LOCTEXT("Styles","预设")) ]
                + SHorizontalBox::Slot().Padding(3,0)[ Tab(1, LOCTEXT("Sculpt", "捏脸")) ]
                + SHorizontalBox::Slot().Padding(6, 0, 0, 0)[ Tab(2, LOCTEXT("Camera", "视角")) ]
            ]
            + SVerticalBox::Slot().AutoHeight()[ Tabs ];
    }

    static TSharedRef<SWidget> Stage(const TSharedRef<SAocietyCharacterPreview>& Preview)
    {
        static const auto Left = Art(TEXT("Left.svg"));
        static const auto Right = Art(TEXT("Right.svg"));
        const auto Turn = [Preview](const FSlateBrush* Arrow, float Degrees)
        {
            return SNew(SButton).ButtonStyle(ButtonStyle()).ButtonColorAndOpacity(Paper)
                .ContentPadding(FMargin(12, 5))
                .OnClicked_Lambda([Preview, Degrees] { return Preview->Rotate(Degrees); })
                [ SNew(SImage).Image(Arrow).ColorAndOpacity(Accent) ];
        };
        return SNew(SOverlay)
            + SOverlay::Slot()[ Preview ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 22)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[ Turn(&Left, -15.f) ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SBox).WidthOverride(102).HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [
                        SNew(STextBlock).ColorAndOpacity(Ink)
                        .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 20))
                        .Text_Lambda([Preview] { return FText::FromString(FString::Printf(
                            TEXT("%d°"), FMath::RoundToInt(Preview->GetYaw()))); })
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth()[ Turn(&Right, 15.f) ]
            ];
    }
}

TSharedRef<SWidget> UAocietyPauseMenuWidget::BuildCharacterPage()
{
    using namespace CharacterStudio;
    const TSharedRef<SAocietyCharacterPreview> Preview = SNew(SAocietyCharacterPreview);
    TWeakObjectPtr<AAocietyPlayerCharacter> Player = Cast<AAocietyPlayerCharacter>(GetOwningPlayerPawn());
    if (Player.IsValid()) Preview->Restore(Player->Profile().Look);
    TSharedPtr<STextBlock> Info;
    TSharedRef<SVerticalBox> Tools = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [ Label(LOCTEXT("Title", "创建角色"), 43, Ink) ];

    Tools->AddSlot().AutoHeight().Padding(0, 0, 0, 25)
    [ SAssignNew(Info, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 17)).ColorAndOpacity(Muted)
        .Text(FText::FromString(Player.IsValid() ? Player->Profile().Summary : FString())) ];
    const auto Commit = [Weak = TWeakObjectPtr<UAocietyPauseMenuWidget>(this), Player, Preview, Info]
        {
            if (!Player.IsValid() || !Player->Profile().Save(Preview->Draft))
            {
                Info->SetText(FText::FromString(TEXT("保存失败，请检查登录状态和磁盘空间")));
                return FReply::Handled();
            }
            Player->Profile().Look.Apply(Player->GetMesh());
            if (Weak.IsValid()) Weak->Close();
            return FReply::Handled();
        };
    Tools->AddSlot().AutoHeight()[ EditorTools(Preview) ];
    Tools->AddSlot().FillHeight(1)[ SNullWidget::NullWidget ];
    Tools->AddSlot().AutoHeight()
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
        [ SNew(SButton).ButtonStyle(ButtonStyle()).ButtonColorAndOpacity(Paper)
            .ContentPadding(FMargin(12,20)).OnClicked_UObject(this, &UAocietyPauseMenuWidget::HandleBackClicked)
            [ Label(FText::FromString(TEXT("取消  P")), 18, Ink) ] ]
        + SHorizontalBox::Slot()
        [ SNew(SButton).ButtonStyle(ButtonStyle()).ButtonColorAndOpacity(Ink)
        .ContentPadding(FMargin(24, 20))
        .OnClicked_Lambda(Commit)
        [
            Label(LOCTEXT("SaveIvory", "保存并进入小镇"), 21, Paper)
        ] ]
    ];

    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
        .BorderBackgroundColor(Paper).Padding(0)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(0.64f)
            [
                Stage(Preview)
            ]
            + SHorizontalBox::Slot().FillWidth(0.36f)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(580).HeightOverride(1000).Padding(FMargin(50, 40))
                    [ Tools ]
                ]
            ]
        ];
}

#undef LOCTEXT_NAMESPACE
