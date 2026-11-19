#include "CyUEPython.h"
#include "CyUEEditorSupports.h"
#include "CyUEBridge.h"
#include "CyUEEditorTools.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Runtime/Launch/Resources/Version.h"
#if CYUE_WITH_ENGINE_PYTHON
#include "IPythonScriptPlugin.h"
#endif
namespace {
const FName PythonOwner(TEXT("CyUEMCPBridge.Python"));
const FCyUEContext* ActivePythonContext = nullptr; // Game thread, supplied by the authenticated host.
constexpr int32 MaxCode = 131072, MaxOutput = 262144;
constexpr int64 MaxResultBytes = 1048576;
bool WritesAllowed() {
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime();
    if (!Runtime || Runtime->bStopping.Load()) return false;
    auto Permissions = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
    bool Allowed = false; return Permissions && Permissions->TryGetBoolField(TEXT("writes"), Allowed) && Allowed;
}
TSharedRef<FJsonObject> Status() {
    auto Value = MakeShared<FJsonObject>(); auto Plugin = IPluginManager::Get().FindPlugin(TEXT("PythonScriptPlugin"));
    Value->SetBoolField(TEXT("compiled"), CYUE_WITH_ENGINE_PYTHON != 0);
    Value->SetBoolField(TEXT("pluginEnabled"), Plugin && Plugin->IsEnabled());
    Value->SetStringField(TEXT("implementation"), TEXT("Unreal PythonScriptPlugin (in-process)"));
    Value->SetStringField(TEXT("pythonToolsClass"), UCyUEEditorTools::StaticClass()->GetName());
    Value->SetBoolField(TEXT("externalRuntime"), false);
#if CYUE_WITH_ENGINE_PYTHON
    auto* Python = IPythonScriptPlugin::Get();
    Value->SetBoolField(TEXT("moduleLoaded"), Python != nullptr);
    Value->SetBoolField(TEXT("engineAvailable"), Python && Python->IsPythonAvailable()); Value->SetBoolField(TEXT("available"), Python && Python->IsPythonAvailable() && CyUEEditorSupports::IsAvailable(TEXT("python")));
#if ENGINE_MAJOR_VERSION >= 5
    if (Python && Python->IsPythonAvailable()) Value->SetStringField(TEXT("interpreter"), Python->GetInterpreterExecutablePath());
#endif
#else
    Value->SetBoolField(TEXT("moduleLoaded"), false); Value->SetBoolField(TEXT("available"), false);
#endif
    Value->SetStringField(TEXT("setup"), TEXT("Enable Unreal's Python Editor Script Plugin and restart. No external Python, pip or runtime download is needed."));
    return Value;
}
FCyUEResult Execute(const FCyUEContext& Context, const TSharedRef<FJsonObject>& Parameters) {
    check(IsInGameThread());
    if (!WritesAllowed()) return FCyUEResult::Error(TEXT("AccessDenied"), TEXT("Enable registered Unreal modifications before executing editor Python."));
    if (ActivePythonContext) return FCyUEResult::Error(TEXT("PythonReentryDenied"), TEXT("A Python bridge call cannot recursively execute another script."));
    FString Code;
    if (!Parameters->TryGetStringField(TEXT("code"), Code) || Code.TrimStartAndEnd().IsEmpty() || Code.Len() > MaxCode)
        return FCyUEResult::Error(TEXT("InvalidParameters"), TEXT("code must contain 1 to 131072 characters of Python source."));
    TSharedPtr<FJsonObject> Inputs = MakeShared<FJsonObject>();
    if (Parameters->HasField(TEXT("parameters"))) {
        const TSharedPtr<FJsonObject>* Object = nullptr;
        if (!Parameters->TryGetObjectField(TEXT("parameters"), Object)) return FCyUEResult::Error(TEXT("InvalidParameters"), TEXT("parameters must be a JSON object."));
        Inputs = *Object;
    }
#if CYUE_WITH_ENGINE_PYTHON
    auto* Python = IPythonScriptPlugin::Get();
    if (!Python || !Python->IsPythonAvailable()) return FCyUEResult::Error(TEXT("PythonUnavailable"), TEXT("Unreal's embedded Python is unavailable. Enable Python Editor Script Plugin and restart; also check whether the editor was launched with Python disabled."));
    FString ResultPath;
    if (!Context.OutputPath(TEXT("python-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".json"), ResultPath))
        return FCyUEResult::Error(TEXT("TaskInvalid"), TEXT("Python execution requires an owned SDK task workspace."));
    struct FOwnedResult { FString Path; ~FOwnedResult() { IFileManager::Get().Delete(*Path, false, true); } } OwnedResult{ResultPath};
    auto Payload = MakeShared<FJsonObject>(); Payload->SetStringField(TEXT("code"), Code);
    Payload->SetObjectField(TEXT("parameters"), Inputs); Payload->SetStringField(TEXT("result_path"), ResultPath);
    auto Metadata = MakeShared<FJsonObject>(); Metadata->SetStringField(TEXT("task_id"), Context.JobId); Metadata->SetStringField(TEXT("workspace"), Context.Workspace);
    Payload->SetObjectField(TEXT("context"), Metadata);
    const FString Json = CyUEJson::Stringify(Payload); FTCHARToUTF8 UTF8(*Json);
    const FString Encoded = FBase64::Encode(reinterpret_cast<const uint8*>(UTF8.Get()), UTF8.Length());
    const FString Function = TEXT("_cyue_run_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    // Only Unreal's interpreter runs this. Fresh script globals avoid cross-chat variables;
    // this namespace isolation is not a security sandbox.
    const FString Script = TEXT("def ") + Function + TEXT("():\n")
        TEXT("    import base64, json, unreal\n")
        TEXT("    payload = json.loads(base64.b64decode('") + Encoded + TEXT("').decode('utf-8'))\n")
        TEXT("    scope = {'__name__': '__cyue_script__', 'unreal': unreal, 'parameters': payload['parameters'], 'context': payload['context']}\n")
        TEXT("    exec(compile(payload['code'], '<CyUE editor script>', 'exec'), scope, scope)\n")
        TEXT("    with open(payload['result_path'], 'w', encoding='utf-8') as output:\n")
        TEXT("        json.dump({'value': scope.get('result')}, output, ensure_ascii=False, allow_nan=False)\n")
        TEXT("try:\n    ") + Function + TEXT("()\nfinally:\n    del ") + Function + TEXT("\n");
    FPythonCommandEx Command; Command.Flags = EPythonCommandFlags::Unattended;
    Command.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile; Command.Command = Script;
    struct FActiveScope { explicit FActiveScope(const FCyUEContext& C) { ActivePythonContext = &C; } ~FActiveScope() { ActivePythonContext = nullptr; } } ActiveScope(Context);
    const double Started = FPlatformTime::Seconds(); const bool Success = Python->ExecPythonCommandEx(Command);
    TArray<TSharedPtr<FJsonValue>> Logs; FString Combined; bool Truncated = false;
    for (const auto& Entry : Command.LogOutput) {
        const int32 Room = MaxOutput - Combined.Len(); if (Room <= 0) { Truncated = true; break; }
        const FString Text = Entry.Output.Left(Room); Truncated |= Text.Len() != Entry.Output.Len();
        auto Line = MakeShared<FJsonObject>(); Line->SetStringField(TEXT("type"), LexToString(Entry.Type)); Line->SetStringField(TEXT("text"), Text);
        Logs.Add(MakeShared<FJsonValueObject>(Line)); Combined += Text + TEXT("\n");
    }
    if (!Success) return FCyUEResult::Error(TEXT("PythonExecutionFailed"), Command.CommandResult.Left(MaxOutput) + (Combined.IsEmpty() ? TEXT("") : TEXT("\nCaptured output:\n") + Combined));
    const int64 Size = IFileManager::Get().FileSize(*ResultPath);
    if (Size < 0 || Size > MaxResultBytes) return FCyUEResult::Error(TEXT("PythonResultInvalid"), TEXT("Assign a JSON-serializable result no larger than 1 MiB; no automatic rollback was performed."));
    FString ResultText;
    if (!FFileHelper::LoadFileToString(ResultText, *ResultPath))
        return FCyUEResult::Error(TEXT("PythonResultInvalid"), TEXT("The script result could not be read as JSON."));
    auto Envelope = CyUEJson::Parse(ResultText);
    if (!Envelope || !Envelope->HasField(TEXT("value"))) return FCyUEResult::Error(TEXT("PythonResultInvalid"), TEXT("The script result envelope is invalid."));
    auto Value = MakeShared<FJsonObject>(); Value->SetBoolField(TEXT("success"), true); Value->SetField(TEXT("result"), Envelope->TryGetField(TEXT("value")));
    Value->SetArrayField(TEXT("logs"), Logs); Value->SetBoolField(TEXT("outputTruncated"), Truncated);
    Value->SetNumberField(TEXT("durationMs"), (FPlatformTime::Seconds() - Started) * 1000); return FCyUEResult::Ok(Value);
#else
    return FCyUEResult::Error(TEXT("PythonUnavailable"), TEXT("This engine installation does not include PythonScriptPlugin. Native MCP/CyUI remain available."));
#endif
}
}
namespace CyUEPython {
void Register() {
    check(IsInGameThread()); auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    auto Add = [&](const TCHAR* Id, const TCHAR* Description, const TCHAR* Input, bool Mutates, FCyUEHandler Handler) {
        auto D = MakeShared<FJsonObject>(); D->SetStringField(TEXT("id"), Id); D->SetStringField(TEXT("description"), Description);
        D->SetObjectField(TEXT("inputSchema"), CyUEJson::Parse(Input)); D->SetObjectField(TEXT("outputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\"}")));
        auto Effects = MakeShared<FJsonObject>(); Effects->SetBoolField(TEXT("modifiesProject"), Mutates); Effects->SetBoolField(TEXT("undoSupported"), false);
        Effects->SetBoolField(TEXT("savesToDisk"), Mutates); Effects->SetStringField(TEXT("saveBehavior"), Mutates ? TEXT("Script-controlled; no automatic save or undo") : TEXT("No changes"));
        D->SetObjectField(TEXT("x-cy-unreal"), Effects); FString Error;
        if (!Registry.Register(PythonOwner, D, Mutates, MoveTemp(Handler), Error)) UE_LOG(LogTemp, Error, TEXT("CyUE Python: %s"), *Error);
    };
    Add(TEXT("ue_python_status"), TEXT("Report Unreal embedded editor Python availability without executing scripts or installing an external runtime."), TEXT("{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}"), false,
        [](const FCyUEContext&, const TSharedRef<FJsonObject>&) { return FCyUEResult::Ok(Status()); });
    Add(TEXT("ue_python_execute"), TEXT("Execute trusted multiline Python on Unreal's game thread. Full enabled Unreal Python API is available as unreal; parameters/context are supplied, assign JSON-serializable result. Requires Unreal modification permission. Runs with editor/user privileges, not sandboxed. No hard timeout, automatic save, rollback or guaranteed Undo; scripts may save files or launch processes. Print output and real Python errors are returned."),
        TEXT("{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":131072},\"parameters\":{\"type\":\"object\"}},\"required\":[\"code\"],\"additionalProperties\":false}"), true, Execute);
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(PythonOwner); }
}
FString UCyUEEditorTools::ListTools() {
    if (!IsInGameThread()) return TEXT("{\"error\":{\"code\":\"WrongThread\",\"message\":\"Call on Unreal's game thread.\"}}");
    auto Value = MakeShared<FJsonObject>(); Value->SetArrayField(TEXT("tools"), FCyUEMCPCoreModule::Get().Registry.Describe()); return CyUEJson::Stringify(Value);
}
FString UCyUEEditorTools::CallTool(const FString& Name, const FString& ArgumentsJson) {
    if (!IsInGameThread()) return TEXT("{\"error\":{\"code\":\"WrongThread\",\"message\":\"Call on Unreal's game thread.\"}}");
    auto P = CyUEJson::Parse(ArgumentsJson); auto Reply = MakeShared<FJsonObject>();
    const FCyUEContext Context = ActivePythonContext ? *ActivePythonContext : FCyUEContext{};
    const auto R = P ? FCyUEMCPCoreModule::Get().Registry.Execute(Name, Context, P.ToSharedRef(), WritesAllowed()) : FCyUEResult::Error(TEXT("InvalidParameters"), TEXT("Expected a JSON object."));
    if (R.Value) Reply->SetObjectField(TEXT("result"), R.Value);
    else { auto E = MakeShared<FJsonObject>(); E->SetStringField(TEXT("code"), R.Code); E->SetStringField(TEXT("message"), R.Message); Reply->SetObjectField(TEXT("error"), E); }
    return CyUEJson::Stringify(Reply);
}
FString UCyUEEditorTools::GetTaskWorkspace() { return IsInGameThread() && ActivePythonContext ? ActivePythonContext->Workspace : FString(); }
FString UCyUEEditorTools::ResolveTaskPath(const FString& RelativePath) { FString Path; if (IsInGameThread() && ActivePythonContext) ActivePythonContext->OutputPath(RelativePath, Path); return Path; }
