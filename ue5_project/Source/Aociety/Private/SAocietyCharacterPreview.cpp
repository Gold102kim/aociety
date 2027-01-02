// Copyright Aociety. All rights reserved.

#include "SAocietyCharacterPreview.h"
#include "Brushes/SlateImageBrush.h"
#include "Components/SkeletalMeshComponent.h"
#include "Rendering/DrawElements.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/Viewport.h"

#include "PreviewScene.h"
#include "Slate/SceneViewport.h"

namespace
{
    constexpr float PreviewFov = 14.f;
    constexpr float BustZoom = 2.12f;
    constexpr float FaceZoom = 4.35f;
    constexpr float MaxZoom = 7.f;


    class FCharacterPreviewClient final : public FUMGViewportClient
    {
    public:
        explicit FCharacterPreviewClient(FPreviewScene* Scene) : FUMGViewportClient(Scene)
        {
            ViewInfo.FOV = PreviewFov;
            ViewInfo.AspectRatio = 1.f;
            ViewInfo.AspectRatioAxisConstraint = AspectRatio_MaintainYFOV;
            SetBackgroundColor(FLinearColor::FromSRGBColor(FColor(201, 201, 213)));
            FEngineShowFlags Flags(ESFIM_Game);
            Flags.DisableAdvancedFeatures();
            Flags.SetMotionBlur(false);
            Flags.SetTonemapper(false);
            Flags.SetAntiAliasing(true);
            Flags.SetTemporalAA(true);
            SetEngineShowFlags(Flags);
        }
    };
}

SAocietyCharacterPreview::~SAocietyCharacterPreview() = default;

void SAocietyCharacterPreview::Construct(const FArguments& Args)
{
    SViewport::Construct(SViewport::FArguments().EnableBlending(false)
        .IgnoreTextureAlpha(true).EnableGammaCorrection(false));
    Scene = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues()
        .SetEditor(false).SetTransactional(false).AllowAudioPlayback(false)
        .SetCreateDefaultLighting(false));
    Client = MakeShared<FCharacterPreviewClient>(Scene.Get());
    Viewport = FSceneViewport::Create(Client, SharedThis(this));
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Aociety/Characters/Studio/SK_Ivory.SK_Ivory"));
    if (Mesh)
    {
        Model = NewObject<USkeletalMeshComponent>();
        Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Model->SetCastShadow(false);
        Model->SetSkeletalMesh(Mesh);
        Model->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Scene->AddComponent(Model.Get(), FTransform(FRotator(0, -90, 0)));
        ApplyAppearance();
    }
    ResetView();
}

void SAocietyCharacterPreview::ApplyAppearance()
{
    if (!Model.IsValid()) return;
    Draft.Apply(Model.Get());
}

void SAocietyCharacterPreview::UpdateFace()
{
    if (Model.IsValid()) Draft.ApplyFace(Model.Get());
}

float SAocietyCharacterPreview::GetFeature(int32 Index) const
{
    return Draft.Features[Index];
}

void SAocietyCharacterPreview::SetFeature(int32 Index, float Value)
{
    Draft.Features[Index] = FMath::Clamp(Value, -1.f, 1.f);
    UpdateFace();
}

FReply SAocietyCharacterPreview::ResetFace()
{
    for (float& Value : Draft.Features) Value = 0.f;
    UpdateFace();
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::SelectStyle(int32 Index, bool bAlternate)
{
    if (Index < 0)
    {
        for (bool& Choice : Draft.Alternate) Choice = bAlternate;
    }
    else
    {
        Draft.Alternate[Index] = bAlternate;
    }
    ApplyAppearance();
    return Index == 3 || Index < 0 ? ShowFullBody() : ShowFace();
}

void SAocietyCharacterPreview::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
    Viewport->Invalidate();
    Viewport->Tick(Geometry, Time, DeltaTime);
    Client->Tick(DeltaTime);
}

