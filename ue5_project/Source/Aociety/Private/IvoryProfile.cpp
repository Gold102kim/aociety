#include "IvoryProfile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

void FIvoryAppearance::Apply(USkeletalMeshComponent* Model) const
{
    if (!Model || Model->GetMaterialIndex(TEXT("Studio_Iris")) == INDEX_NONE) return;
    auto* Iris = Model->CreateDynamicMaterialInstance(Model->GetMaterialIndex(TEXT("Studio_Iris")));
    auto* Ribbon = Model->CreateDynamicMaterialInstance(Model->GetMaterialIndex(TEXT("Studio_Ribbon")));

    // The raw asset hides the interchangeable sections so its thumbnail and the
    // skeletal mesh editor show the default silhouette. Only this instance swaps them.
    const auto UseMaterial = [Model](FName Target, FName Source)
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
    const auto ShowSection = [Model](FName Name, bool bShow)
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
    if (Iris)
    {
        Iris->SetVectorParameterValue(TEXT("Tint"), Alternate[2]
            ? FLinearColor(0.57f, 1.18f, 2.36f) : FLinearColor::White);
    }
    if (Ribbon)
    {
        Ribbon->SetVectorParameterValue(TEXT("Tint"), Alternate[3]
            ? FLinearColor(1.94f, 0.72f, 0.65f) : FLinearColor::White);
    }
    ApplyFace(Model);
}

void FIvoryAppearance::ApplyFace(USkeletalMeshComponent* Model) const
{
    static const FName FeatureNames[] = {
        TEXT("FaceWidth"), TEXT("ChinLength"), TEXT("EyeSize"),
        TEXT("EyeDistance"), TEXT("NoseTip"), TEXT("MouthWidth")
    };
    static_assert(UE_ARRAY_COUNT(Features) == UE_ARRAY_COUNT(FeatureNames));
    Model->SetMorphTarget(TEXT("RoundFace"), Alternate[1] ? 1.f : 0.f);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(FeatureNames); ++Index)
    {
        Model->SetMorphTarget(FeatureNames[Index], Features[Index]);
    }
    Model->RefreshBoneTransforms();
    Model->MarkRenderDynamicDataDirty();
}


namespace
{
    TSharedPtr<FJsonObject> ReadProfileJson(const FString& Path)
    {
        FString Raw;
        TSharedPtr<FJsonObject> Data;
        if (IFileManager::Get().FileSize(*Path) > 16384 || !FFileHelper::LoadFileToString(Raw, *Path)) return nullptr;
        return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Data) ? Data : nullptr;
    }

    FString Field(const TSharedPtr<FJsonObject>& Data, const TCHAR* Key)
    {
        FString Value;
        if (Data) Data->TryGetStringField(Key, Value);
        return Value;
    }
}

void FIvoryProfile::Load()
{
    *this = FIvoryProfile();
    FString Path, Launch, Key = TEXT("local");
    const TCHAR* Cmd = FCommandLine::Get();
    if (FParse::Value(Cmd, TEXT("LauncherSessionFile="), Path) || FCString::Strifind(Cmd, TEXT("LauncherLaunchId=")))
    {
        Summary = TEXT("登录信息无效，请从启动器重新进入");
        // A local session identifies a development save slot, never an authenticated network player.
#if UE_BUILD_SHIPPING
        return;
#endif
        FString Version;
        if (!FParse::Value(Cmd, TEXT("LauncherContractVersion="), Version) || Version != TEXT("1.0")) return;
        const auto Data = ReadProfileJson(Path);
        FDateTime Expiry;
        FGuid Id;
        const TSharedPtr<FJsonObject>* Account = nullptr;
        if (!Data || Field(Data, TEXT("contractVersion")) != TEXT("1.0")
            || !FParse::Value(Cmd, TEXT("LauncherLaunchId="), Launch)
            || !FGuid::Parse(Launch, Id) || Field(Data, TEXT("launchId")) != Launch
            || !FDateTime::ParseIso8601(*Field(Data, TEXT("expiresAt")), Expiry) || Expiry <= FDateTime::UtcNow()
            || !Data->TryGetObjectField(TEXT("account"), Account)
            || !FGuid::Parse(Field(*Account, TEXT("accountId")), Id) || !Id.IsValid()) return;
        Key = Id.ToString(EGuidFormats::Digits);
        Summary = Field(*Account, TEXT("displayName")).Left(14).Replace(TEXT("\n"), TEXT(" "));
        const TSharedPtr<FJsonObject>* Traits = nullptr;
        if (Data->TryGetObjectField(TEXT("preferences"), Traits))
        {
            ReplyStyle = Field(*Traits, TEXT("replyStyle"));
            MusicGenre = Field(*Traits, TEXT("musicGenre"));
            if (ReplyStyle != TEXT("简短") && ReplyStyle != TEXT("详细")) ReplyStyle.Reset();
            static const TArray<FString> Genres = {TEXT("爵士乐"), TEXT("摇滚乐"), TEXT("古典音乐"), TEXT("电子音乐"), TEXT("流行音乐")};
            if (!Genres.Contains(MusicGenre)) MusicGenre.Reset();
            if (!ReplyStyle.IsEmpty()) Summary += TEXT(" · ") + ReplyStyle + TEXT("回复");
            if (!MusicGenre.IsEmpty()) Summary += TEXT(" · ") + MusicGenre;
        }
        bFirstVisit = true;
    }
    File = FPaths::ProjectSavedDir() / TEXT("Ivory") / (Key + TEXT(".json"));
    if (!FPaths::FileExists(File)) return;
    const auto Data = ReadProfileJson(File);
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Data || Field(Data, TEXT("schema")) != TEXT("ivory-1")
        || !Data->TryGetArrayField(TEXT("look"), Values) || Values->Num() != 10) return;
    FIvoryAppearance Draft;
    int32 N = 0;
    for (bool& Choice : Draft.Alternate)
    {
        if (!(*Values)[N++]->TryGetBool(Choice)) return;
    }
    for (float& Feature : Draft.Features)
    {
        double Value;
        if (!(*Values)[N++]->TryGetNumber(Value) || !FMath::IsFinite(Value)) return;
        Feature = FMath::Clamp(Value, -1., 1.);
    }
    Look = Draft;
    bFirstVisit = false;
}

bool FIvoryProfile::Save(const FIvoryAppearance& Draft)
{
    if (File.IsEmpty()) return false;
    TArray<TSharedPtr<FJsonValue>> Values;
    for (bool Choice : Draft.Alternate) Values.Add(MakeShared<FJsonValueBoolean>(Choice));
    for (float Feature : Draft.Features) Values.Add(MakeShared<FJsonValueNumber>(Feature));
    auto Data = MakeShared<FJsonObject>();
    Data->SetStringField(TEXT("schema"), TEXT("ivory-1"));
    Data->SetArrayField(TEXT("look"), Values);
    FString Json;
    const FString Temp = File + TEXT(".tmp");
    if (!FJsonSerializer::Serialize(Data, TJsonWriterFactory<>::Create(&Json))
        || !IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true)
        || !FFileHelper::SaveStringToFile(Json, *Temp)
        || !IFileManager::Get().Move(*File, *Temp, true)) return false;
    Look = Draft;
    bFirstVisit = false;
    return true;
}
