// Copyright Aociety. 保留所有权利.

#include "AocietyGameMode.h"
#include "AocietyClientSubsystem.h"
#include "AocietyPlayerCharacter.h"
#include "AocietyNPCCharacter.h"
#include "AocietyWorldBoundary.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "Animation/AnimSequence.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"

namespace
{
AAocietyNPCCharacter* FindResidentNPC(
    const UObject* WorldContext,
    const FString& NpcId)
{
    if (!WorldContext || NpcId.IsEmpty())
    {
        return nullptr;
    }

    TArray<AActor*> MatchingActors;
    UGameplayStatics::GetAllActorsWithTag(
        WorldContext, FName(*NpcId), MatchingActors);
    for (AActor* Actor : MatchingActors)
    {
        if (AAocietyNPCCharacter* NPC = Cast<AAocietyNPCCharacter>(Actor))
        {
            return NPC;
        }
    }
    return nullptr;
}

FString GetResidentDisplayName(
    const UObject* WorldContext,
    const FString& NpcId)
{
    if (const AAocietyNPCCharacter* NPC = FindResidentNPC(WorldContext, NpcId))
    {
        return NPC->DisplayName;
    }
    if (NpcId == TEXT("npc_01"))
    {
        return TEXT("林汐");
    }
    if (NpcId == TEXT("npc_02"))
    {
        return TEXT("小樱");
    }
    if (NpcId == TEXT("npc_03"))
    {
        return TEXT("夏音");
    }
    return TEXT("小镇居民");
}

void EnsureTripoResident(UWorld* World)
{
    if (!World || FindResidentNPC(World, TEXT("npc_03")))
    {
        return;
    }

    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/TripoModels/anime_girl_3d_model_1/anime_girl_3d_model_1.anime_girl_3d_model_1"));
    UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/TripoModels/anime_girl_3d_model_1/Animations/anime_girl_3d_model_1_idle.anime_girl_3d_model_1_idle"));
    UAnimSequence* Walk = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/TripoModels/anime_girl_3d_model_1/Animations/anime_girl_3d_model_1_walk.anime_girl_3d_model_1_walk"));
    if (!Mesh || !Idle || !Walk)
    {
        UE_LOG(LogTemp, Error,
            TEXT("[AocietyNPC] Tripo npc_03 assets unavailable mesh=%s idle=%s walk=%s"),
            *GetNameSafe(Mesh), *GetNameSafe(Idle), *GetNameSafe(Walk));
        return;
    }

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.Name = TEXT("AocietyResident_Npc03_Xiayin");
    SpawnParameters.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    AAocietyNPCCharacter* Resident = World->SpawnActor<AAocietyNPCCharacter>(
        AAocietyNPCCharacter::StaticClass(), FVector(1240.0f, 1180.0f, 110.0f),
        FRotator(0.0f, 135.0f, 0.0f), SpawnParameters);
    if (!Resident)
    {
        UE_LOG(LogTemp, Error, TEXT("[AocietyNPC] Failed to spawn npc_03"));
        return;
    }

    Resident->NpcId = TEXT("npc_03");
    Resident->DisplayName = TEXT("夏音");
    Resident->Tags.AddUnique(FName("npc_03"));
    Resident->WanderRadius = 360.0f;
    Resident->WanderSpeed = 92.0f;
    Resident->bEnableWander = true;
    Resident->GetMesh()->SetSkeletalMeshAsset(Mesh);
    Resident->IdleAnimation = Idle;
    Resident->WalkAnimation = Walk;
    UE_LOG(LogTemp, Display,
        TEXT("[AocietyNPC] Spawned Tripo npc_03 with imported idle/walk animations"));
}
}

AAocietyGameMode::AAocietyGameMode()
{
    DefaultPawnClass = AAocietyPlayerCharacter::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.1f;
}

