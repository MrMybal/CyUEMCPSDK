#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#if WITH_DEV_AUTOMATION_TESTS && __has_include("AlphaAIBridge.h") && __has_include("BetaAIBridge.h")
#include "AlphaAIBridge.h"
#include "BetaAIBridge.h"
#include "AlphaAIEditorTools.h"
#include "BetaAIEditorTools.h"
#include "AlphaAIAssistant.h"
#include "BetaAIAssistant.h"
#include "Widgets/SWidget.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyEmbeddedCopies, "CyUEMCP.Python.EmbeddedCopies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyEmbeddedCopies::RunTest(const FString&) {
    auto A = FAlphaAIBridgeModule::Get().GetRuntime(); auto B = FBetaAIBridgeModule::Get().GetRuntime();
    TestTrue(TEXT("Both single Editor modules start independently"), A.IsValid() && B.IsValid());
    if (!A || !B) return false;
    TestTrue(TEXT("Renamed native DLLs are separate images"), A->Library != B->Library);
    TestTrue(TEXT("Independent native services"), A->Service != B->Service);
    TestNotEqual(TEXT("Connection files do not collide"), FAlphaAIBridgeModule::Get().GetConnectionFile(), FBetaAIBridgeModule::Get().GetConnectionFile());
    auto InfoA = AlphaAIJson::Parse(A->Call(TEXT("{\"action\":\"info\"}")));
    auto InfoB = BetaAIJson::Parse(B->Call(TEXT("{\"action\":\"info\"}")));
    TestNotEqual(TEXT("Different authenticated endpoints"), InfoA->GetStringField(TEXT("url")), InfoB->GetStringField(TEXT("url")));
    TestTrue(TEXT("Different endpoint credentials"), InfoA->GetStringField(TEXT("token")) != InfoB->GetStringField(TEXT("token")));
    auto& RA = FAlphaAIMCPCoreModule::Get().Registry; auto& RB = FBetaAIMCPCoreModule::Get().Registry;
    auto Descriptor = MakeShared<FJsonObject>(); Descriptor->SetStringField(TEXT("id"), TEXT("fixture_identity"));
    Descriptor->SetObjectField(TEXT("inputSchema"), AlphaAIJson::Parse(TEXT("{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}")));
    Descriptor->SetObjectField(TEXT("outputSchema"), AlphaAIJson::Parse(TEXT("{\"type\":\"object\"}")));
    FString Error;
    RA.Register(TEXT("EmbeddingFixture"), Descriptor, false, [](const FAlphaAIContext&, const TSharedRef<FJsonObject>&) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("integration"), TEXT("alpha")); return FAlphaAIResult::Ok(O); }, Error);
    RB.Register(TEXT("EmbeddingFixture"), Descriptor, false, [](const FBetaAIContext&, const TSharedRef<FJsonObject>&) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("integration"), TEXT("beta")); return FBetaAIResult::Ok(O); }, Error);
    A->RefreshOperations(); B->RefreshOperations();
    auto BeforeA = AlphaAIJson::Parse(A->Call(TEXT("{\"action\":\"permissions\"}")));
    auto BeforeB = BetaAIJson::Parse(B->Call(TEXT("{\"action\":\"permissions\"}")));
    struct FRestore {
        TSharedPtr<FAlphaAINativeRuntime, ESPMode::ThreadSafe> A; TSharedPtr<FBetaAINativeRuntime, ESPMode::ThreadSafe> B;
        bool WritesA, WritesB; FString Workspace;
        ~FRestore() {
            A->Call(WritesA ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}"));
            B->Call(WritesB ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}"));
            FAlphaAIMCPCoreModule::Get().Registry.UnregisterOwner(TEXT("EmbeddingFixture"));
            FBetaAIMCPCoreModule::Get().Registry.UnregisterOwner(TEXT("EmbeddingFixture"));
            IFileManager::Get().DeleteDirectory(*Workspace, false, true);
        }
    } Restore{A, B, BeforeA->GetBoolField(TEXT("writes")), BeforeB->GetBoolField(TEXT("writes")), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("EmbeddingTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits))};
    IFileManager::Get().MakeDirectory(*Restore.Workspace, true);
    A->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}")); B->Call(TEXT("{\"action\":\"writes\",\"enabled\":false}"));
    auto NativeA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("fixture_identity"), TEXT("{}")));
    auto NativeB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("fixture_identity"), TEXT("{}")));
    TestEqual(TEXT("A native helper uses A registry"), NativeA->GetObjectField(TEXT("result"))->GetStringField(TEXT("integration")), FString(TEXT("alpha")));
    TestEqual(TEXT("B native helper uses B registry"), NativeB->GetObjectField(TEXT("result"))->GetStringField(TEXT("integration")), FString(TEXT("beta")));
    auto Empty = MakeShared<FJsonObject>();
    auto Status = RA.Execute(TEXT("ue_python_status"), {}, Empty, false);
    if (Status.Value && Status.Value->GetBoolField(TEXT("available"))) {
        auto ArgsA = MakeShared<FJsonObject>(); ArgsA->SetStringField(TEXT("code"), TEXT("import json\ncross_plugin_variable = 1\nresult = json.loads(unreal.AlphaAIEditorTools.call_tool('fixture_identity', '{}'))['result']['integration']"));
        auto PythonA = RA.Execute(TEXT("ue_python_execute"), {TEXT("alpha"), Restore.Workspace / TEXT("alpha")}, ArgsA, true);
        TestTrue(TEXT("A reflected Python class operates on A"), PythonA.Value && PythonA.Value->GetStringField(TEXT("result")) == TEXT("alpha"));
        auto ArgsB = MakeShared<FJsonObject>(); ArgsB->SetStringField(TEXT("code"), TEXT("import json\nresult = {'integration': json.loads(unreal.BetaAIEditorTools.call_tool('fixture_identity', '{}'))['result']['integration'], 'isolated': 'cross_plugin_variable' not in globals()}"));
        TestEqual(TEXT("A permission does not authorize B"), RB.Execute(TEXT("ue_python_execute"), {TEXT("beta"), Restore.Workspace / TEXT("beta")}, ArgsB, true).Code, FString(TEXT("AccessDenied")));
        B->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}"));
        auto PythonB = RB.Execute(TEXT("ue_python_execute"), {TEXT("beta"), Restore.Workspace / TEXT("beta")}, ArgsB, true);
        TestTrue(TEXT("B reflected class and globals isolated"), PythonB.Value && PythonB.Value->GetObjectField(TEXT("result"))->GetStringField(TEXT("integration")) == TEXT("beta") && PythonB.Value->GetObjectField(TEXT("result"))->GetBoolField(TEXT("isolated")));
    }
    FAlphaAIAssistantContext ContextA; ContextA.Id = TEXT("embedding:alpha"); ContextA.AutomaticConnection = false;
    FBetaAIAssistantContext ContextB; ContextB.Id = TEXT("embedding:beta"); ContextB.AutomaticConnection = false;
    auto ViewA = IAlphaAIAssistantModule::Get().CreateAssistant(ContextA);
    auto ViewB = IBetaAIAssistantModule::Get().CreateAssistant(ContextB);
    TestTrue(TEXT("Both native assistant factories coexist"), &ViewA.Get() != &ViewB.Get());
    return !HasAnyErrors();
}
#endif
