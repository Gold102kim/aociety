// Copyright Aociety. All rights reserved.

#include "AocietyNPCCharacter.h"
#include "AocietyNPCBubbleWidget.h"
#include "Animation/AnimSequence.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Materials/MaterialInterface.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace
{
void DisableLegacyWorldText(UTextRenderComponent* TextComponent)
{
    if (!TextComponent)
    {
        return;
    }

    TextComponent->SetText(FText::GetEmpty());
    TextComponent->SetVisibility(false, true);
    TextComponent->SetHiddenInGame(true, true);
    TextComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TextComponent->SetCastShadow(false);
}

void ApplyResidentVariantMaterials(
    USkeletalMeshComponent* VisualMesh,
    const FString& NpcId)
{
    if (!VisualMesh)
    {
        return;
    }

    const TCHAR* ClothPath = nullptr;
    const TCHAR* HairPath = nullptr;
    if (NpcId == TEXT("npc_01"))
    {
        ClothPath = TEXT("/Game/Aociety/Characters/GeneratedMaterials/M_EcyNPC_Linxi_Cloth.M_EcyNPC_Linxi_Cloth");
        HairPath = TEXT("/Game/Aociety/Characters/GeneratedMaterials/M_EcyNPC_Linxi_Hair.M_EcyNPC_Linxi_Hair");
    }
    else if (NpcId == TEXT("npc_02"))
    {
        ClothPath = TEXT("/Game/Aociety/Characters/GeneratedMaterials/M_EcyNPC_Sakura_Cloth.M_EcyNPC_Sakura_Cloth");
        HairPath = TEXT("/Game/Aociety/Characters/GeneratedMaterials/M_EcyNPC_Sakura_Hair.M_EcyNPC_Sakura_Hair");
    }

    if (ClothPath)
    {
        if (UMaterialInterface* Cloth = LoadObject<UMaterialInterface>(nullptr, ClothPath))
        {
            VisualMesh->SetMaterial(0, Cloth);
        }
    }
    if (HairPath)
    {
        if (UMaterialInterface* Hair = LoadObject<UMaterialInterface>(nullptr, HairPath))
        {
            VisualMesh->SetMaterial(3, Hair);
        }
    }
}
}

USkeletalMeshComponent* AAocietyNPCCharacter::GetResidentVisual() const
{
    if (IsValid(RuntimeVisualActor))
    {
        return RuntimeVisualActor->GetSkeletalMeshComponent();
    }
    return GetMesh();
}