void AAocietyGameMode::BeginPlay()
{
    Super::BeginPlay();

    bTwilightBay = UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("Aociety_TwilightBay");
    if (UWorld* World = GetWorld())
    {
        if (!World->GetAuthGameMode())
        {
            return;
        }
        AAocietyWorldBoundary* Boundary = nullptr;
        for (TActorIterator<AAocietyWorldBoundary> It(World); It; ++It)
        {
            Boundary = *It;
            break;
        }
        if (!Boundary)
        {
            Boundary = World->SpawnActor<AAocietyWorldBoundary>(
                AAocietyWorldBoundary::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
        }
        if (Boundary)
        {
            if (bTwilightBay)
            {
                // Include the descending trail and the entire pier below town elevation.
                Boundary->Configure(FVector2D(-4200.f, -5900.f), FVector2D(19700.f, 6100.f), -1800.f, 4000.f);
            }
            else
            {
                Boundary->Configure(FVector2D(-4200.0f, -3600.0f), FVector2D(4200.0f, 4200.0f));
            }
        }
    }

    // The bay has a dedicated sunset rig and local Niagara effects.
    if (!bTwilightBay)
    {
        InitializeWorldEnvironment();
    }
    else
    {
        SetActorTickInterval(0.f);
        InitializeBayLighting();
    }
#if !UE_BUILD_SHIPPING
    bBayWalkTest = bTwilightBay && GetWorld()->WorldType == EWorldType::Game
        && FParse::Param(FCommandLine::Get(), TEXT("AocietyBayWalkTest"));
    bBayTimeStudy = bTwilightBay && GetWorld()->WorldType == EWorldType::Game
        && (FParse::Param(FCommandLine::Get(), TEXT("BayTimeStudy"))
            || FParse::Param(FCommandLine::Get(), TEXT("BaySurfaceStudy")));
    if (bBayTimeStudy)
    {
        WorldDayLengthSeconds = 0.f;
        WorldClockMinutes = 5.5f * 60.f;
        UpdateBayLighting(0.f);
    }
    if (bBayWalkTest || bBayTimeStudy)
    {
        SetActorTickInterval(0.f);
        bCaptureBayFrames = FParse::Param(FCommandLine::Get(), TEXT("BayCapture"));
    }
#endif
    // Defer the streamed Tripo skeletal asset until the world has completed
    // BeginPlay. This lets the third resident receive its own BeginPlay and
    // animation initialization after the town is fully ready.
    TWeakObjectPtr<UWorld> ResidentWorld = GetWorld();
    GetWorldTimerManager().SetTimerForNextTick([ResidentWorld]()
    {
        EnsureTripoResident(ResidentWorld.Get());
        UWorld* W = ResidentWorld.Get();
        if (!W || !W->GetMapName().Contains(TEXT("TwilightBay"))) return;
        // Soft bounce on characters only. Keep the shoreline and window glass dark.
        for (TActorIterator<AActor> It(W); It; ++It)
        for (USkeletalMeshComponent* Skin : TInlineComponentArray<USkeletalMeshComponent*>(*It))
        {
            AActor* Owner = Skin->GetOwner();
            if (!Owner || !Skin->IsVisible() || !Skin->GetSkeletalMeshAsset()) continue;
            AActor* Body = Owner->IsA<ACharacter>() ? Owner : Owner->GetAttachParentActor();
            if (!Body || !Body->IsA<ACharacter>()) continue;
            Skin->SetLightingChannels(true,true,false);
            if (Body->ActorHasTag(TEXT("Bay_Bounce"))) continue;
            Body->Tags.AddUnique(TEXT("Bay_Bounce"));
            UPointLightComponent* Bounce = NewObject<UPointLightComponent>(Body);
            Bounce->SetupAttachment(Body->GetRootComponent());
            Bounce->SetRelativeLocation(FVector(84, -32, 138));
            Bounce->SetLightingChannels(false,true,false);
            Bounce->SetCastShadows(false);
            Bounce->SetAttenuationRadius(253.f);
            Bounce->SetSourceRadius(54.f);
            Bounce->SetLightColor(FLinearColor(.69f,.75f,1.f));
            Bounce->SetIntensity(1.15f);
            Bounce->SetVolumetricScatteringIntensity(0.f);
            Bounce->RegisterComponent();
        }
    });

    TArray<AActor*> DialogueTriggers;
    UGameplayStatics::GetAllActorsWithTag(
        this, FName("AocietyDialogueTrigger"), DialogueTriggers);

    for (AActor* Trigger : DialogueTriggers)
    {
        if (IsValid(Trigger))
        {
            Trigger->OnActorBeginOverlap.AddDynamic(
                this, &AAocietyGameMode::HandleDialogueTrigger);
            Trigger->OnActorEndOverlap.AddDynamic(
                this, &AAocietyGameMode::HandleDialogueTriggerEnd);
        }
    }

    if (UGameInstance* GameInstance = GetGameInstance())
    {
        if (UAocietyClientSubsystem* Client =
                GameInstance->GetSubsystem<UAocietyClientSubsystem>())
        {
            Client->OnNPCDialogue.AddDynamic(
                this, &AAocietyGameMode::HandleNPCDialogue);
        }
    }

    UE_LOG(LogTemp, Log, TEXT("[AocietyGameMode] Bound %d DeepSeek dialogue triggers"),
           DialogueTriggers.Num());

    if (bTwilightBay && !bBayTimeStudy && !bBayWalkTest)
        NextBaySong();
    if (!bBayTimeStudy && !bBayWalkTest && (!bTwilightBay || FParse::Param(FCommandLine::Get(), TEXT("BayAmbientAI"))))
    {
        GetWorldTimerManager().SetTimer(
            AmbientConversationTimer, this,
            &AAocietyGameMode::StartAmbientNPCConversation,
            32.0f, true, 14.0f);
    }
}

void AAocietyGameMode::NextBaySong()
{
    if (!bTwilightBay) return;
    constexpr int32 TrackCount = 10;
    for (int32 Attempt=0; Attempt<TrackCount; ++Attempt)
    {
        if (SongBag.IsEmpty())
        {
            for (int32 I=1; I<=TrackCount; ++I) SongBag.Add(I);
            for (int32 I=SongBag.Num()-1; I>0; --I) SongBag.Swap(I,FMath::RandRange(0,I));
            if (SongBag.Last()==Song) SongBag.Swap(0,SongBag.Num()-1);
        }
        const int32 Id=SongBag.Pop();
        const FString Path=FString::Printf(TEXT("/Game/Aociety/TwilightBay/Music/BayTrack%02d.BayTrack%02d"),Id,Id);
        USoundWave* Wave=LoadObject<USoundWave>(nullptr,*Path);
        if (!Wave) continue;
        if (BayAudio)
        {
            BayAudio->OnAudioFinished.RemoveDynamic(this,&AAocietyGameMode::SongFinished);
            BayAudio->Stop();
            BayAudio->SetSound(Wave);
        }
        else BayAudio=UGameplayStatics::CreateSound2D(this,Wave,.21f,1.f,0.f,nullptr,false,false);
        if (!BayAudio) return;
        Song=Id;
        bMusicPaused=false;
        BayAudio->OnAudioFinished.AddUniqueDynamic(this,&AAocietyGameMode::SongFinished);
        BayAudio->FadeIn(1.25f,1.f);
        UE_LOG(LogTemp,Display,TEXT("Bay playlist %s %.1fs"),*Wave->GetName(),Wave->Duration);
        return;
    }
}

void AAocietyGameMode::SongFinished()
{
    if (GetWorld() && !GetWorld()->bIsTearingDown && !bMusicPaused && BayAudio && !BayAudio->IsPlaying())
        NextBaySong();
}

void AAocietyGameMode::ToggleBayMusic()
{
    if (!BayAudio) { NextBaySong(); return; }
    bMusicPaused=!bMusicPaused;
    BayAudio->SetPaused(bMusicPaused);
}

FString AAocietyGameMode::BayStatus() const
{
    static const TCHAR* Names[]={TEXT("晴朗"),TEXT("海雾"),TEXT("松林飘雪")};
    const int32 Minutes=int32(WorldClockMinutes);
    return FString::Printf(TEXT("%02d:%02d    /    %s    /    %s %02d"),Minutes/60,Minutes%60,Names[WeatherIndex],
        bMusicPaused ? TEXT("已暂停") : TEXT("曲目"),Song);
}

void AAocietyGameMode::CycleBayTime()
{
    const float Times[]={360.f,540.f,720.f,960.f,1056.f,1125.f,1320.f,60.f};
    float Best=1441.f;
    for (float When : Times)
    {
        const float Gap=FMath::Fmod(When-WorldClockMinutes+1440.f,1440.f);
        if (Gap>2.f && Gap<Best) Best=Gap;
    }
    WorldClockMinutes=FMath::Fmod(WorldClockMinutes+Best,1440.f);
    UpdateBayLighting(0.f);
    UE_LOG(LogTemp,Display,TEXT("Bay time %s"),*BayStatus());
}

void AAocietyGameMode::CycleBayWeather()
{
    WeatherIndex=(WeatherIndex+1)%3;
    if (IsValid(WeatherParticles.Get()) && WeatherIndex==2) WeatherParticles->Activate(true);
    UE_LOG(LogTemp,Display,TEXT("Bay weather %s"),*BayStatus());
}

void AAocietyGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bTwilightBay)
    {
        if (!bBayTimeStudy) UpdateBayLighting(DeltaSeconds);
        UpdateBayWalk(DeltaSeconds);
        return;
    }
    UpdateWorldEnvironment(DeltaSeconds);
}

