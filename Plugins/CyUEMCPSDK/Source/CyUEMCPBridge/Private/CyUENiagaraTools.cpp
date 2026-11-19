#include "CyUENiagaraTools.h"
#include "CyUEEditorSupports.h"
#include "CyUEEditorToolSupport.h"
#include "Interfaces/IPluginManager.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "UObject/StructOnScope.h"
#include "Misc/App.h"
#if CYUE_WITH_NIAGARA
#include "NiagaraSystem.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEmitter.h"
#include "NiagaraComponent.h"
#include "NiagaraScript.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraClipboard.h"
#include "ViewModels/NiagaraSystemViewModel.h"
#include "ViewModels/NiagaraEmitterHandleViewModel.h"
#include "ViewModels/Stack/NiagaraStackViewModel.h"
#include "ViewModels/Stack/NiagaraStackScriptItemGroup.h"
#include "ViewModels/Stack/NiagaraStackModuleItem.h"
#include "ViewModels/Stack/NiagaraStackFunctionInput.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LevelUtils.h"
#endif

namespace CyUENiagaraTools {
namespace {
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.NiagaraTools"));
bool Available() {
#if CYUE_WITH_NIAGARA
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("Niagara")); return Plugin && Plugin->IsEnabled() && FModuleManager::Get().LoadModulePtr<IModuleInterface>(TEXT("NiagaraEditor"));
#else
    return false;
#endif
}
FCyUEResult Unavailable() { return FCyUEResult::Error(TEXT("NiagaraUnavailable"), TEXT("Niagara editor tools are unavailable. Enable the engine Niagara plugin and rebuild/restart this Editor integration; native world/Blueprint tools and chat remain independent.")); }
FCyUEResult Status(const FCyUEContext&, const FObject&) { auto O = MakeShared<FJsonObject>(); O->SetBoolField(TEXT("compiled"), CYUE_WITH_NIAGARA != 0); O->SetBoolField(TEXT("engineAvailable"), Available()); O->SetBoolField(TEXT("available"), Available() && CyUEEditorSupports::IsAvailable(TEXT("niagara"))); O->SetStringField(TEXT("implementation"), TEXT("Native Niagara Editor stack/clipboard APIs, no external Python")); return FCyUEResult::Ok(O); }
#if CYUE_WITH_NIAGARA
bool Editing() { return GEditor && !GEditor->PlayWorld && !GEditor->bIsSimulatingInEditor; }
void CompileForEditing(UNiagaraSystem* Asset) {
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 4
    Asset->SetCompileForEdit(true);
#elif ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 2
    // The processing-only stack model deliberately does not own an editor window.
    // Match the editor's compile mode so rapid-iteration preparation happens before
    // asynchronous job IDs are captured, rather than invalidating update jobs later.
    Asset->bCompileForEdit = true;
#endif
}
UNiagaraSystem* System(const FObject& P) { return Cast<UNiagaraSystem>(Load(S(P, TEXT("system")))); }
FString TypeName(const FNiagaraTypeDefinition& T) {
    if (T == FNiagaraTypeDefinition::GetFloatDef()) return TEXT("float"); if (T == FNiagaraTypeDefinition::GetIntDef()) return TEXT("int"); if (T == FNiagaraTypeDefinition::GetBoolDef()) return TEXT("bool");
    if (T == FNiagaraTypeDefinition::GetVec2Def()) return TEXT("vec2"); if (T == FNiagaraTypeDefinition::GetVec3Def()) return TEXT("vec3"); if (T == FNiagaraTypeDefinition::GetVec4Def()) return TEXT("vec4"); if (T == FNiagaraTypeDefinition::GetColorDef()) return TEXT("color"); return T.GetName();
}
FNiagaraTypeDefinition Type(const FString& Name) {
    if (Name == TEXT("float")) return FNiagaraTypeDefinition::GetFloatDef(); if (Name == TEXT("int")) return FNiagaraTypeDefinition::GetIntDef(); if (Name == TEXT("bool")) return FNiagaraTypeDefinition::GetBoolDef();
    if (Name == TEXT("vec2")) return FNiagaraTypeDefinition::GetVec2Def(); if (Name == TEXT("vec3")) return FNiagaraTypeDefinition::GetVec3Def(); if (Name == TEXT("vec4")) return FNiagaraTypeDefinition::GetVec4Def(); if (Name == TEXT("color")) return FNiagaraTypeDefinition::GetColorDef(); return FNiagaraTypeDefinition();
}
TSharedPtr<FJsonValue> Read(const FNiagaraTypeDefinition& T, const uint8* Data) {
    if (!Data) return nullptr;
    if (T == FNiagaraTypeDefinition::GetFloatDef()) { float V; FMemory::Memcpy(&V, Data, sizeof(V)); return FMath::IsFinite(V) ? MakeShared<FJsonValueNumber>(V) : TSharedPtr<FJsonValue>(); }
    if (T == FNiagaraTypeDefinition::GetIntDef()) { int32 V; FMemory::Memcpy(&V, Data, sizeof(V)); return MakeShared<FJsonValueNumber>(V); }
    if (T == FNiagaraTypeDefinition::GetBoolDef()) { FNiagaraBool V; FMemory::Memcpy(&V, Data, sizeof(V)); return MakeShared<FJsonValueBoolean>(V.GetValue()); }
    const int32 Count = T == FNiagaraTypeDefinition::GetVec2Def() ? 2 : T == FNiagaraTypeDefinition::GetVec3Def() ? 3 : (T == FNiagaraTypeDefinition::GetVec4Def() || T == FNiagaraTypeDefinition::GetColorDef()) ? 4 : 0;
    if (!Count) return nullptr; FValues A; for (int32 I = 0; I < Count; ++I) { float V; FMemory::Memcpy(&V, Data + I * sizeof(float), sizeof(float)); if (!FMath::IsFinite(V)) return nullptr; A.Add(MakeShared<FJsonValueNumber>(V)); } return MakeShared<FJsonValueArray>(A);
}
bool Write(const FNiagaraTypeDefinition& T, const TSharedPtr<FJsonValue>& Json, FNiagaraVariable& Out) {
    Out = FNiagaraVariable(T, NAME_None); const FString Name = TypeName(T); if (!Json || !Type(Name).IsValid()) return false; Out.AllocateData();
    if (Name == TEXT("bool")) { if (Json->Type != EJson::Boolean) return false; FNiagaraBool Value; Value.SetValue(Json->AsBool()); Out.SetValue<FNiagaraBool>(Value); return true; }
    if (Name == TEXT("int") || Name == TEXT("float")) {
        if (Json->Type != EJson::Number || !FMath::IsFinite(Json->AsNumber())) return false; const double N = Json->AsNumber();
        if (Name == TEXT("int")) { if (N < MIN_int32 || N > MAX_int32 || N != static_cast<int32>(N)) return false; Out.SetValue<int32>(static_cast<int32>(N)); } else { if (FMath::Abs(N) > 1.e30) return false; Out.SetValue<float>(static_cast<float>(N)); } return true;
    }
    const int32 Count = Name == TEXT("vec2") ? 2 : Name == TEXT("vec3") ? 3 : 4; if (Json->Type != EJson::Array || Json->AsArray().Num() != Count || Out.GetSizeInBytes() != Count * sizeof(float)) return false;
    for (int32 I = 0; I < Count; ++I) { const auto& V = Json->AsArray()[I]; if (V->Type != EJson::Number || !FMath::IsFinite(V->AsNumber()) || FMath::Abs(V->AsNumber()) > 1.e30) return false; const float N = static_cast<float>(V->AsNumber()); FMemory::Memcpy(Out.GetData() + I * sizeof(float), &N, sizeof(N)); } return true;
}
FValues Parameters(const FNiagaraParameterStore& Store) {
    TArray<FNiagaraVariable> Variables; Store.GetParameters(Variables); FValues Values;
    for (int32 I = 0; I < Variables.Num() && I < 200; ++I) { const auto& V = Variables[I]; auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("name"), V.GetName().ToString()); O->SetStringField(TEXT("type"), TypeName(V.GetType())); auto Value = Type(TypeName(V.GetType())).IsValid() ? Read(V.GetType(), Store.GetParameterData(V)) : TSharedPtr<FJsonValue>(); if (Value) O->SetField(TEXT("value"), Value); else O->SetBoolField(TEXT("valueOmitted"), true); Push(Values, O); } return Values;
}
FCyUEResult Inspect(const FCyUEContext&, const FObject& P) {
    if (!Available()) return Unavailable(); const bool ComponentTarget = !S(P, TEXT("component")).IsEmpty(); if (ComponentTarget == !S(P, TEXT("system")).IsEmpty()) return Fail(TEXT("Supply exactly one of system or component."));
    auto* Component = ComponentTarget ? FindObject<UNiagaraComponent>(nullptr, *S(P, TEXT("component"))) : nullptr; auto* Asset = Component ? Component->GetAsset() : System(P);
    if (!Asset || (ComponentTarget && (!Editing() || !Component || !Component->GetOwner() || Component->GetWorld() != GEditor->GetEditorWorldContext().World()))) return FCyUEResult::Error(TEXT("NiagaraTargetUnavailable"), TEXT("Choose a System asset or loaded Niagara component of this editor world."));
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("system"), Asset->GetPathName()); O->SetBoolField(TEXT("dirty"), Asset->GetOutermost()->IsDirty()); O->SetArrayField(TEXT("parameters"), Parameters(Asset->GetExposedParameters()));
    TArray<FNiagaraVariable> Variables; Asset->GetExposedParameters().GetParameters(Variables); O->SetNumberField(TEXT("parameterTotal"), Variables.Num());
    if (Component) { O->SetStringField(TEXT("component"), Component->GetPathName()); O->SetArrayField(TEXT("instanceParameters"), Parameters(Component->GetOverrideParameters())); }
    FValues Emitters; for (const auto& E : Asset->GetEmitterHandles()) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("emitter"), Id(E.GetId())); V->SetStringField(TEXT("name"), E.GetName().ToString()); V->SetBoolField(TEXT("enabled"), E.GetIsEnabled()); Push(Emitters, V); } O->SetArrayField(TEXT("emitters"), Emitters); return FCyUEResult::Ok(O);
}
struct FStack {
    TSharedRef<FNiagaraSystemViewModel> Model = MakeShared<FNiagaraSystemViewModel>();
    TArray<UNiagaraStackEntry*> Entries;
    bool Initialize(UNiagaraSystem* Asset, const FString& Emitter) {
        FNiagaraSystemViewModelOptions Options; Options.bCanAutoCompile = false; Options.bCanSimulate = false; Options.bIsForDataProcessingOnly = true; Options.MessageLogGuid = FGuid::NewGuid(); Model->Initialize(*Asset, Options);
        UNiagaraStackViewModel* Stack = nullptr;
        if (Emitter.IsEmpty()) Stack = Model->GetSystemStackViewModel(); else for (const auto& E : Model->GetEmitterHandleViewModels()) if (Id(E->GetId()).Equals(Emitter, ESearchCase::IgnoreCase)) Stack = E->GetEmitterStackViewModel();
        if (!Stack || !Stack->GetRootEntry()) return false; Entries.Add(Stack->GetRootEntry());
        for (int32 I = 0; I < Entries.Num(); ++I) { TArray<UNiagaraStackEntry*> Children; Entries[I]->GetUnfilteredChildren(Children); for (auto* Child : Children) if (Child) Entries.Add(Child); if (Entries.Num() > 10000) return false; } return true;
    }
    UNiagaraStackScriptItemGroup* Group(const FString& Guid) { for (auto* E : Entries) if (auto* G = Cast<UNiagaraStackScriptItemGroup>(E)) if (auto* Output = G->GetScriptOutputNode()) if (Id(Output->NodeGuid).Equals(Guid, ESearchCase::IgnoreCase)) return G; return nullptr; }
};
FString InputId(UNiagaraStackFunctionInput* Input) { TArray<FString> Parts; for (const auto& H : Input->GetInputParameterHandlePath()) Parts.Add(H.GetParameterHandleString().ToString()); return FString::Join(Parts, TEXT("/")); }
TArray<UNiagaraStackModuleItem*> Modules(UNiagaraStackScriptItemGroup* Group) { TArray<UNiagaraStackModuleItem*> Found; Group->GetUnfilteredChildrenOfType(Found); return Found; }
UNiagaraStackModuleItem* Module(UNiagaraStackScriptItemGroup* Group, const FString& Guid) { for (auto* M : Modules(Group)) if (Id(M->GetModuleNode().NodeGuid).Equals(Guid, ESearchCase::IgnoreCase)) return M; return nullptr; }
FObject ModuleInfo(UNiagaraStackModuleItem* M, FStack& Stack, bool Inputs) {
    auto O = MakeShared<FJsonObject>(); auto& N = M->GetModuleNode(); O->SetStringField(TEXT("module"), Id(N.NodeGuid)); O->SetStringField(TEXT("name"), N.GetFunctionName()); O->SetStringField(TEXT("script"), N.FunctionScript ? N.FunctionScript->GetPathName() : FString()); O->SetBoolField(TEXT("enabled"), M->GetIsEnabled()); O->SetBoolField(TEXT("inherited"), !M->CanMoveAndDelete()); O->SetNumberField(TEXT("index"), M->GetModuleIndex());
    if (Inputs) {
        TSet<UNiagaraStackEntry*> Descendants; TArray<UNiagaraStackEntry*> Pending{M};
        for (int32 I = 0; I < Pending.Num() && Pending.Num() <= 10000; ++I) { TArray<UNiagaraStackEntry*> Children; Pending[I]->GetUnfilteredChildren(Children); for (auto* E : Children) if (E && !Descendants.Contains(E)) { Descendants.Add(E); Pending.Add(E); } }
        FValues Values; int32 Total = 0;
        for (auto* Entry : Stack.Entries) if (Descendants.Contains(Entry)) if (auto* Input = Cast<UNiagaraStackFunctionInput>(Entry)) { ++Total; if (Values.Num() >= 200) continue; auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("input"), InputId(Input)); V->SetStringField(TEXT("type"), TypeName(Input->GetInputType())); V->SetNumberField(TEXT("mode"), static_cast<int32>(Input->GetValueMode())); V->SetBoolField(TEXT("enabled"), Input->GetIsEnabled());
            if (Input->GetValueMode() == UNiagaraStackFunctionInput::EValueMode::Local) { auto Local = Input->GetLocalValueStruct(); auto Value = Local ? Read(Input->GetInputType(), Local->GetStructMemory()) : TSharedPtr<FJsonValue>(); if (Value) V->SetField(TEXT("value"), Value); } Push(Values, V); }
        O->SetArrayField(TEXT("inputs"), Values); O->SetNumberField(TEXT("inputTotal"), Total);
    } return O;
}
FCyUEResult InspectStack(const FCyUEContext&, const FObject& P) {
    if (!Available()) return Unavailable(); if (!Editing()) return FCyUEResult::Error(TEXT("EditorBusy"), TEXT("Stop PIE/simulation before Niagara stack access.")); auto* Asset = System(P); if (!Asset) return FCyUEResult::Error(TEXT("NiagaraSystemNotFound"), TEXT("Niagara System asset not found."));
    FStack Stack; if (!Stack.Initialize(Asset, S(P, TEXT("emitter")))) return FCyUEResult::Error(TEXT("NiagaraStackUnavailable"), TEXT("Emitter handle not found or stack exceeds 10000 entries.")); auto O = MakeShared<FJsonObject>();
    if (S(P, TEXT("stack")).IsEmpty()) { FValues Groups; for (auto* E : Stack.Entries) if (auto* G = Cast<UNiagaraStackScriptItemGroup>(E)) if (auto* Output = G->GetScriptOutputNode()) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("stack"), Id(Output->NodeGuid)); V->SetStringField(TEXT("name"), G->GetDisplayName().ToString()); V->SetNumberField(TEXT("usage"), static_cast<int32>(G->GetScriptUsage())); V->SetStringField(TEXT("usageName"), StaticEnum<ENiagaraScriptUsage>()->GetNameStringByValue(static_cast<int64>(G->GetScriptUsage()))); V->SetStringField(TEXT("usageId"), Id(G->GetScriptUsageId())); V->SetNumberField(TEXT("modules"), Modules(G).Num()); Push(Groups, V); } O->SetArrayField(TEXT("stacks"), Groups); }
    else { auto* Group = Stack.Group(S(P, TEXT("stack"))); if (!Group) return FCyUEResult::Error(TEXT("NiagaraStackNotFound"), TEXT("Choose a stack output GUID returned by this emitter's inspection.")); const auto Items = Modules(Group); const int32 Offset = P->HasField(TEXT("offset")) ? P->GetIntegerField(TEXT("offset")) : 0, Limit = P->HasField(TEXT("limit")) ? P->GetIntegerField(TEXT("limit")) : 100; FValues Values; for (int32 I = Offset; I < Items.Num() && I - Offset < Limit; ++I) Push(Values, ModuleInfo(Items[I], Stack, B(P, TEXT("inputs")))); O->SetArrayField(TEXT("modules"), Values); O->SetNumberField(TEXT("total"), Items.Num()); }
    return FCyUEResult::Ok(O);
}
FCyUEResult Parameter(const FCyUEContext&, const FObject& P) {
    if (!Available()) return Unavailable(); if (!Editing()) return FCyUEResult::Error(TEXT("EditorBusy"), TEXT("Stop PIE/simulation before Niagara parameter changes."));
    const bool ComponentTarget = !S(P, TEXT("component")).IsEmpty(); if (ComponentTarget == !S(P, TEXT("system")).IsEmpty()) return Fail(TEXT("Supply exactly one of system or component."));
    UNiagaraComponent* Component = ComponentTarget ? FindObject<UNiagaraComponent>(nullptr, *S(P, TEXT("component"))) : nullptr; UNiagaraSystem* Asset = Component ? Component->GetAsset() : System(P);
    if (!Asset || (ComponentTarget && (!Component || !Component->GetOwner() || Component->GetWorld() != GEditor->GetEditorWorldContext().World() || FLevelUtils::IsLevelLocked(Component->GetOwner()->GetLevel())))) return FCyUEResult::Error(TEXT("NiagaraTargetUnavailable"), TEXT("Choose a System asset or a loaded unlocked Niagara component in the editor world."));
    const FString Name = S(P, TEXT("name")); if (!Name.StartsWith(TEXT("User.")) || Name.Len() < 6 || Name.Len() > 128) return Fail(TEXT("Use a User. parameter name from inspection."));
    TArray<FNiagaraVariable> Vars; Asset->GetExposedParameters().GetParameters(Vars); auto* Existing = Vars.FindByPredicate([&](const FNiagaraVariable& V) { return V.GetName() == FName(*Name); });
    const bool Add = S(P, TEXT("action")) == TEXT("add"); if ((Add && (ComponentTarget || Existing)) || (!Add && !Existing)) return Fail(TEXT("add creates a new System User parameter; set requires an existing exposed parameter."));
    const auto T = Existing ? Existing->GetType() : Type(S(P, TEXT("type"))); FNiagaraVariable Data; if (!T.IsValid() || !Write(T, P->TryGetField(TEXT("value")), Data)) return Fail(TEXT("Value/type mismatch. Supported: float, int32, bool, vec2/vec3/vec4 and color numeric arrays."));
    const FNiagaraVariable Variable(T, *Name); if (!Component) CompileForEditing(Asset); FScopedTransaction Transaction(NSLOCTEXT("CyUE", "NiagaraParameter", "Edit Niagara parameter via MCP"));
    if (Component) { Component->GetOwner()->Modify(); Component->Modify(); Component->GetOverrideParameters().SetParameterData(Data.GetData(), Variable, true); Component->MarkPackageDirty(); if (Component->IsRegistered()) Component->ReinitializeSystem(); }
    else { Asset->Modify(); Asset->GetExposedParameters().SetParameterData(Data.GetData(), Variable, Add); Asset->PostEditChange(); Asset->MarkPackageDirty(); }
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("name"), Name); O->SetField(TEXT("value"), Read(T, Data.GetData())); O->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(O);
}
FCyUEResult EditStack(const FCyUEContext&, const FObject& P) {
    if (!Available()) return Unavailable(); if (!Editing()) return FCyUEResult::Error(TEXT("EditorBusy"), TEXT("Stop PIE/simulation before Niagara editing.")); auto* Asset = System(P); if (!Asset) return FCyUEResult::Error(TEXT("NiagaraSystemNotFound"), TEXT("Niagara System asset not found."));
    CompileForEditing(Asset); FStack Stack; if (!Stack.Initialize(Asset, S(P, TEXT("emitter")))) return FCyUEResult::Error(TEXT("NiagaraStackUnavailable"), TEXT("Emitter handle missing or stack too large.")); auto* Group = Stack.Group(S(P, TEXT("stack"))); if (!Group) return FCyUEResult::Error(TEXT("NiagaraStackNotFound"), TEXT("Stack output GUID not found for this emitter."));
    const FString Action = S(P, TEXT("action")); auto* M = Module(Group, S(P, TEXT("module"))); UNiagaraStackFunctionInput* Input = nullptr; FNiagaraVariable Local; UNiagaraClipboardContent* Clipboard = nullptr; UNiagaraStackModuleItem* After = nullptr; FText Reason;
    if (Action == TEXT("add_module")) {
        auto* Script = Cast<UNiagaraScript>(Load(S(P, TEXT("script")))); if (!Script || Script->GetUsage() != ENiagaraScriptUsage::Module) return Fail(TEXT("script must be a Niagara module script asset."));
        const auto Version = Script->GetExposedVersion().VersionGuid; auto* Data = Script->GetScriptData(Version); if (!Data || !UNiagaraScript::IsSupportedUsageContextForBitmask(Data->ModuleUsageBitmask, Group->GetScriptUsage())) return Fail(TEXT("Module does not support this stack's usage context."));
        Clipboard = UNiagaraClipboardContent::Create(); Clipboard->Functions.Add(UNiagaraClipboardFunction::CreateScriptFunction(Clipboard, Script->GetName(), Script, Version));
        if (!S(P, TEXT("afterModule")).IsEmpty()) { After = Module(Group, S(P, TEXT("afterModule"))); if (!After || !After->TestCanPasteWithMessage(Clipboard, Reason)) return FCyUEResult::Error(TEXT("NiagaraPasteRefused"), Reason.IsEmpty() ? TEXT("afterModule not found in this stack.") : Reason.ToString()); }
        else if (!Group->TestCanPasteWithMessage(Clipboard, Reason)) return FCyUEResult::Error(TEXT("NiagaraPasteRefused"), Reason.ToString());
    } else {
        if (!M) return FCyUEResult::Error(TEXT("NiagaraModuleNotFound"), TEXT("Use a module node GUID from stack inspection."));
        if (Action == TEXT("remove_module") && !M->TestCanDeleteWithMessage(Reason)) return FCyUEResult::Error(TEXT("NiagaraDeleteRefused"), Reason.ToString());
        if (Action == TEXT("set_enabled") && !P->HasField(TEXT("enabled"))) return Fail(TEXT("enabled is required."));
        if (Action == TEXT("set_input") || Action == TEXT("link_input")) {
            TSet<UNiagaraStackEntry*> Descendants; TArray<UNiagaraStackEntry*> Queue{M}; for (int32 I = 0; I < Queue.Num(); ++I) { TArray<UNiagaraStackEntry*> Children; Queue[I]->GetUnfilteredChildren(Children); for (auto* E : Children) if (E && !Descendants.Contains(E)) { Descendants.Add(E); Queue.Add(E); } if (Queue.Num() > 10000) return Fail(TEXT("Input subtree too large.")); }
            for (auto* E : Descendants) if (auto* Candidate = Cast<UNiagaraStackFunctionInput>(E)) if (InputId(Candidate) == S(P, TEXT("input"))) { if (Input) return Fail(TEXT("Input path is ambiguous.")); Input = Candidate; }
            if (!Input || !Input->GetIsEnabled()) return FCyUEResult::Error(TEXT("NiagaraInputUnavailable"), TEXT("Choose an enabled input path from module inspection; edit conditions and disabled modules are respected."));
            if (Action == TEXT("set_input") && !Write(Input->GetInputType(), P->TryGetField(TEXT("value")), Local)) return Fail(TEXT("Input value/type mismatch; supported literals are float, int32, bool, vec2/3/4 and color."));
            if (Action == TEXT("link_input")) { const FNiagaraVariable Variable(Input->GetInputType(), *S(P, TEXT("parameter"))); TArray<FNiagaraVariable> Vars; Asset->GetExposedParameters().GetParameters(Vars); if (!Vars.Contains(Variable)) return Fail(TEXT("Choose an exposed User parameter with exactly the same input type.")); }
        }
    }
    const auto Before = Modules(Group); TSet<FGuid> BeforeIds; for (auto* Item : Before) BeforeIds.Add(Item->GetModuleNode().NodeGuid);
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "NiagaraStack", "Edit Niagara stack via MCP")); Asset->Modify(); if (auto* Output = Group->GetScriptOutputNode()) { auto* Graph = Output->GetGraph(); Graph->Modify(); for (UEdGraphNode* Node : Graph->Nodes) if (Node) { Node->Modify(); for (auto* Pin : Node->Pins) if (Pin) Pin->Modify(); } }
    FText Warning;
    if (Clipboard) { if (After) After->Paste(Clipboard, Warning); else Group->Paste(Clipboard, Warning); }
    else if (Action == TEXT("remove_module")) M->Delete(); else if (Action == TEXT("set_enabled")) M->SetEnabled(B(P, TEXT("enabled")));
    else if (Action == TEXT("set_input")) { auto Value = MakeShared<FStructOnScope>(Input->GetInputType().GetStruct()); FMemory::Memcpy(Value->GetStructMemory(), Local.GetData(), Local.GetSizeInBytes()); Input->SetLocalValue(Value); }
    else if (Action == TEXT("link_input")) {
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 6
        Input->SetLinkedParameterValue(FNiagaraVariableBase(Input->GetInputType(), *S(P, TEXT("parameter"))));
#else
        Input->SetLinkedValueHandle(FNiagaraParameterHandle(*S(P, TEXT("parameter"))));
#endif
    }
    else { Transaction.Cancel(); return Fail(TEXT("Unsupported stack action.")); }
    Asset->MarkPackageDirty(); Group->RefreshChildren(); auto O = MakeShared<FJsonObject>(); O->SetBoolField(TEXT("saved"), false); O->SetBoolField(TEXT("requiresCompile"), true); O->SetStringField(TEXT("warning"), Warning.ToString());
    FValues Added; for (auto* Item : Modules(Group)) if (!BeforeIds.Contains(Item->GetModuleNode().NodeGuid)) Push(Added, ModuleInfo(Item, Stack, false)); O->SetArrayField(TEXT("addedModules"), Added);
    if (Clipboard && Added.Num() == 0) return FCyUEResult::Error(TEXT("NiagaraPasteFailed"), TEXT("No module was added. ") + Warning.ToString() + TEXT(" Recorded editor changes can be undone; no save occurred.")); return FCyUEResult::Ok(O);
}
FCyUEResult CompileState(const FCyUEContext&, const FObject& P, bool Request) {
    if (!Available()) return Unavailable(); if (!Editing()) return FCyUEResult::Error(TEXT("EditorBusy"), TEXT("Stop PIE/simulation before Niagara compilation access.")); auto* Asset = System(P); if (!Asset) return FCyUEResult::Error(TEXT("NiagaraSystemNotFound"), TEXT("Niagara System asset not found."));
    bool Requested = false; if (Request) { CompileForEditing(Asset); Requested = Asset->RequestCompile(B(P, TEXT("force"))); }
    const bool Pending = Asset->HasOutstandingCompilationRequests(true); auto O = MakeShared<FJsonObject>(); O->SetBoolField(TEXT("requested"), Requested); O->SetBoolField(TEXT("pending"), Pending); O->SetBoolField(TEXT("renderingAvailable"), FApp::CanEverRender()); O->SetBoolField(TEXT("readyToRun"), !Pending && Asset->IsReadyToRun()); O->SetBoolField(TEXT("saved"), false); FValues Diagnostics;
    TArray<UNiagaraScript*> Scripts{Asset->GetSystemSpawnScript(), Asset->GetSystemUpdateScript()};
    for (const auto& Handle : Asset->GetEmitterHandles()) if (Handle.GetIsEnabled()) {
#if ENGINE_MAJOR_VERSION >= 5
        if (auto* Data = Handle.GetEmitterData()) Data->GetScripts(Scripts, true, true);
#else
        if (auto* Emitter = Handle.GetInstance()) Emitter->GetScripts(Scripts, true, true);
#endif
    }
    bool Compiled = !Pending && Scripts.Num() >= 2;
    for (auto* Script : Scripts) if (Script) { const auto Status = Script->GetLastCompileStatus(); const bool Synchronized = !Script->IsCompilable() || Script->AreScriptAndSourceSynchronized(); Compiled &= Synchronized && (Status == ENiagaraScriptCompileStatus::NCS_UpToDate || Status == ENiagaraScriptCompileStatus::NCS_UpToDateWithWarnings || Status == ENiagaraScriptCompileStatus::NCS_ComputeUpToDateWithWarnings); if (Diagnostics.Num() >= 200) continue; auto D = MakeShared<FJsonObject>(); D->SetStringField(TEXT("script"), Script->GetPathName()); D->SetBoolField(TEXT("sourceSynchronized"), Synchronized); D->SetStringField(TEXT("status"), StaticEnum<ENiagaraScriptCompileStatus>()->GetNameStringByValue(static_cast<int64>(Status))); D->SetStringField(TEXT("message"), Script->GetVMExecutableData().ErrorMsg.Left(16384)); Push(Diagnostics, D); } else Compiled = false;
    O->SetBoolField(TEXT("compileSucceeded"), Compiled); O->SetNumberField(TEXT("scriptTotal"), Scripts.Num()); O->SetArrayField(TEXT("diagnostics"), Diagnostics); return FCyUEResult::Ok(O);
}
#else
FCyUEResult Inspect(const FCyUEContext&, const FObject&) { return Unavailable(); }
FCyUEResult InspectStack(const FCyUEContext&, const FObject&) { return Unavailable(); }
FCyUEResult Parameter(const FCyUEContext&, const FObject&) { return Unavailable(); }
FCyUEResult EditStack(const FCyUEContext&, const FObject&) { return Unavailable(); }
FCyUEResult CompileState(const FCyUEContext&, const FObject&, bool) { return Unavailable(); }
#endif
}
void Register() {
    using namespace CyUEEditorToolSupport; const FString String = Str(), Target = TEXT("\"system\":") + String, Stack = Target + TEXT(",\"emitter\":") + String + TEXT(",\"stack\":") + String;
    Add(Owner, TEXT("ue_niagara_status"), TEXT("Report native Niagara Editor tool availability. Python is optional. A project disabling Niagara builds this integration without its Niagara dependencies."), TEXT(""), TEXT(""), false, false, false, Status);
    Add(Owner, TEXT("ue_niagara_inspect"), TEXT("Inspect a Niagara System asset or loaded editor component, emitter handle GUIDs and first 200 exposed User parameters/types/values. Supply exactly one of system/component; component inspection also returns instance parameters. Unsupported object/interface/enum values are omitted."), Target + TEXT(",\"component\":") + String, TEXT(""), false, false, false, Inspect);
    Add(Owner, TEXT("ue_niagara_stack_inspect"), TEXT("Inspect actual Niagara editor stacks. system is an asset path; emitter is an optional handle GUID (omit for System stacks). Omit stack to discover stack output GUIDs; supply stack to page its ordered modules. inputs=true includes up to 200 inputs per module with exact paths, types, modes and supported local values. No simulation or auto-compilation."), Stack + TEXT(",\"inputs\":{\"type\":\"boolean\"},") + Paging(), TEXT("\"system\""), false, false, false, InspectStack);
    Add(Owner, TEXT("ue_niagara_parameter_edit"), TEXT("Transactionally add/set a System User parameter default or set a loaded Niagara component's instance override. Supply exactly one of system/component and a User. name. add requires system + type; set requires an existing exposed parameter. Supported: float, int, bool, vec2, vec3, vec4, color; vector/color values are numeric arrays. No save."), Target + TEXT(",\"component\":") + String + TEXT(",\"name\":{\"type\":\"string\",\"minLength\":6,\"maxLength\":128},\"action\":{\"type\":\"string\",\"enum\":[\"add\",\"set\"]},\"type\":") + String + TEXT(",\"value\":{}"), TEXT("\"name\",\"action\",\"value\""), true, true, false, Parameter);
    Add(Owner, TEXT("ue_niagara_stack_edit"), TEXT("Edit a Niagara System/emitter stack through native Editor stack APIs. add_module(script asset, optional afterModule GUID; otherwise appends); remove_module(module GUID; inherited restrictions apply); set_enabled(module,enabled); set_input(module,input path,value literal); link_input(module,input path,parameter exposed User. name of matching type). No arbitrary graph rewiring, simulation, automatic compile or save. Uses transactions; inspect/compile in Niagara after changes. Clipboard objects are in-memory engine data and do not touch the OS clipboard."), Stack + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"add_module\",\"remove_module\",\"set_enabled\",\"set_input\",\"link_input\"]},\"module\":") + String + TEXT(",\"script\":") + String + TEXT(",\"afterModule\":") + String + TEXT(",\"input\":") + String + TEXT(",\"parameter\":") + String + TEXT(",\"enabled\":{\"type\":\"boolean\"},\"value\":{}"), TEXT("\"system\",\"stack\",\"action\""), true, true, false, EditStack);
    Add(Owner, TEXT("ue_niagara_compile_request"), TEXT("Request native asynchronous Niagara compilation without saving or blocking the editor for completion. force=true bypasses cached results. Poll ue_niagara_compile_status on later turns. Compilation has no guaranteed Undo."), Target + TEXT(",\"force\":{\"type\":\"boolean\"}"), TEXT("\"system\""), true, false, false, [](const FCyUEContext& C, const FObject& P) { return CompileState(C, P, true); });
    Add(Owner, TEXT("ue_niagara_compile_status"), TEXT("Read native outstanding Niagara compilation/shader state, compileSucceeded, render availability/readiness and up to 200 system/enabled-emitter script diagnostics. pending=false alone does not mean success. readyToRun also depends on rendering, so it can be false under NullRHI after a successful compile. Does not request compilation or save."), Target, TEXT("\"system\""), false, false, false, [](const FCyUEContext& C, const FObject& P) { return CompileState(C, P, false); });
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
