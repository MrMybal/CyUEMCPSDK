#include "CyUEBridge.h"
#include "CyUEEditorTools.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "GameFramework/Actor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Kismet2/KismetEditorUtilities.h"
#if CYUE_WITH_NIAGARA
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "CyUEWorldFixturesTests.inl"
#endif
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyPythonBridge, "CyUEMCP.Python.Bridge", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyPythonBridge::RunTest(const FString&) {
    if (!FCyUEBridgeModule::Get().Start()) { AddError(TEXT("Native bridge did not start")); return false; }
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime();
    auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    auto Empty = MakeShared<FJsonObject>();
    const auto Status = Registry.Execute(TEXT("ue_python_status"), {}, Empty, false);
    TestTrue(TEXT("Python status is a real registered tool"), Status.Value.IsValid());
    if (!Status.Value) return false;
    const FString Workspace = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CyPythonTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
    IFileManager::Get().MakeDirectory(*Workspace, true);
    auto Permissions = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
    const bool BeforeWrites = Permissions && Permissions->GetBoolField(TEXT("writes"));
    struct FCleanup {
        TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime; FString Workspace; bool Writes;
        ~FCleanup() { Runtime->Call(Writes ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); IFileManager::Get().DeleteDirectory(*Workspace, false, true); }
    } Cleanup{Runtime, Workspace, BeforeWrites};
    auto Run = [&](const FString& Code, bool Allow = true, TSharedPtr<FJsonObject> Parameters = {}) {
        auto Args = MakeShared<FJsonObject>(); Args->SetStringField(TEXT("code"), Code);
        if (Parameters) Args->SetObjectField(TEXT("parameters"), Parameters);
        return Registry.Execute(TEXT("ue_python_execute"), {TEXT("test-owned"), Workspace}, Args, Allow);
    };
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":false}"));
    TestEqual(TEXT("Scripts are refused before their source executes"), Run(TEXT("raise RuntimeError('must not execute')"), false).Code, FString(TEXT("AccessDenied")));
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}"));
    if (FParse::Param(FCommandLine::Get(), TEXT("DisablePython"))) {
        TestFalse(TEXT("Disabled Python reported honestly"), Status.Value->GetBoolField(TEXT("available")));
        TestEqual(TEXT("Optional Python absence does not call an unavailable interpreter"), Run(TEXT("result = 1")).Code, FString(TEXT("SupportUnavailable")));
        TestTrue(TEXT("Native editor extension still works without Python"), CyUEJson::Parse(UCyUEEditorTools::ListTools())->HasField(TEXT("tools")));
        return true;
    }
    if (!Status.Value->GetBoolField(TEXT("available"))) { AddError(TEXT("Embedded Python unavailable in the enabled test run")); return false; }
    auto Inputs = MakeShared<FJsonObject>(); Inputs->SetNumberField(TEXT("value"), 41); Inputs->SetStringField(TEXT("text"), TEXT("Cy\u00e9"));
    auto First = Run(TEXT("import json\nprint('CYUE_ENGINE_PYTHON_OK')\nvariable_from_previous = 1\nresult = {'answer': parameters['value'] + 1, 'text': parameters['text'], 'engine': unreal.SystemLibrary.get_engine_version(), 'tools': json.loads(unreal.CyUEEditorTools.list_tools())['tools'], 'workspace': unreal.CyUEEditorTools.get_task_workspace()}"), true, Inputs);
    TestTrue(TEXT("Multiline code executes inside Unreal"), First.Value.IsValid());
    if (!First.Value) { AddError(First.Message); return false; }
    const auto Data = First.Value->GetObjectField(TEXT("result"));
    TestEqual(TEXT("Structured result returned"), Data->GetNumberField(TEXT("answer")), 42.);
    TestEqual(TEXT("Unicode parameters preserved"), Data->GetStringField(TEXT("text")), FString(TEXT("Cy\u00e9")));
    TestEqual(TEXT("Native extension sees only this task workspace"), Data->GetStringField(TEXT("workspace")), Workspace);
    TestTrue(TEXT("Standard Unreal Python API available"), !Data->GetStringField(TEXT("engine")).IsEmpty());
    TestTrue(TEXT("Print output captured"), CyUEJson::Stringify(First.Value.ToSharedRef()).Contains(TEXT("CYUE_ENGINE_PYTHON_OK")));
    auto Isolated = Run(TEXT("result = 'variable_from_previous' in globals()"));
    TestTrue(TEXT("Script globals isolated between calls"), Isolated.Value && !Isolated.Value->GetBoolField(TEXT("result")));
    AddExpectedError(TEXT("CYUE_EXPECTED_SCRIPT_ERROR"), EAutomationExpectedErrorFlags::Contains, 1);
    AddExpectedError(TEXT("(Traceback \\(most recent call last\\):|File \"<(string|CyUE editor script)>\")"), EAutomationExpectedErrorFlags::Contains, 0);
    auto Failed = Run(TEXT("print('output before failure')\nraise ValueError('CYUE_EXPECTED_SCRIPT_ERROR')"));
    TestEqual(TEXT("Python failure is a tool failure"), Failed.Code, FString(TEXT("PythonExecutionFailed")));
    TestTrue(TEXT("Actual traceback and earlier output preserved"), Failed.Message.Contains(TEXT("ValueError")) && Failed.Message.Contains(TEXT("output before failure")));
    auto Recursive = Run(TEXT("import json\nresult = json.loads(unreal.CyUEEditorTools.call_tool('ue_python_execute', '{\"code\":\"result = 1\"}'))"));
    TestTrue(TEXT("Recursive bridge execution refused"), Recursive.Value && Recursive.Value->GetObjectField(TEXT("result"))->GetObjectField(TEXT("error"))->GetStringField(TEXT("code")) == TEXT("PythonReentryDenied"));
    UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!World) { AddError(TEXT("Editor world unavailable")); return false; }
    TArray<TWeakObjectPtr<AActor>> PreviousSelection;
    for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It) if (auto* Actor = Cast<AActor>(*It)) PreviousSelection.Add(Actor);
    const bool WasDirty = World->GetOutermost()->IsDirty();
    FActorSpawnParameters Spawn; Spawn.ObjectFlags |= RF_Transient | RF_Transactional;
    AActor* Actor = World->SpawnActor<AActor>(Spawn);
    if (!Actor) { AddError(TEXT("Transient actor fixture could not be created")); return false; }
    GEditor->SelectNone(false, true); GEditor->SelectActor(Actor, true, false);
    auto ActorInputs = MakeShared<FJsonObject>(); ActorInputs->SetStringField(TEXT("path"), Actor->GetPathName()); ActorInputs->SetStringField(TEXT("label"), TEXT("CyPython_Actor"));
    auto Edited = Run(TEXT("import json\nactor = unreal.find_object(None, parameters['path'])\nwith unreal.ScopedEditorTransaction('Cy Python test'):\n    actor.modify()\n    actor.set_actor_label(parameters['label'], False)\nresult = {'label': actor.get_actor_label(), 'native': json.loads(unreal.CyUEEditorTools.call_tool('ue_list_selection', '{}'))}"), true, ActorInputs);
    TestTrue(TEXT("Python edits a real transient editor actor"), Edited.Value.IsValid());
    TestEqual(TEXT("Actor change reached the editor"), Actor->GetActorLabel(), FString(TEXT("CyPython_Actor")));
    GEditor->SelectNone(false, true); World->DestroyActor(Actor);
    for (auto Weak : PreviousSelection) if (auto* Previous = Weak.Get()) GEditor->SelectActor(Previous, true, false);
    World->GetOutermost()->SetDirtyFlag(WasDirty);
    return !HasAnyErrors();
}
namespace {
class FCyPythonMcpWait : public IAutomationLatentCommand {
    FAutomationTestBase* Test; FProcHandle Process;
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime;
    FString Report; bool Writes; double Started = FPlatformTime::Seconds();
    UBlueprint* Fixture;
    UObject* NiagaraFixture;
public:
    FCyPythonMcpWait(FAutomationTestBase* T, FProcHandle P, TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> R, FString Path, bool Before, UBlueprint* BP, UObject* Niagara)
        : Test(T), Process(P), Runtime(R), Report(MoveTemp(Path)), Writes(Before), Fixture(BP), NiagaraFixture(Niagara) {}
    ~FCyPythonMcpWait() { Fixture->RemoveFromRoot(); Fixture->GetOutermost()->SetDirtyFlag(false); if (NiagaraFixture) { NiagaraFixture->RemoveFromRoot(); NiagaraFixture->GetOutermost()->SetDirtyFlag(false); } }
    bool Update() override {
        if (FPlatformProcess::IsProcRunning(Process) && FPlatformTime::Seconds() - Started < 40) return false;
        if (FPlatformProcess::IsProcRunning(Process)) { FPlatformProcess::TerminateProc(Process); Test->AddError(TEXT("MCP Python runner timed out")); }
        int32 Code = -1; FPlatformProcess::GetProcReturnCode(Process, &Code); FPlatformProcess::CloseProc(Process);
        Runtime->Call(Writes ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}"));
        Test->TestEqual(TEXT("Authenticated native MCP/stdio/Python runner exit"), Code, 0);
        FString Text;
        auto Result = FFileHelper::LoadFileToString(Text, *Report) ? CyUEJson::Parse(Text) : TSharedPtr<FJsonObject>();
        Test->TestTrue(TEXT("Actual embedded Python round trip over MCP"), Result && Result->GetBoolField(TEXT("embeddedPythonOverMcp")));
        Test->TestTrue(TEXT("Actual asset inspection over MCP"), Result && Result->GetBoolField(TEXT("assetInspectionOverMcp")));
        Test->TestTrue(TEXT("Actual Blueprint editing/compile over MCP"), Result && Result->GetBoolField(TEXT("blueprintEditingOverMcp")) && Result->GetBoolField(TEXT("blueprintSurvivesTaskCleanup")));
        Test->TestTrue(TEXT("Actual editor actor editing over MCP"), Result && Result->GetBoolField(TEXT("worldActorEditingOverMcp")));
        if (NiagaraFixture) Test->TestTrue(TEXT("Actual Niagara stack editing over MCP"), Result && Result->GetBoolField(TEXT("niagaraStackEditingOverMcp")));
        return true;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyPythonMcp, "CyUEMCP.Python.MCPRoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyPythonMcp::RunTest(const FString&) {
    if (FParse::Param(FCommandLine::Get(), TEXT("DisablePython"))) return true;
    FString Program; FParse::Value(FCommandLine::Get(), TEXT("CyUEEditorCheckPath="), Program);
    if (Program.IsEmpty() || !IFileManager::Get().FileExists(*Program)) { AddError(TEXT("Supply -CyUEEditorCheckPath=<native test executable> for this integration test.")); return false; }
    auto& Bridge = FCyUEBridgeModule::Get(); if (!Bridge.Start()) return false;
    auto Runtime = Bridge.GetRuntime(); auto Before = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}"));
    const FString Report = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CyPythonMCP.json"));
#if PLATFORM_WINDOWS
    const FString Relay = FPaths::GetPath(Program) / TEXT("CyUEMCPRelay.exe");
#else
    const FString Relay = FPaths::GetPath(Program) / TEXT("CyUEMCPRelay");
#endif
    UPackage* Package = CreatePackage(*(TEXT("/Temp/CyMCPGraph_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))); Package->SetFlags(RF_Transient);
    UBlueprint* Fixture = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), Package, TEXT("MCPFixture"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!Fixture) { Runtime->Call(Before->GetBoolField(TEXT("writes")) ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); AddError(TEXT("Cannot create transient MCP graph fixture")); return false; }
    Fixture->SetFlags(RF_Transient); Fixture->AddToRoot();
    UObject* NiagaraFixture = nullptr; FString NiagaraArgument;
#if CYUE_WITH_NIAGARA
    if (auto* Template = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"))) {
        auto* System = CyUEWorldFixtures::CreateSystem(Package, TEXT("NiagaraMCPFixture")); if (!System) { AddError(TEXT("Niagara fixture factory unavailable")); Fixture->RemoveFromRoot(); return false; } System->AddToRoot(); NiagaraFixture = System;
#if ENGINE_MAJOR_VERSION >= 5
        FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template, Template->GetExposedVersion().VersionGuid);
#else
        FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template);
#endif
        NiagaraArgument = TEXT(" \"--niagara=") + System->GetPathName() + TEXT("\"");
    }
#endif
    const FString Arguments = FString::Printf(TEXT("\"%s\" \"%s\" \"%s\" --python \"--blueprint=%s\""), *Bridge.GetConnectionFile(), *Report, *Relay, *Fixture->GetPathName()) + NiagaraArgument;
    auto Process = FPlatformProcess::CreateProc(*Program, *Arguments, false, true, true, nullptr, 0, nullptr, nullptr);
    if (!Process.IsValid()) { Fixture->RemoveFromRoot(); Fixture->GetOutermost()->SetDirtyFlag(false); if (NiagaraFixture) NiagaraFixture->RemoveFromRoot(); Runtime->Call(Before->GetBoolField(TEXT("writes")) ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); AddError(TEXT("Cannot start native MCP runner")); return false; }
    AddCommand(new FCyPythonMcpWait(this, Process, Runtime, Report, Before->GetBoolField(TEXT("writes")), Fixture, NiagaraFixture)); return true;
}
#endif