AAocietyNPCCharacter::AAocietyNPCCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    GetCapsuleComponent()->InitCapsuleSize(38.0f, 88.0f);

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    Movement->bOrientRotationToMovement = true;
    Movement->bUseControllerDesiredRotation = false;
    Movement->RotationRate = FRotator(0.0f, 300.0f, 0.0f);
    Movement->MaxWalkSpeed = WanderSpeed;
    Movement->BrakingDecelerationWalking = 720.0f;

    ResidentVisual = CreateDefaultSubobject<USkeletalMeshComponent>(
        TEXT("ResidentVisual"));
    ResidentVisual->SetupAttachment(GetCapsuleComponent());
    ResidentVisual->SetRelativeLocation(FVector(0.0f, 0.0f, -46.0f));
    ResidentVisual->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
    ResidentVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ResidentVisual->SetGenerateOverlapEvents(false);
    ResidentVisual->SetReceivesDecals(false);
    ResidentVisual->SetVisibility(false, true);
    ResidentVisual->SetHiddenInGame(true, true);

    GetMesh()->SetReceivesDecals(false);

    Nameplate = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Nameplate"));
    Nameplate->SetupAttachment(RootComponent);
    Nameplate->SetRelativeLocation(FVector(0.0f, 0.0f, 205.0f));
    Nameplate->SetHorizontalAlignment(EHTA_Center);
    Nameplate->SetWorldSize(24.0f);
    Nameplate->SetTextRenderColor(FColor(110, 235, 255));
    Nameplate->SetText(FText::FromString(TEXT("AI 居民 · DeepSeek V4 Flash")));
    DisableLegacyWorldText(Nameplate);

    SpeechBubble = CreateDefaultSubobject<UTextRenderComponent>(TEXT("SpeechBubble"));
    SpeechBubble->SetupAttachment(RootComponent);
    SpeechBubble->SetRelativeLocation(FVector(0.0f, 0.0f, 250.0f));
    SpeechBubble->SetHorizontalAlignment(EHTA_Center);
    SpeechBubble->SetWorldSize(27.0f);
    SpeechBubble->SetTextRenderColor(FColor(255, 230, 150));
    DisableLegacyWorldText(SpeechBubble);

    SolidBubble = CreateDefaultSubobject<UWidgetComponent>(TEXT("SolidBubble"));
    SolidBubble->SetupAttachment(RootComponent);
    SolidBubble->SetRelativeLocation(FVector(0.0f, 0.0f, 150.0f));
    SolidBubble->SetDrawSize(FVector2D(512.0f, 210.0f));
    SolidBubble->SetRelativeScale3D(FVector(0.18f));
    SolidBubble->SetWidgetSpace(EWidgetSpace::World);
    SolidBubble->SetPivot(FVector2D(0.5f, 1.0f));
    SolidBubble->SetBlendMode(EWidgetBlendMode::Transparent);
    SolidBubble->SetBackgroundColor(FLinearColor::Transparent);
    SolidBubble->SetTintColorAndOpacity(FLinearColor::White);
    SolidBubble->SetTwoSided(false);
    SolidBubble->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SolidBubble->SetCastShadow(false);
    SolidBubble->SetTranslucentSortPriority(20);
    SolidBubble->SetWidgetClass(UAocietyNPCBubbleWidget::StaticClass());
    SolidBubble->SetVisibility(false);
}

