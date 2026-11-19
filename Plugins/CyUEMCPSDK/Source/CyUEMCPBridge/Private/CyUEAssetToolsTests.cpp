#include "CyUEBridge.h"
#include "CyUEEditorTools.h"
#include "Editor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "K2Node_CallFunction.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyAssetGraphTools, "CyUEMCP.Blueprint.NativeTools", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyAssetGraphTools::RunTest(const FString&) {
    if (!FCyUEBridgeModule::Get().Start()) return false;
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime(); auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    auto Args = [](const FString& Json) { return CyUEJson::Parse(Json).ToSharedRef(); };
    auto Search = Registry.Execute(TEXT("ue_assets_search"), {}, Args(TEXT("{\"path\":\"/Engine/BasicShapes\",\"filter\":\"Cube\",\"limit\":2}")), false);
    TestTrue(TEXT("AssetRegistry finds real assets without loading"), Search.Value && Search.Value->GetArrayField(TEXT("assets")).Num() > 0);
    auto Cube = Registry.Execute(TEXT("ue_asset_inspect"), {}, Args(TEXT("{\"asset\":\"/Engine/BasicShapes/Cube.Cube\",\"limit\":2}")), false);
    TestTrue(TEXT("Real mesh metadata and bounded visible properties"), Cube.Value && Cube.Value->GetStringField(TEXT("class")).Contains(TEXT("StaticMesh")) && Cube.Value->GetArrayField(TEXT("properties")).Num() <= 2);
    auto Catalog = Registry.Execute(TEXT("ue_blueprint_functions"), {}, Args(TEXT("{\"class\":\"/Script/Engine.KismetStringLibrary\",\"filter\":\"Conv_IntToString\"}")), false);
    TestTrue(TEXT("Reflected callable function catalog"), Catalog.Value && Catalog.Value->GetNumberField(TEXT("total")) >= 1);
    TestEqual(TEXT("Invalid direct-call pagination refused"), Registry.Execute(TEXT("ue_assets_search"), {}, Args(TEXT("{\"limit\":0}")), false).Code, FString(TEXT("InvalidParameters")));
    const FString PackageName = TEXT("/Temp/CyUEGraphTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    UPackage* Package = CreatePackage(*PackageName); Package->SetFlags(RF_Transient);
    UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), Package, TEXT("GraphFixture"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!BP) { AddError(TEXT("Transient Blueprint fixture creation failed")); return false; }
    BP->SetFlags(RF_Transient); BP->AddToRoot();
    struct FFixture { UBlueprint* BP; ~FFixture() { BP->RemoveFromRoot(); BP->GetOutermost()->SetDirtyFlag(false); } } Fixture{BP};
    auto Run = [&](const TCHAR* Tool, const FString& Fields, bool Writes = true) {
        auto P = Args(TEXT("{") + Fields + TEXT("}")); P->SetStringField(TEXT("asset"), BP->GetPathName());
        const auto R = Registry.Execute(Tool, {}, P, Writes); return R;
    };
    auto Edit = [&](const FString& Fields) { auto R = Run(TEXT("ue_blueprint_edit"), Fields); if (!R.Value) AddError(R.Code + TEXT(": ") + R.Message); return R; };
    FModuleManager::LoadModuleChecked<IModuleInterface>(TEXT("AnimGraph"));
    UClass* SpecializedSchema = FindObject<UClass>(nullptr, TEXT("/Script/AnimGraph.AnimationGraphSchema"));
    if (!SpecializedSchema) { AddError(TEXT("Real derived K2 schema fixture unavailable")); return false; }
    auto* Specialized = NewObject<UEdGraph>(BP, NAME_None, RF_Transient); Specialized->Schema = SpecializedSchema; Specialized->bEditable = true; Specialized->GraphGuid = FGuid::NewGuid(); BP->FunctionGraphs.Add(Specialized);
    auto SpecializedResult = Run(TEXT("ue_blueprint_edit"), TEXT("\"action\":\"move_node\",\"node\":\"missing\",\"graph\":\"") + Specialized->GraphGuid.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\""));
    TestEqual(TEXT("Specialized schemas derived from K2 require dedicated APIs"), SpecializedResult.Code, FString(TEXT("UnsupportedGraph"))); BP->FunctionGraphs.Remove(Specialized);
    const auto Denied = Run(TEXT("ue_blueprint_edit"), TEXT("\"action\":\"add_variable\",\"name\":\"Counter\",\"type\":\"int\""), false);
    TestEqual(TEXT("Native mutations gated before modifying Blueprint"), Denied.Code, FString(TEXT("AccessDenied"))); TestEqual(TEXT("Denied call did not create variable"), BP->NewVariables.Num(), 0);
    if (!Edit(TEXT("\"action\":\"add_variable\",\"name\":\"Counter\",\"type\":\"int\"")).Value) return false;
    TestEqual(TEXT("Real member variable added"), BP->NewVariables[0].VarName, FName(TEXT("Counter")));
    if (!Edit(TEXT("\"action\":\"add_function\",\"name\":\"Compute\"")).Value) return false;
    UEdGraph* G = nullptr; for (UEdGraph* Graph : BP->FunctionGraphs) if (Graph->GetName() == TEXT("Compute")) G = Graph;
    if (!G) { AddError(TEXT("Function graph not created")); return false; }
    const FString GraphField = TEXT("\"graph\":\"") + G->GraphGuid.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\",");
    auto AddGet = Edit(GraphField + TEXT("\"action\":\"add_get\",\"name\":\"Counter\",\"x\":10"));
    auto AddCall = Edit(GraphField + TEXT("\"action\":\"add_call\",\"function\":\"/Script/Engine.KismetStringLibrary:Conv_IntToString\",\"x\":200"));
    if (!AddGet.Value || !AddCall.Value) return false;
    auto FindNode = [&](const TSharedPtr<FJsonObject>& Result) -> UEdGraphNode* {
        const FString Id = Result->GetObjectField(TEXT("node"))->GetStringField(TEXT("node"));
        for (UEdGraphNode* N : G->Nodes) if (N && N->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens) == Id) return N; return nullptr;
    };
    auto* Getter = FindNode(AddGet.Value); auto* Function = FindNode(AddCall.Value);
    if (!Getter || !Function) { AddError(TEXT("Added nodes missing")); return false; }
    auto* Output = Getter->FindPin(TEXT("Counter")); auto* Input = Function->FindPin(TEXT("InInt"));
    if (!Output || !Input) { AddError(TEXT("Expected K2 pins missing")); return false; }
    auto Endpoint = [](UEdGraphPin* P, bool Target) { return FString(Target ? TEXT("\"targetNode\":\"") : TEXT("\"node\":\"")) + P->GetOwningNode()->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens) + (Target ? TEXT("\",\"targetPin\":\"") : TEXT("\",\"pin\":\"")) + P->PinId.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\""); };
    auto Connected = Edit(GraphField + TEXT("\"action\":\"connect\",") + Endpoint(Output, false) + TEXT(",") + Endpoint(Input, true));
    TestTrue(TEXT("K2 schema connected real pins"), Connected.Value && Output->LinkedTo.Contains(Input));
    auto OtherGet = Edit(GraphField + TEXT("\"action\":\"add_get\",\"name\":\"Counter\"")); if (!OtherGet.Value) return false;
    auto* OtherNode = FindNode(OtherGet.Value); auto* OtherOutput = OtherNode ? OtherNode->FindPin(TEXT("Counter")) : nullptr; if (!OtherOutput) return false;
    const FString Replacement = GraphField + TEXT("\"action\":\"connect\",") + Endpoint(OtherOutput, false) + TEXT(",") + Endpoint(Input, true);
    auto RefusedReplacement = Run(TEXT("ue_blueprint_edit"), Replacement);
    TestEqual(TEXT("Existing links require explicit replacement"), RefusedReplacement.Code, FString(TEXT("ConnectionRefused")));
    TestTrue(TEXT("Refused replacement preserved original edge"), Input->LinkedTo.Contains(Output));
    if (!Edit(Replacement + TEXT(",\"replaceLinks\":true")).Value) return false;
    TestTrue(TEXT("Explicit replacement switched the input edge"), Input->LinkedTo.Contains(OtherOutput) && !Input->LinkedTo.Contains(Output));
    GEditor->UndoTransaction(); TestTrue(TEXT("Undo restored replaced links on both endpoints"), Input->LinkedTo.Contains(Output) && Output->LinkedTo.Contains(Input) && !OtherOutput->LinkedTo.Contains(Input));
    if (!Edit(GraphField + TEXT("\"action\":\"disconnect\",") + Endpoint(Output, false) + TEXT(",") + Endpoint(Input, true)).Value) return false;
    TestFalse(TEXT("Disconnect removed reciprocal links"), Output->LinkedTo.Contains(Input) || Input->LinkedTo.Contains(Output));
    if (!Edit(GraphField + TEXT("\"action\":\"set_default\",\"value\":\"41\",") + Endpoint(Input, false)).Value) return false;
    TestEqual(TEXT("Native K2 input default updated"), Input->DefaultValue, FString(TEXT("41")));
    const FString FunctionId = Function->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens);
    if (!Edit(GraphField + TEXT("\"action\":\"move_node\",\"node\":\"") + FunctionId + TEXT("\",\"x\":640,\"y\":128")).Value) return false;
    TestEqual(TEXT("Node moved"), Function->NodePosX, 640); GEditor->UndoTransaction(); TestEqual(TEXT("Real Unreal Undo restored node position"), Function->NodePosX, 200);
    GEditor->RedoTransaction(); TestEqual(TEXT("Real Unreal Redo reapplied node position"), Function->NodePosX, 640);
    const int32 Before = G->Nodes.Num();
    auto InvalidNode = Run(TEXT("ue_blueprint_edit"), GraphField + TEXT("\"action\":\"remove_node\",\"node\":\"not-a-guid\""));
    TestEqual(TEXT("Stale/invalid node identity refused"), InvalidNode.Code, FString(TEXT("NodeNotFound"))); TestEqual(TEXT("Refusal leaves graph intact"), G->Nodes.Num(), Before);
    auto BoolCall = Edit(GraphField + TEXT("\"action\":\"add_call\",\"function\":\"/Script/Engine.KismetMathLibrary:Not_PreBool\"")); if (!BoolCall.Value) return false;
    auto* BoolNode = FindNode(BoolCall.Value); auto* BoolPin = BoolNode ? BoolNode->FindPin(TEXT("A")) : nullptr;
    if (!BoolPin) { AddError(TEXT("Bool pin fixture missing")); return false; }
    auto WrongType = Run(TEXT("ue_blueprint_edit"), GraphField + TEXT("\"action\":\"connect\",") + Endpoint(Output, false) + TEXT(",") + Endpoint(BoolPin, true));
    TestEqual(TEXT("Incompatible connection/conversion refused by schema"), WrongType.Code, FString(TEXT("ConnectionRefused")));
    const int32 WithBool = G->Nodes.Num();
    if (!Edit(GraphField + TEXT("\"action\":\"remove_node\",\"node\":\"") + BoolNode->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\"")).Value) return false;
    TestEqual(TEXT("Node deleted"), G->Nodes.Num(), WithBool - 1); GEditor->UndoTransaction(); TestEqual(TEXT("Undo restores deleted node"), G->Nodes.Num(), WithBool);
    GEditor->RedoTransaction(); TestEqual(TEXT("Redo removes node again"), G->Nodes.Num(), WithBool - 1);
    auto Setter = Edit(GraphField + TEXT("\"action\":\"add_set\",\"name\":\"Counter\"")); TestTrue(TEXT("Native variable setter node created"), Setter.Value.IsValid());
    auto Inspection = Run(TEXT("ue_blueprint_graph"), GraphField.LeftChop(1) + TEXT(",\"limit\":2"));
    TestTrue(TEXT("Graph inspection paginated"), Inspection.Value && Inspection.Value->GetArrayField(TEXT("nodes")).Num() == 2);
    auto Compile = Run(TEXT("ue_blueprint_compile"), TEXT("")); TestTrue(TEXT("Real compiler accepts edited Blueprint"), Compile.Value && Compile.Value->GetBoolField(TEXT("success")));
    TestTrue(TEXT("Compiler returns actual diagnostics"), Compile.Value && Compile.Value->HasField(TEXT("diagnostics")) && !Compile.Value->GetBoolField(TEXT("saved")));
    // Deliberately damage an executed call in this transient fixture, then verify the
    // compiler's own diagnostic reaches the tool result (without touching Content).
    auto BadCall = Edit(GraphField + TEXT("\"action\":\"add_call\",\"function\":\"/Script/Engine.KismetSystemLibrary:PrintString\"")); if (!BadCall.Value) return false;
    auto* BadNode = Cast<UK2Node_CallFunction>(FindNode(BadCall.Value)); UEdGraphPin* EntryExec = nullptr;
    for (UEdGraphNode* Existing : G->Nodes) if (Existing && Existing->GetClass()->GetName() == TEXT("K2Node_FunctionEntry")) EntryExec = Existing->FindPin(TEXT("then"));
    auto* BadExec = BadNode ? BadNode->FindPin(TEXT("execute")) : nullptr; if (!EntryExec || !BadExec) { AddError(TEXT("Compiler failure fixture pins missing")); return false; }
    if (!Edit(GraphField + TEXT("\"action\":\"connect\",") + Endpoint(EntryExec, false) + TEXT(",") + Endpoint(BadExec, true)).Value) return false;
    BadNode->FunctionReference.SetExternalMember(TEXT("CyMissingFunctionForCompilerTest"), BadNode->FunctionReference.GetMemberParentClass());
    auto Broken = Run(TEXT("ue_blueprint_compile"), TEXT(""));
    TestTrue(TEXT("Actual compiler failure and detailed message returned"), Broken.Value && !Broken.Value->GetBoolField(TEXT("success")) && Broken.Value->GetNumberField(TEXT("errors")) > 0 && Broken.Value->GetArrayField(TEXT("diagnostics")).Num() > 0 && CyUEJson::Stringify(Broken.Value.ToSharedRef()).Contains(TEXT("CyMissingFunctionForCompilerTest")));
    if (!Edit(GraphField + TEXT("\"action\":\"remove_node\",\"node\":\"") + BadNode->NodeGuid.ToString(EGuidFormats::DigitsWithHyphens) + TEXT("\"")).Value) return false;
    Compile = Run(TEXT("ue_blueprint_compile"), TEXT("")); TestTrue(TEXT("Fixture compiles again after removing invalid call"), Compile.Value && Compile.Value->GetBoolField(TEXT("success")));
    if (FParse::Param(FCommandLine::Get(), TEXT("DisablePython"))) {
        TestTrue(TEXT("All native graph operations work with Python disabled"), Compile.Value.IsValid()); return !HasAnyErrors();
    }
    auto Permissions = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}"))); const bool BeforeWrites = Permissions && Permissions->GetBoolField(TEXT("writes"));
    const FString Workspace = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CyGraphTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
    struct FRestore { TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime; bool Writes; FString Workspace; ~FRestore() { Runtime->Call(Writes ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); IFileManager::Get().DeleteDirectory(*Workspace, false, true); } } Restore{Runtime, BeforeWrites, Workspace};
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}"));
    auto Script = MakeShared<FJsonObject>(); auto Parameters = MakeShared<FJsonObject>(); Parameters->SetStringField(TEXT("asset"), BP->GetPathName()); Script->SetObjectField(TEXT("parameters"), Parameters);
    Script->SetStringField(TEXT("code"), TEXT("import json\np = {'asset': parameters['asset'], 'action': 'add_variable', 'name': 'FromPython', 'type': 'bool'}\nreply = json.loads(unreal.CyUEEditorTools.call_tool('ue_blueprint_edit', json.dumps(p)))\nassert 'result' in reply, reply\nresult = json.loads(unreal.CyUEEditorTools.call_tool('ue_blueprint_inspect', json.dumps({'asset': parameters['asset']})))['result']"));
    auto Python = Registry.Execute(TEXT("ue_python_execute"), {TEXT("graph-test"), Workspace}, Script, true);
    TestTrue(TEXT("Embedded Python calls same native graph editor"), Python.Value.IsValid()); if (!Python.Value) AddError(Python.Message);
    TestTrue(TEXT("Python change reached actual Blueprint variables"), BP->NewVariables.ContainsByPredicate([](const FBPVariableDescription& V) { return V.VarName == TEXT("FromPython"); }));
    return !HasAnyErrors();
}
#endif
