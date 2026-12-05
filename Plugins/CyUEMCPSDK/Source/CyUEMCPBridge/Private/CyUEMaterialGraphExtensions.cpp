// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUEMaterialGraphExtensions.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEEditorSupports.h"
#if CYUE_WITH_MATERIAL_EDITOR
#include "CyUESpecializedTools.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialInstanceConstant.h"
#include "StaticParameterSet.h"
#include "ScopedTransaction.h"
#include "Runtime/Launch/Resources/Version.h"

namespace CyUEMaterialGraphExtensions
{
namespace
{
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.MaterialGraphExtensions"));
template <typename T> auto MaterialNodes(T* Asset, int) -> decltype(Asset->GetExpressions()) { return Asset->GetExpressions(); }
template <typename T> auto MaterialNodes(T* Asset, long) -> decltype((Asset->Expressions)) { return Asset->Expressions; }
TArray<UMaterialExpression*> Nodes(UObject* Asset)
{
    TArray<UMaterialExpression*> Result;
    if (auto* Material = Cast<UMaterial>(Asset)) for (UMaterialExpression* N : MaterialNodes(Material, 0)) if (N) Result.Add(N);
    if (auto* Function = Cast<UMaterialFunction>(Asset)) {
#if ENGINE_MAJOR_VERSION >= 5
        for (UMaterialExpression* N : Function->GetExpressions()) if (N) Result.Add(N);
#else
        for (auto* N : Function->FunctionExpressions) if (N) Result.Add(N);
#endif
    }
    return Result;
}
UMaterialExpression* Find(const TArray<UMaterialExpression*>& All, const FString& Name)
{
    for (auto* Node : All) if (Node->GetName() == Name || Node->GetPathName() == Name) return Node;
    return nullptr;
}
bool GraphAsset(UObject* Object) { return Object && (Object->IsA<UMaterial>() || Object->IsA<UMaterialFunction>()); }
FObject Row(UMaterialExpression* Node)
{
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("node"), Node->GetName()); Result->SetStringField(TEXT("object"), Node->GetPathName()); Result->SetStringField(TEXT("class"), Node->GetClass()->GetPathName()); Result->SetNumberField(TEXT("x"), Node->MaterialExpressionEditorX); Result->SetNumberField(TEXT("y"), Node->MaterialExpressionEditorY);
    FValues Inputs, Outputs;
    for (int32 I = 0; I < 200; ++I) {
        auto* Input = Node->GetInput(I); if (!Input) break;
        auto V = MakeShared<FJsonObject>(); V->SetNumberField(TEXT("index"), I); V->SetStringField(TEXT("name"), Node->GetInputName(I).ToString()); V->SetBoolField(TEXT("connected"), Input->Expression != nullptr);
        if (Input->Expression) { V->SetStringField(TEXT("sourceNode"), Input->Expression->GetName()); V->SetNumberField(TEXT("sourceOutput"), Input->OutputIndex); } Push(Inputs, V);
    }
    for (int32 I = 0; I < Node->GetOutputs().Num() && I < 200; ++I) { auto V = MakeShared<FJsonObject>(); V->SetNumberField(TEXT("index"), I); V->SetStringField(TEXT("name"), Node->GetOutputs()[I].OutputName.ToString()); Push(Outputs, V); }
    Result->SetArrayField(TEXT("inputs"), Inputs); Result->SetArrayField(TEXT("outputs"), Outputs);
    if (auto* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Node)) Result->SetStringField(TEXT("function"), Call->MaterialFunction ? Call->MaterialFunction->GetPathName() : FString());
    return Result;
}
FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    UObject* Asset = Load(S(Args, TEXT("asset"))); if (!GraphAsset(Asset)) return Fail(TEXT("asset must identify a Material or MaterialFunction."));
    const auto All = Nodes(Asset); const int32 Offset = Args->HasField(TEXT("offset")) ? Args->GetIntegerField(TEXT("offset")) : 0, Limit = Args->HasField(TEXT("limit")) ? Args->GetIntegerField(TEXT("limit")) : 100;
    FValues Rows; for (int32 I = Offset; I < All.Num() && I - Offset < Limit; ++I) Push(Rows, Row(All[I]));
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("asset"), Asset->GetPathName()); Result->SetArrayField(TEXT("nodes"), Rows); Result->SetNumberField(TEXT("total"), All.Num()); Result->SetNumberField(TEXT("offset"), Offset); Result->SetBoolField(TEXT("dirty"), Asset->GetOutermost()->IsDirty()); return FCyUEResult::Ok(Result);
}
FCyUEResult Create(const FCyUEContext&, const FObject& Args)
{
    const FString Path = S(Args, TEXT("path"));
    if (!Path.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Path) || FPackageName::DoesPackageExist(Path) || FindPackage(nullptr, *Path)) return Fail(TEXT("Use a new /Game/ package path."));
    UObject* Asset = S(Args, TEXT("kind")) == TEXT("material") ? static_cast<UObject*>(NewObject<UMaterial>(CreatePackage(*Path), *FPackageName::GetLongPackageAssetName(Path), RF_Public | RF_Standalone | RF_Transactional)) : static_cast<UObject*>(NewObject<UMaterialFunction>(CreatePackage(*Path), *FPackageName::GetLongPackageAssetName(Path), RF_Public | RF_Standalone | RF_Transactional));
    FAssetRegistryModule::AssetCreated(Asset); Asset->MarkPackageDirty();
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("asset"), Asset->GetPathName()); Result->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(Result);
}
FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    UObject* Asset = Load(S(Args, TEXT("asset"))); if (!GraphAsset(Asset)) return Fail(TEXT("asset must identify a Material or MaterialFunction."));
    const FString Problem = CyUESpecializedTools::EditProblem(Asset); if (!Problem.IsEmpty()) return Fail(Problem);
    auto* Material = Cast<UMaterial>(Asset); auto* Function = Cast<UMaterialFunction>(Asset); auto All = Nodes(Asset);
    const FString Action = S(Args, TEXT("action")); auto* Node = Find(All, S(Args, TEXT("node"))); auto* Source = Find(All, S(Args, TEXT("sourceNode")));
    UClass* Class = nullptr; UMaterialFunctionInterface* Called = nullptr; FExpressionInput* Input = nullptr;
    const int32 InputIndex = Args->HasField(TEXT("input")) ? Args->GetIntegerField(TEXT("input")) : 0, OutputIndex = Args->HasField(TEXT("sourceOutput")) ? Args->GetIntegerField(TEXT("sourceOutput")) : 0;
    if (Action == TEXT("add_node")) {
        Class = Cast<UClass>(Load(S(Args, TEXT("class"))));
        if (!Class || !Class->IsChildOf(UMaterialExpression::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return Fail(TEXT("class must identify a concrete MaterialExpression. Discover subclasses with ue_reflection_search."));
    } else if (Action != TEXT("layout") && Action != TEXT("update")) {
        if (!Node) return Fail(TEXT("Choose a node from this asset's graph inspection."));
        if (Action == TEXT("connect") || Action == TEXT("disconnect")) {
            Input = Node->GetInput(InputIndex); if (!Input) return Fail(TEXT("input must identify an existing input index."));
            if (Action == TEXT("connect") && (!Source || !Source->GetOutputs().IsValidIndex(OutputIndex) || Source == Node)) return Fail(TEXT("Choose a distinct source node and valid output."));
        } else if (Action == TEXT("set_function")) {
            Called = Cast<UMaterialFunctionInterface>(Load(S(Args, TEXT("function"))));
            if (!Cast<UMaterialExpressionMaterialFunctionCall>(Node) || !Called || Called == Function) return Fail(TEXT("Choose a MaterialFunctionCall node and a different MaterialFunctionInterface."));
        } else if (Action != TEXT("move_node") && Action != TEXT("remove_node")) return Fail(TEXT("Unsupported material graph action."));
    }
    if (Action == TEXT("update")) {
        if (Function) UMaterialEditingLibrary::UpdateMaterialFunction(Function); else UMaterialEditingLibrary::RecompileMaterial(Material);
    } else {
        FScopedTransaction Transaction(NSLOCTEXT("CyUE", "MaterialGraphExtended", "Edit material or material function graph")); Asset->Modify(); for (auto* Existing : All) Existing->Modify();
        if (Action == TEXT("add_node")) {
            const int32 X = Args->HasField(TEXT("x")) ? Args->GetIntegerField(TEXT("x")) : 0, Y = Args->HasField(TEXT("y")) ? Args->GetIntegerField(TEXT("y")) : 0;
            Node = Function ? UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class, X, Y) : UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
            if (!Node) { Transaction.Cancel(); return Fail(TEXT("Unreal refused expression creation.")); } Node->SetFlags(RF_Transactional);
        } else if (Action == TEXT("remove_node")) {
            if (Function) UMaterialEditingLibrary::DeleteMaterialExpressionInFunction(Function, Node); else UMaterialEditingLibrary::DeleteMaterialExpression(Material, Node); Node = nullptr;
        } else if (Action == TEXT("move_node")) { Node->MaterialExpressionEditorX = Args->HasField(TEXT("x")) ? Args->GetIntegerField(TEXT("x")) : Node->MaterialExpressionEditorX; Node->MaterialExpressionEditorY = Args->HasField(TEXT("y")) ? Args->GetIntegerField(TEXT("y")) : Node->MaterialExpressionEditorY; }
        else if (Action == TEXT("connect")) Input->Connect(OutputIndex, Source);
        else if (Action == TEXT("disconnect")) Input->Expression = nullptr;
        else if (Action == TEXT("set_function")) { if (!CastChecked<UMaterialExpressionMaterialFunctionCall>(Node)->SetMaterialFunction(Called)) return Fail(TEXT("Unreal refused the function assignment (including recursive function dependencies).")); }
        else if (Action == TEXT("layout")) { if (Function) UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function); else UMaterialEditingLibrary::LayoutMaterialExpressions(Material); }
    }
    Asset->MarkPackageDirty(); auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("asset"), Asset->GetPathName()); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresUpdate"), Action != TEXT("update")); if (Node) Result->SetObjectField(TEXT("node"), Row(Node)); return FCyUEResult::Ok(Result);
}
FCyUEResult StaticSwitch(const FCyUEContext&, const FObject& Args)
{
    auto* Instance = Cast<UMaterialInstanceConstant>(Load(S(Args, TEXT("instance")))); if (!Instance) return Fail(TEXT("Choose a MaterialInstanceConstant."));
    const FString Problem = CyUESpecializedTools::EditProblem(Instance); if (!Problem.IsEmpty()) return Fail(Problem);
    TArray<FMaterialParameterInfo> Infos; TArray<FGuid> Ids; Instance->GetAllStaticSwitchParameterInfo(Infos, Ids);
    const FString Name = S(Args, TEXT("parameter")); const int32 Index = Args->HasField(TEXT("index")) ? Args->GetIntegerField(TEXT("index")) : INDEX_NONE;
    const FString Association = S(Args, TEXT("association")); const auto A = Association == TEXT("layer") ? EMaterialParameterAssociation::LayerParameter : Association == TEXT("blend") ? EMaterialParameterAssociation::BlendParameter : EMaterialParameterAssociation::GlobalParameter;
    const FMaterialParameterInfo Parameter(*Name, A, Index); if (!Infos.Contains(Parameter)) return Fail(TEXT("Static switch parameter not found with this name/association/index."));
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "StaticSwitch", "Set material instance static switch")); Instance->Modify();
    FStaticParameterSet Parameters;
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 1
    Parameters = Instance->GetStaticParameters();
