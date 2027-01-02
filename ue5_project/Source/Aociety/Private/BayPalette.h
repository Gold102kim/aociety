#pragma once
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"

namespace BayPalette
{
inline const FSlateBrush* Panel()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor(.024f,.025f,.066f,.969f),22.f,FLinearColor(.37f,.32f,.59f,.48f),1.f);
    return &Brush;
}
inline const FSlateBrush* Well()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor(.012f,.014f,.04f,.87f),14.f);
    return &Brush;
}
inline const FButtonStyle* Button(bool Primary=false)
{
    auto Make=[](FLinearColor C)
    {
        FButtonStyle S=FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
        S.SetNormal(FSlateRoundedBoxBrush(C,10.f))
         .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.29f,.21f,.49f),10.f))
         .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.105f,.08f,.21f),10.f))
         .SetNormalPadding(FMargin(17,10)).SetPressedPadding(FMargin(17,11,17,9));
        return S;
    };
    static const auto Regular=Make(FLinearColor(.073f,.072f,.155f));
    static const auto Accent=Make(FLinearColor(.26f,.15f,.46f));
    return Primary ? &Accent : &Regular;
}
}