void AAocietyGameMode::InitializeBayLighting()
{
    float Hour = 17.48f;
    FParse::Value(FCommandLine::Get(), TEXT("AocietyStartHour="), Hour);
    WorldClockMinutes = FMath::Fmod(FMath::Max(Hour, 0.f), 24.f) * 60.f;
    WorldDayLengthSeconds = 1800.f;
    FParse::Value(FCommandLine::Get(), TEXT("BayDaySeconds="), WorldDayLengthSeconds);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* A = *It;
        // The modular front wall can spawn its own static door over the working hinge.
        if (A->GetClass()->GetName().StartsWith(TEXT("Wall_Door_Windows_8m")))
        {
            TInlineComponentArray<UStaticMeshComponent*> Parts(A);
            for (UStaticMeshComponent* Part : Parts)
            {
                if (Part->GetFName() != FName(TEXT("Door_01"))) continue;
                Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Part->SetVisibility(false,true);
                Part->SetHiddenInGame(true,true);
            }
        }
        if (A->ActorHasTag(TEXT("Bay_Hinge")))
        {
            BayDoors.Add(A);
            ClosedYaw.Add(A,A->GetActorRotation().Yaw);
        }
        if (A->ActorHasTag(TEXT("Bay_Snow")))
        {
            WeatherParticles=A->FindComponentByClass<UNiagaraComponent>();
            if (IsValid(WeatherParticles.Get())) WeatherParticles->DeactivateImmediate();
        }
        if (A->ActorHasTag(TEXT("Bay_Aurora")))
            if (auto* Mesh = A->FindComponentByClass<UStaticMeshComponent>())
                Aurora = Mesh->CreateDynamicMaterialInstance(0);
        if (A->ActorHasTag(TEXT("Bay_EnvSun"))) SunLight = Cast<ADirectionalLight>(A);
        else if (A->ActorHasTag(TEXT("Bay_EnvHaze"))) HeightFog = Cast<AExponentialHeightFog>(A);
        else if (A->ActorHasTag(TEXT("Bay_Moon"))) BayMoon = A;
        else if (A->ActorHasTag(TEXT("Bay_EnvFill")))
        {
            SkyLight = Cast<ASkyLight>(A);
            if (USkyLightComponent* Sky = A->FindComponentByClass<USkyLightComponent>())
            {
                Sky->SetRealTimeCapture(true);
            }
        }
        else if (A->ActorHasTag(TEXT("Bay_EnvTone"))) BayTone = A;
        else if (A->ActorHasTag(TEXT("Bay_DockGlow")) || A->ActorHasTag(TEXT("Bay_WalkGlow"))
            || A->ActorHasTag(TEXT("Bay_CabinGlow")) || A->ActorHasTag(TEXT("Bay_Prism")) || A->ActorHasTag(TEXT("Bay_Porch")) || A->ActorHasTag(TEXT("Bay_InnLight")))
        {
            if (UPointLightComponent* Light = A->FindComponentByClass<UPointLightComponent>())
            {
                NightLights.Add(Light);
                OriginalLightIntensities.Add(Light, Light->Intensity);
                if (A->ActorHasTag(TEXT("Bay_Prism")) && !BaySearchlight.IsValid())
                {
                    auto* Beam = NewObject<USpotLightComponent>(A, TEXT("HarbourSweep"));
                    Beam->SetMobility(EComponentMobility::Movable);
                    Beam->SetupAttachment(Light);
                    // The existing point light is 186 cm west of the optical axis.
                    Beam->SetRelativeLocation(FVector(186,0,12));
                    Beam->SetIntensityUnits(ELightUnits::Candelas);
                    Beam->SetIntensity(0.f);
                    Beam->SetLightColor(FLinearColor(1.f,.86f,.65f));
                    Beam->SetInnerConeAngle(1.6f);
                    Beam->SetOuterConeAngle(3.7f);
                    Beam->SetAttenuationRadius(21500.f);
                    Beam->SetSourceRadius(32.f);
                    Beam->SetCastShadows(false);
                    Beam->SetVisibility(false);
                    Beam->RegisterComponent();
                    BaySearchlight = Beam;
                }
            }
        }
        else if (A->ActorHasTag(TEXT("Bay_BeaconLens")) || A->ActorHasTag(TEXT("Bay_PierFlame")) || A->ActorHasTag(TEXT("Bay_Avenue")) || A->ActorHasTag(TEXT("Bay_InnGlass")))
        {
            if (UStaticMeshComponent* Mesh = A->FindComponentByClass<UStaticMeshComponent>())
            {
                const int32 Slot = A->ActorHasTag(TEXT("Bay_Avenue")) ? 2 : 0;
                if (UMaterialInstanceDynamic* Lens = Mesh->CreateDynamicMaterialInstance(Slot)) BayLenses.Add(Lens);
            }
        }
    }
    for (TActorIterator<ASkyAtmosphere> It(GetWorld()); It; ++It)
    {
        BayAtmosphere = It->FindComponentByClass<USkyAtmosphereComponent>();
        if (BayAtmosphere.IsValid()) break;
    }
    UpdateBayLighting(0.f);
    UE_LOG(LogTemp, Display, TEXT("TwilightBay hour=%.2f lights=%d lenses=%d sun=%d sky=%d"), Hour, NightLights.Num(), BayLenses.Num(), SunLight.IsValid(), SkyLight.IsValid());
}

void AAocietyGameMode::UpdateBayLighting(float DeltaSeconds)
{
    if (WorldDayLengthSeconds > 0.f)
        WorldClockMinutes = FMath::Fmod(WorldClockMinutes + DeltaSeconds * 1440.f / WorldDayLengthSeconds, 1440.f);
    CloudWeight=FMath::FInterpTo(CloudWeight,WeatherIndex==1 ? 1.f : 0.f,DeltaSeconds,1.f);
    SnowWeight=FMath::FInterpTo(SnowWeight,WeatherIndex==2 ? 1.f : 0.f,DeltaSeconds,.85f);
    if (IsValid(WeatherParticles.Get()) && WeatherParticles->IsActive())
    {
        WeatherParticles->SetVariableFloat(TEXT("User.Snow_SpawnRate"),195.f*SnowWeight);
        if (WeatherIndex!=2 && SnowWeight<.01f) WeatherParticles->Deactivate();
    }
    const float Phase = WorldClockMinutes * PI / 720.f;
    const float Elevation = -FMath::Cos(Phase) * 56.f;
    const float Azimuth = WorldClockMinutes * .25f - 75.f;
    const float Day = FMath::SmoothStep(-4.f, 6.f, Elevation);
    if (Aurora.IsValid())
        Aurora->SetScalarParameterValue(TEXT("Curtain"), 1.f - FMath::SmoothStep(-20.f, -5.f, Elevation));
    const float Noon = FMath::SmoothStep(3.f, 45.f, Elevation);
    const float Dusk = 1.f - FMath::SmoothStep(-1.f, 13.f, Elevation);
    if (USpotLightComponent* Beam = BaySearchlight.Get())
    {
        // Only the seaward sector of a full revolution is exposed.
        BeaconSeconds = Dusk > .01f ? FMath::Fmod(BeaconSeconds + DeltaSeconds, 30.f) : 0.f;
        const float T = BeaconSeconds - 2.f;
        const float Fade = FMath::SmoothStep(0.f,1.1f,T) * (1.f-FMath::SmoothStep(6.9f,8.f,T));
        const float Power = Dusk * Fade;
        if (Power > 0.f)
        {
            Beam->SetWorldRotation(FRotator(-6.5f,-64.f+12.f*T,0.f));
            Beam->SetVolumetricScatteringIntensity(1.6f+.85f*CloudWeight);
            Beam->SetIntensity(Power*(32000.f+60000.f*Day));
        }
        if (Beam->IsVisible() != (Power > 0.f)) Beam->SetVisibility(Power > 0.f);
    }
    // The afterglow extends below the horizon. Keep some violet in the shaded sky at night.
    const float Violet = 1.f - FMath::SmoothStep(1.f, 15.f, Elevation);
    const float Afterglow = 1.f - FMath::SmoothStep(2.f, 27.f, FMath::Abs(Elevation + 5.f));
    if (USkyAtmosphereComponent* Atmosphere = BayAtmosphere.Get())
    {
        const FLinearColor Night = FMath::Lerp(FLinearColor(.58f,.315f,1.28f), FLinearColor(1.05f,.41f,1.58f), Afterglow);
        Atmosphere->SetSkyLuminanceFactor(FMath::Lerp(FLinearColor::White, Night, Violet));
    }
    if (AExponentialHeightFog* Fog = HeightFog.Get())
    {
        if (auto* Haze = Fog->FindComponentByClass<UExponentialHeightFogComponent>())
        {
            const FLinearColor BlueHour = FMath::Lerp(FLinearColor(.121f,.087f,.243f), FLinearColor(.201f,.104f,.261f), Afterglow);
            Haze->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.12f,.145f,.22f),BlueHour,Violet));
            Haze->SetFogDensity(.013f - .002f * Violet + .066f*CloudWeight + .023f*SnowWeight);
        }
    }
    if (AActor* Sun = SunLight.Get())
    {
        Sun->SetActorRotation(FRotator(-Elevation, Azimuth, 0.f));
        if (auto* SunComponent = Sun->FindComponentByClass<UDirectionalLightComponent>())
        {
            SunComponent->SetIntensity(Day*(24.f+Noon*19.f)*(1.f-.62f*CloudWeight-.43f*SnowWeight) + 1.8f * Afterglow * (1.f-Day));
            SunComponent->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f,.56f,.79f), FLinearColor(1.f,.981f,.946f), Noon));
        }
    }
    if (AActor* MoonActor = BayMoon.Get())
    {
        MoonActor->SetActorRotation(FRotator(Elevation, Azimuth+180.f, 0.f));
        if (auto* MoonComponent = MoonActor->FindComponentByClass<UDirectionalLightComponent>())
        {
            MoonComponent->SetIntensity((1.f-Day)*(.52f+.19f*Afterglow));
            MoonComponent->SetLightColor(FLinearColor(.39f,.35f,1.f));
        }
    }
    if (AActor* Sky = SkyLight.Get())
    {
        if (auto* Ambient = Sky->FindComponentByClass<USkyLightComponent>())
        {
            Ambient->SetIntensity(3.78f + .88f*Noon + .24f*(1.f-Day));
            Ambient->SetLightColor(FMath::Lerp(FLinearColor::White, FLinearColor(.86f,.81f,1.f), Violet));
        }
    }
    if (APostProcessVolume* Volume = Cast<APostProcessVolume>(BayTone.Get()))
    {
        const float EV = -1.58f + 2.97f*Day + 1.33f*Noon - .37f*CloudWeight;
        Volume->Settings.bOverride_ColorGainMidtones = true;
        Volume->Settings.ColorGainMidtones = FVector4(1.f + .032f*Violet, 1.f - .043f*Violet, 1.f + .064f*Violet, 1.f);
        Volume->Settings.AutoExposureMinBrightness = EV;
        Volume->Settings.AutoExposureMaxBrightness = EV;
    }
    for (const auto& Weak : NightLights)
    {
        if (ULightComponent* Light = Weak.Get())
        {
            // The interior stays occupied during daylight. Match the outdoor exposure
            // without turning the glass or exterior sconces into light sources.
            const bool Pendant = Light->GetOwner() && Light->GetOwner()->ActorHasTag(TEXT("Bay_Pendant"));
            const float Gain = Pendant ? .29f + Day * (.92f + 3.6f * Noon) : Dusk * (.29f+.71f*Day);
            Light->SetIntensity(OriginalLightIntensities.FindRef(Weak) * Gain);
        }
    }
    for (const auto& Weak : BayLenses)
        if (UMaterialInstanceDynamic* Lens = Weak.Get()) Lens->SetScalarParameterValue(TEXT("Burn"), Dusk*(.18f+.82f*Day));
}