#else
    Instance->GetStaticParameterValues(Parameters);
#endif
    FStaticSwitchParameter* Switch = Parameters.StaticSwitchParameters.FindByPredicate([&](const FStaticSwitchParameter& P) { return P.ParameterInfo == Parameter; });
    const bool Override = B(Args, TEXT("override"), true);
    if (Switch) { Switch->Value = B(Args, TEXT("value")); Switch->bOverride = Override; }
    else Parameters.StaticSwitchParameters.Add(FStaticSwitchParameter(Parameter, B(Args, TEXT("value")), Override, Ids[Infos.IndexOfByKey(Parameter)]));
    Instance->UpdateStaticPermutation(Parameters);
    UMaterialEditingLibrary::UpdateMaterialInstance(Instance); Instance->MarkPackageDirty(); auto Result = MakeShared<FJsonObject>(); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("value"), B(Args, TEXT("value"))); return FCyUEResult::Ok(Result);
}
}
void Register()
{
    using namespace CyUEEditorToolSupport;
    Add(Owner, TEXT("ue_material_graph_inspect"), TEXT("Inspect every top-level expression class in a Material or MaterialFunction, with stable object paths, positions, numbered inputs/outputs and links. Use reflection tools on returned expression objects for detailed typed properties, including texture/function/custom expression settings."), TEXT("\"asset\":") + Str() + TEXT(",") + Paging(), TEXT("\"asset\""), false, false, false, Inspect, TEXT("Inspection only; may load the requested asset."));
    Add(Owner, TEXT("ue_material_asset_create"), TEXT("Create a new unsaved Material or MaterialFunction in /Game without overwriting existing packages. The asset belongs to the project and survives task cleanup."), TEXT("\"path\":") + Str() + TEXT(",\"kind\":{\"type\":\"string\",\"enum\":[\"material\",\"function\"]}"), TEXT("\"path\",\"kind\""), true, false, false, Create, TEXT("New project-owned unsaved asset; no guaranteed Undo or automatic save."));
    Add(Owner, TEXT("ue_material_graph_edit"), TEXT("Edit a Material or MaterialFunction using native material editing APIs: add any concrete MaterialExpression class, move/remove nodes, connect/disconnect numbered inputs, assign a MaterialFunctionCall, layout, or update/recompile. Close the asset editor first. Node properties are editable through ue_reflection_set. Compile/update separately. No save."),
        TEXT("\"asset\":") + Str() + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"add_node\",\"move_node\",\"remove_node\",\"connect\",\"disconnect\",\"set_function\",\"layout\",\"update\"]},\"class\":") + Str() + TEXT(",\"node\":") + Str() + TEXT(",\"sourceNode\":") + Str() + TEXT(",\"function\":") + Str() + TEXT(",\"input\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":199},\"sourceOutput\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":199},\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000}"),
        TEXT("\"asset\",\"action\""), true, false, false, Edit, TEXT("Graph edits record editor transactions; update/recompile and shader jobs have no Undo guarantee. No automatic save."));
    Add(Owner, TEXT("ue_material_static_switch_set"), TEXT("Set/reset an existing static switch override on a MaterialInstanceConstant by exact name/association/index. Supports global, layer and blend parameters. override=false resets the local override. Requires the asset editor closed. Native static permutation/shader updates may be asynchronous. No save."),
        TEXT("\"instance\":") + Str() + TEXT(",\"parameter\":") + Str() + TEXT(",\"value\":{\"type\":\"boolean\"},\"override\":{\"type\":\"boolean\"},\"association\":{\"type\":\"string\",\"enum\":[\"global\",\"layer\",\"blend\"]},\"index\":{\"type\":\"integer\",\"minimum\":-1,\"maximum\":1024}"), TEXT("\"instance\",\"parameter\",\"value\""), true, true, false, StaticSwitch);
    FCyUEMCPCoreModule::Get().Registry.SetOwnerAvailability(Owner, [](const FString& Op) { return CyUEEditorSupports::IsAvailable(Op == TEXT("ue_material_static_switch_set") ? TEXT("material_instance") : TEXT("material")) ? FString() : TEXT("Material support is disabled/unavailable."); });
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
#else
void CyUEMaterialGraphExtensions::Register() {}
void CyUEMaterialGraphExtensions::Unregister() {}
#endif
