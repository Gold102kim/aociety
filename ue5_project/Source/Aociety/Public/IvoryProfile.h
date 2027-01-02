#pragma once
#include "CoreMinimal.h"

class USkeletalMeshComponent;

struct FIvoryAppearance
{
    float Features[6] = {};
    bool Alternate[4] = {};
    void Apply(USkeletalMeshComponent* Model) const;
    void ApplyFace(USkeletalMeshComponent* Model) const;
};

struct FIvoryProfile
{
    FIvoryAppearance Look;
    FString Summary = TEXT("本机角色");
    FString ReplyStyle, MusicGenre;
    bool bFirstVisit = false;
    void Load();
    bool Save(const FIvoryAppearance& Draft);
private:
    FString File;
};