void AAocietyGameMode::UpdateBayWalk(float DeltaSeconds)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player) return;
    const FVector P = Player->GetActorLocation();
    bool UseDoor = PC->WasInputKeyJustPressed(EKeys::F);
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(), TEXT("BayReviewControls")))
    {
        const float OldTime=BayWalkTime;
        BayWalkTime+=DeltaSeconds;
        auto Cross=[&](float T){return OldTime<T && BayWalkTime>=T;};
        if (Cross(3.f)) CycleBayTime();
        if (Cross(4.f)) CycleBayWeather();
        if (Cross(5.f)) NextBaySong();
        if (Cross(6.f)) ToggleBayMusic();
        if (Cross(7.f)) ToggleBayMusic();
        if (Cross(8.f)) CycleBayWeather();
        if (Cross(9.f)) CycleBayTime();
        if (Cross(10.f)) CycleBayTime();
        if (Cross(11.f)) CycleBayWeather();
        int32 N=0;
        for (const auto& Hinge : BayDoors)
        {
            if (!Hinge.IsValid() || Hinge->GetActorLocation().X>4000.) continue;
            const float Start=12.f+N++*5.f;
            const FRotator Basis(0,ClosedYaw.FindRef(Hinge),0);
            const FVector In=-Basis.RotateVector(FVector::RightVector);
            const FVector Threshold=Hinge->GetActorLocation()+Basis.Vector()*49.f;
            const double Depth=FVector::DotProduct(P-Threshold,In);
            if (Cross(Start))
            {
                Player->SetActorLocation(Threshold-In*450+FVector(0,0,98),false,nullptr,ETeleportType::TeleportPhysics);
                PC->SetControlRotation(In.Rotation());
            }
            if (BayWalkTime>Start+.65f && BayWalkTime<Start+4.4f)
            {
                if (Depth<-132. || (BayWalkTime>Start+2.85f && Depth<105.)) Player->AddMovementInput(In,1.f,true);
                if (Cross(Start+2.3f))
                {
                    UseDoor=true;
                    UE_LOG(LogTemp,Display,TEXT("Testing door %d from %.0f"),N,Depth);
                }
            }
            if (Cross(Start+4.6f))
            {
                UE_LOG(LogTemp,Display,TEXT("Lodge %d depth=%.0f at %s"),N,Depth,*P.ToString());
                if (Depth<0)
                {
                    FHitResult Hit;
                    FCollisionQueryParams Params;
                    Params.AddIgnoredActor(Player);
                    if(GetWorld()->SweepSingleByChannel(Hit,P,P+In*65,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(23,81),Params))
                        UE_LOG(LogTemp,Display,TEXT("Blocked door %.1f by %s %s"),Hinge->GetActorRotation().Yaw,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()));
                }
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Lodge%d.png"),N),false,false);
            }
        }
        if (Cross(43.f)) FPlatformMisc::RequestExit(false);
    }
#endif
    if (PC->bShowMouseCursor) return;
    if (PC->WasInputKeyJustPressed(EKeys::T)) CycleBayTime();
    if (PC->WasInputKeyJustPressed(EKeys::Y)) CycleBayWeather();
    if (PC->WasInputKeyJustPressed(EKeys::M)) ToggleBayMusic();
    if (PC->WasInputKeyJustPressed(EKeys::N)) NextBaySong();
    bool ToggleSpeed = PC->WasInputKeyJustPressed(EKeys::G);

#if !UE_BUILD_SHIPPING
    static const bool bCheckEntry = FParse::Param(FCommandLine::Get(), TEXT("BayCheckEntry"));
    if (bCheckEntry && !bBayTimeStudy)
    {
        const float Prev = BayWalkTime;
        BayWalkTime += DeltaSeconds;
        for (int32 N = 0; N < 2; ++N)
        {
            const float Start = 2.f + N*6.f;
            auto At = [&](float T){ return Prev < Start+T && BayWalkTime >= Start+T; };
            const FVector Entry = N == 0 ? FVector(11736,2130,-862) : FVector(13494,-373,-886);
            const FVector Dir(0,N == 0 ? 1 : -1,0);
            if (At(0)) Player->SetActorLocation(Entry-Dir*139+FVector(0,0,88),false,nullptr,ETeleportType::TeleportPhysics);
            if (At(.7f)) UseDoor = true;
            if (BayWalkTime > Start+1.7f && BayWalkTime < Start+3.f && FVector::DotProduct(P-Entry,Dir)<84.)
                Player->AddMovementInput(Dir);
            if (At(3.5f)) UE_LOG(LogTemp,Display,TEXT("Entry %d inside=%.1f location=%s"),N,FVector::DotProduct(P-Entry,Dir),*P.ToString());
        }
        if (Prev<12.f && BayWalkTime>=12.f)
        {
            Player->SetActorLocation(FVector(13400.,890.,-800.),false,nullptr,ETeleportType::TeleportPhysics);
            ToggleSpeed=true;
        }
        if (BayWalkTime>12.f) Player->AddMovementInput(FVector(.961,-.276,0));
        if (Prev<12.9f && BayWalkTime>=12.9f)
            UE_LOG(LogTemp,Display,TEXT("Bay sprint speed=%.1f"),Player->GetVelocity().Size2D());
        if (BayWalkTime>13.f) FPlatformMisc::RequestExit(false);
    }
