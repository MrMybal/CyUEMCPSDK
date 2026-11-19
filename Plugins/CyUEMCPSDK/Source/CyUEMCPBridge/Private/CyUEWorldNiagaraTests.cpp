#include "CyUEBridge.h"
#include "CyUEEditorToolSupport.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Selection.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#if CYUE_WITH_NIAGARA
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraComponent.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraEditorSettings.h"
#include "CyUEWorldFixturesTests.inl"
#endif

#if WITH_DEV_AUTOMATION_TESTS
namespace CyUEWorldTest {
using namespace CyUEEditorToolSupport;
FCyUEResult Call(const TCHAR* Name, const FObject& Args, bool Writes = true) { return FCyUEMCPCoreModule::Get().Registry.Execute(Name, {}, Args, Writes); }
FObject Args(const FString& Json) { return CyUEJson::Parse(Json).ToSharedRef(); }
bool Python(FAutomationTestBase* Test, const FString& Code, const FObject& Parameters) {
    auto Status = Call(TEXT("ue_python_status"), MakeShared<FJsonObject>(), false); if (!Status.Value || !Status.Value->GetBoolField(TEXT("available"))) return true;
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime(); const auto Before = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
    const FString Workspace = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("WorldNativeTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
    struct FRestore { TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime; bool Writes; FString Workspace; ~FRestore() { Runtime->Call(Writes ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); IFileManager::Get().DeleteDirectory(*Workspace, false, true); } } Restore{Runtime, Before->GetBoolField(TEXT("writes")), Workspace};
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}")); auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("code"), Code); P->SetObjectField(TEXT("parameters"), Parameters);
    auto R = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_python_execute"), {TEXT("world-native-test"), Workspace}, P, true); if (!R.Value) Test->AddError(R.Code + TEXT(": ") + R.Message); return R.Value.IsValid();
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyWorldActors, "CyUEMCP.World.Actors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyWorldActors::RunTest(const FString&) {
    using namespace CyUEWorldTest; if (!FCyUEBridgeModule::Get().Start()) return false;
    auto* W = GEditor->GetEditorWorldContext().World(); if (!W) return false;
    const FString Label = TEXT("CYUE_NATIVE_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    struct FOwned { UWorld* W; TArray<TWeakObjectPtr<AActor>> Actors; TMap<UPackage*, bool> Dirty; TArray<TWeakObjectPtr<AActor>> Selection; ~FOwned() { for (auto Weak : Actors) if (auto* A = Weak.Get()) if (A->GetWorld() == W) W->EditorDestroyActor(A, true); GEditor->SelectNone(false, true); for (auto Weak : Selection) if (auto* A = Weak.Get()) GEditor->SelectActor(A, true, false); for (const auto& P : Dirty) P.Key->SetDirtyFlag(P.Value); } } Owned{W};
    for (auto* L : W->GetLevels()) Owned.Dirty.Add(L->GetOutermost(), L->GetOutermost()->IsDirty()); for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It) if (auto* A = Cast<AActor>(*It)) Owned.Selection.Add(A);
    auto Levels = Call(TEXT("ue_levels_inspect"), MakeShared<FJsonObject>(), false); TestTrue(TEXT("Actual editor level inspection"), Levels.Value && Levels.Value->GetArrayField(TEXT("levels")).Num() > 0);
    auto Spawn = Args(TEXT("{\"asset\":\"/Engine/BasicShapes/Cube.Cube\",\"location\":[100,200,300]}")); Spawn->SetStringField(TEXT("label"), Label);
    TestEqual(TEXT("Spawn denied before mutation"), Call(TEXT("ue_actor_spawn"), Spawn, false).Code, FString(TEXT("AccessDenied")));
    auto First = Call(TEXT("ue_actor_spawn"), Spawn); if (!First.Value) { AddError(First.Message); return false; }
    auto* A = FindObject<AStaticMeshActor>(nullptr, *First.Value->GetStringField(TEXT("actor"))); if (!A) return false; A->SetFlags(RF_Transient); Owned.Actors.Add(A);
    TestTrue(TEXT("Spawned mesh actor uses real asset and transform"), A->GetStaticMeshComponent()->GetStaticMesh() && A->GetActorLocation().Equals(FVector(100,200,300)));
    auto Second = Call(TEXT("ue_actor_spawn"), Args(TEXT("{\"class\":\"/Script/Engine.StaticMeshActor\"}"))); if (!Second.Value) { AddError(Second.Message); return false; }
    auto* Parent = FindObject<AActor>(nullptr, *Second.Value->GetStringField(TEXT("actor"))); if (!Parent) return false; Parent->SetFlags(RF_Transient); Owned.Actors.Add(Parent);
    auto ActorArgs = [&](const FString& Json) { auto P = Args(Json); P->SetStringField(TEXT("actor"), A->GetPathName()); return P; };
    auto Move = Call(TEXT("ue_actor_edit"), ActorArgs(TEXT("{\"action\":\"transform\",\"location\":[400,500,600],\"rotation\":[0,90,0]}")));
    TestTrue(TEXT("Actual actor moved"), Move.Value && A->GetActorLocation().Equals(FVector(400,500,600))); GEditor->UndoTransaction(); TestTrue(TEXT("Undo restores transform"), A->GetActorLocation().Equals(FVector(100,200,300))); GEditor->RedoTransaction(); TestTrue(TEXT("Redo restores edited transform"), A->GetActorLocation().Equals(FVector(400,500,600)));
    auto Attach = ActorArgs(TEXT("{\"action\":\"attach\"}")); Attach->SetStringField(TEXT("parent"), Parent->GetPathName()); auto Attached = Call(TEXT("ue_actor_edit"), Attach); if (!Attached.Value) AddError(Attached.Message); TestTrue(TEXT("Attachment applied"), A->GetAttachParentActor() == Parent);
    auto Cycle = Args(TEXT("{\"action\":\"attach\"}")); Cycle->SetStringField(TEXT("actor"), Parent->GetPathName()); Cycle->SetStringField(TEXT("parent"), A->GetPathName()); TestEqual(TEXT("Attachment cycles refused"), Call(TEXT("ue_actor_edit"), Cycle).Code, FString(TEXT("InvalidParameters")));
    Call(TEXT("ue_actor_edit"), ActorArgs(TEXT("{\"action\":\"detach\"}"))); TestTrue(TEXT("Detach preserves world pose"), !A->GetAttachParentActor() && A->GetActorLocation().Equals(FVector(400,500,600))); GEditor->UndoTransaction(); TestTrue(TEXT("Undo restores attachment"), A->GetAttachParentActor() == Parent);
    auto Property = Args(TEXT("{\"property\":\"CastShadow\",\"value\":false}")); auto* Component = A->GetStaticMeshComponent(); const bool OldShadow = Component->CastShadow; Property->SetStringField(TEXT("object"), Component->GetPathName()); auto Changed = Call(TEXT("ue_object_property_edit"), Property); if (!Changed.Value) AddError(Changed.Message); TestTrue(TEXT("Native component property modified"), Changed.Value && !Component->CastShadow); GEditor->UndoTransaction(); TestEqual(TEXT("Undo restores component property"), bool(Component->CastShadow), OldShadow);
    auto PropertyQuery = MakeShared<FJsonObject>(); PropertyQuery->SetStringField(TEXT("object"), Component->GetPathName()); PropertyQuery->SetStringField(TEXT("filter"), TEXT("CastShadow")); auto PropertyRead = Call(TEXT("ue_object_properties"), PropertyQuery, false); TestTrue(TEXT("Native property inspection exposes writable field"), PropertyRead.Value && PropertyRead.Value->GetArrayField(TEXT("properties")).Num() > 0 && PropertyRead.Value->GetArrayField(TEXT("properties"))[0]->AsObject()->GetBoolField(TEXT("editableByTool")));
    auto Copy = Call(TEXT("ue_actor_edit"), ActorArgs(TEXT("{\"action\":\"duplicate\",\"offset\":[10,0,0]}"))); if (!Copy.Value) { AddError(Copy.Message); return false; } auto* D = FindObject<AStaticMeshActor>(nullptr, *Copy.Value->GetStringField(TEXT("actor"))); if (!D) return false; D->SetFlags(RF_Transient); Owned.Actors.Add(D);
    TestTrue(TEXT("Duplicate preserves mesh and applies offset"), D != A && D->GetStaticMeshComponent()->GetStaticMesh() == Component->GetStaticMesh() && D->GetActorLocation().Equals(A->GetActorLocation() + FVector(10,0,0)));
    auto Delete = MakeShared<FJsonObject>(); Delete->SetStringField(TEXT("actor"), D->GetPathName()); Delete->SetStringField(TEXT("action"), TEXT("delete")); auto Deleted = Call(TEXT("ue_actor_edit"), Delete); TestTrue(TEXT("Delete changes actual world"), Deleted.Value && !IsValid(D)); GEditor->UndoTransaction(); TestTrue(TEXT("Undo restores deleted actor"), IsValid(D));
    auto Query = MakeShared<FJsonObject>(); Query->SetStringField(TEXT("filter"), Label); Query->SetNumberField(TEXT("limit"), 1); auto Listed = Call(TEXT("ue_actors_list"), Query, false); TestTrue(TEXT("Paged actor listing"), Listed.Value && Listed.Value->GetArrayField(TEXT("actors")).Num() == 1);
    TestEqual(TEXT("Invalid nested vectors rejected for direct C++ callers"), Call(TEXT("ue_actor_edit"), ActorArgs(TEXT("{\"action\":\"transform\",\"location\":[1,2]}"))).Code, FString(TEXT("InvalidParameters")));
    const auto Original = W->GetPathName(); TestEqual(TEXT("Dirty-world replacement refused"), Call(TEXT("ue_level_open"), Args(TEXT("{\"action\":\"new\"}"))).Code, FString(TEXT("UnsavedLevels"))); TestEqual(TEXT("World preserved after refusal"), GEditor->GetEditorWorldContext().World()->GetPathName(), Original);
    auto Inputs = MakeShared<FJsonObject>(); Inputs->SetStringField(TEXT("actor"), A->GetPathName());
    TestTrue(TEXT("Python calls C++ actor editor"), Python(this, TEXT("import json\np = {'actor': parameters['actor'], 'action': 'transform', 'location': [700, 800, 900]}\nreply = json.loads(unreal.CyUEEditorTools.call_tool('ue_actor_edit', json.dumps(p)))\nassert 'result' in reply, reply\nresult = reply"), Inputs));
    auto PythonStatus = Call(TEXT("ue_python_status"), MakeShared<FJsonObject>(), false); if (PythonStatus.Value->GetBoolField(TEXT("available"))) TestTrue(TEXT("Python change reaches real actor"), A->GetActorLocation().Equals(FVector(700,800,900)));
    return !HasAnyErrors();
}

#if CYUE_WITH_NIAGARA
namespace CyUEWorldTest {
class FCompileWait : public IAutomationLatentCommand {
    FAutomationTestBase* Test; UNiagaraSystem* Asset; double Started = FPlatformTime::Seconds(); bool Finished = false;
public:
    FCompileWait(FAutomationTestBase* InTest, UNiagaraSystem* InAsset) : Test(InTest), Asset(InAsset) {}
    ~FCompileWait() { if (Finished) { Asset->RemoveFromRoot(); Asset->GetOutermost()->SetDirtyFlag(false); } }
    bool Update() override { auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("system"), Asset->GetPathName()); auto R = Call(TEXT("ue_niagara_compile_status"), P, false); if (!R.Value) { Test->AddError(R.Message); Finished = !Asset->HasOutstandingCompilationRequests(true); return true; } if (R.Value->GetBoolField(TEXT("pending"))) { if (FPlatformTime::Seconds() - Started < 90.) return false; Test->AddError(TEXT("Niagara compilation timed out; fixture retained while engine jobs are pending")); return true; } Finished = true; FFileHelper::SaveStringToFile(CyUEJson::Stringify(R.Value.ToSharedRef()), *(FPaths::ProjectSavedDir() / TEXT("NiagaraCompileResult.json"))); Test->TestTrue(TEXT("Actual Niagara compiler succeeds independently of render availability"), R.Value->GetBoolField(TEXT("compileSucceeded"))); if (R.Value->GetBoolField(TEXT("renderingAvailable"))) Test->TestTrue(TEXT("Compiled Niagara system is runnable with rendering enabled"), R.Value->GetBoolField(TEXT("readyToRun"))); Test->TestTrue(TEXT("Compiler diagnostics returned"), R.Value->GetArrayField(TEXT("diagnostics")).Num() >= 2); return true; }
};
}
#endif
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyNiagaraNative, "CyUEMCP.World.Niagara", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyNiagaraNative::RunTest(const FString&) {
    using namespace CyUEWorldTest; if (!FCyUEBridgeModule::Get().Start()) return false; auto Status = Call(TEXT("ue_niagara_status"), MakeShared<FJsonObject>(), false); if (!Status.Value) return false;
#if !CYUE_WITH_NIAGARA
    TestFalse(TEXT("Disabled Niagara reported honestly"), Status.Value->GetBoolField(TEXT("available"))); TestEqual(TEXT("Native world tools survive Niagara absence"), Call(TEXT("ue_levels_inspect"), MakeShared<FJsonObject>(), false).Code, FString()); auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("system"), TEXT("/Temp/Missing.Missing")); TestEqual(TEXT("Unavailable Niagara tool has actionable error"), Call(TEXT("ue_niagara_inspect"), P, false).Code, FString(TEXT("SupportUnavailable"))); return !HasAnyErrors();