void AAocietyNPCCharacter::BeginPlay()
{
    Super::BeginPlay();

    bBayResident = UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("Aociety_TwilightBay");
    float VisualBase = -46.f;
    if (bBayResident)
    {
        // Use unpadded mesh bounds. The source rigs have different pivots, including a centred pelvis.
        if (const USkeletalMesh* Asset = GetMesh()->GetSkeletalMeshAsset())
        {
            const FBox Box = Asset->GetImportedBounds().GetBox();
            VisualScale = FMath::Clamp(160.f / FMath::Max(1.f, float(Box.GetSize().Z)), 0.25f, 3.f);
            VisualBase = -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - 2.f - Box.Min.Z * VisualScale;
        }
        SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f));
    }
    VisualScale = FMath::Clamp(VisualScale, 0.25f, 3.0f);

    ResidentVisual->SetReceivesDecals(false);
    GetMesh()->SetReceivesDecals(false);

    if (!GetActorScale3D().Equals(FVector::OneVector, KINDA_SMALL_NUMBER))
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[AocietyNPC] Resetting unexpected actor scale for %s: %s"),
            *NpcId, *GetActorScale3D().ToCompactString());
        SetActorScale3D(FVector::OneVector);
    }
    if (!GetMesh()->GetRelativeScale3D().Equals(
            FVector::OneVector, KINDA_SMALL_NUMBER))
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[AocietyNPC] Resetting unexpected mesh scale for %s: %s"),
            *NpcId, *GetMesh()->GetRelativeScale3D().ToCompactString());
        GetMesh()->SetRelativeScale3D(FVector::OneVector);
    }
    ResidentVisual->SetVisibility(false, true);
    ResidentVisual->SetHiddenInGame(true, true);
    GetMesh()->SetVisibility(false, true);
    GetMesh()->SetHiddenInGame(true, true);

    FActorSpawnParameters VisualSpawnParameters;
    VisualSpawnParameters.Owner = this;
    VisualSpawnParameters.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    VisualSpawnParameters.ObjectFlags |= RF_Transient;
    RuntimeVisualActor = GetWorld()->SpawnActor<ASkeletalMeshActor>(
        ASkeletalMeshActor::StaticClass(),
        GetActorTransform(),
        VisualSpawnParameters);
    if (IsValid(RuntimeVisualActor))
    {
        RuntimeVisualActor->AttachToActor(
            this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        RuntimeVisualActor->SetActorRelativeLocation(FVector(0.0f, 0.0f, VisualBase));
        RuntimeVisualActor->SetActorRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
        RuntimeVisualActor->SetActorRelativeScale3D(FVector(VisualScale));

        USkeletalMeshComponent* VisualMesh =
            RuntimeVisualActor->GetSkeletalMeshComponent();
        VisualMesh->SetSkeletalMeshAsset(GetMesh()->GetSkeletalMeshAsset());
        for (int32 MaterialIndex = 0;
             MaterialIndex < GetMesh()->GetNumMaterials();
             ++MaterialIndex)
        {
            VisualMesh->SetMaterial(
                MaterialIndex, GetMesh()->GetMaterial(MaterialIndex));
        }
        ApplyResidentVariantMaterials(VisualMesh, NpcId);
        UE_LOG(LogTemp, Log,
            TEXT("[AocietyNPC] %s visual cloth=%s hair=%s"),
            *NpcId,
            *GetPathNameSafe(VisualMesh->GetMaterial(0)),
            *GetPathNameSafe(VisualMesh->GetMaterial(3)));
        VisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        VisualMesh->SetGenerateOverlapEvents(false);
        VisualMesh->SetReceivesDecals(false);
        VisualMesh->SetVisibility(true, true);
        VisualMesh->SetHiddenInGame(false, true);
        VisualMesh->SetRenderInMainPass(true);
        VisualMesh->SetRenderInDepthPass(true);
        VisualMesh->bEnableUpdateRateOptimizations = false;
        VisualMesh->VisibilityBasedAnimTickOption =
            EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        VisualMesh->bComponentUseFixedSkelBounds = true;
        VisualMesh->SetBoundsScale(1.5f);
        VisualMesh->MarkRenderStateDirty();
    }
    else
    {
        UE_LOG(LogTemp, Error,
            TEXT("[AocietyNPC] Could not create runtime visual for %s"),
            *NpcId);
    }

    HomeLocation = GetActorLocation();
    // Placed instances may retain serialized visibility from the retired
    // TextRender UI. Keep those components permanently disabled so only the
    // styled UMG bubble can render in game.
    DisableLegacyWorldText(Nameplate);
    DisableLegacyWorldText(SpeechBubble);

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    Movement->bOrientRotationToMovement = true;
    Movement->bUseControllerDesiredRotation = false;
    Movement->MaxWalkSpeed = WanderSpeed;
    if (bBayResident)
    {
        Movement->RotationRate.Yaw = 160.f;
        Movement->MaxAcceleration = 295.f;
        Movement->BrakingDecelerationWalking = 350.f;
        Movement->GroundFriction = 4.f;
        Movement->MaxWalkSpeed = FMath::Clamp(WanderSpeed, 88.f, 112.f);
    }
    SolidBubble->SetRelativeLocation(FVector(0.0f, 0.0f, bBayResident ? 101.f : 150.0f * VisualScale));
    SolidBubble->SetDrawSize(FVector2D(512.0f, 210.0f));
    SolidBubble->SetRelativeScale3D(FVector(0.18f));
    SolidBubble->SetWidgetSpace(EWidgetSpace::World);
    SolidBubble->SetPivot(FVector2D(0.5f, 1.0f));
    SolidBubble->SetBlendMode(EWidgetBlendMode::Transparent);
    SolidBubble->SetBackgroundColor(FLinearColor::Transparent);
    SolidBubble->SetTintColorAndOpacity(FLinearColor::White);
    SolidBubble->SetTwoSided(false);
    SolidBubble->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SolidBubble->SetCastShadow(false);
    SolidBubble->SetTranslucentSortPriority(20);
    SolidBubble->SetWidgetClass(UAocietyNPCBubbleWidget::StaticClass());
    SolidBubble->SetVisibility(false);
    SolidBubble->InitWidget();
    Nameplate->SetText(FText::FromString(
        FString::Printf(TEXT("%s [%s] · DeepSeek V4 Flash"), *DisplayName, *NpcId)));
    if (UAocietyNPCBubbleWidget* Widget =
            Cast<UAocietyNPCBubbleWidget>(SolidBubble->GetUserWidgetObject()))
    {
        Widget->SetIdle(DisplayName);
    }
    BeginWanderPause();
    PlayLocomotionAnimation(false);
    UE_LOG(LogTemp, Log,
        TEXT("[AocietyNPC] ready id=%s actor_scale=%s mesh_scale=%s idle=%s walk=%s"),
        *NpcId,
        *GetActorScale3D().ToCompactString(),
        *FString::Printf(TEXT("%.2f"), VisualScale),
        *GetNameSafe(IdleAnimation),
        *GetNameSafe(WalkAnimation));
}

