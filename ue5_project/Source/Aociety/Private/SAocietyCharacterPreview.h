// Copyright Aociety. All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "IvoryProfile.h"
#include "Widgets/SViewport.h"

class FPreviewScene;
class FSceneViewport;
class FUMGViewportClient;
class USkeletalMeshComponent;

class SAocietyCharacterPreview final : public SViewport
{
public:
    SLATE_BEGIN_ARGS(SAocietyCharacterPreview) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    virtual ~SAocietyCharacterPreview() override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
    virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;
    FReply ShowFullBody();
    FReply ShowBust();
    FReply ShowFace();
    FReply ResetView();
    FReply Rotate(float Degrees);
    float GetYaw() const { return Yaw; }
    float GetZoom() const { return Zoom; }
    float GetZoomFraction() const;
    void SetZoomFraction(float Fraction);
    int32 GetPreset() const;
    bool IsAlternate(int32 Index) const { return Draft.Alternate[Index]; }
    FReply SelectStyle(int32 Index, bool bAlternate);
    float GetFeature(int32 Index) const;
    void SetFeature(int32 Index, float Value);
    FReply ResetFace();
    FIvoryAppearance Draft;
    void Restore(const FIvoryAppearance& Value) { Draft = Value; ApplyAppearance(); }

private:
    void UpdateView();
    void ApplyAppearance();
    void UpdateFace();
    // Destruction order matters: the viewport client refers to the scene.
    TUniquePtr<FPreviewScene> Scene;
    TSharedPtr<FUMGViewportClient> Client;
    TSharedPtr<FSceneViewport> Viewport;
    float Yaw = 0.f;
    float Zoom = 1.f;
    // The scene owns the mesh component, which holds its material instances.
    TWeakObjectPtr<USkeletalMeshComponent> Model;
};