#endif
    if (ToggleSpeed)
    {
        bBayRunning = !bBayRunning;
        UE_LOG(LogTemp,Display,TEXT("Bay running=%d"),bBayRunning);
        if (auto* C = Cast<ACharacter>(Player))
            C->GetCharacterMovement()->MaxWalkSpeed = bBayRunning ? 755.f : 420.f;
    }
    for (auto& Entry : BayDoors)
    {
        AActor* Door = Entry.Get();
        if (!Door) continue;
        const float Facing = ClosedYaw.FindRef(Entry);
        const FVector Local = FRotator(0,Facing,0).UnrotateVector(P-Door->GetActorLocation());
        const bool Near = FMath::Abs(Local.Z)<130 && FMath::Abs(Local.Y)<169 && FMath::Abs(Local.X-52)<92;
        const FName OpenTag(TEXT("Bay_Open"));
        bool Open = Door->ActorHasTag(OpenTag);
        if (Near && UseDoor)
        {
            if (!Open) { Door->Tags.AddUnique(OpenTag); Open=true; }
            else if (FMath::Abs(Local.Y)>55) { Door->Tags.Remove(OpenTag); Open=false; }
        }
        const FRotator Target(0,Facing+(Open ? (Door->GetActorLocation().X<4000. ? -101.f : 101.f) : 0.f),0);
        if (!Door->GetActorRotation().Equals(Target,.01f))
            Door->SetActorRotation(FMath::RInterpConstantTo(Door->GetActorRotation(),Target,DeltaSeconds,126.f));
    }
    if (P.Z < -1070.0)
    {
        Player->TeleportTo(FVector(11900., 980., -735.), FRotator::ZeroRotator);
    }
#if !UE_BUILD_SHIPPING
    if (bBayTimeStudy)
    {
        if (BayWalkTime == 0.f)
        {
            ACameraActor* View = GetWorld()->SpawnActor<ACameraActor>(FVector(13280,938,-706), FRotator(5,-5,0));
            if (!View)
            {
                FPlatformMisc::RequestExit(false);
                return;
            }
            View->GetCameraComponent()->SetFieldOfView(72.f);
            PC->bAutoManageActiveCameraTarget = false;
            PC->SetViewTarget(View);
        }
        BayWalkTime += DeltaSeconds;
        if (BayWalkTime < 4.f) return;
        // Repeatable material checks. Give temporal reflections and the sky capture time to settle after each cut.
        static const bool bInspectSurfaces = FParse::Param(FCommandLine::Get(), TEXT("BaySurfaceStudy"));
        if (bInspectSurfaces)
        {
            struct FSurfaceShot
            {
                const TCHAR* Name;
                FVector Location;
                float Pitch, Yaw, Fov, Hour;
            };
            static const FSurfaceShot Shots[] =
            {
                {TEXT("NorthRoom"), {11732,2180,-721}, -18, 52, 86, 20.f},
                {TEXT("SouthRoom"), {13487,-421,-746}, -18, -127, 85, 14.f},
                {TEXT("Aurora"), {16150,100,-736}, 14, -84, 86, 22.f},
                {TEXT("Ramp"), {1330,-840,83}, 4, 0, 87, 11.f},
                {TEXT("Porch"), {11850,1480,-711}, -4, 94, 83, 13.f},
                {TEXT("BackPier"), {17540,-285,-741}, 3, 164, 73, 18.9f},
                {TEXT("DuskBay"), {13280,938,-706}, 6, -5, 72, 18.45f},
                {TEXT("Pines"), {8070,852,-435}, 7, 170, 74, 21.5f},
                {TEXT("Keep"), {17300,-230,-731}, 24, -19, 72, 11.f},
                {TEXT("Joinery"), {16930,75,-766}, -11, 144, 70, 10.f},
                {TEXT("BayHome"), {12840,1010,-726}, 6, 126, 73, 16.8f},
                {TEXT("Village"), {1760,1690,125}, -6, -172, 75, 10.f},
                {TEXT("OldTown"), {-100,1120,205}, -3, 164, 80, 10.f},
                {TEXT("Paving"),  {10500,761,-683}, -30,   8, 68,  9.0f},
                {TEXT("Trail"),   { 8200,930,-416},  -8,  -2, 74,  9.0f},
                {TEXT("Grasses"), { 7390,1290,-414},-15,  32, 63, 10.0f},
                {TEXT("Canopy"),  { 5450,1750,-114}, 25, -36, 68, 10.0f},
                {TEXT("Verge"),   { 4220,1720, -56}, -8, -28, 62, 15.0f},
                {TEXT("Wood"),    {14500, 610,-763},-34,  -2, 72, 10.0f},
                {TEXT("Deck"),    {13280, 938,-706}, -8,  -5, 72, 12.0f},
                {TEXT("Ocean"),   {15500, 604,-673}, -6,  18, 51, 12.0f},
                {TEXT("Surf"),    {16390,2150,-960}, -3, -38, 75, 14.0f},
                {TEXT("SeaLight"),{16510,1460,-843}, -8,  -5, 68, 16.8f},
                {TEXT("Sunset"),  {13280, 938,-706},  5,  -5, 72, 17.6f},
                {TEXT("Pier"),    {14050, 668,-798},-12, -10, 76, 17.3f},
                {TEXT("Avenue"),  { 7340,1160,-342}, -4, -11, 69, 17.4f},
                {TEXT("Meadow"),  { 9640, 602,-630}, -8, -23, 64, 16.4f},
                {TEXT("Bay"),     {10300, 732,-616}, -6,  -4, 66, 17.5f}
            };
            constexpr int32 SettleFrames = 38;
            static const int32 FrameCount = []()
            {
                int32 Frames = 1;
                FParse::Value(FCommandLine::Get(), TEXT("BaySurfaceFrames="), Frames);
                return FMath::Clamp(Frames, 1, 240);
            }();
            const int32 Index = BayFrameNumber / (SettleFrames + FrameCount);
            const int32 LocalFrame = BayFrameNumber % (SettleFrames + FrameCount);
            ACameraActor* Camera = Cast<ACameraActor>(PC->GetViewTarget());
            if (!Camera || Index >= UE_ARRAY_COUNT(Shots))
            {
                if (!FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
                return;
            }
            const FSurfaceShot& Shot = Shots[Index];
            if (LocalFrame == 0)
            {
                WorldClockMinutes = Shot.Hour * 60.f;
                UpdateBayLighting(0.f);
                Camera->SetActorLocationAndRotation(Shot.Location, FRotator(Shot.Pitch, Shot.Yaw, 0.f));
                Camera->GetCameraComponent()->SetFieldOfView(Shot.Fov);
            }
            if (LocalFrame >= SettleFrames)
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return;
                // Avoid blocking the game thread on PNG compression for each frame of a sequence.
                const FString File = FrameCount == 1
                    ? FString(Shot.Name) + TEXT(".png")
                    : FString::Printf(TEXT("%s_%04d.bmp"), Shot.Name, LocalFrame - SettleFrames);
                FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BaySurfaces"), File), false, false);
            }
            ++BayFrameNumber;
            return;
        }
        if (BayFrameNumber >= 432)
        {
            if (!FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
            return;
        }
        // Advance slowly close to the horizon to retain cloud and exposure transitions.
        const float Hours[] = {5.5f,6.7f,12.f,16.7f,18.4f,21.f};
        const int32 Frames[] = {0,72,168,264,370,431};
        int32 Index = 0;
        while (Index < 4 && BayFrameNumber > Frames[Index+1]) ++Index;
        const float Alpha = float(BayFrameNumber - Frames[Index]) / (Frames[Index+1] - Frames[Index]);
        WorldClockMinutes = FMath::Lerp(Hours[Index], Hours[Index+1], Alpha) * 60.f;
        UpdateBayLighting(0.f);
        const FString File = FString::Printf(TEXT("Bay_%05d.png"), BayFrameNumber++);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BayStudy"), File), false, false);
        return;
    }
    if (!bBayWalkTest) return;
    BayWalkTime += DeltaSeconds;
    if (BayWalkTime < 5.f) return;
    const double X = P.X + 165.;
    const double Y = X < 12600. ? 1610. + 410.*FMath::Sin((X-2000.)/1580.) - .062*(X-2000.)
        : 1124. - .28755*(X-12600.);
    const FVector Forward = FVector(X-P.X, Y-P.Y, 0.).GetSafeNormal();
    if (P.X < 17500.)
    {
        Player->AddMovementInput(Forward, 1.f, true);
        const double Horizon = FMath::SmoothStep(7000., 13500., P.X);
        const FRotator View(-6. + Horizon * 9., Forward.Rotation().Yaw + 6. * Horizon, 0.);
        PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), View, DeltaSeconds, 3.f));
    }
    const double Stations[] = {2100., 4800., 8710., 13400., 17450.};
    if (BayWalkFrame < 5 && P.X >= Stations[BayWalkFrame])
    {
        ++BayWalkFrame;
        const FString Name = FString::Printf(TEXT("BayWalk%d.png"), BayWalkFrame);
        if (!bCaptureBayFrames)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), Name), false, false);
        }
        UE_LOG(LogTemp, Display, TEXT("BayWalk station %d at %s time %.1f"), BayWalkFrame, *P.ToString(), BayWalkTime);
    }
    if (bCaptureBayFrames && BayWalkFrame < 5 && BayFrameNumber < 1500)
    {
        const FString File = FString::Printf(TEXT("Bay_%05d.png"), BayFrameNumber++);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TwilightFrames"), File), false, false);
    }
    if ((BayWalkFrame == 5 && !FScreenshotRequest::IsScreenshotRequested()) || BayWalkTime > 70.f)
    {
        UE_LOG(LogTemp, Display, TEXT("BayWalk finished with %d stations at %s"), BayWalkFrame, *P.ToString());
        FPlatformMisc::RequestExit(false);
    }