void AAocietyNPCCharacter::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    if (IsValid(RuntimeVisualActor))
    {
        RuntimeVisualActor->Destroy();
        RuntimeVisualActor = nullptr;
    }
    Super::EndPlay(EndPlayReason);
}

void AAocietyNPCCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (APlayerCameraManager* Camera =
            UGameplayStatics::GetPlayerCameraManager(this, 0))
    {
        FRotator Facing = UKismetMathLibrary::FindLookAtRotation(
            SolidBubble->GetComponentLocation(), Camera->GetCameraLocation());
        Facing.Pitch = 0.0f;
        Facing.Roll = 0.0f;
        SolidBubble->SetWorldRotation(Facing);
    }

    if (FocusActor.IsValid() && GetWorld()->GetTimeSeconds() < FocusEndTime)
    {
        FVector ToFocus = FocusActor->GetActorLocation() - GetActorLocation();
        ToFocus.Z = 0.0f;
        if (!ToFocus.IsNearlyZero())
        {
            TurnTowards(ToFocus, DeltaSeconds);
        }
        GetCharacterMovement()->StopMovementImmediately();
        PlayLocomotionAnimation(false);
        return;
    }
    FocusActor.Reset();

    if (!bEnableWander)
    {
        GetCharacterMovement()->StopMovementImmediately();
        PlayLocomotionAnimation(false);
        return;
    }

    APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
    if (IsValid(PlayerPawn))
    {
        const FVector ToPlayer = PlayerPawn->GetActorLocation() - GetActorLocation();
        const float StopDistance = bBayResident ? (bGreetingPlayer ? 158.f : 116.f) : 150.f;
        bGreetingPlayer = ToPlayer.SizeSquared2D() < FMath::Square(StopDistance)
            && (!bBayResident || FMath::Abs(ToPlayer.Z) < 105.f);
        if (bGreetingPlayer)
        {
            TurnTowards(ToPlayer, DeltaSeconds);
            GetCharacterMovement()->StopMovementImmediately();
            PlayLocomotionAnimation(false);
            return;
        }
    }

    TimeUntilNextTarget -= DeltaSeconds;
    if (bWaitingAtTarget)
    {
        if (TimeUntilNextTarget <= 0.0f)
        {
            PickWanderTarget();
        }
        else
        {
            GetCharacterMovement()->StopMovementImmediately();
            PlayLocomotionAnimation(false);
            return;
        }
    }

    FVector ToTarget = WanderTarget - GetActorLocation();
    ToTarget.Z = 0.0f;
    if (ToTarget.SizeSquared() < FMath::Square(bBayResident ? 23.f : 60.f))
    {
        BeginWanderPause();
        return;
    }
    if (bBayResident)
    {
        const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(
            float(GetActorRotation().Yaw), float(ToTarget.Rotation().Yaw)));
        if (YawError > 48.f && GetVelocity().SizeSquared2D() < 36.f)
        {
            TurnTowards(ToTarget, DeltaSeconds);
            PlayLocomotionAnimation(false);
            return;
        }
        BlockedSeconds = GetVelocity().SizeSquared2D() < 25.f ? BlockedSeconds + DeltaSeconds : 0.f;
        if (BlockedSeconds > .85f || TimeUntilNextTarget <= 0.f)
        {
            RouteDirection = -RouteDirection;
            BeginWanderPause();
            return;
        }
    }
    if (TimeUntilNextTarget <= 0.0f)
    {
        PickWanderTarget();
        ToTarget = WanderTarget - GetActorLocation();
        ToTarget.Z = 0.0f;
    }

    if (!ToTarget.IsNearlyZero())
    {
        const float Approach = bBayResident ? FMath::Clamp(float(ToTarget.Size2D()) / 77.f, .34f, 1.f) : 1.f;
        AddMovementInput(ToTarget.GetSafeNormal(), Approach);
    }

    const bool bMoving = GetVelocity().SizeSquared2D() > FMath::Square(5.0f);
    PlayLocomotionAnimation(bMoving);
    if (bBayResident && bMoving && ActiveAnimation == WalkAnimation)
    {
        GetResidentVisual()->SetPlayRate(FMath::Clamp(float(GetVelocity().Size2D()) / 109.f, .52f, 1.08f));
    }
}

