#pragma once

#include "CoreMinimal.h"
#include "LevelLoadingLog.h"
#include "UObject/SoftObjectPtr.h"

namespace LevelLoading
{
// Returns the already-loaded asset. If the loader didn't load it, loads it now and warns.
template <typename T>
T* ResolveLoaded(TSoftObjectPtr<T> const & Soft, const TCHAR* Name)
{
    if (Soft.IsNull())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s is empty in the data asset."), Name);
        return nullptr;
    }
    if (T* Obj = Soft.Get())
        return Obj;

    UE_LOG(LogLevelLoader,
           Warning,
           TEXT("%s was not preloaded, loading synchronously. Is its data "
                "asset listed in the level definition?"),
           Name);
    return Soft.LoadSynchronous();
}

// Same for class pointers (AnimBP, Blueprint classes)
template <typename T>
UClass* ResolveLoaded(TSoftClassPtr<T> const & Soft, const TCHAR* Name)
{
    if (Soft.IsNull())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s is empty in the data asset."), Name);
        return nullptr;
    }
    if (UClass* Cls = Soft.Get())
        return Cls;

    UE_LOG(LogLevelLoader,
           Warning,
           TEXT("%s was not preloaded, loading synchronously."),
           Name);
    return Soft.LoadSynchronous();
}
}  // namespace LevelLoading