#endif
}

void AAocietyGameMode::InitializeWorldEnvironment()
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    float RequestedStartHour = 0.0f;
    if (FParse::Value(
            FCommandLine::Get(), TEXT("AocietyStartHour="), RequestedStartHour))
    {
        WorldClockMinutes = FMath::Fmod(
            FMath::Max(0.0f, RequestedStartHour), 24.0f) * 60.0f;
    }
    FParse::Value(FCommandLine::Get(), TEXT("AocietyWeatherState="), WeatherState);
    WeatherState = FMath::Clamp(WeatherState, 0, 2);

    TArray<AActor*> Directionals;
    UGameplayStatics::GetAllActorsOfClass(World, ADirectionalLight::StaticClass(), Directionals);
    ADirectionalLight* FallbackSun = nullptr;
    for (AActor* Actor : Directionals)
    {
        if (ADirectionalLight* Candidate = Cast<ADirectionalLight>(Actor))
        {
            if (!FallbackSun)
            {
                FallbackSun = Candidate;
            }
            if (const UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(
                    Candidate->GetLightComponent()); Component && Component->bAtmosphereSunLight)
            {
                SunLight = Candidate;
            }
        }
    }
    if (!SunLight.IsValid())
    {
        SunLight = FallbackSun;
    }
    for (AActor* Actor : Directionals)
    {
        if (ADirectionalLight* Candidate = Cast<ADirectionalLight>(Actor))
        {
            if (Candidate == SunLight.Get())
            {
                Candidate->GetLightComponent()->SetMobility(EComponentMobility::Movable);
            }
            else
            {
                Candidate->GetLightComponent()->SetVisibility(false);
            }
        }
    }

    TArray<AActor*> Skies;
    UGameplayStatics::GetAllActorsOfClass(World, ASkyLight::StaticClass(), Skies);
    if (Skies.Num() > 0)
    {
        SkyLight = Cast<ASkyLight>(Skies[0]);
        if (SkyLight.IsValid())
        {
            SkyLight->GetLightComponent()->SetMobility(EComponentMobility::Movable);
        }
    }

    TArray<AActor*> Fogs;
    UGameplayStatics::GetAllActorsOfClass(World, AExponentialHeightFog::StaticClass(), Fogs);
    if (Fogs.Num() > 0)
    {
        HeightFog = Cast<AExponentialHeightFog>(Fogs[0]);
    }

    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TArray<ULightComponent*> Components;
        It->GetComponents<ULightComponent>(Components);
        for (ULightComponent* Component : Components)
        {
            if (!Component || !Component->IsA<UPointLightComponent>() && !Component->IsA<USpotLightComponent>())
            {
                continue;
            }
            NightLights.Add(Component);
            OriginalLightIntensities.Add(Component, Component->Intensity);
        }
    }
    {
        // Cabin interiors already receive light from their authored emissive
        // materials.  Do not put large point lights inside them: at night that
        // turns every room into a blown-out white box.  These are deliberately
        // small, exterior-only porch pools.
        const FVector PorchLightLocations[] = {
            FVector(-1220.0f, -520.0f, 260.0f),
            FVector(520.0f, -480.0f, 250.0f),
            FVector(-980.0f, 820.0f, 250.0f),
            FVector(900.0f, 860.0f, 250.0f)};
        for (const FVector& Location : PorchLightLocations)
        {
            if (APointLight* Actor = World->SpawnActor<APointLight>(
                    APointLight::StaticClass(), Location, FRotator::ZeroRotator))
            {
                UPointLightComponent* Component = Cast<UPointLightComponent>(
                    Actor->GetLightComponent());
                if (!Component)
                {
                    continue;
                }
                Component->SetMobility(EComponentMobility::Movable);
                Component->SetIntensity(700.0f);
                Component->SetAttenuationRadius(420.0f);
                Component->SetLightColor(FLinearColor(1.0f, 0.59f, 0.30f));
                Component->SetCastShadows(true);
                NightLights.Add(Component);
                OriginalLightIntensities.Add(Component, Component->Intensity);
            }
        }

        // A separate road-light layer keeps the paths readable without
        // bleaching the cabins.  Keep it independent from porch lights so a
        // future house-art pass can never make the street lights disappear.
        const FVector RoadLightLocations[] = {
            FVector(-1500.0f, -1050.0f, 310.0f),
            FVector(-600.0f, -980.0f, 310.0f),
            FVector(260.0f, -730.0f, 310.0f),
            FVector(1120.0f, -360.0f, 310.0f),
            FVector(-1360.0f, 260.0f, 310.0f),
            FVector(-300.0f, 410.0f, 310.0f),
            FVector(620.0f, 520.0f, 310.0f),
            FVector(1480.0f, 820.0f, 310.0f)};
        for (const FVector& Location : RoadLightLocations)
        {
            if (APointLight* Actor = World->SpawnActor<APointLight>(
                    APointLight::StaticClass(), Location, FRotator::ZeroRotator))
            {
                UPointLightComponent* Component = Cast<UPointLightComponent>(
                    Actor->GetLightComponent());
                if (!Component)
                {
                    continue;
                }
                Component->SetMobility(EComponentMobility::Movable);
                Component->SetIntensity(2100.0f);
                Component->SetAttenuationRadius(620.0f);
                Component->SetSourceRadius(12.0f);
                Component->SetSoftSourceRadius(48.0f);
                Component->SetLightColor(FLinearColor(1.0f, 0.72f, 0.43f));
                Component->SetCastShadows(true);
                NightLights.Add(Component);
                OriginalLightIntensities.Add(Component, Component->Intensity);
            }
        }
    }

    if (UNiagaraSystem* RainSystem = LoadObject<UNiagaraSystem>(
            nullptr, TEXT("/DynamicSkySystem/Niagara/Rain/NS_Rain.NS_Rain")))
    {
        WeatherParticles = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
            World, RainSystem, FVector::ZeroVector, FRotator::ZeroRotator,
            FVector::OneVector, false, false, ENCPoolMethod::None, true);
        if (WeatherParticles)
        {
            WeatherParticles->SetVisibility(false, true);
            WeatherParticles->SetComponentTickEnabled(false);
            WeatherParticles->SetAutoActivate(false);
        }
    }

    bWorldEnvironmentInitialized = true;
    UE_LOG(LogTemp, Display, TEXT("[AocietyEnvironment] initialized sun=%s skylight=%s fog=%s night_lights=%d"),
        *GetNameSafe(SunLight.Get()), *GetNameSafe(SkyLight.Get()), *GetNameSafe(HeightFog.Get()), NightLights.Num());
}

