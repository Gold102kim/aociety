// Copyright Aociety. All rights reserved.

#include "AocietyPauseMenuWidget.h"
#include "TimerManager.h"
#include "AocietyPlayerCharacter.h"
#include "BayPalette.h"
#include "AocietyGameMode.h"
#include "Engine/World.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> UAocietyPauseMenuWidget::RebuildWidget()
{
    TSharedRef<SWidgetSwitcher> Switcher = SNew(SWidgetSwitcher)
        + SWidgetSwitcher::Slot()[ BuildPausePanel() ];
    Pages = Switcher;
    const auto* Player = Cast<AAocietyPlayerCharacter>(GetOwningPlayerPawn());
    if (((Player && Player->Profile().bFirstVisit) || FParse::Param(FCommandLine::Get(), TEXT("CharacterStudio"))) && GetWorld() && GetWorld()->IsGameWorld())
    {
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
        {
            Open(GetWorld()->GetFirstPlayerController());
            HandleCreateCharacterClicked();
        }));
    }
    return Switcher;
}

TSharedRef<SWidget> UAocietyPauseMenuWidget::BuildPausePanel()
{
    TWeakObjectPtr<AAocietyGameMode> GM=GetWorld() ? GetWorld()->GetAuthGameMode<AAocietyGameMode>() : nullptr;
    const auto* Resident = Cast<AAocietyPlayerCharacter>(GetOwningPlayerPawn());
    auto Action=[](const TCHAR* Label,FOnClicked Handler,bool Primary=false)
    {
        return SNew(SButton).ButtonStyle(BayPalette::Button(Primary)).HAlign(HAlign_Center)
            .OnClicked(Handler)
            [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular",16))
              .ColorAndOpacity(FLinearColor(.97f,.94f,1.f)) ];
    };
    auto Option=[GM,Action](const TCHAR* Label,void (AAocietyGameMode::*Fn)())
    {
        return Action(Label,FOnClicked::CreateLambda([GM,Fn]()
        {
            if (GM.IsValid()) (GM.Get()->*Fn)();
            return FReply::Handled();
        }));
    };
    return SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
    .HAlign(HAlign_Center).VAlign(VAlign_Center)
    [
        SNew(SBox).WidthOverride(484)
        [
            SNew(SBorder).BorderImage(BayPalette::Panel()).Padding(32)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,6)
                [ SNew(STextBlock).Text(FText::FromString(TEXT("A O C I E T Y     /     暮光湾")))
                  .Font(FCoreStyle::GetDefaultFontStyle("Bold",13)).ColorAndOpacity(FLinearColor(.86f,.69f,1.f)) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,20)
                [ SNew(STextBlock).Text_Lambda([GM](){return FText::FromString(GM.IsValid() && GM->IsBay() ? GM->BayStatus() : FString(TEXT("小镇时光")));})
                  .Font(FCoreStyle::GetDefaultFontStyle("Regular",20)).ColorAndOpacity(FLinearColor::White) ]
                + SVerticalBox::Slot().AutoHeight()
                [ SNew(STextBlock).Text(FText::FromString(Resident ? Resident->Profile().Summary : FString()))
                  .Font(FCoreStyle::GetDefaultFontStyle("Regular",15)).ColorAndOpacity(FLinearColor(.86f,.78f,1.f)).AutoWrapText(true) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
                [ Action(TEXT("继续漫游"),FOnClicked::CreateUObject(this,&UAocietyPauseMenuWidget::HandleResumeClicked),true) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,12)
                [
                    SNew(SVerticalBox).Visibility(GM.IsValid() && GM->IsBay() ? EVisibility::Visible : EVisibility::Collapsed)
                    + SVerticalBox::Slot().AutoHeight()
                    [ SNew(SHorizontalBox)
                      + SHorizontalBox::Slot().Padding(0,0,5,0)[Option(TEXT("T    切换时段"),&AAocietyGameMode::CycleBayTime)]
                      + SHorizontalBox::Slot().Padding(5,0,0,0)[Option(TEXT("Y    切换天气"),&AAocietyGameMode::CycleBayWeather)] ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
                    [ SNew(SHorizontalBox)
                      + SHorizontalBox::Slot().Padding(0,0,5,0)[Option(TEXT("M    播放 / 暂停"),&AAocietyGameMode::ToggleBayMusic)]
                      + SHorizontalBox::Slot().Padding(5,0,0,0)[Option(TEXT("N    下一首"),&AAocietyGameMode::NextBaySong)] ]
                ]
                + SVerticalBox::Slot().AutoHeight()
                [ Action(TEXT("创建角色"),FOnClicked::CreateUObject(this,&UAocietyPauseMenuWidget::HandleCreateCharacterClicked)) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
                [ Action(TEXT("退出游戏"),FOnClicked::CreateUObject(this,&UAocietyPauseMenuWidget::HandleQuitClicked)) ]
            ]
        ]
    ];
}

void UAocietyPauseMenuWidget::Open(APlayerController* PlayerController)
{
    OwningController = PlayerController;
    SetVisibility(ESlateVisibility::Visible);
    ApplyInputMode(true);
}

void UAocietyPauseMenuWidget::ReleaseCharacterPage()
{
    if (TSharedPtr<SWidgetSwitcher> Switcher = Pages.Pin();
        Switcher && Switcher->GetActiveWidgetIndex() == 1)
    {
        const TSharedRef<SWidget> Page = Switcher->GetActiveWidget().ToSharedRef();
        Switcher->SetActiveWidgetIndex(0);
        Switcher->RemoveSlot(Page);
    }
}

void UAocietyPauseMenuWidget::Close()
{
    ReleaseCharacterPage();
    SetVisibility(ESlateVisibility::Collapsed);
    ApplyInputMode(false);
}

void UAocietyPauseMenuWidget::NavigateBack()
{
    if (TSharedPtr<SWidgetSwitcher> Switcher = Pages.Pin();
        Switcher && Switcher->GetActiveWidgetIndex() == 1)
    {
        ReleaseCharacterPage();
        return;
    }
    Close();
}

FReply UAocietyPauseMenuWidget::HandleCreateCharacterClicked()
{
    if (TSharedPtr<SWidgetSwitcher> Switcher = Pages.Pin();
        Switcher && Switcher->GetActiveWidgetIndex() == 0)
    {
        Switcher->AddSlot()[ BuildCharacterPage() ];
        Switcher->SetActiveWidgetIndex(1);
    }
    return FReply::Handled();
}

FReply UAocietyPauseMenuWidget::HandleBackClicked()
{
    NavigateBack();
    return FReply::Handled();
}

bool UAocietyPauseMenuWidget::IsMenuOpen() const
{
    return GetVisibility() != ESlateVisibility::Collapsed
        && GetVisibility() != ESlateVisibility::Hidden;
}

FReply UAocietyPauseMenuWidget::HandleResumeClicked()
{
    Close();
    return FReply::Handled();
}

FReply UAocietyPauseMenuWidget::HandleQuitClicked()
{
    if (APlayerController* Controller = OwningController.Get())
    {
        UKismetSystemLibrary::QuitGame(
            Controller, nullptr, EQuitPreference::Quit, false);
    }
    return FReply::Handled();
}

void UAocietyPauseMenuWidget::ApplyInputMode(bool bEnableUI)
{
    APlayerController* Controller = OwningController.Get();
    if (!Controller)
    {
        return;
    }

    if (bEnableUI)
    {
        Controller->SetPause(true);
        FInputModeGameAndUI InputMode;
        InputMode.SetWidgetToFocus(TakeWidget());
        InputMode.SetHideCursorDuringCapture(false);
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Controller->SetInputMode(InputMode);
        Controller->bShowMouseCursor = true;
    }
    else
    {
        Controller->SetPause(false);
        FInputModeGameOnly InputMode;
        Controller->SetInputMode(InputMode);
        Controller->bShowMouseCursor = false;
        if (FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
        }
    }
}
