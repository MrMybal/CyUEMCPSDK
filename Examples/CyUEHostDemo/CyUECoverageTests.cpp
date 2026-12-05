// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUECoverageFixture.h"
#include "CyUERegistry.h"
#include "CyUEBridge.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/Actor.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyUEReflectionCoverage, "CyUEMCP.Coverage.Reflection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyUEReflectionCoverage::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start()) return false;
    auto& Registry = FCyUEMCPCoreModule::Get().Registry; auto Runtime = FCyUEBridgeModule::Get().GetRuntime();
    auto Args = [](const FString& Text) { return CyUEJson::Parse(Text).ToSharedRef(); };
    auto Call = [&](const TCHAR* Name, const FString& Text, bool Write = false) { return Registry.Execute(Name, {}, Args(Text), Write); };
    const FString Root = TEXT("/Temp/CyCoverage_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    UPackage* Package = CreatePackage(*Root);
    auto* Fixture = NewObject<UCyUECoverageFixture>(Package, TEXT("Fixture"), RF_Public | RF_Standalone | RF_Transactional); Fixture->AddToRoot();
    Fixture->Items.Add(FCyUECoverageSettings());
    const FString Object = TEXT("\"object\":\"") + Fixture->GetPathName() + TEXT("\",");
    auto Set = [&](const FString& Property, const FString& Json, bool Allowed = true) { return Call(TEXT("ue_reflection_set"), TEXT("{") + Object + TEXT("\"property\":\"") + Property + TEXT("\",\"value\":") + Json + TEXT("}"), Allowed); };
    auto Permissions = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}"))); const bool BeforeWrites = Permissions->GetBoolField(TEXT("writes"));
    struct FRestore { UCyUECoverageFixture* Fixture; TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime; bool Writes; ~FRestore() { Fixture->RemoveFromRoot(); Fixture->ClearFlags(RF_Standalone); Fixture->GetOutermost()->SetDirtyFlag(false); Runtime->Call(Writes ? TEXT("{\"action\":\"writes\",\"enabled\":true}") : TEXT("{\"action\":\"writes\",\"enabled\":false}")); } } Restore{Fixture, Runtime, BeforeWrites};
    TestEqual(TEXT("Mutation gate applies before setting values"), Set(TEXT("Settings.Position.X"), TEXT("12"), false).Code, FString(TEXT("AccessDenied")));
    auto Search = Call(TEXT("ue_reflection_search"), TEXT("{\"filter\":\"CyUECoverage\",\"kind\":\"struct\"}"));
    TestTrue(TEXT("Find project reflected types"), Search.Value && Search.Value->GetIntegerField(TEXT("total")) >= 1);
    const FString Function = UCyUECoverageFixture::StaticClass()->GetPathName() + TEXT(":Measure");
    auto Description = Call(TEXT("ue_reflection_describe"), TEXT("{\"path\":\"") + Function + TEXT("\"}"));
    TestTrue(TEXT("Complete function signature includes inputs, out and return"), Description.Value && Description.Value->GetArrayField(TEXT("parameters")).Num() == 4 && Description.Value->GetObjectField(TEXT("inputSchema"))->GetObjectField(TEXT("properties"))->HasField(TEXT("Position")));
    for (TObjectIterator<UDelegateFunction> It; It; ++It) if (!It->GetTypedOuter<UClass>()) {
        auto Delegate = Call(TEXT("ue_reflection_describe"), TEXT("{\"path\":\"") + It->GetPathName() + TEXT("\"}"));
        TestTrue(TEXT("Standalone delegate signatures can be described without a class owner"), Delegate.Value && !Delegate.Value->GetBoolField(TEXT("directCallSupported")));
        break;
    }
    const FString Invocation = TEXT("{\"function\":\"") + Function + TEXT("\",\"arguments\":{\"Position\":{\"X\":10,\"Y\":2,\"Z\":3},\"Extra\":5}}");
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":false}"));
    TestEqual(TEXT("Even direct arbitrary reflection calls require explicit permission"), Call(TEXT("ue_reflection_call"), Invocation, true).Code, FString(TEXT("AccessDenied")));
    Runtime->Call(TEXT("{\"action\":\"writes\",\"enabled\":true}"));
    auto Invoked = Call(TEXT("ue_reflection_call"), Invocation, true);
    TestTrue(TEXT("Native ProcessEvent returns real return and out parameters"), Invoked.Value && Invoked.Value->GetObjectField(TEXT("outputs"))->GetNumberField(TEXT("ReturnValue")) == 15 && Invoked.Value->GetObjectField(TEXT("outputs"))->GetIntegerField(TEXT("Count")) == 6);
    auto Struct = Set(TEXT("Settings"), TEXT("{\"Position\":{\"X\":20},\"Numbers\":[1,2,3],\"Labels\":[\"A\",\"B\"],\"Points\":[{\"key\":\"Home\",\"value\":{\"X\":4,\"Y\":5,\"Z\":6}}],\"Large\":\"9223372036854775807\",\"Mode\":\"PhysicsOnly\"}"));
    if (!Struct.Value) AddError(Struct.Code + TEXT(": ") + Struct.Message);
    TestTrue(TEXT("Structured values actually change Unreal data"), Struct.Value && Fixture->Settings.Position == FVector(20,2,3) && Fixture->Settings.Numbers.Num() == 3 && Fixture->Settings.Labels.Num() == 2 && Fixture->Settings.Points.FindRef(TEXT("Home")) == FVector(4,5,6) && Fixture->Settings.Mode == ECollisionEnabled::PhysicsOnly && Fixture->Settings.Large == MAX_int64);
    const auto Before = Fixture->Settings.Position;
    TestFalse(TEXT("Invalid struct field is refused"), Set(TEXT("Settings"), TEXT("{\"Position\":{\"X\":999},\"NoSuchField\":1}")).Value.IsValid());
    TestTrue(TEXT("Invalid partial struct write leaves the real object unchanged"), Fixture->Settings.Position == Before);
    TestFalse(TEXT("Duplicate set members refused"), Set(TEXT("Settings.Labels"), TEXT("[\"A\",\"A\"]")).Value.IsValid());
    TestFalse(TEXT("Duplicate map keys refused"), Set(TEXT("Settings.Points"), TEXT("[{\"key\":\"X\",\"value\":{}},{\"key\":\"X\",\"value\":{}}]")).Value.IsValid());
    TestFalse(TEXT("Int64 overflow refused"), Set(TEXT("Settings.Large"), TEXT("\"9223372036854775808\"")).Value.IsValid());
    TestFalse(TEXT("Visible-only property remains read only"), Set(TEXT("ReadOnly"), TEXT("12")).Value.IsValid());
    auto Indexed = Set(TEXT("Items[0].Position.Z"), TEXT("99"));
    TestTrue(TEXT("Nested array element addressing works"), Indexed.Value && Fixture->Items[0].Position.Z == 99);
    GEditor->UndoTransaction(); TestTrue(TEXT("Undo restores nested property"), Fixture->Items[0].Position.Z == 3);
    GEditor->RedoTransaction(); TestTrue(TEXT("Redo restores nested property"), Fixture->Items[0].Position.Z == 99);
    auto Read = Call(TEXT("ue_reflection_get"), TEXT("{") + Object + TEXT("\"property\":\"Settings\"}"));
    TestTrue(TEXT("Int64 return is lossless decimal text"), Read.Value && Read.Value->GetObjectField(TEXT("value"))->GetStringField(TEXT("Large")) == TEXT("9223372036854775807"));
    auto Properties = Call(TEXT("ue_reflection_properties"), TEXT("{") + Object + TEXT("\"filter\":\"Settings\"}"));
    TestTrue(TEXT("Property discovery includes complete schema and structured value"), Properties.Value && Properties.Value->GetArrayField(TEXT("properties")).Num() == 1 && Properties.Value->GetArrayField(TEXT("properties"))[0]->AsObject()->HasField(TEXT("schema")));
    auto PythonStatus = Call(TEXT("ue_python_status"), TEXT("{}"));
    if (PythonStatus.Value && PythonStatus.Value->GetBoolField(TEXT("available"))) {
        const FString Workspace = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CyReflectionTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
        auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("code"), TEXT("import json\nresult = json.loads(unreal.CyUEEditorTools.call_tool('ue_reflection_describe', json.dumps({'path': '/Script/CyUEHostDemo.CyUECoverageFixture:Measure'})))['result']['parameters']"));
        auto Python = Registry.Execute(TEXT("ue_python_execute"), {TEXT("reflection-test"), Workspace}, P, true);
        TestTrue(TEXT("Embedded Python reaches complete native reflection descriptors"), Python.Value && Python.Value->GetArrayField(TEXT("result")).Num() == 4);
        IFileManager::Get().DeleteDirectory(*Workspace, false, true);
    }
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyUEBlueprintCoverage, "CyUEMCP.Coverage.BlueprintMembers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyUEBlueprintCoverage::RunTest(const FString&)
{
    auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    const FString PackageName = TEXT("/Temp/CyMembers_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto* BP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), CreatePackage(*PackageName), TEXT("Fixture"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!BP) return false; BP->AddToRoot();
    struct FRestore { UBlueprint* BP; ~FRestore() { BP->RemoveFromRoot(); BP->GetOutermost()->SetDirtyFlag(false); } } Restore{BP};
    auto Run = [&](const FString& Fields) { auto P = CyUEJson::Parse(TEXT("{\"asset\":\"") + BP->GetPathName() + TEXT("\",") + Fields + TEXT("}")); auto R = Registry.Execute(TEXT("ue_blueprint_members_edit"), {}, P.ToSharedRef(), true); if (!R.Value) AddError(R.Code + TEXT(": ") + R.Message); return R; };
    if (!Run(TEXT("\"action\":\"add_variable\",\"name\":\"Points\",\"type\":{\"category\":\"vector\",\"container\":\"array\"}")).Value) return false;
    TestTrue(TEXT("Complex Blueprint variable type created"), BP->NewVariables.Num() == 1 && BP->NewVariables[0].VarType.ContainerType == EPinContainerType::Array);
    Run(TEXT("\"action\":\"rename_variable\",\"name\":\"Points\",\"newName\":\"Waypoints\""));
    TestTrue(TEXT("Variable rename updates declared member"), BP->NewVariables[0].VarName == TEXT("Waypoints"));
    auto Function = Run(TEXT("\"action\":\"add_function\",\"name\":\"Calculate\",\"inputs\":[{\"name\":\"Amount\",\"type\":\"int\"}],\"outputs\":[{\"name\":\"Result\",\"type\":\"int\"}]"));
    if (!Function.Value) return false;
    const FString G = Function.Value->GetStringField(TEXT("graph"));
    auto AddArgs = CyUEJson::Parse(TEXT("{\"asset\":\"") + BP->GetPathName() + TEXT("\",\"graph\":\"") + G + TEXT("\",\"kind\":\"branch\"}"));
    auto Branch = Registry.Execute(TEXT("ue_blueprint_node_add"), {}, AddArgs.ToSharedRef(), true);
    TestTrue(TEXT("Typed branch node created through native K2 API"), Branch.Value.IsValid());
    auto CompileArgs = CyUEJson::Parse(TEXT("{\"asset\":\"") + BP->GetPathName() + TEXT("\"}"));
    auto Compile = Registry.Execute(TEXT("ue_blueprint_compile"), {}, CompileArgs.ToSharedRef(), true);
    if (!Compile.Value || !Compile.Value->GetBoolField(TEXT("success"))) { AddError(TEXT("Generated Blueprint signature failed compilation.")); return false; }
    auto* Reflected = BP->GeneratedClass->FindFunctionByName(TEXT("Calculate"));
    TestTrue(TEXT("Compiled input and output parameters exist"), Reflected && FindFProperty<FProperty>(Reflected, TEXT("Amount")) && FindFProperty<FProperty>(Reflected, TEXT("Result")));
    auto Defaults = CyUEJson::Parse(TEXT("{\"object\":\"") + BP->GetPathName() + TEXT("\",\"classDefault\":true,\"property\":\"Waypoints\",\"value\":[{\"X\":1,\"Y\":2,\"Z\":3}]}"));
    auto DefaultEdit = Registry.Execute(TEXT("ue_reflection_set"), {}, Defaults.ToSharedRef(), true);
    TestTrue(TEXT("Structured Blueprint class defaults are editable"), DefaultEdit.Value.IsValid());
    auto Signature = Run(TEXT("\"action\":\"set_signature\",\"graph\":\"") + G + TEXT("\",\"inputs\":[{\"name\":\"ChangedAmount\",\"type\":\"int\"}],\"outputs\":[{\"name\":\"ChangedResult\",\"type\":\"int\"}]"));
    TestTrue(TEXT("Existing function signature can be replaced"), Signature.Value.IsValid());
    Compile = Registry.Execute(TEXT("ue_blueprint_compile"), {}, CompileArgs.ToSharedRef(), true);
    Reflected = BP->GeneratedClass->FindFunctionByName(TEXT("Calculate"));
    TestTrue(TEXT("Recompiled signature contains replacement parameters"), Compile.Value && Compile.Value->GetBoolField(TEXT("success")) && Reflected && FindFProperty<FProperty>(Reflected, TEXT("ChangedAmount")) && !FindFProperty<FProperty>(Reflected, TEXT("Amount")));
    Defaults->RemoveField(TEXT("value")); auto DefaultRead = Registry.Execute(TEXT("ue_reflection_get"), {}, Defaults.ToSharedRef(), false);
    TestTrue(TEXT("Blueprint default edits survive compilation"), DefaultRead.Value && DefaultRead.Value->GetArrayField(TEXT("value")).Num() == 1);
    Run(TEXT("\"action\":\"add_macro\",\"name\":\"MyMacro\",\"inputs\":[{\"name\":\"Value\",\"type\":\"int\"}],\"outputs\":[{\"name\":\"Result\",\"type\":\"int\"}]")); TestEqual(TEXT("Macro graph with typed tunnel pins created"), BP->MacroGraphs.Num(), 1);
    Run(TEXT("\"action\":\"remove_variable\",\"name\":\"Waypoints\"")); TestEqual(TEXT("Variable removed"), BP->NewVariables.Num(), 0);
    GEditor->UndoTransaction(); TestEqual(TEXT("Variable removal undo restores member"), BP->NewVariables.Num(), 1);
    return !HasAnyErrors();
}

namespace
{
struct FCyCoverageRelayWait : IAutomationLatentCommand
{
    FAutomationTestBase* Test; FProcHandle Process; void* Read; void* Write; FString Output; double Started = FPlatformTime::Seconds();
    FCyCoverageRelayWait(FAutomationTestBase* InTest, FProcHandle InProcess, void* InRead, void* InWrite) : Test(InTest), Process(InProcess), Read(InRead), Write(InWrite) {}
    ~FCyCoverageRelayWait() { FPlatformProcess::CloseProc(Process); FPlatformProcess::ClosePipe(Read, Write); }
    bool Update() override {
        Output += FPlatformProcess::ReadPipe(Read);
        if (FPlatformProcess::IsProcRunning(Process)) { if (FPlatformTime::Seconds() - Started < 60) return false; FPlatformProcess::TerminateProc(Process); Test->AddError(TEXT("Native MCP reflection check timed out.")); return true; }
        Output += FPlatformProcess::ReadPipe(Read); int32 Code = -1; FPlatformProcess::GetProcReturnCode(Process, &Code);
        auto Reply = CyUEJson::Parse(Output);
        Test->TestTrue(TEXT("External native MCP client gets the live C++ function signature"), Code == 0 && Reply && Reply->HasTypedField<EJson::Object>(TEXT("result")) && Reply->GetObjectField(TEXT("result"))->GetArrayField(TEXT("parameters")).Num() == 4);
        if (Code != 0 || !Reply) Test->AddError(Output.Left(4096));
        return true;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyUECoverageMcp, "CyUEMCP.Coverage.MCPReflection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyUECoverageMcp::RunTest(const FString&)
{
    FString Program; FParse::Value(FCommandLine::Get(), TEXT("CyUEMCPRelayPath="), Program);
    if (Program.IsEmpty() || !IFileManager::Get().FileExists(*Program)) { AddError(TEXT("Supply -CyUEMCPRelayPath=<native CLI/relay> for the external MCP coverage check.")); return false; }
    if (!FCyUEBridgeModule::Get().Start()) return false;
    void* Read = nullptr; void* Write = nullptr; FPlatformProcess::CreatePipe(Read, Write);
    const FString Function = UCyUECoverageFixture::StaticClass()->GetPathName() + TEXT(":Measure");
    const FString Arguments = TEXT("--editor \"") + FCyUEBridgeModule::Get().GetConnectionFile() + TEXT("\" call ue_reflection_describe \"{\\\"path\\\":\\\"") + Function + TEXT("\\\"}\"");
    auto Process = FPlatformProcess::CreateProc(*Program, *Arguments, false, true, true, nullptr, 0, nullptr, Write);
    if (!Process.IsValid()) { FPlatformProcess::ClosePipe(Read, Write); AddError(TEXT("Cannot launch native MCP relay.")); return false; }
    AddCommand(new FCyCoverageRelayWait(this, Process, Read, Write)); return true;
}

class FCyCoverageGatewayWait : public IAutomationLatentCommand
{
    FAutomationTestBase* Test; FProcHandle Process; void* Read; void* Write; FString Output;
    double Started = FPlatformTime::Seconds();
public:
    FCyCoverageGatewayWait(FAutomationTestBase* T, FProcHandle P, void* R, void* W) : Test(T), Process(P), Read(R), Write(W) {}
    bool Update() override {
        Output += FPlatformProcess::ReadPipe(Read);
        if (FPlatformProcess::IsProcRunning(Process) && FPlatformTime::Seconds() - Started < 45) return false;
        if (FPlatformProcess::IsProcRunning(Process)) { FPlatformProcess::TerminateProc(Process, true); Test->AddError(TEXT("SDK080 native gateway check timed out.")); }
        else {
            Output += FPlatformProcess::ReadPipe(Read); int32 Code = -1; FPlatformProcess::GetProcReturnCode(Process, &Code);
            Test->TestEqual(TEXT("External native SDK080 check exited successfully"), Code, 0);
            auto Report = CyUEJson::Parse(Output);
            Test->TestTrue(TEXT("Live gateway categories, schemas, retained grep, readable docs and optional API chain"), Report && Report->HasField(TEXT("sdk080")) && Report->GetBoolField(TEXT("sdk080")));
            if (FParse::Param(FCommandLine::Get(), TEXT("CyUEExpectCodeMode")))
                Test->TestTrue(TEXT("Unreal default enables embedded Code Mode without an options file"), Report && Report->HasField(TEXT("code_mode")) && Report->GetBoolField(TEXT("code_mode")));
            if (Code != 0) Test->AddError(Output);
        }
        FPlatformProcess::CloseProc(Process); FPlatformProcess::ClosePipe(Read, Write); return true;
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyUECoverageGateway, "CyUEMCP.Coverage.SDK080Gateway", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyUECoverageGateway::RunTest(const FString&)
{
    FString Program; FParse::Value(FCommandLine::Get(), TEXT("CyUEEditorCheckPath="), Program);
    if (Program.IsEmpty() || !IFileManager::Get().FileExists(*Program)) { AddError(TEXT("Supply -CyUEEditorCheckPath=<native SDK check> and enable the documentation index for this integration test.")); return false; }
    if (!FCyUEBridgeModule::Get().Start()) return false;
    void* Read = nullptr; void* Write = nullptr; FPlatformProcess::CreatePipe(Read, Write);
    const FString Args = TEXT("--sdk080-check \"") + FCyUEBridgeModule::Get().GetConnectionFile() + TEXT("\"");
    auto Process = FPlatformProcess::CreateProc(*Program, *Args, false, true, true, nullptr, 0, nullptr, Write);
    if (!Process.IsValid()) { FPlatformProcess::ClosePipe(Read, Write); AddError(TEXT("Cannot launch native SDK080 check.")); return false; }
    AddCommand(new FCyCoverageGatewayWait(this, Process, Read, Write)); return true;
}
#endif
