// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUENiagaraGraphExtensions.h"
#include "CyUENiagaraExtensions.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEEditorSupports.h"
#if CYUE_WITH_NIAGARA
#include "CyUESpecializedTools.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNode.h"
#include "NiagaraNodeCustomHlsl.h"
#include "ScopedTransaction.h"
#include "UObject/UnrealType.h"
namespace CyUENiagaraGraphExtensions
{
namespace
{
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.NiagaraGraphExtensions"));
UNiagaraGraph* Graph(const FObject& Args)
{
    const FString Path = S(Args, TEXT("graph"));
    if (!Path.IsEmpty() && Path.Len() <= 1024) return FindObject<UNiagaraGraph>(nullptr, *Path);
    if (auto* Script = Cast<UNiagaraScript>(Load(S(Args, TEXT("script"))))) if (auto* Source = Cast<UNiagaraScriptSource>(Script->GetLatestSource())) return Source->NodeGraph;
    return nullptr;
}
FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* G = Graph(Args); if (!G) return Fail(TEXT("Supply a loaded graph object path from emitter inspection, or a Niagara script asset."));
    int32 Offset = Args->HasField(TEXT("offset")) ? Args->GetIntegerField(TEXT("offset")) : 0, Limit = Args->HasField(TEXT("limit")) ? Args->GetIntegerField(TEXT("limit")) : 100;
    FValues Rows;
    for (int32 I = Offset; I < G->Nodes.Num() && I - Offset < Limit; ++I) {
        UEdGraphNode* N = G->Nodes[I]; if (!N) continue;
        auto R = MakeShared<FJsonObject>(); R->SetStringField(TEXT("node"), Id(N->NodeGuid)); R->SetStringField(TEXT("object"), N->GetPathName()); R->SetStringField(TEXT("class"), N->GetClass()->GetPathName()); R->SetNumberField(TEXT("x"), N->NodePosX); R->SetNumberField(TEXT("y"), N->NodePosY); FValues Pins;
        for (auto* P : N->Pins) if (P) {
            auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("pin"), Id(P->PinId)); V->SetStringField(TEXT("name"), P->PinName.ToString()); V->SetStringField(TEXT("direction"), P->Direction == EGPD_Input ? TEXT("input") : TEXT("output")); V->SetStringField(TEXT("category"), P->PinType.PinCategory.ToString()); V->SetStringField(TEXT("typeObject"), P->PinType.PinSubCategoryObject.IsValid() ? P->PinType.PinSubCategoryObject->GetPathName() : FString()); V->SetStringField(TEXT("default"), P->DefaultValue.Left(8192));
            FValues Links; for (auto* L : P->LinkedTo) if (L) { auto Link = MakeShared<FJsonObject>(); Link->SetStringField(TEXT("node"), Id(L->GetOwningNode()->NodeGuid)); Link->SetStringField(TEXT("pin"), Id(L->PinId)); Push(Links, Link); } V->SetArrayField(TEXT("links"), Links); Push(Pins, V);
        }
        R->SetArrayField(TEXT("pins"), Pins);
        if (N->IsA<UNiagaraNodeCustomHlsl>()) if (auto* P = FindFProperty<FStrProperty>(N->GetClass(), TEXT("CustomHlsl"))) R->SetStringField(TEXT("hlsl"), P->GetPropertyValue_InContainer(N).Left(262144));
        Push(Rows, R);
    }
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("graph"), G->GetPathName()); Result->SetArrayField(TEXT("nodes"), Rows); Result->SetNumberField(TEXT("total"), G->Nodes.Num()); Result->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(Result);
}
FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* G = Graph(Args); auto* Source = G ? G->GetTypedOuter<UNiagaraScriptSource>() : nullptr;
    UObject* Asset = G ? static_cast<UObject*>(G->GetTypedOuter<UNiagaraSystem>()) : nullptr;
    if (!Asset && G) Asset = G->GetTypedOuter<UNiagaraEmitter>(); if (!Asset && G) Asset = G->GetTypedOuter<UNiagaraScript>();
    if (!G || !Source || !Asset || !G->bEditable) return Fail(TEXT("Choose an editable source graph belonging to a Niagara asset."));
    const FString Problem = CyUESpecializedTools::EditProblem(Asset); if (!Problem.IsEmpty()) return Fail(Problem);
    const FString Action = S(Args, TEXT("action")); UNiagaraNode* Node = nullptr; UNiagaraNode* Other = nullptr;
    for (UEdGraphNode* N : G->Nodes) if (auto* Ni = Cast<UNiagaraNode>(N)) { if (Id(Ni->NodeGuid) == S(Args, TEXT("node"))) Node = Ni; if (Id(Ni->NodeGuid) == S(Args, TEXT("targetNode"))) Other = Ni; }
    if (!Node) return Fail(TEXT("Choose a node GUID from Niagara graph inspection."));
    UEdGraphPin* Pin = nullptr; UEdGraphPin* Target = nullptr; FStrProperty* Code = nullptr;
    if (Action == TEXT("set_custom_hlsl")) {
        Code = Node->IsA<UNiagaraNodeCustomHlsl>() ? FindFProperty<FStrProperty>(Node->GetClass(), TEXT("CustomHlsl")) : nullptr;
        if (!Code || !Args->HasTypedField<EJson::String>(TEXT("value"))) return Fail(TEXT("Choose an existing Custom HLSL node and supply value as source text."));
    } else if (Action == TEXT("remove_node")) { if (!Node->CanUserDeleteNode()) return Fail(TEXT("Required input/output nodes cannot be removed.")); }
    else if (Action != TEXT("move_node")) {
        for (auto* P : Node->Pins) if (P && Id(P->PinId) == S(Args, TEXT("pin"))) Pin = P;
        if (!Pin || Pin->bOrphanedPin) return Fail(TEXT("Choose a current pin GUID."));
        if (Action == TEXT("set_default")) {
            if (Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() || Pin->bDefaultValueIsReadOnly || Pin->bDefaultValueIsIgnored) return Fail(TEXT("Choose an unlinked editable input."));
            const FString Invalid = G->GetSchema()->IsPinDefaultValid(Pin, S(Args, TEXT("value")), nullptr, FText::GetEmpty()); if (!Invalid.IsEmpty()) return Fail(Invalid);
        } else if (Action == TEXT("connect") || Action == TEXT("disconnect")) {
            if (Other) for (auto* P : Other->Pins) if (P && Id(P->PinId) == S(Args, TEXT("targetPin"))) Target = P;
            if (!Target || Target == Pin || Target->bOrphanedPin) return Fail(TEXT("Choose a distinct target pin in this source graph."));
            if (Action == TEXT("connect")) { const auto R = G->GetSchema()->CanCreateConnection(Pin, Target); const bool Breaks = R.Response == CONNECT_RESPONSE_BREAK_OTHERS_A || R.Response == CONNECT_RESPONSE_BREAK_OTHERS_B || R.Response == CONNECT_RESPONSE_BREAK_OTHERS_AB;
                if (R.Response != CONNECT_RESPONSE_MAKE && !(Breaks && B(Args, TEXT("replaceLinks")))) return Fail(R.Message.ToString());
            } else if (!Pin->LinkedTo.Contains(Target)) return Fail(TEXT("Pins are not linked."));
        } else return Fail(TEXT("Unsupported Niagara graph action."));
    }
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "NiagaraSourceGraphEdit", "Edit Niagara source graph")); Asset->Modify(); Source->Modify(); G->Modify(); for (UEdGraphNode* N : G->Nodes) if (N) { N->Modify(); for (auto* P : N->Pins) if (P) P->Modify(); }
    if (Code) { Code->SetPropertyValue_InContainer(Node, S(Args, TEXT("value"))); Node->RefreshFromExternalChanges(); Node->MarkNodeRequiresSynchronization(TEXT("MCP Custom HLSL edit"), true); }
    else if (Action == TEXT("move_node")) { if (Args->HasField(TEXT("x"))) Node->NodePosX = Args->GetIntegerField(TEXT("x")); if (Args->HasField(TEXT("y"))) Node->NodePosY = Args->GetIntegerField(TEXT("y")); }
    else if (Action == TEXT("remove_node")) Node->DestroyNode();
    else if (Action == TEXT("connect")) { if (!G->GetSchema()->TryCreateConnection(Pin, Target)) return Fail(TEXT("The Niagara schema refused this connection.")); }
    else if (Action == TEXT("disconnect")) G->GetSchema()->BreakSinglePinLink(Pin, Target);
    else G->GetSchema()->TrySetDefaultValue(*Pin, S(Args, TEXT("value")));
    CyUENiagaraExtensions::NotifySourceChanged(Source, TEXT("MCP Niagara source graph edit")); G->NotifyGraphChanged(); Asset->MarkPackageDirty(); auto Result = MakeShared<FJsonObject>(); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresCompile"), true); return FCyUEResult::Ok(Result);
}
}
void Register()
{
    using namespace CyUEEditorToolSupport; const FString Target = TEXT("\"graph\":") + Str() + TEXT(",\"script\":") + Str();
    Add(Owner, TEXT("ue_niagara_graph_inspect"), TEXT("Inspect native Niagara source/module/scratch graphs by loaded graph object path or standalone script asset. Returns node/class/object paths, typed pins and links, positions and existing Custom HLSL source. Obtain emitter graph paths with ue_niagara_emitter_objects."), Target + TEXT(",") + Paging(), TEXT(""), false, false, false, Inspect, TEXT("Read-only inspection; may load a requested script asset."));
    Add(Owner, TEXT("ue_niagara_graph_edit"), TEXT("Edit an existing Niagara source/module/scratch graph: move/remove deletable nodes, connect/disconnect current pin GUIDs, set textual input defaults, or set_custom_hlsl on an existing Custom HLSL node. Uses native schema and graph synchronization. Close owning asset editor first. Requires explicit later compilation; no save or rendering guarantee."),
        Target + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"move_node\",\"remove_node\",\"connect\",\"disconnect\",\"set_default\",\"set_custom_hlsl\"]},\"node\":") + Str() + TEXT(",\"pin\":") + Str() + TEXT(",\"targetNode\":") + Str() + TEXT(",\"targetPin\":") + Str() + TEXT(",\"value\":{\"type\":\"string\",\"maxLength\":262144},\"replaceLinks\":{\"type\":\"boolean\"},\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000}"), TEXT("\"action\",\"node\""), true, true, false, Edit);
    FCyUEMCPCoreModule::Get().Registry.SetOwnerAvailability(Owner, [](const FString&) { return CyUEEditorSupports::IsAvailable(TEXT("niagara")) ? FString() : TEXT("Niagara support is disabled/unavailable."); });
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
#else
void CyUENiagaraGraphExtensions::Register() {}
void CyUENiagaraGraphExtensions::Unregister() {}
#endif