#else
    if (!Status.Value->GetBoolField(TEXT("available"))) { AddError(TEXT("Niagara unavailable in enabled test build")); return false; }
    auto* Template = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain")); if (!Template) { AddError(TEXT("Engine Fountain fixture missing")); return false; } const bool TemplateDirty = Template->GetOutermost()->IsDirty();
    auto* Package = CreatePackage(*(TEXT("/Temp/CyNiagara_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))); Package->SetFlags(RF_Transient); auto* Asset = CyUEWorldFixtures::CreateSystem(Package, TEXT("NativeFixture")); if (!Asset) { AddError(TEXT("Niagara System factory unavailable")); return false; } Asset->AddToRoot();
    struct FOwned { UNiagaraSystem* Asset; bool Transfer = false; ~FOwned() { if (!Transfer) { Asset->RemoveFromRoot(); Asset->GetOutermost()->SetDirtyFlag(false); } } } Owned{Asset};
#if ENGINE_MAJOR_VERSION >= 5
    FNiagaraEditorUtilities::AddEmitterToSystem(*Asset, *Template, Template->GetExposedVersion().VersionGuid);
#else
    FNiagaraEditorUtilities::AddEmitterToSystem(*Asset, *Template);
#endif
    if (!Asset->GetEmitterHandles().Num()) return false; const auto Handle = Asset->GetEmitterHandles().Last();
    auto InitialCompile = MakeShared<FJsonObject>(); InitialCompile->SetStringField(TEXT("system"), Asset->GetPathName()); InitialCompile->SetBoolField(TEXT("force"), true); Call(TEXT("ue_niagara_compile_request"), InitialCompile); Asset->WaitForCompilationComplete(false, false);
    auto Params = [&](const FString& Json) { auto P = Args(Json); P->SetStringField(TEXT("system"), Asset->GetPathName()); return P; };
    FValues Trace; auto Checkpoint = [&](const TCHAR* Step) { auto State = Call(TEXT("ue_niagara_compile_status"), Params(TEXT("{}")), false); if (State.Value) { State.Value->SetStringField(TEXT("phase"), Step);
#if ENGINE_MAJOR_VERSION >= 5
        State.Value->SetStringField(TEXT("requiredSystemUpdate"), GetDefault<UNiagaraEditorSettings>()->RequiredSystemUpdateScript.ToString());
        State.Value->SetNumberField(TEXT("updateUsage"), static_cast<int32>(Asset->GetSystemUpdateScript()->GetUsage()));
        if (auto* Source = Cast<UNiagaraScriptSource>(Asset->GetSystemUpdateScript()->GetLatestSource())) { FValues Outputs; TArray<UNiagaraNodeOutput*> Nodes; Source->NodeGraph->GetNodesOfClass(Nodes); for (auto* N : Nodes) { auto O = MakeShared<FJsonObject>(); O->SetNumberField(TEXT("usage"), static_cast<int32>(N->GetUsage())); O->SetStringField(TEXT("id"), N->GetUsageId().ToString()); Push(Outputs, O); } State.Value->SetArrayField(TEXT("outputs"), Outputs); }
#endif
        Push(Trace, State.Value.ToSharedRef()); auto Root = MakeShared<FJsonObject>(); Root->SetArrayField(TEXT("steps"), Trace); FFileHelper::SaveStringToFile(CyUEJson::Stringify(Root), *(FPaths::ProjectSavedDir() / TEXT("NiagaraCompileTrace.json"))); } }; Checkpoint(TEXT("initial"));
    auto AddParam = Params(TEXT("{\"action\":\"add\",\"name\":\"User.NativeRate\",\"type\":\"float\",\"value\":123}")); TestEqual(TEXT("Niagara writes gated"), Call(TEXT("ue_niagara_parameter_edit"), AddParam, false).Code, FString(TEXT("AccessDenied"))); auto Added = Call(TEXT("ue_niagara_parameter_edit"), AddParam); if (!Added.Value) { AddError(Added.Message); return false; }
    const FNiagaraVariable Variable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.NativeRate")); TestEqual(TEXT("Actual System default stored"), Asset->GetExposedParameters().GetParameterValue<float>(Variable), 123.f);
    auto Set = Call(TEXT("ue_niagara_parameter_edit"), Params(TEXT("{\"action\":\"set\",\"name\":\"User.NativeRate\",\"value\":456}"))); TestTrue(TEXT("Parameter changed"), Set.Value && Asset->GetExposedParameters().GetParameterValue<float>(Variable) == 456.f); GEditor->UndoTransaction(); TestEqual(TEXT("Undo restores exposed parameter"), Asset->GetExposedParameters().GetParameterValue<float>(Variable), 123.f);
    { auto* W = GEditor->GetEditorWorldContext().World(); const bool Dirty = W->GetOutermost()->IsDirty(); FActorSpawnParameters Spawn; Spawn.ObjectFlags = RF_Transient | RF_Transactional; auto* Actor = W->SpawnActor<AActor>(Spawn);
      if (!Actor) return false; auto* Component = NewObject<UNiagaraComponent>(Actor, TEXT("NativeNiagaraComponent"), RF_Transient | RF_Transactional); Actor->AddInstanceComponent(Component); Component->SetAsset(Asset);
      auto Override = Args(TEXT("{\"action\":\"set\",\"name\":\"User.NativeRate\",\"value\":77}")); Override->SetStringField(TEXT("component"), Component->GetPathName()); auto Changed = Call(TEXT("ue_niagara_parameter_edit"), Override); TestTrue(TEXT("Native component override set"), Changed.Value && Component->GetOverrideParameters().GetParameterValue<float>(Variable) == 77.f); TestEqual(TEXT("Instance override preserves System default"), Asset->GetExposedParameters().GetParameterValue<float>(Variable), 123.f); GEditor->UndoTransaction(); TestEqual(TEXT("Undo restores component override"), Component->GetOverrideParameters().GetParameterValue<float>(Variable), 123.f);
      auto Query = MakeShared<FJsonObject>(); Query->SetStringField(TEXT("component"), Component->GetPathName()); auto Read = Call(TEXT("ue_niagara_inspect"), Query, false); TestTrue(TEXT("Component inspection includes instance values"), Read.Value && Read.Value->HasField(TEXT("instanceParameters"))); W->DestroyActor(Actor); W->GetOutermost()->SetDirtyFlag(Dirty); }
    Checkpoint(TEXT("parameters")); auto Target = Params(TEXT("{}")); Target->SetStringField(TEXT("emitter"), Handle.GetId().ToString(EGuidFormats::DigitsWithHyphens)); auto Stacks = Call(TEXT("ue_niagara_stack_inspect"), Target, false); if (!Stacks.Value) { AddError(Stacks.Message); return false; } Checkpoint(TEXT("firstInspection"));
    FString StackId; for (const auto& Item : Stacks.Value->GetArrayField(TEXT("stacks"))) if (Item->AsObject()->GetStringField(TEXT("usageName")) == TEXT("EmitterUpdateScript")) StackId = Item->AsObject()->GetStringField(TEXT("stack"));
    if (StackId.IsEmpty()) { AddError(TEXT("Real emitter update stack missing")); return false; } Target->SetStringField(TEXT("stack"), StackId); Target->SetBoolField(TEXT("inputs"), true);
    auto Before = Call(TEXT("ue_niagara_stack_inspect"), Target, false); const int32 BeforeCount = Before.Value ? Before.Value->GetIntegerField(TEXT("total")) : -1;
    auto Edit = Params(TEXT("{\"action\":\"add_module\",\"script\":\"/Niagara/Modules/Emitter/SpawnRate.SpawnRate\"}")); Edit->SetStringField(TEXT("emitter"), Handle.GetId().ToString(EGuidFormats::DigitsWithHyphens)); Edit->SetStringField(TEXT("stack"), StackId); auto Module = Call(TEXT("ue_niagara_stack_edit"), Edit); if (!Module.Value) { AddError(Module.Message); return false; }
    if (Module.Value->GetArrayField(TEXT("addedModules")).Num() == 0) { AddError(TEXT("Module paste returned no added node")); return false; } const FString ModuleId = Module.Value->GetArrayField(TEXT("addedModules"))[0]->AsObject()->GetStringField(TEXT("module"));
    auto After = Call(TEXT("ue_niagara_stack_inspect"), Target, false); TestTrue(TEXT("Actual Niagara module inserted"), After.Value && After.Value->GetIntegerField(TEXT("total")) == BeforeCount + 1); GEditor->UndoTransaction(); auto Undone = Call(TEXT("ue_niagara_stack_inspect"), Target, false); TestTrue(TEXT("Undo removes inserted module"), Undone.Value && Undone.Value->GetIntegerField(TEXT("total")) == BeforeCount); GEditor->RedoTransaction();
    After = Call(TEXT("ue_niagara_stack_inspect"), Target, false); FString InputPath; for (const auto& Entry : After.Value->GetArrayField(TEXT("modules"))) if (Entry->AsObject()->GetStringField(TEXT("module")) == ModuleId) for (const auto& Input : Entry->AsObject()->GetArrayField(TEXT("inputs"))) if (Input->AsObject()->GetStringField(TEXT("input")).EndsWith(TEXT("SpawnRate"))) InputPath = Input->AsObject()->GetStringField(TEXT("input"));
    if (InputPath.IsEmpty()) { AddError(TEXT("SpawnRate input path unavailable")); return false; }
    Edit->RemoveField(TEXT("script")); Edit->SetStringField(TEXT("module"), ModuleId); Edit->SetStringField(TEXT("input"), InputPath); Edit->SetStringField(TEXT("action"), TEXT("set_input")); Edit->SetNumberField(TEXT("value"), 321); auto InputSet = Call(TEXT("ue_niagara_stack_edit"), Edit); if (!InputSet.Value) { AddError(InputSet.Message); return false; }
    After = Call(TEXT("ue_niagara_stack_inspect"), Target, false); bool ActualInput = false; for (const auto& Entry : After.Value->GetArrayField(TEXT("modules"))) if (Entry->AsObject()->GetStringField(TEXT("module")) == ModuleId) for (const auto& Input : Entry->AsObject()->GetArrayField(TEXT("inputs"))) if (Input->AsObject()->GetStringField(TEXT("input")) == InputPath) ActualInput = Input->AsObject()->HasField(TEXT("value")) && Input->AsObject()->GetNumberField(TEXT("value")) == 321.; TestTrue(TEXT("Module input actually changed"), ActualInput);
    Edit->SetStringField(TEXT("action"), TEXT("link_input")); Edit->RemoveField(TEXT("value")); Edit->SetStringField(TEXT("parameter"), TEXT("User.NativeRate")); auto Linked = Call(TEXT("ue_niagara_stack_edit"), Edit); TestTrue(TEXT("Native input linked to exposed parameter"), Linked.Value.IsValid()); if (!Linked.Value) AddError(Linked.Message);
    Edit->SetStringField(TEXT("action"), TEXT("set_enabled")); Edit->SetBoolField(TEXT("enabled"), false); auto Disabled = Call(TEXT("ue_niagara_stack_edit"), Edit); TestTrue(TEXT("Module can be disabled"), Disabled.Value.IsValid()); GEditor->UndoTransaction();
    Edit->SetStringField(TEXT("action"), TEXT("remove_module")); auto Removed = Call(TEXT("ue_niagara_stack_edit"), Edit); TestTrue(TEXT("Module removed through native stack API"), Removed.Value.IsValid()); auto RemovedView = Call(TEXT("ue_niagara_stack_inspect"), Target, false); TestTrue(TEXT("Stack is back to original module count"), RemovedView.Value && RemovedView.Value->GetIntegerField(TEXT("total")) == BeforeCount); GEditor->UndoTransaction();
    auto Inputs = MakeShared<FJsonObject>(); Inputs->SetStringField(TEXT("system"), Asset->GetPathName()); TestTrue(TEXT("Python invokes native Niagara parameter editor"), Python(this, TEXT("import json\np = {'system': parameters['system'], 'action': 'set', 'name': 'User.NativeRate', 'value': 789}\nr = json.loads(unreal.CyUEEditorTools.call_tool('ue_niagara_parameter_edit', json.dumps(p)))\nassert 'result' in r, r\nresult = r"), Inputs));
    TestEqual(TEXT("Original engine emitter was never modified"), Template->GetOutermost()->IsDirty(), TemplateDirty);
    Checkpoint(TEXT("afterEdits")); auto Requested = Call(TEXT("ue_niagara_compile_request"), Params(TEXT("{\"force\":true}"))); if (!Requested.Value) { AddError(Requested.Message); return false; } Owned.Transfer = true; AddCommand(new FCompileWait(this, Asset)); return !HasAnyErrors();
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyMapLifecycle, "CyUEMCP.World.MapLifecycle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyMapLifecycle::RunTest(const FString&) {
    using namespace CyUEWorldTest;
    if (!FParse::Param(FCommandLine::Get(), TEXT("CyWorldLifecycleTest"))) { AddInfo(TEXT("Map lifecycle requires -CyWorldLifecycleTest in an isolated test project; no map replaced.")); return true; }
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 3
    AddExpectedError(TEXT("WorldSettings - EditCondition attempted to use an invalid operand \"WorldPartition\""), EAutomationExpectedErrorFlags::Contains, 0);
#endif
    if (!FCyUEBridgeModule::Get().Start()) return false; const FString Folder = TEXT("/Game/CyNativeMapTests/T") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto Bootstrap = MakeShared<FJsonObject>(); Bootstrap->SetStringField(TEXT("path"), Folder / TEXT("Bootstrap")); auto Preserved = Call(TEXT("ue_level_save"), Bootstrap); if (!Preserved.Value) { AddError(Preserved.Message); return false; }
    auto NewMap = Call(TEXT("ue_level_open"), Args(TEXT("{\"action\":\"new\"}"))); if (!NewMap.Value) { AddError(NewMap.Message); return false; }
    auto Save = MakeShared<FJsonObject>(); Save->SetStringField(TEXT("path"), Folder / TEXT("Main")); auto Main = Call(TEXT("ue_level_save"), Save); if (!Main.Value) { AddError(Main.Message); return false; }
    NewMap = Call(TEXT("ue_level_open"), Args(TEXT("{\"action\":\"new\"}"))); if (!NewMap.Value) { AddError(NewMap.Message); return false; } Save->SetStringField(TEXT("path"), Folder / TEXT("Sub")); auto Sub = Call(TEXT("ue_level_save"), Save); if (!Sub.Value) { AddError(Sub.Message); return false; }
    auto Load = Args(TEXT("{\"action\":\"load\"}")); Load->SetStringField(TEXT("path"), Folder / TEXT("Main")); auto Opened = Call(TEXT("ue_level_open"), Load); if (!Opened.Value) { AddError(Opened.Message); return false; }
    auto Add = Args(TEXT("{\"action\":\"add_sublevel\"}")); Add->SetStringField(TEXT("level"), Folder / TEXT("Sub")); auto Added = Call(TEXT("ue_level_edit"), Add); if (!Added.Value) { AddError(Added.Message); return false; } TestTrue(TEXT("Actual sublevel loaded"), Added.Value->GetArrayField(TEXT("levels")).Num() >= 2);
    auto Visibility = Args(TEXT("{\"action\":\"set_visibility\",\"visible\":false}")); Visibility->SetStringField(TEXT("level"), Folder / TEXT("Sub")); TestTrue(TEXT("Loaded level visibility changed"), Call(TEXT("ue_level_edit"), Visibility).Value.IsValid());
    Save->SetStringField(TEXT("path"), Folder / TEXT("Main")); TestTrue(TEXT("Explicit map save succeeds"), Call(TEXT("ue_level_save"), Save).Value.IsValid());
    TestTrue(TEXT("Saved project map is retained"), FPackageName::DoesPackageExist(Folder / TEXT("Main")) && FPackageName::DoesPackageExist(Folder / TEXT("Sub"))); AddInfo(TEXT("Retained test maps: ") + Folder); return !HasAnyErrors();
}
#endif
