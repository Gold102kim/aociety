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
    const FName FeatureNames[] = {
        TEXT("FaceWidth"), TEXT("ChinLength"), TEXT("EyeSize"),
        TEXT("EyeDistance"), TEXT("NoseTip"), TEXT("MouthWidth")
    };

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
        Iris = Model->CreateDynamicMaterialInstance(Model->GetMaterialIndex(TEXT("Studio_Iris")));
        Ribbon = Model->CreateDynamicMaterialInstance(Model->GetMaterialIndex(TEXT("Studio_Ribbon")));

        // The raw asset hides the interchangeable sections so its thumbnail and the
        // skeletal mesh editor show the default silhouette. Only this instance swaps them.
        const auto UseMaterial = [this](FName Target, FName Source)
        {
            const int32 Slot = Model->GetMaterialIndex(Target);
            const int32 Pattern = Model->GetMaterialIndex(Source);
            if (Slot != INDEX_NONE && Pattern != INDEX_NONE)
            {
                Model->SetMaterial(Slot, Model->GetMaterial(Pattern));
            }
        };
        UseMaterial(TEXT("Studio_Bun_Tint"), TEXT("Studio_Tint"));
        UseMaterial(TEXT("Studio_Bun_Silk"), TEXT("Studio_Silk"));
        UseMaterial(TEXT("Studio_Petal"), TEXT("Studio_Tint"));
        Scene->AddComponent(Model.Get(), FTransform(FRotator(0, -90, 0)));
        ApplyAppearance();
    }
    ResetView();
}

void SAocietyCharacterPreview::ApplyAppearance()
{
    if (!Model.IsValid()) return;
    const auto ShowSection = [this](FName Name, bool bShow)
    {
        const int32 Slot = Model->GetMaterialIndex(Name);
        if (Slot != INDEX_NONE) Model->ShowMaterialSection(Slot, Slot, bShow, 0);
    };
    ShowSection(TEXT("Studio_Pony_Silk"), !Alternate[0]);
    ShowSection(TEXT("Studio_Pony_Tint"), !Alternate[0]);
    ShowSection(TEXT("Studio_Bun_Silk"), Alternate[0]);
    ShowSection(TEXT("Studio_Bun_Tint"), Alternate[0]);
    ShowSection(TEXT("Studio_Pleated"), !Alternate[3]);
    ShowSection(TEXT("Studio_Petal"), Alternate[3]);
    if (Iris.IsValid())
    {
        Iris->SetVectorParameterValue(TEXT("Tint"), Alternate[2]
            ? FLinearColor(0.57f, 1.18f, 2.36f) : FLinearColor::White);
    }
    if (Ribbon.IsValid())
    {
        Ribbon->SetVectorParameterValue(TEXT("Tint"), Alternate[3]
            ? FLinearColor(1.94f, 0.72f, 0.65f) : FLinearColor::White);
    }
    UpdateFace();
}

void SAocietyCharacterPreview::UpdateFace()
{
    static_assert(UE_ARRAY_COUNT(Features) == UE_ARRAY_COUNT(FeatureNames));
    if (!Model.IsValid()) return;
    Model->SetMorphTarget(TEXT("RoundFace"), Alternate[1] ? 1.f : 0.f);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(FeatureNames); ++Index)
    {
        Model->SetMorphTarget(FeatureNames[Index], Features[Index]);
    }
    Model->RefreshBoneTransforms();
    Model->MarkRenderDynamicDataDirty();
}

float SAocietyCharacterPreview::GetFeature(int32 Index) const
{
    return Features[Index];
}

void SAocietyCharacterPreview::SetFeature(int32 Index, float Value)
{
    Features[Index] = FMath::Clamp(Value, -1.f, 1.f);
    UpdateFace();
}

FReply SAocietyCharacterPreview::ResetFace()
{
    for (float& Value : Features) Value = 0.f;
    UpdateFace();
    return FReply::Handled();
}

FReply SAocietyCharacterPreview::SelectStyle(int32 Index, bool bAlternate)
{
    if (Index < 0)
    {
        for (bool& Choice : Alternate) Choice = bAlternate;
    }
    else
    {
        Alternate[Index] = bAlternate;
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
