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
        InitializeBayLighting();
    }
#if !UE_BUILD_SHIPPING
    bBayWalkTest = bTwilightBay && GetWorld()->WorldType == EWorldType::Game
        && FParse::Param(FCommandLine::Get(), TEXT("AocietyBayWalkTest"));
    bBayTimeStudy = bTwilightBay && GetWorld()->WorldType == EWorldType::Game
        && FParse::Param(FCommandLine::Get(), TEXT("BayTimeStudy"));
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

    GetWorldTimerManager().SetTimer(
        AmbientConversationTimer, this,
        &AAocietyGameMode::StartAmbientNPCConversation,
        32.0f, true, 14.0f);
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
    float Hour = 17.32f;
    FParse::Value(FCommandLine::Get(), TEXT("AocietyStartHour="), Hour);
    WorldClockMinutes = FMath::Fmod(FMath::Max(Hour, 0.f), 24.f) * 60.f;
    WorldDayLengthSeconds = 1800.f;
    FParse::Value(FCommandLine::Get(), TEXT("BayDaySeconds="), WorldDayLengthSeconds);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* A = *It;
        if (A->ActorHasTag(TEXT("Bay_EnvSun"))) SunLight = Cast<ADirectionalLight>(A);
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
            || A->ActorHasTag(TEXT("Bay_CabinGlow")) || A->ActorHasTag(TEXT("Bay_Prism")) || A->ActorHasTag(TEXT("Bay_Porch")))
        {
            if (UPointLightComponent* Light = A->FindComponentByClass<UPointLightComponent>())
            {
                NightLights.Add(Light);
                OriginalLightIntensities.Add(Light, Light->Intensity);
            }
        }
        else if (A->ActorHasTag(TEXT("Bay_BeaconLens")) || A->ActorHasTag(TEXT("Bay_PierFlame")) || A->ActorHasTag(TEXT("Bay_Avenue")))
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
    const float Phase = WorldClockMinutes * PI / 720.f;
    const float Elevation = -FMath::Cos(Phase) * 56.f;
    const float Azimuth = WorldClockMinutes * .25f - 75.f;
    const float Day = FMath::SmoothStep(-4.f, 6.f, Elevation);
    const float Noon = FMath::SmoothStep(3.f, 45.f, Elevation);
    const float Dusk = 1.f - FMath::SmoothStep(-1.f, 13.f, Elevation);
    // Tint only the scattered light at low solar angles. Keep daylight neutral.
    const float Twilight = 1.f - FMath::SmoothStep(1.f, 16.f, FMath::Abs(Elevation - 3.f));
    if (USkyAtmosphereComponent* Atmosphere = BayAtmosphere.Get())
    {
        const FLinearColor HorizonTint = FMath::Lerp(FLinearColor(.45f,.40f,.85f), FLinearColor::White, Day);
        Atmosphere->SetSkyLuminanceFactor(FMath::Lerp(HorizonTint, FLinearColor(.94f,.53f,1.38f), Twilight));
    }
    if (AActor* Sun = SunLight.Get())
    {
        Sun->SetActorRotation(FRotator(-Elevation, Azimuth, 0.f));
        if (auto* SunComponent = Sun->FindComponentByClass<UDirectionalLightComponent>())
        {
            SunComponent->SetIntensity(Day*(26.f+Noon*25.f));
            SunComponent->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f,.73f,.82f), FLinearColor(1.f,.981f,.946f), Noon));
        }
    }
    if (AActor* MoonActor = BayMoon.Get())
    {
        MoonActor->SetActorRotation(FRotator(Elevation, Azimuth+180.f, 0.f));
        if (auto* MoonComponent = MoonActor->FindComponentByClass<UDirectionalLightComponent>())
            MoonComponent->SetIntensity((1.f-Day)*.52f);
    }
    if (AActor* Sky = SkyLight.Get())
        if (auto* Ambient = Sky->FindComponentByClass<USkyLightComponent>()) Ambient->SetIntensity(2.12f - .8f*Noon);
    if (APostProcessVolume* Volume = Cast<APostProcessVolume>(BayTone.Get()))
    {
        const float EV = -1.3f + 2.75f*Day + 1.64f*Noon;
        Volume->Settings.AutoExposureMinBrightness = EV;
        Volume->Settings.AutoExposureMaxBrightness = EV;
    }
    for (const auto& Weak : NightLights)
    {
        if (ULightComponent* Light = Weak.Get())
            Light->SetIntensity(OriginalLightIntensities.FindRef(Weak) * Dusk * (.37f+.63f*Day));
    }
    for (const auto& Weak : BayLenses)
        if (UMaterialInstanceDynamic* Lens = Weak.Get()) Lens->SetScalarParameterValue(TEXT("Burn"), Dusk*(.26f+.74f*Day));
}

void AAocietyGameMode::UpdateBayWalk(float DeltaSeconds)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player) return;
    const FVector P = Player->GetActorLocation();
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
    const FString& ListenerId = ResidentIds[ListenerIndex];

    AAocietyNPCCharacter* Speaker = FindResidentNPC(this, SpeakerId);
    AAocietyNPCCharacter* Listener = FindResidentNPC(this, ListenerId);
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