void AAocietyGameMode::UpdateWorldEnvironment(float DeltaSeconds)
{
    if (!bWorldEnvironmentInitialized)
    {
        return;
    }

    WorldClockMinutes = FMath::Fmod(
        WorldClockMinutes + DeltaSeconds * (1440.0f / WorldDayLengthSeconds), 1440.0f);
    if (WorldClockMinutes < 0.0f)
    {
        WorldClockMinutes += 1440.0f;
    }
    WeatherElapsedSeconds += DeltaSeconds;
    if (WeatherElapsedSeconds > 75.0f)
    {
        WeatherElapsedSeconds = 0.0f;
        WeatherState = (WeatherState + 1) % 3; // clear -> overcast -> rain
        UE_LOG(LogTemp, Display, TEXT("[AocietyEnvironment] weather=%s"),
            WeatherState == 0 ? TEXT("clear") : WeatherState == 1 ? TEXT("overcast") : TEXT("rain"));
    }

    const float WeatherLightScale = WeatherState == 0
        ? 1.0f : WeatherState == 1 ? 0.78f : 0.62f;
    const float SunAngle = (WorldClockMinutes / 1440.0f) * 360.0f - 90.0f;
    const float SolarElevation = FMath::Sin(FMath::DegreesToRadians(SunAngle));
    const bool bNight = SolarElevation < -0.08f;
    const float DayBlend = FMath::Clamp((SolarElevation + 0.12f) / 0.45f, 0.0f, 1.0f);

    if (SunLight.IsValid())
    {
        // UE directional lights point along local -X; a negative pitch puts the
        // morning/noon sun toward the authored ground instead of above the sky.
        const float LightingAngle = bNight ? SunAngle + 180.0f : SunAngle;
        SunLight->SetActorRotation(FRotator(-LightingAngle, -35.0f, 0.0f));
        if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(
                SunLight->GetLightComponent()))
        {
            Light->SetIntensity(
                FMath::Lerp(1.0f, 4.2f, DayBlend) * WeatherLightScale);
            const FLinearColor DayColor = WeatherState == 0
                ? FLinearColor(1.0f, 0.88f, 0.68f)
                : FLinearColor(0.72f, 0.76f, 0.82f);
            Light->SetLightColor(FLinearColor::LerpUsingHSV(
                FLinearColor(0.18f, 0.24f, 0.42f), DayColor, DayBlend));
        }
    }
    if (SkyLight.IsValid())
    {
        USkyLightComponent* Light = SkyLight->GetLightComponent();
        Light->SetIntensity(
            FMath::Lerp(1.25f, 1.12f, DayBlend) * FMath::Lerp(0.9f, 1.0f, WeatherLightScale));
        Light->SetLightColor(WeatherState == 0
            ? FLinearColor::White
            : FLinearColor(0.62f, 0.68f, 0.76f));
        if (FMath::IsNearlyEqual(FMath::Fmod(WorldClockMinutes, 30.0f), 0.0f, 0.2f))
        {
            Light->RecaptureSky();
        }
    }

    if (HeightFog.IsValid())
    {
        UExponentialHeightFogComponent* Fog = HeightFog->GetComponent();
        const float WeatherFog = WeatherState == 0 ? 0.0008f : WeatherState == 1 ? 0.0022f : 0.0045f;
        Fog->FogDensity = FMath::Lerp(WeatherFog, WeatherFog * 1.35f, bNight ? 1.0f : 0.0f);
        Fog->FogHeightFalloff = 0.18f;
        const FLinearColor FogColor = bNight
            ? FLinearColor(0.012f, 0.008f, 0.026f)
            : FLinearColor(0.72f, 0.82f, 1.0f);
        Fog->SetFogInscatteringColor(FogColor);
        Fog->SetDirectionalInscatteringColor(FogColor);
    }

    // The authored DynamicSkySystem sphere is used only after dusk.  During
    // the day SkyAtmosphere remains authoritative; at night the sphere gives
    // us its proper Milky Way texture instead of a procedural blue horizon.
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("AocietyNightSky")))
        {
            continue;
        }
        TArray<UStaticMeshComponent*> SkyMeshes;
        It->GetComponents<UStaticMeshComponent>(SkyMeshes);
        for (UStaticMeshComponent* SkyMesh : SkyMeshes)
        {
            if (SkyMesh)
            {
                SkyMesh->SetVisibility(bNight, true);
            }
        }
    }
    const bool bRain = WeatherState == 2;
    if (WeatherParticles)
    {
        if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            WeatherParticles->SetWorldLocation(
                Player->GetActorLocation() + FVector(0.0f, 0.0f, 1200.0f));
        }
        if (bRain && !WeatherParticles->IsActive())
        {
            WeatherParticles->Activate(true);
        }
        else if (!bRain && WeatherParticles->IsActive())
        {
            WeatherParticles->DeactivateImmediate();
        }
        WeatherParticles->SetVisibility(bRain, true);
        WeatherParticles->SetComponentTickEnabled(bRain);
    }
    for (const TWeakObjectPtr<ULightComponent>& WeakLight : NightLights)
    {
        if (ULightComponent* Light = WeakLight.Get())
        {
            const float* Original = OriginalLightIntensities.Find(WeakLight);
            Light->SetVisibility(bNight);
            if (Original)
            {
                Light->SetIntensity(bNight ? *Original * 1.10f : 0.0f);
            }
        }
    }
}

