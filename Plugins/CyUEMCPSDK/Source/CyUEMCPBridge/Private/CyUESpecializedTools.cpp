#include "CyUESpecializedTools.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"

namespace CyUESpecializedTools
{
const FName Owner(TEXT("CyUEMCPBridge.SpecializedTools"));
const TCHAR* AssetField = TEXT("\"asset\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":1024}");
const TCHAR* IndexField = TEXT("{\"type\":\"integer\",\"minimum\":0,\"maximum\":1000000}");
const TCHAR* Coordinates = TEXT("\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},"
    "\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000}");

int32 Int(const FObject& Args, const TCHAR* Key, int32 Default)
{
    return Args->HasField(Key) ? Args->GetIntegerField(Key) : Default;
}

FString EditProblem(UObject* Asset, bool RequireClosed)
{
    if (!GEditor || GEditor->PlayWorld || GEditor->bIsSimulatingInEditor)
        return TEXT("Stop play or simulation before editing.");
    if (Asset->GetOutermost()->HasAnyPackageFlags(PKG_Cooked)
        || Asset->GetPathName().StartsWith(TEXT("/Engine/")))
        return TEXT("Choose an editable asset in the project or its plugins.");
    auto* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
    if (RequireClosed && Editors && Editors->FindEditorForAsset(Asset, false))
        return TEXT("Apply pending changes and close the asset editor first.");
    return {};
}

FObject AssetInfo(UObject* Asset)
{
    auto Reply = MakeShared<FJsonObject>();
    Reply->SetStringField(TEXT("asset"), Asset->GetPathName());
    Reply->SetStringField(TEXT("class"), Asset->GetClass()->GetPathName());
    Reply->SetBoolField(TEXT("dirty"), Asset->GetOutermost()->IsDirty());
    return Reply;
}

FCyUEResult Edited(UObject* Asset)
{
    Asset->MarkPackageDirty();
    auto Reply = AssetInfo(Asset);
    Reply->SetBoolField(TEXT("saved"), false);
    return FCyUEResult::Ok(Reply);
}

void Modify(UObject* Object)
{
    Object->SetFlags(RF_Transactional);
    Object->Modify();
}

void RegisterRead(const TCHAR* Tool, const TCHAR* Description, const FString& Extra, FCyUEHandler Handler)
{
    Add(Owner, Tool, Description, FString(AssetField) + (Extra.IsEmpty() ? FString() : TEXT(",") + Extra),
        TEXT("\"asset\""), false, false, false, MoveTemp(Handler), TEXT("Read only."));
}

void RegisterEdit(const TCHAR* Tool, const TCHAR* Description, const FString& Fields, FCyUEHandler Handler,
    const TCHAR* ExtraRequired, bool Undo, const TCHAR* Effects)
{
    Add(Owner, Tool, Description, FString(AssetField) + (Fields.IsEmpty() ? FString() : TEXT(",") + Fields),
        *(FString(TEXT("\"asset\"")) + ExtraRequired), true, Undo, false, MoveTemp(Handler), Effects);
}

void AddPage(const FObject& Reply, const TCHAR* Field, FValues&& Rows, int32 Total, int32 Offset)
{
    Reply->SetArrayField(Field, MoveTemp(Rows));
    Reply->SetNumberField(TEXT("total"), Total);
    Reply->SetNumberField(TEXT("offset"), Offset);
}

void Register()
{
    RegisterAnimation();
    RegisterSoundCue();
    RegisterCascade();
    RegisterPCG();
    RegisterMetaSound();
    RegisterControlRig();
    RegisterMotionDesign();
}

void Unregister()
{
    if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore")))
        FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner);
}
}
