#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Kismet2/KismetEditorUtilities.h"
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
    TestNotEqual(TEXT("Different local endpoints"), InfoA->GetStringField(TEXT("url")), InfoB->GetStringField(TEXT("url")));
    if (InfoA->GetBoolField(TEXT("require_token")) && InfoB->GetBoolField(TEXT("require_token")))
        TestNotEqual(TEXT("Different endpoint credentials"), InfoA->GetStringField(TEXT("token")), InfoB->GetStringField(TEXT("token")));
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
    auto AssetA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_asset_inspect"), TEXT("{\"asset\":\"/Engine/BasicShapes/Cube.Cube\",\"limit\":1}")));
    auto AssetB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_assets_search"), TEXT("{\"path\":\"/Engine/BasicShapes\",\"filter\":\"Cube\"}")));
    TestTrue(TEXT("Both renamed modules include native asset tools"), AssetA && AssetA->HasField(TEXT("result")) && AssetB && AssetB->HasField(TEXT("result")));
    auto EditB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_blueprint_edit"), TEXT("{\"asset\":\"/Temp/Missing.Missing\",\"action\":\"add_variable\",\"name\":\"Counter\",\"type\":\"int\"}")));
    TestTrue(TEXT("Generated graph editor respects its own write gate"), EditB && EditB->GetObjectField(TEXT("error"))->GetStringField(TEXT("code")) == TEXT("AccessDenied"));
    auto* EditorWorld = GEditor->GetEditorWorldContext().World(); const bool WorldWasDirty = EditorWorld->GetOutermost()->IsDirty();
    auto WorldActor = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_actor_spawn"), TEXT("{\"asset\":\"/Engine/BasicShapes/Cube.Cube\",\"label\":\"CYUE_EMBEDDED_WORLD_FIXTURE\"}")));
    if (!WorldActor || !WorldActor->HasField(TEXT("result"))) { AddError(TEXT("Renamed Alpha actor spawn failed")); return false; }
    auto* OwnedActor = FindObject<AActor>(nullptr, *WorldActor->GetObjectField(TEXT("result"))->GetStringField(TEXT("actor"))); if (!OwnedActor) return false; OwnedActor->SetFlags(RF_Transient);
    struct FActorRestore { AActor* Actor; UWorld* World; bool Dirty; ~FActorRestore() { if (IsValid(Actor)) World->EditorDestroyActor(Actor, true); World->GetOutermost()->SetDirtyFlag(Dirty); } } ActorRestore{OwnedActor, EditorWorld, WorldWasDirty};
    auto ActorInput = MakeShared<FJsonObject>(); ActorInput->SetStringField(TEXT("actor"), OwnedActor->GetPathName()); ActorInput->SetStringField(TEXT("action"), TEXT("label")); ActorInput->SetStringField(TEXT("label"), TEXT("BetaNativeActor"));
    auto ActorDenied = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_actor_edit"), BetaAIJson::Stringify(ActorInput))); TestTrue(TEXT("Alpha's actor permission does not authorize Beta"), ActorDenied && ActorDenied->GetObjectField(TEXT("error"))->GetStringField(TEXT("code")) == TEXT("AccessDenied"));
    UPackage* GraphPackage = CreatePackage(*(TEXT("/Temp/CyEmbeddedGraph_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))); GraphPackage->SetFlags(RF_Transient);
    UBlueprint* GraphFixture = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GraphPackage, TEXT("EmbeddedFixture"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!GraphFixture) { AddError(TEXT("Cannot create embedded graph fixture")); return false; }
    GraphFixture->SetFlags(RF_Transient); GraphFixture->AddToRoot();
    struct FGraphRestore { UBlueprint* BP; ~FGraphRestore() { BP->RemoveFromRoot(); BP->GetOutermost()->SetDirtyFlag(false); } } GraphRestore{GraphFixture};
    auto GraphArgs = MakeShared<FJsonObject>(); GraphArgs->SetStringField(TEXT("asset"), GraphFixture->GetPathName()); GraphArgs->SetStringField(TEXT("action"), TEXT("add_variable")); GraphArgs->SetStringField(TEXT("name"), TEXT("FromAlpha")); GraphArgs->SetStringField(TEXT("type"), TEXT("int"));
    auto NativeGraphA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_blueprint_edit"), AlphaAIJson::Stringify(GraphArgs)));
    TestTrue(TEXT("Renamed Alpha module edits a real Blueprint"), NativeGraphA && NativeGraphA->HasField(TEXT("result")) && GraphFixture->NewVariables.Num() == 1);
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
        auto GraphScript = MakeShared<FJsonObject>(); auto Inputs = MakeShared<FJsonObject>(); Inputs->SetStringField(TEXT("asset"), GraphFixture->GetPathName()); GraphScript->SetObjectField(TEXT("parameters"), Inputs);
        GraphScript->SetStringField(TEXT("code"), TEXT("import json\np = {'asset': parameters['asset'], 'action': 'add_variable', 'name': 'FromBetaPython', 'type': 'bool'}\nresult = json.loads(unreal.BetaAIEditorTools.call_tool('ue_blueprint_edit', json.dumps(p)))"));
        auto PythonGraphB = RB.Execute(TEXT("ue_python_execute"), {TEXT("beta"), Restore.Workspace / TEXT("beta")}, GraphScript, true);
        TestTrue(TEXT("Renamed Beta Python API invokes its C++ graph editor"), PythonGraphB.Value && PythonGraphB.Value->GetObjectField(TEXT("result"))->HasField(TEXT("result")) && GraphFixture->NewVariables.Num() == 2);
        auto WorldScript = MakeShared<FJsonObject>(); auto WorldInputs = MakeShared<FJsonObject>(); WorldInputs->SetStringField(TEXT("actor"), OwnedActor->GetPathName()); WorldScript->SetObjectField(TEXT("parameters"), WorldInputs);
        WorldScript->SetStringField(TEXT("code"), TEXT("import json\np = {'actor': parameters['actor'], 'action': 'transform', 'location': [11,22,33]}\nresult = json.loads(unreal.BetaAIEditorTools.call_tool('ue_actor_edit', json.dumps(p)))\nassert 'result' in result, result"));
        auto WorldPython = RB.Execute(TEXT("ue_python_execute"), {TEXT("beta"), Restore.Workspace / TEXT("beta")}, WorldScript, true); TestTrue(TEXT("Renamed Beta Python API edits Alpha-created actor through its own registry"), WorldPython.Value && OwnedActor->GetActorLocation().Equals(FVector(11,22,33)));
        auto NiagaraStatus = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_niagara_status"), TEXT("{}")));
        if (NiagaraStatus && NiagaraStatus->GetObjectField(TEXT("result"))->GetBoolField(TEXT("available"))) {
            auto NiagaraScript = MakeShared<FJsonObject>();
            NiagaraScript->SetStringField(TEXT("code"), TEXT("import json, uuid\nfx = unreal.AssetToolsHelpers.get_asset_tools().create_asset('EmbeddedFX', '/Game/CyEmbeddedNiagaraTests/T' + uuid.uuid4().hex, unreal.NiagaraSystem, unreal.NiagaraSystemFactoryNew())\nassert fx is not None\np = {'system': fx.get_path_name(), 'action': 'add', 'name': 'User.BetaRate', 'type': 'float', 'value': 19}\nr = json.loads(unreal.BetaAIEditorTools.call_tool('ue_niagara_parameter_edit', json.dumps(p)))\nassert 'result' in r, r\nresult = json.loads(unreal.BetaAIEditorTools.call_tool('ue_niagara_inspect', json.dumps({'system': fx.get_path_name()})))"));
            auto NiagaraPython = RB.Execute(TEXT("ue_python_execute"), {TEXT("beta"), Restore.Workspace / TEXT("beta")}, NiagaraScript, true); TestTrue(TEXT("Renamed Beta native Niagara tools are callable from Python"), NiagaraPython.Value && NiagaraPython.Value->GetObjectField(TEXT("result"))->HasField(TEXT("result"))); if (!NiagaraPython.Value) AddError(NiagaraPython.Message);
        }
    }
    auto SupportsA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_supports_list"), TEXT("{}")));
    auto SupportsB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_supports_list"), TEXT("{}")));
    TestTrue(TEXT("Both renamed modules expose independent support registries"), SupportsA && SupportsA->HasField(TEXT("result")) && SupportsB && SupportsB->HasField(TEXT("result")));
    const TCHAR* MaterialRequest = TEXT("{\"material\":\"/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial\"}");
    auto MaterialA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_material_inspect"), MaterialRequest));
    auto MaterialB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_material_inspect"), MaterialRequest));
    TestTrue(TEXT("Both renamed helpers inspect a real Material"),
        MaterialA && MaterialA->HasField(TEXT("result")) && MaterialB && MaterialB->HasField(TEXT("result")));
    if (SupportsA && SupportsA->HasField(TEXT("result"))) {
        bool BeforeActors = true; for (const auto& Item : SupportsA->GetObjectField(TEXT("result"))->GetArrayField(TEXT("supports"))) if (Item->AsObject()->GetStringField(TEXT("id")) == TEXT("actors")) BeforeActors = Item->AsObject()->GetBoolField(TEXT("requestedEnabled"));
        const FString Path = FPaths::ProjectSavedDir() / TEXT("AlphaAIMCPSDK/Supports.json"); FString Original; const bool Existed = FFileHelper::LoadFileToString(Original, *Path);
        auto Disabled = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_support_set_enabled"), TEXT("{\"support\":\"actors\",\"enabled\":false}"))); TestTrue(TEXT("A support can be disabled"), Disabled && Disabled->HasField(TEXT("result")));
        auto BlockedA = AlphaAIJson::Parse(UAlphaAIEditorTools::CallTool(TEXT("ue_actors_list"), TEXT("{}"))); auto AllowedB = BetaAIJson::Parse(UBetaAIEditorTools::CallTool(TEXT("ue_actors_list"), TEXT("{}")));
        TestTrue(TEXT("A's support preference does not disable B"), BlockedA && BlockedA->GetObjectField(TEXT("error"))->GetStringField(TEXT("code")) == TEXT("SupportUnavailable") && AllowedB && AllowedB->HasField(TEXT("result")));
        UAlphaAIEditorTools::CallTool(TEXT("ue_support_set_enabled"), BeforeActors ? TEXT("{\"support\":\"actors\",\"enabled\":true}") : TEXT("{\"support\":\"actors\",\"enabled\":false}")); if (Existed) FFileHelper::SaveStringToFile(Original, *Path); else IFileManager::Get().Delete(*Path, false, true);
    }
    FAlphaAIAssistantContext ContextA; ContextA.Id = TEXT("embedding:alpha"); ContextA.AutomaticConnection = false;
    FBetaAIAssistantContext ContextB; ContextB.Id = TEXT("embedding:beta"); ContextB.AutomaticConnection = false;
    auto ViewA = IAlphaAIAssistantModule::Get().CreateAssistant(ContextA);
    auto ViewB = IBetaAIAssistantModule::Get().CreateAssistant(ContextB);
    TestTrue(TEXT("Both native assistant factories coexist"), &ViewA.Get() != &ViewB.Get());
    return !HasAnyErrors();
}
#endif
