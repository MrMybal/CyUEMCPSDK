// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUENiagaraExtensions.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEEditorSupports.h"
#if CYUE_WITH_NIAGARA
#include "CyUESpecializedTools.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraSimulationStageBase.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraNodeInput.h"
#include "ScopedTransaction.h"
#include "Runtime/Launch/Resources/Version.h"

namespace CyUENiagaraExtensions
{
FORCENOINLINE void NotifySourceChanged(UNiagaraScriptSourceBase* Source, const FString& Reason)
{
    if (Source) Source->MarkNotSynchronized(Reason);
}
namespace
{
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.NiagaraExtensions"));
const FNiagaraEmitterHandle* Handle(UNiagaraSystem* System, const FString& Guid)
{
    if (!System) return nullptr;
    for (const auto& H : System->GetEmitterHandles()) if (Id(H.GetId()) == Guid) return &H;
    return nullptr;
}
FObject ObjectRow(UObject* Object)
{
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("object"), Object->GetPathName()); Result->SetStringField(TEXT("class"), Object->GetClass()->GetPathName()); return Result;
}
FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* System = Cast<UNiagaraSystem>(Load(S(Args, TEXT("system")))); auto* H = Handle(System, S(Args, TEXT("emitter"))); if (!H) return Fail(TEXT("Choose an emitter handle GUID from ue_niagara_inspect."));
#if ENGINE_MAJOR_VERSION >= 5
    auto* Data = H->GetEmitterData(); UNiagaraEmitter* Emitter = H->GetInstance().Emitter;
#else
    auto* Data = H->GetInstance(); UNiagaraEmitter* Emitter = H->GetInstance();
#endif
    if (!Data || !Emitter) return Fail(TEXT("Emitter data is unavailable (for example a stateless emitter)."));
    FValues Renderers, Stages;
    for (UNiagaraRendererProperties* Renderer : Data->GetRenderers()) if (Renderer) { auto R = ObjectRow(Renderer); R->SetBoolField(TEXT("enabled"), Renderer->GetIsEnabled()); Push(Renderers, R); }
    for (UNiagaraSimulationStageBase* Stage : Data->GetSimulationStages()) if (Stage) { auto R = ObjectRow(Stage); R->SetBoolField(TEXT("enabled"), Stage->bEnabled); if (Stage->Script) { R->SetStringField(TEXT("script"), Stage->Script->GetPathName()); R->SetStringField(TEXT("usageId"), Id(Stage->Script->GetUsageId())); } Push(Stages, R); }
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("system"), System->GetPathName()); Result->SetStringField(TEXT("emitter"), Id(H->GetId())); Result->SetStringField(TEXT("object"), Emitter->GetPathName()); Result->SetArrayField(TEXT("renderers"), Renderers); Result->SetArrayField(TEXT("simulationStages"), Stages);
    if (auto* Source = Cast<UNiagaraScriptSource>(Data->GraphSource)) if (Source->NodeGraph) Result->SetStringField(TEXT("graph"), Source->NodeGraph->GetPathName());
    return FCyUEResult::Ok(Result);
}
FCyUEResult Edit(const FCyUEContext& Context, const FObject& Args)
{
    auto* System = Cast<UNiagaraSystem>(Load(S(Args, TEXT("system")))); auto* H = Handle(System, S(Args, TEXT("emitter"))); if (!H) return Fail(TEXT("Choose an emitter handle GUID from ue_niagara_inspect."));
    const FString Problem = CyUESpecializedTools::EditProblem(System); if (!Problem.IsEmpty()) return Fail(Problem);
#if ENGINE_MAJOR_VERSION >= 5
    auto* Data = H->GetEmitterData(); auto Instance = H->GetInstance(); UNiagaraEmitter* Emitter = Instance.Emitter;
#else
    auto* Data = H->GetInstance(); UNiagaraEmitter* Emitter = H->GetInstance();
#endif
    if (!Data || !Emitter) return Fail(TEXT("Editable emitter data is unavailable."));
    const FString Action = S(Args, TEXT("action")), Kind = S(Args, TEXT("kind")); const bool RendererKind = Kind == TEXT("renderer");
    UObject* Target = nullptr;
    if (RendererKind) { for (UNiagaraRendererProperties* R : Data->GetRenderers()) if (R && R->GetPathName() == S(Args, TEXT("object"))) Target = R; }
    else { for (UNiagaraSimulationStageBase* Sg : Data->GetSimulationStages()) if (Sg && Sg->GetPathName() == S(Args, TEXT("object"))) Target = Sg; }
    UClass* Class = nullptr; UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(Data->GraphSource);
    if (Action == TEXT("add")) {
        Class = Cast<UClass>(Load(S(Args, TEXT("class")))); UClass* Base = RendererKind ? UNiagaraRendererProperties::StaticClass() : UNiagaraSimulationStageBase::StaticClass();
        if (!Class || !Class->IsChildOf(Base) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated)) return Fail(TEXT("Choose a concrete renderer/simulation-stage class through reflection search."));
        if (!RendererKind && (!Source || !Source->NodeGraph)) return Fail(TEXT("A simulation stage requires a source graph."));
    } else if (!Target) return Fail(TEXT("object must belong to this emitter's selected renderer/stage collection."));
    if (Action != TEXT("add") && Action != TEXT("remove") && Action != TEXT("set_enabled") && Action != TEXT("move")) return Fail(TEXT("Unsupported emitter object action."));
    const int32 Count = RendererKind ? Data->GetRenderers().Num() : Data->GetSimulationStages().Num(), Index = Args->HasField(TEXT("index")) ? Args->GetIntegerField(TEXT("index")) : -1;
    if (Action == TEXT("move") && (Index < 0 || Index >= Count)) return Fail(TEXT("index must be an existing collection position."));
