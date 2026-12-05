// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUEBridge.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEEditorSupports.h"
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_DEV_AUTOMATION_TESTS
#if CYUE_WITH_MATERIAL_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialExpression.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyMaterialGraphCoverage, "CyUEMCP.Coverage.MaterialFunctions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyMaterialGraphCoverage::RunTest(const FString&)
{
    using namespace CyUEEditorToolSupport;
    if (!FCyUEBridgeModule::Get().Start()) return false;
    UPackage* Package = CreatePackage(*(TEXT("/Temp/CyFunctionCoverage_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    TStrongObjectPtr<UMaterialFunction> Function(NewObject<UMaterialFunction>(Package, TEXT("Function"), RF_Public | RF_Standalone | RF_Transactional));
    TStrongObjectPtr<UMaterial> Material(NewObject<UMaterial>(Package, TEXT("Material"), RF_Public | RF_Standalone | RF_Transactional));
    struct FRestore { UPackage* Package; ~FRestore() { Package->SetDirtyFlag(false); } } Restore{Package};
    auto Run = [&](UObject* Asset, const FString& Fields) { auto P = CyUEJson::Parse(TEXT("{\"asset\":\"") + Asset->GetPathName() + TEXT("\",") + Fields + TEXT("}")); auto R = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_material_graph_edit"), {}, P.ToSharedRef(), true); if (!R.Value) AddError(R.Code + TEXT(": ") + R.Message); return R; };
    auto Constant = Run(Function.Get(), TEXT("\"action\":\"add_node\",\"class\":\"/Script/Engine.MaterialExpressionConstant\""));
    auto Output = Run(Function.Get(), TEXT("\"action\":\"add_node\",\"class\":\"/Script/Engine.MaterialExpressionFunctionOutput\""));
    if (!Constant.Value || !Output.Value) return false;
    const FString ConstantName = Constant.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("node"));
    const FString OutputName = Output.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("node"));
    auto Connected = Run(Function.Get(), TEXT("\"action\":\"connect\",\"sourceNode\":\"") + ConstantName + TEXT("\",\"node\":\"") + OutputName + TEXT("\",\"input\":0,\"sourceOutput\":0"));
    TestTrue(TEXT("A real MaterialFunction graph accepts native expression links"), Connected.Value.IsValid());
    auto Property = CyUEJson::Parse(TEXT("{\"object\":\"") + Constant.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("object")) + TEXT("\",\"property\":\"R\",\"value\":0.75}"));
    auto Set = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_reflection_set"), {}, Property.ToSharedRef(), true);
    TestTrue(TEXT("Reflected typed editing works on function-owned expression objects"), Set.Value.IsValid());
    auto Call = Run(Material.Get(), TEXT("\"action\":\"add_node\",\"class\":\"/Script/Engine.MaterialExpressionMaterialFunctionCall\""));
    if (!Call.Value) return false;
    auto Assigned = Run(Material.Get(), TEXT("\"action\":\"set_function\",\"node\":\"") + Call.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("node")) + TEXT("\",\"function\":\"") + Function->GetPathName() + TEXT("\""));
    TestTrue(TEXT("Native function-call expression references the real MaterialFunction"), Assigned.Value.IsValid());
    auto P = CyUEJson::Parse(TEXT("{\"asset\":\"") + Function->GetPathName() + TEXT("\"}"));
    auto Inspected = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_material_graph_inspect"), {}, P.ToSharedRef(), false);
    TestTrue(TEXT("MaterialFunction inspector sees both expression classes"), Inspected.Value && Inspected.Value->GetIntegerField(TEXT("total")) == 2);
    Function->ClearFlags(RF_Standalone); Material->ClearFlags(RF_Standalone); return !HasAnyErrors();
}
#endif
#if CYUE_WITH_NIAGARA
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeCustomHlsl.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraSimulationStageBase.h"
#include "UObject/UnrealType.h"
#include "CyUEWorldFixturesTests.inl"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyNiagaraGraphCoverage, "CyUEMCP.Coverage.NiagaraObjectsAndGraphs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyNiagaraGraphCoverage::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start()) return false;
    if (!CyUEEditorSupports::IsAvailable(TEXT("niagara"))) return true;
    auto* Template = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));
    if (!Template) { AddError(TEXT("Niagara Fountain fixture is unavailable.")); return false; }
    UPackage* Package = CreatePackage(*(TEXT("/Temp/CyEmitterCoverage_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    TStrongObjectPtr<UNiagaraSystem> System(CyUEWorldFixtures::CreateSystem(Package, TEXT("System"))); if (!System) return false;
#if ENGINE_MAJOR_VERSION >= 5
    FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template, Template->GetExposedVersion().VersionGuid);
#else
    FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template);
#endif
    const auto& H = System->GetEmitterHandles()[0];
#if ENGINE_MAJOR_VERSION >= 5
    auto* Data = H.GetEmitterData();
#else
    auto* Data = H.GetInstance();
#endif
    struct FRestore { UNiagaraSystem* Asset; ~FRestore() { Asset->GetOutermost()->SetDirtyFlag(false); } } Restore{System.Get()};
    auto Run = [&](const FString& Fields) { auto P = CyUEJson::Parse(TEXT("{\"system\":\"") + System->GetPathName() + TEXT("\",\"emitter\":\"") + H.GetId().ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\",") + Fields + TEXT("}")); auto R = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_niagara_emitter_object_edit"), {}, P.ToSharedRef(), true); if (!R.Value) AddError(R.Code + TEXT(": ") + R.Message); return R; };
    const int32 Renderers = Data->GetRenderers().Num();
    auto Added = Run(TEXT("\"kind\":\"renderer\",\"action\":\"add\",\"class\":\"/Script/Niagara.NiagaraSpriteRendererProperties\""));
    if (!Added.Value) return false;
    TestEqual(TEXT("Native renderer was added to the selected emitter"), Data->GetRenderers().Num(), Renderers + 1);
    const FString Renderer = Added.Value->GetStringField(TEXT("editedObject"));
    Run(TEXT("\"kind\":\"renderer\",\"action\":\"set_enabled\",\"object\":\"") + Renderer + TEXT("\",\"enabled\":false"));
    TestFalse(TEXT("Renderer enabled state really changed"), Data->GetRenderers().Last()->GetIsEnabled());
    Run(TEXT("\"kind\":\"renderer\",\"action\":\"remove\",\"object\":\"") + Renderer + TEXT("\""));
    TestEqual(TEXT("Renderer removed through emitter API"), Data->GetRenderers().Num(), Renderers);
    auto Stage = Run(TEXT("\"kind\":\"simulation_stage\",\"action\":\"add\",\"class\":\"/Script/Niagara.NiagaraSimulationStageGeneric\""));
    if (!Stage.Value) return false;
    TestTrue(TEXT("Simulation stage has its real initialized script"), Data->GetSimulationStages().Num() > 0 && Data->GetSimulationStages().Last()->Script != nullptr);
    Run(TEXT("\"kind\":\"simulation_stage\",\"action\":\"remove\",\"object\":\"") + Stage.Value->GetStringField(TEXT("editedObject")) + TEXT("\""));
    auto* Source = CastChecked<UNiagaraScriptSource>(Data->GraphSource); UNiagaraGraph* Graph = Source->NodeGraph;
    auto* Custom = NewObject<UNiagaraNodeCustomHlsl>(Graph, NAME_None, RF_Transactional); Custom->Signature.Name = TEXT("CoverageHlsl"); Custom->Signature.Inputs.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("A"))); Custom->Signature.Outputs.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("Result")));
    Graph->AddNode(Custom, false, false); Custom->CreateNewGuid(); Custom->PostPlacedNewNode(); Custom->AllocateDefaultPins();
    auto P = CyUEJson::Parse(TEXT("{\"graph\":\"") + Graph->GetPathName() + TEXT("\",\"action\":\"set_custom_hlsl\",\"node\":\"") + Custom->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\",\"value\":\"Result = A * 2.0;\"}"));
    auto Edited = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_niagara_graph_edit"), {}, P.ToSharedRef(), true);
    auto* Code = FindFProperty<FStrProperty>(Custom->GetClass(), TEXT("CustomHlsl"));
    TestTrue(TEXT("Existing Custom HLSL source changes through native graph adapter"), Edited.Value && Code && Code->GetPropertyValue_InContainer(Custom) == TEXT("Result = A * 2.0;"));
    GEditor->UndoTransaction(); TestTrue(TEXT("Custom HLSL change is undoable"), Code && Code->GetPropertyValue_InContainer(Custom) != TEXT("Result = A * 2.0;"));
    return !HasAnyErrors();
}
#endif
#endif