int32 SAocietyCharacterPreview::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& Clip, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = SViewport::OnPaint(Args, Geometry, Clip, Elements, Layer, Style, bParentEnabled);
    const FVector2f Size = Geometry.GetLocalSize();
    // A viewport-sized SVG can become opaque at the Slate atlas boundary.
    // Keep the studio backdrop independent of the display scale.
    const FLinearColor Fog = FLinearColor::FromSRGBColor(FColor(239, 241, 250));
    FSlateDrawElement::MakeGradient(Elements, ++Layer, Geometry.ToPaintGeometry(),
        { FSlateGradientStop(FVector2f(0, 0), Fog.CopyWithNewOpacity(0.28f)),
          FSlateGradientStop(FVector2f(0, Size.Y * 0.18f), Fog.CopyWithNewOpacity(0.f)),
          FSlateGradientStop(FVector2f(0, Size.Y * 0.86f), Fog.CopyWithNewOpacity(0.f)),
          FSlateGradientStop(FVector2f(0, Size.Y * 0.98f), Fog.CopyWithNewOpacity(0.93f)) },
        Orient_Horizontal);
    if (Zoom < 1.04f)
    {
        static const FSlateVectorImageBrush Shadow(FPaths::ProjectContentDir() /
            TEXT("Aociety/UI/CharacterCreation/Shadow.svg"), FVector2f(340, 36));
        const FVector2f Extent = FVector2f(0.32f, 0.034f) * Size.Y;
        const FVector2f Origin(Size.X * 0.5f, Size.Y * 0.872f);
        FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(
            Extent, FSlateLayoutTransform(Origin - Extent * 0.5f)), &Shadow,
            ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, (1.04f - Zoom) * 25.f));
    }
    return Layer;
}

void SAocietyCharacterPreview::UpdateView()
{
    // Reserve space for the rotation scale under the feet when framing the whole mesh.
    const float BodyWeight = FMath::Clamp((BustZoom - Zoom) / (BustZoom - 1.f), 0.f, 1.f);
    constexpr float HalfHeight = 79.f;
    const FVector Center(0, 0, HalfHeight);
    const FVector FaceCenter(0, 0, 139.9f);
    const float Margin = 1.17f + 0.05f * BodyWeight;
    const float Distance = HalfHeight * Margin / (Zoom * FMath::Tan(FMath::DegreesToRadians(PreviewFov * 0.5f)));
    const float Focus = FMath::Min(1.f, (1.f - 1.f / Zoom) / (1.f - 1.f / FaceZoom));
    const FVector Target = FMath::Lerp(Center, FaceCenter, Focus)
        - FVector(0, 0, HalfHeight * 0.10f * BodyWeight);
    const FVector Direction = FRotator(0, Yaw, 0).Vector();
    Client->SetViewLocation(Target + Direction * Distance);
    Client->SetViewRotation((-Direction).Rotation());
}

FReply SAocietyCharacterPreview::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    return FReply::Unhandled();
}

FReply SAocietyCharacterPreview::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && HasMouseCapture())
    {
        return FReply::Handled().ReleaseMouseCapture();
    }
    return FReply::Unhandled();
}

FReply SAocietyCharacterPreview::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (HasMouseCapture() && Event.IsMouseButtonDown(EKeys::LeftMouseButton))
    {
        const float Delta = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X
            - Geometry.AbsoluteToLocal(Event.GetLastScreenSpacePosition()).X;
        return Rotate(Delta * 360.f / FMath::Max(1.f, float(Geometry.GetLocalSize().X)));
    }
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::OnMouseWheel(const FGeometry&, const FPointerEvent& Event)
{
    SetZoomFraction(GetZoomFraction() + Event.GetWheelDelta() * 0.065f);
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::Rotate(float Degrees)
{
    Yaw = FRotator::NormalizeAxis(Yaw + Degrees);
    UpdateView();
    return FReply::Handled();
}

float SAocietyCharacterPreview::GetZoomFraction() const
{
    return (Zoom - 1.f) / (MaxZoom - 1.f);
}

void SAocietyCharacterPreview::SetZoomFraction(float Fraction)
{
    Zoom = FMath::Lerp(1.f, MaxZoom, FMath::Clamp(Fraction, 0.f, 1.f));
    UpdateView();
}

int32 SAocietyCharacterPreview::GetPreset() const
{
    return Zoom >= (FaceZoom + BustZoom) * 0.5f ? 0 : Zoom >= (BustZoom + 1.f) * 0.5f ? 1 : 2;
}

FCursorReply SAocietyCharacterPreview::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
    return FCursorReply::Cursor(HasMouseCapture() ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand);
}

FReply SAocietyCharacterPreview::ShowFullBody()
{
    Zoom = 1.f;
    UpdateView();
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::ShowBust()
{
    Zoom = BustZoom;
    UpdateView();
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::ShowFace()
{
    Zoom = FaceZoom;
    UpdateView();
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::ResetView()
{
    Yaw = 0.f;
    return ShowFullBody();
}
