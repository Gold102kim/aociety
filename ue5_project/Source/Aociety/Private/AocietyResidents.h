#pragma once

#include "CoreMinimal.h"

namespace AocietyResidents
{
struct FResident
{
    const TCHAR* Id;
    const TCHAR* Name;
};

inline constexpr FResident Roster[] = {
    {TEXT("npc_01"), TEXT("林汐")}, {TEXT("npc_02"), TEXT("小樱")},
    {TEXT("npc_03"), TEXT("夏音")}, {TEXT("npc_04"), TEXT("绫音")},
    {TEXT("npc_05"), TEXT("露娜")}, {TEXT("npc_06"), TEXT("悠璃")}
};

inline FString NameFor(const FString& Id)
{
    for (const auto& Resident : Roster)
    {
        if (Id == Resident.Id) return Resident.Name;
    }
    return {};
}
}