void AAocietyNPCCharacter::ShowDialogue(
    const FString& Line,
    const FString& Source,
    const FString& Model,
    float Duration)
{
    const FString Wrapped = Line.Len() > 64 ? Line.Left(64) + TEXT("...") : Line;
    SolidBubble->SetVisibility(true);
    if (UAocietyNPCBubbleWidget* Widget =
            Cast<UAocietyNPCBubbleWidget>(SolidBubble->GetUserWidgetObject()))
    {
        Widget->SetDialogue(DisplayName, Wrapped, Source, Model);
    }
    GetWorldTimerManager().ClearTimer(DialogueTimer);
    GetWorldTimerManager().SetTimer(
        DialogueTimer, this, &AAocietyNPCCharacter::ClearDialogue,
        FMath::Max(2.0f, Duration), false);
}

void AAocietyNPCCharacter::ShowThinking()
{
    SolidBubble->SetVisibility(true);
    if (UAocietyNPCBubbleWidget* Widget =
            Cast<UAocietyNPCBubbleWidget>(SolidBubble->GetUserWidgetObject()))
    {
        Widget->SetThinking(DisplayName, TEXT("deepseek-v4-flash"));
    }
    GetWorldTimerManager().ClearTimer(DialogueTimer);
    GetWorldTimerManager().SetTimer(
        DialogueTimer, this, &AAocietyNPCCharacter::ClearDialogue,
        30.0f, false);
}

void AAocietyNPCCharacter::ShowListening(
    const FString& SpeakerName,
    float Duration)
{
    SolidBubble->SetVisibility(true);
    if (UAocietyNPCBubbleWidget* Widget =
            Cast<UAocietyNPCBubbleWidget>(SolidBubble->GetUserWidgetObject()))
    {
        Widget->SetListening(DisplayName, SpeakerName, TEXT("deepseek-v4-flash"));
    }
    GetWorldTimerManager().ClearTimer(DialogueTimer);
    GetWorldTimerManager().SetTimer(
        DialogueTimer, this, &AAocietyNPCCharacter::ClearDialogue,
        FMath::Max(2.0f, Duration), false);
}

void AAocietyNPCCharacter::FocusOnActor(AActor* OtherActor, float Duration)
{
    if (!IsValid(OtherActor) || OtherActor == this)
    {
        FocusActor.Reset();
        FocusEndTime = 0.0;
        return;
    }

    FocusActor = OtherActor;
    FocusEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(1.0f, Duration);
}