#if ENGINE_MAJOR_VERSION < 5
    if (Action == TEXT("move")) return Fail(TEXT("Emitter renderer/stage reordering requires the versioned UE5 emitter adapter."));
#endif
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "NiagaraEmitterObjects", "Edit Niagara renderer or simulation stage")); System->Modify(); Emitter->Modify(); if (Target) Target->Modify();
    if (Source) { Source->Modify(); if (Source->NodeGraph) Source->NodeGraph->Modify(); }
    if (Action == TEXT("add")) {
        Target = NewObject<UObject>(Emitter, Class, NAME_None, RF_Transactional);
        if (!RendererKind) {
            auto* Stage = CastChecked<UNiagaraSimulationStageBase>(Target); Stage->Script = NewObject<UNiagaraScript>(Stage, NAME_None, RF_Transactional); Stage->Script->SetUsage(ENiagaraScriptUsage::ParticleSimulationStageScript); Stage->Script->SetUsageId(Stage->GetMergeId()); Stage->Script->SetLatestSource(Source);
        }
    }
    if (auto* Renderer = Cast<UNiagaraRendererProperties>(Target)) {
#if ENGINE_MAJOR_VERSION >= 5
        if (Action == TEXT("add")) Emitter->AddRenderer(Renderer, Instance.Version);
        else if (Action == TEXT("remove")) Emitter->RemoveRenderer(Renderer, Instance.Version);
        else if (Action == TEXT("move")) Emitter->MoveRenderer(Renderer, Index, Instance.Version);
#else
        if (Action == TEXT("add")) Emitter->AddRenderer(Renderer); else if (Action == TEXT("remove")) Emitter->RemoveRenderer(Renderer);
#endif
        if (Action == TEXT("set_enabled")) Renderer->SetIsEnabled(B(Args, TEXT("enabled")));
    } else if (auto* Stage = Cast<UNiagaraSimulationStageBase>(Target)) {
#if ENGINE_MAJOR_VERSION >= 5
        if (Action == TEXT("add")) Emitter->AddSimulationStage(Stage, Instance.Version);
        else if (Action == TEXT("remove")) Emitter->RemoveSimulationStage(Stage, Instance.Version);
        else if (Action == TEXT("move")) Emitter->MoveSimulationStageToIndex(Stage, Index, Instance.Version);
#else
        if (Action == TEXT("add")) Emitter->AddSimulationStage(Stage); else if (Action == TEXT("remove")) Emitter->RemoveSimulationStage(Stage);
#endif
        if (Action == TEXT("add")) {
            // Build a minimal pass-through stage with public graph/node APIs. The engine's
            // stack reset utility is not exported by installed Editor DLLs.
            UNiagaraGraph* Graph = Source->NodeGraph;
            auto* Input = NewObject<UNiagaraNodeInput>(Graph, NAME_None, RF_Transactional);
            Input->Input = FNiagaraVariable(FNiagaraTypeDefinition::GetParameterMapDef(), TEXT("Map")); Input->Usage = ENiagaraInputNodeUsage::Parameter;
            auto* Output = NewObject<UNiagaraNodeOutput>(Graph, NAME_None, RF_Transactional);
            Output->SetUsage(ENiagaraScriptUsage::ParticleSimulationStageScript); Output->SetUsageId(Stage->Script->GetUsageId()); Output->Outputs.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetParameterMapDef(), TEXT("Map")));
            Graph->AddNode(Input, false, false); Input->CreateNewGuid(); Input->PostPlacedNewNode(); Input->AllocateDefaultPins();
            Graph->AddNode(Output, false, false); Output->CreateNewGuid(); Output->PostPlacedNewNode(); Output->AllocateDefaultPins(); Output->NodePosX = 400;
            UEdGraphPin* From = nullptr; UEdGraphPin* To = nullptr;
            for (auto* P : Input->Pins) if (P && P->Direction == EGPD_Output) From = P;
            for (auto* P : Output->Pins) if (P && P->Direction == EGPD_Input) To = P;
            if (!From || !To || !Graph->GetSchema()->TryCreateConnection(From, To)) return FCyUEResult::Error(TEXT("StageGraphFailed"), TEXT("The stage was created but its initial graph could not be linked; inspect or Undo."));
            NotifySourceChanged(Source, TEXT("MCP added simulation stage")); Graph->NotifyGraphChanged();
        }
        if (Action == TEXT("remove") && Source && Source->NodeGraph && Stage->Script) {
            // Traverse public pins, preserving any dependency also used outside this stage.
            TSet<UEdGraphNode*> Reachable; TArray<UEdGraphNode*> Pending;
            for (UEdGraphNode* N : Source->NodeGraph->Nodes) if (auto* Output = Cast<UNiagaraNodeOutput>(N)) if (Output->GetUsage() == ENiagaraScriptUsage::ParticleSimulationStageScript && Output->GetUsageId() == Stage->Script->GetUsageId()) Pending.Add(Output);
            while (Pending.Num()) { auto* N = Pending.Pop(); if (Reachable.Contains(N)) continue; Reachable.Add(N); for (auto* P : N->Pins) if (P && P->Direction == EGPD_Input) for (auto* Link : P->LinkedTo) if (Link) Pending.Add(Link->GetOwningNode()); }
            TSet<UEdGraphNode*> Shared;
            for (auto* N : Reachable) for (auto* P : N->Pins) if (P && P->Direction == EGPD_Output) for (auto* Link : P->LinkedTo) if (Link && !Reachable.Contains(Link->GetOwningNode())) Pending.Add(N);
            while (Pending.Num()) { auto* N = Pending.Pop(); if (Shared.Contains(N)) continue; Shared.Add(N); for (auto* P : N->Pins) if (P && P->Direction == EGPD_Input) for (auto* Link : P->LinkedTo) if (Link && Reachable.Contains(Link->GetOwningNode())) Pending.Add(Link->GetOwningNode()); }
            for (auto* N : Reachable) if (!Shared.Contains(N)) { N->Modify(); N->DestroyNode(); }
            NotifySourceChanged(Source, TEXT("MCP removed simulation stage")); Source->NodeGraph->NotifyGraphChanged();
        }
        if (Action == TEXT("set_enabled")) Stage->SetEnabled(B(Args, TEXT("enabled")));
    }
    System->MarkPackageDirty(); auto Result = Inspect(Context, Args); if (Result.Value) { Result.Value->SetBoolField(TEXT("saved"), false); Result.Value->SetBoolField(TEXT("requiresCompile"), true); if (Action != TEXT("remove")) Result.Value->SetStringField(TEXT("editedObject"), Target->GetPathName()); } return Result;
}
}
void Register()
{
    using namespace CyUEEditorToolSupport; const FString Target = TEXT("\"system\":") + Str() + TEXT(",\"emitter\":") + Str();
    Add(Owner, TEXT("ue_niagara_emitter_objects"), TEXT("Inspect native renderer and simulation-stage objects on an exact emitter version in a Niagara System. Returns object/class paths, enabled states and stage script IDs. Use reflection describe/get/set for detailed typed renderer/stage settings; compile explicitly after editing."), Target, TEXT("\"system\",\"emitter\""), false, false, false, Inspect, TEXT("Inspection only; may load the requested System."));
    Add(Owner, TEXT("ue_niagara_emitter_object_edit"), TEXT("Add/remove/enable/reorder a renderer or simulation stage through native Niagara emitter APIs. Supply kind, emitter GUID, action, class for add or object from inspection for edits. Stage creation initializes a native simulation-stage script/output. move requires UE5. Close the Niagara editor first. Changes need explicit Niagara compilation; no save or rendering guarantee."),
        Target + TEXT(",\"kind\":{\"type\":\"string\",\"enum\":[\"renderer\",\"simulation_stage\"]},\"action\":{\"type\":\"string\",\"enum\":[\"add\",\"remove\",\"set_enabled\",\"move\"]},\"class\":") + Str() + TEXT(",\"object\":") + Str() + TEXT(",\"enabled\":{\"type\":\"boolean\"},\"index\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":4095}"), TEXT("\"system\",\"emitter\",\"kind\",\"action\""), true, true, false, Edit);
    FCyUEMCPCoreModule::Get().Registry.SetOwnerAvailability(Owner, [](const FString&) { return CyUEEditorSupports::IsAvailable(TEXT("niagara")) ? FString() : TEXT("Niagara support is disabled/unavailable."); });
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
#else
void CyUENiagaraExtensions::Register() {}
void CyUENiagaraExtensions::Unregister() {}
#endif
