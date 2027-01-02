// Copyright Aociety. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "IvoryProfile.h"
#include "AocietyPlayerCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class AAocietyNPCCharacter;
class UAocietyConversationWidget;
class UAocietyPauseMenuWidget;

UCLASS()
class AOCIETY_API AAocietyPlayerCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    FIvoryProfile& Profile() const;
    AAocietyPlayerCharacter();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    void SetNearbyNPC(AAocietyNPCCharacter* NPC);
    void ClearNearbyNPC(AAocietyNPCCharacter* NPC);

protected:
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    void MoveForward(float Value);
    void MoveRight(float Value);
    void Interact();
    void ToggleInbox();
    void HandleEscape();
    void TogglePauseMenu();
    void RunRuntimeAudit(float DeltaSeconds);
    void CaptureRuntimeAuditScreenshot(const TCHAR* FileName) const;

    UPROPERTY(VisibleAnywhere, Category="Aociety|Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, Category="Aociety|Camera")
    TObjectPtr<UCameraComponent> FollowCamera;

    UPROPERTY(Transient)
    TObjectPtr<UAocietyConversationWidget> ConversationWidget;

    UPROPERTY(Transient)
    TObjectPtr<UAocietyPauseMenuWidget> PauseMenuWidget;

    TWeakObjectPtr<AAocietyNPCCharacter> NearbyNPC;
    bool bInitialCameraPitchApplied = false;
    bool bRuntimeAuditEnabled = false;
    bool bRuntimeAuditIdleCaptured = false;
    bool bRuntimeAuditWalkCaptured = false;
    bool bRuntimeAuditJumpStarted = false;
    bool bRuntimeAuditJumpCaptured = false;
    bool bRuntimeAuditFinalCaptured = false;
    bool bRuntimeAuditNPCViewSet = false;
    bool bRuntimeAuditNPCThinkingCaptured = false;
    bool bRuntimeAuditNPCReplyCaptured = false;
    bool bRuntimeAuditPlayerInteractionStarted = false;
    bool bRuntimeAuditPlayerPendingCaptured = false;
    bool bRuntimeAuditPlayerReplyCaptured = false;
    float RuntimeAuditElapsed = 0.0f;
};
