// Copyright Aociety. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AocietyNPCCharacter.generated.h"

class UTextRenderComponent;
class UWidgetComponent;
class USkeletalMeshComponent;
class ASkeletalMeshActor;

UCLASS()
class AOCIETY_API AAocietyNPCCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    AAocietyNPCCharacter();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

    USkeletalMeshComponent* GetResidentVisual() const;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|NPC")
    FString NpcId = TEXT("npc_01");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|NPC")
    FString DisplayName = TEXT("居民");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|NPC")
    float WanderRadius = 420.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|NPC")
    float WanderSpeed = 105.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|NPC")
    bool bEnableWander = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|Animation")
    TObjectPtr<class UAnimSequence> IdleAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|Animation")
    TObjectPtr<class UAnimSequence> WalkAnimation;

    // Keeps imported characters visually consistent with Ecy without changing
    // their gameplay capsule or interaction distances.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Aociety|Visual", meta=(ClampMin="0.25", ClampMax="3.0"))
    float VisualScale = 1.0f;

    UFUNCTION(BlueprintCallable, Category="Aociety|NPC")
    void ShowDialogue(
        const FString& Line,
        const FString& Source,
        const FString& Model,
        float Duration);

    UFUNCTION(BlueprintCallable, Category="Aociety|NPC")
    void ShowThinking();

    UFUNCTION(BlueprintCallable, Category="Aociety|NPC")
    void ShowListening(const FString& SpeakerName, float Duration = 30.0f);

    UFUNCTION(BlueprintCallable, Category="Aociety|NPC")
    void FocusOnActor(AActor* OtherActor, float Duration = 30.0f);

private:
    void PickWanderTarget();
    void PickBayTarget();
    void TurnTowards(const FVector& Direction, float DeltaSeconds);
    bool bBayResident = false;
    bool bGreetingPlayer = false;
    int32 RouteStep = 0;
    int32 RouteDirection = 1;
    float BlockedSeconds = 0.f;
    void BeginWanderPause();
    void PlayLocomotionAnimation(bool bMoving);
    void ClearDialogue();

    UPROPERTY(VisibleAnywhere, Category="Aociety|NPC")
    TObjectPtr<UTextRenderComponent> Nameplate;

    UPROPERTY(VisibleAnywhere, Category="Aociety|NPC")
    TObjectPtr<UTextRenderComponent> SpeechBubble;

    UPROPERTY(VisibleAnywhere, Category="Aociety|NPC")
    TObjectPtr<UWidgetComponent> SolidBubble;

    UPROPERTY(VisibleAnywhere, Category="Aociety|NPC")
    TObjectPtr<USkeletalMeshComponent> ResidentVisual;

    UPROPERTY(Transient)
    TObjectPtr<ASkeletalMeshActor> RuntimeVisualActor;

    FVector HomeLocation = FVector::ZeroVector;
    FVector WanderTarget = FVector::ZeroVector;
    float TimeUntilNextTarget = 0.0f;
    FTimerHandle DialogueTimer;
    bool bWasMoving = false;
    bool bWaitingAtTarget = true;
    double FocusEndTime = 0.0;
    TWeakObjectPtr<AActor> FocusActor;

    UPROPERTY(Transient)
    TObjectPtr<class UAnimSequence> ActiveAnimation;
};