void AAocietyNPCCharacter::TurnTowards(const FVector& Direction, float DeltaSeconds)
{
    const FRotator Facing(0.f, Direction.Rotation().Yaw, 0.f);
    SetActorRotation(bBayResident ? FMath::RInterpConstantTo(GetActorRotation(), Facing, DeltaSeconds, 138.f) : Facing);
}

void AAocietyNPCCharacter::PickBayTarget()
{
    // These lanes leave the centre free for the player. Residents reverse at the ends.
    static const FVector2D Pier[] = {{13450, 1000}, {14600, 670}, {15700, 354}, {16950,-6}};
    static const FVector2D Lane[] = {{8350, 790}, {9340, 660}, {10300, 625}, {11200, 747}, {12200, 937}};
    const bool bPier = ActorHasTag(TEXT("Bay_PierKeeper"));
    const bool bLane = ActorHasTag(TEXT("Bay_Promenade"));
    const int32 Last = bPier ? UE_ARRAY_COUNT(Pier) - 1 : UE_ARRAY_COUNT(Lane) - 1;
    const FVector Here = GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BayWalking), false, this);
    BlockedSeconds = 0.f;
    for (int32 Attempt = 0; Attempt < (bPier || bLane ? 2 : 14); ++Attempt)
    {
        int32 Next = RouteStep + RouteDirection;
        if (Next < 0 || Next > Last)
        {
            RouteDirection *= -1;
            Next = RouteStep + RouteDirection;
        }
        const FVector2D XY = bPier ? Pier[Next] : bLane ? Lane[Next]
            : FVector2D(HomeLocation) + FMath::RandPointInCircle(FMath::Clamp(WanderRadius, 260.f, 480.f));
        const double Distance = FVector2D::Distance(XY, FVector2D(Here));
        if (Distance < 150.) continue;
        // Validate the whole segment, including each intermediate ground hit and head clearance.
        FVector Previous = Here;
        const int32 Steps = FMath::CeilToInt(Distance / 65.);
        bool bReachable = true;
        for (int32 i = 1; i <= Steps; ++i)
        {
            const FVector2D Sample = FMath::Lerp(FVector2D(Here), XY, double(i) / Steps);
            const FVector Centre(Sample, Previous.Z);
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByChannel(Hit, Centre, Centre - FVector(0,0,151), ECC_Visibility, Query)
                || Hit.ImpactNormal.Z < .82 || Hit.ImpactPoint.Z < -960.)
            {
                bReachable = false;
                break;
            }
            const FVector Foot = Hit.ImpactPoint + FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.f);
            if (FMath::Abs(Foot.Z - Previous.Z) > 32. ||
                GetWorld()->SweepTestByChannel(Previous, Foot, FQuat::Identity, ECC_Pawn,
                    FCollisionShape::MakeCapsule(37.f, 68.f), Query))
            {
                bReachable = false;
                break;
            }
            Previous = Foot;
        }
        if (!bReachable)
        {
            RouteDirection *= -1;
            continue;
        }
        if (bPier || bLane) RouteStep = Next;
        WanderTarget = Previous;
        bWaitingAtTarget = false;
        TimeUntilNextTarget = 5.f + Distance / 62.f;
        return;
    }
    BeginWanderPause();
}

