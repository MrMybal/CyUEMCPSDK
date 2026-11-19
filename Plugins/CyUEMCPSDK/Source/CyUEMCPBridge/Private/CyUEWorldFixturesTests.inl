#pragma once
#include "Factories/Factory.h"
#include "NiagaraSystem.h"
#include "NiagaraEditorUtilities.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
namespace CyUEWorldFixtures {
inline UNiagaraSystem* CreateSystem(UPackage* Package, FName Name) {
    // Use UFactory's exported virtual API, including on UE 4.27 where the concrete
    // Niagara factory's static InitializeSystem helper is not exported.
    UClass* Type = FindObject<UClass>(nullptr, TEXT("/Script/NiagaraEditor.NiagaraSystemFactoryNew"));
    if (!Type) return nullptr;
    auto* Factory = NewObject<UFactory>(GetTransientPackage(), Type);
    const FString Folder = TEXT("/Game/CyNativeNiagaraTests/T") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    return Cast<UNiagaraSystem>(FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().CreateAsset(Name.ToString(), Folder, UNiagaraSystem::StaticClass(), Factory));
}
}