void AAocietyGameMode::HandleDialogueTrigger(AActor* TriggerActor, AActor* OtherActor)
{
    AAocietyPlayerCharacter* Player = Cast<AAocietyPlayerCharacter>(OtherActor);
    if (!IsValid(TriggerActor) || !IsValid(Player))
    {
        return;
    }

    FString NpcId;
    for (const FName& Tag : TriggerActor->Tags)
    {
        const FString TagText = Tag.ToString();
        if (TagText.StartsWith(TEXT("npc_")))
        {
            NpcId = TagText;
            break;
        }
    }
    if (NpcId.IsEmpty())
    {
        return;
    }

    TArray<AActor*> MatchingNPCs;
    UGameplayStatics::GetAllActorsWithTag(this, FName(*NpcId), MatchingNPCs);
    for (AActor* Actor : MatchingNPCs)
    {
        if (AAocietyNPCCharacter* NPC = Cast<AAocietyNPCCharacter>(Actor))
        {
            Player->SetNearbyNPC(NPC);
            return;
        }
    }
}

void AAocietyGameMode::HandleDialogueTriggerEnd(
    AActor* TriggerActor, AActor* OtherActor)
{
    AAocietyPlayerCharacter* Player = Cast<AAocietyPlayerCharacter>(OtherActor);
    if (!IsValid(TriggerActor) || !IsValid(Player))
    {
        return;
    }

    for (const FName& Tag : TriggerActor->Tags)
    {
        const FString TagText = Tag.ToString();
        if (!TagText.StartsWith(TEXT("npc_")))
        {
            continue;
        }
        TArray<AActor*> MatchingNPCs;
        UGameplayStatics::GetAllActorsWithTag(this, Tag, MatchingNPCs);
        for (AActor* Actor : MatchingNPCs)
        {
            if (AAocietyNPCCharacter* NPC = Cast<AAocietyNPCCharacter>(Actor))
            {
                Player->ClearNearbyNPC(NPC);
            }
        }
    }
}

void AAocietyGameMode::HandleNPCDialogue(FAocietyNPCDialogue Dialogue)
{
    AAocietyNPCCharacter* Speaker = FindResidentNPC(this, Dialogue.NpcId);
    const FString SpeakerName = Speaker
        ? Speaker->DisplayName
        : GetResidentDisplayName(this, Dialogue.NpcId);
    const FString Attribution = Dialogue.Model.IsEmpty()
        ? Dialogue.Source
        : FString::Printf(TEXT("%s / %s"), *Dialogue.Source, *Dialogue.Model);

    UE_LOG(LogTemp, Log, TEXT("[Aociety][NPC] %s: %s (%s)"),
           *Dialogue.NpcId, *Dialogue.Message, *Attribution);

    if (!Speaker)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[Aociety][NPC] No world actor found for %s"),
            *Dialogue.NpcId);
        return;
    }

    const bool bAmbient = Dialogue.Mode.Equals(
        TEXT("ambient"), ESearchCase::IgnoreCase) &&
        !Dialogue.CounterpartId.IsEmpty();
    AAocietyNPCCharacter* Listener = bAmbient
        ? FindResidentNPC(this, Dialogue.CounterpartId)
        : nullptr;
    const FString ListenerName = bAmbient
        ? GetResidentDisplayName(this, Dialogue.CounterpartId)
        : FString();
    const FString VisibleLine = bAmbient
        ? FString::Printf(TEXT("对 %s：%s"),
            *ListenerName, *Dialogue.Message)
        : Dialogue.Message;

    Speaker->ShowDialogue(
        VisibleLine,
        Dialogue.Source.IsEmpty() ? TEXT("error") : Dialogue.Source,
        Dialogue.Model.IsEmpty() ? TEXT("unavailable") : Dialogue.Model,
        12.0f);

    if (Listener)
    {
        Speaker->FocusOnActor(Listener, 12.0f);
        Listener->FocusOnActor(Speaker, 12.0f);
        Listener->ShowListening(SpeakerName, 12.0f);
    }
}

void AAocietyGameMode::StartAmbientNPCConversation()
{
    UGameInstance* GameInstance = GetGameInstance();
    UAocietyClientSubsystem* Client = GameInstance
        ? GameInstance->GetSubsystem<UAocietyClientSubsystem>()
        : nullptr;
    if (!Client)
    {
        return;
    }

    static const FString ResidentIds[] = {
        TEXT("npc_01"), TEXT("npc_02"), TEXT("npc_03"),
        TEXT("npc_04"), TEXT("npc_05"), TEXT("npc_06")};
    constexpr int32 ResidentCount = UE_ARRAY_COUNT(ResidentIds);
    const int32 SpeakerIndex = AmbientConversationIndex % ResidentCount;
    const int32 ListenerIndex = (SpeakerIndex + 1) % ResidentCount;
    AmbientConversationIndex = (AmbientConversationIndex + 1) % ResidentCount;
    const FString& SpeakerId = ResidentIds[SpeakerIndex];
    AAocietyNPCCharacter* Speaker = FindResidentNPC(this, SpeakerId);
    AAocietyNPCCharacter* Listener = nullptr;
    if (bTwilightBay)
    {
        // Never stop a resident to speak to somebody across the bay or behind a wall.
        if (!Speaker) return;
        double Nearest = FMath::Square(350.);
        for (TActorIterator<AAocietyNPCCharacter> It(GetWorld()); It; ++It)
        {
            AAocietyNPCCharacter* Other = *It;
            if (Other == Speaker) continue;
            const double DistSq = FVector::DistSquared(Other->GetActorLocation(), Speaker->GetActorLocation());
            if (DistSq >= Nearest) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(BayConversation), false, Speaker);
            Query.AddIgnoredActor(Other);
            if (!GetWorld()->LineTraceTestByChannel(Speaker->GetPawnViewLocation(), Other->GetPawnViewLocation(), ECC_Visibility, Query))
            {
                Nearest = DistSq;
                Listener = Other;
            }
        }
        if (!Listener) return;
    }
    else
    {
        Listener = FindResidentNPC(this, ResidentIds[ListenerIndex]);
    }
    const FString& ListenerId = Listener ? Listener->NpcId : ResidentIds[ListenerIndex];
    const FString ListenerName = GetResidentDisplayName(this, ListenerId);
    if (Speaker)
    {
        Speaker->ShowThinking();
    }
    if (Listener)
    {
        Listener->ShowListening(
            Speaker ? Speaker->DisplayName : GetResidentDisplayName(this, SpeakerId),
            12.0f);
    }
    if (Speaker && Listener)
    {
        Speaker->FocusOnActor(Listener, 12.0f);
        Listener->FocusOnActor(Speaker, 12.0f);
    }

    Client->RequestNPCDialogue(
        SpeakerId,
        FString::Printf(
            TEXT("你正在森林小镇里散步，并遇到了居民 %s。请结合当前环境和你自己的性格，对对方自然说一句简短的话，不要提到你是AI。"),
            *ListenerName),
        TEXT("forest_town"),
        TEXT("ambient_resident_chat"));
}
