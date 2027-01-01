// Copyright Aociety. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AocietyIvoryAnimInstance.generated.h"

// In-place animation for SK_Ivory. CharacterMovement owns translation and collision.
UCLASS(Transient, NotBlueprintable)
class UAocietyIvoryAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