void AAocietyNPCCharacter::PickWanderTarget()
{
    if (bBayResident)
    {
        PickBayTarget();
        return;
    }
    // Only accept destinations baked into the level's navigation mesh.  The
    // former geometric circle could select terrain outside the walkable town
    // and made residents cross empty space or fall through map edges.
    UNavigationSystemV1* NavigationSystem =
        FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    FNavLocation NavigationLocation;
    if (NavigationSystem &&
        NavigationSystem->GetRandomReachablePointInRadius(
            HomeLocation, WanderRadius, NavigationLocation))
    {
        WanderTarget = NavigationLocation.Location;
        TimeUntilNextTarget = FMath::Max(
            8.0f,
            (WanderRadius / FMath::Max(1.0f, WanderSpeed)) * 3.0f + 4.0f);
        bWaitingAtTarget = false;
        return;
    }

    // The prototype map does not yet have a baked NavMesh in every open
    // garden area.  In that case retain organic movement, but restrict it to
    // nearby points that have an actual walkable ground hit.  This is safer
    // than using raw XY coordinates, which was the cause of void walks.
    const float SafeRadius = FMath::Min(WanderRadius, 180.0f);
    FCollisionQueryParams GroundQuery(
        SCENE_QUERY_STAT(AocietyNPCWanderGround), false, this);
    for (int32 Attempt = 0; Attempt < 18; ++Attempt)
    {
        const FVector2D Offset = FMath::RandPointInCircle(SafeRadius);
        if (Offset.SizeSquared() < FMath::Square(60.0f))
        {
            continue;
        }

        const FVector Candidate(HomeLocation.X + Offset.X,
            HomeLocation.Y + Offset.Y, HomeLocation.Z);
        FHitResult GroundHit;
        if (GetWorld()->LineTraceSingleByChannel(
                GroundHit,
                Candidate + FVector(0.0f, 0.0f, 900.0f),
                Candidate - FVector(0.0f, 0.0f, 1600.0f),
                ECC_Visibility,
                GroundQuery) &&
            GroundHit.ImpactNormal.Z >= 0.65f)
        {
            WanderTarget = GroundHit.ImpactPoint;
            TimeUntilNextTarget = FMath::Max(
                6.0f,
                (SafeRadius / FMath::Max(1.0f, WanderSpeed)) * 2.0f + 3.0f);
            bWaitingAtTarget = false;
            return;
        }
    }

    UE_LOG(LogTemp, Warning,
        TEXT("[AocietyNPC] No safe wander ground for %s; waiting at home"),
        *NpcId);
    WanderTarget = GetActorLocation();
    bWaitingAtTarget = true;
    TimeUntilNextTarget = FMath::FRandRange(3.0f, 6.0f);
    GetCharacterMovement()->StopMovementImmediately();
    PlayLocomotionAnimation(false);
}

void AAocietyNPCCharacter::BeginWanderPause()
{
    bWaitingAtTarget = true;
    TimeUntilNextTarget = bBayResident ? FMath::FRandRange(3.2f, 7.5f) : FMath::FRandRange(2.5f, 5.0f);
    GetCharacterMovement()->StopMovementImmediately();
    PlayLocomotionAnimation(false);
}

void AAocietyNPCCharacter::PlayLocomotionAnimation(bool bMoving)
{
    UAnimSequence* Desired = bMoving ? WalkAnimation : IdleAnimation;
    bWasMoving = bMoving;
    if (!Desired || ActiveAnimation == Desired)
    {
        return;
    }

    USkeletalMeshComponent* VisualMesh = GetResidentVisual();
    if (!VisualMesh)
    {
        return;
    }
    if (VisualMesh->GetSkeletalMeshAsset() != GetMesh()->GetSkeletalMeshAsset())
    {
        return;
    }
    VisualMesh->SetRelativeScale3D(FVector(bBayResident ? VisualScale : 1.f));
    VisualMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    VisualMesh->PlayAnimation(Desired, true);
    if (bBayResident) VisualMesh->SetPlayRate(1.f);
    ActiveAnimation = Desired;

    UE_LOG(LogTemp, Log,
        TEXT("[AocietyNPC] %s animation=%s speed=%.1f"),
        *NpcId, bMoving ? TEXT("walk") : TEXT("idle"),
        GetVelocity().Size2D());
}

void AAocietyNPCCharacter::ClearDialogue()
{
    if (UAocietyNPCBubbleWidget* Widget =
            Cast<UAocietyNPCBubbleWidget>(SolidBubble->GetUserWidgetObject()))
    {
        Widget->SetIdle(DisplayName);
    }
    SolidBubble->SetVisibility(false);
}
