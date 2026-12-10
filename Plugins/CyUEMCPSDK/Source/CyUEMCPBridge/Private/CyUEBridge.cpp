#include "CyUEBridge.h"
#include "CyUEPython.h"
#include "CyUEAssetTools.h"
#include "CyUEReflectionTools.h"
#include "CyUEBlueprintExtensions.h"
#include "CyUELevelTools.h"
#include "CyUENiagaraTools.h"
#include "CyUENiagaraExtensions.h"
#include "CyUENiagaraGraphExtensions.h"
#include "CyUEEditorSupports.h"
#include "CyUEMaterialTools.h"
#include "CyUEMaterialGraphExtensions.h"
#include "CyUESpecializedTools.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "PluginDescriptor.h"
IMPLEMENT_MODULE(FCyUEBridgeModule, CyUEMCPBridge)
namespace {
struct FNativeCall {
    FString Operation, Parameters, Workspace, Request, Result;
    FEvent* Done = FPlatformProcess::GetSynchEventFromPool(true);
    TAtomic<bool> Cancelled{false};
    FCriticalSection StateMutex;
    bool Started = false;
    ~FNativeCall() { FPlatformProcess::ReturnSynchEventToPool(Done); }
};
int NativeInvoke(void* User, const char* Operation, const char* Parameters, const char* Workspace,
    const char* Request, CyNativeCancelled Check, void* Cancellation, char* Output, uint32_t Capacity)
{
    auto* Borrowed = static_cast<FCyNativeRuntime*>(User);
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime;
    { FScopeLock Lifetime(&Borrowed->CallbackMutex); if (!Borrowed->bStopping.Load()) Runtime = Borrowed->AsShared(); }
    if (!Runtime) {
        const ANSICHAR* Message = "{\"error\":{\"code\":\"Cancelled\",\"message\":\"Editor service is stopping\"}}";
        const int Length = FCStringAnsi::Strlen(Message); if (uint32(Length) >= Capacity) return -1;
        FMemory::Memcpy(Output, Message, Length); return Length;
    }
    auto Call = MakeShared<FNativeCall, ESPMode::ThreadSafe>();
    Call->Operation = UTF8_TO_TCHAR(Operation); Call->Parameters = UTF8_TO_TCHAR(Parameters);
    Call->Workspace = UTF8_TO_TCHAR(Workspace); Call->Request = UTF8_TO_TCHAR(Request);
    AsyncTask(ENamedThreads::GameThread, [Runtime, Call] {
        bool Execute = false;
        { FScopeLock State(&Call->StateMutex); Execute = !Runtime->bStopping.Load() && !Call->Cancelled.Load(); if (Execute) Call->Started = true; }
        if (Execute) {
            auto P = CyUEJson::Parse(Call->Parameters);
            auto Reply = MakeShared<FJsonObject>();
            auto Policy = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
            bool AllowWrites = false;
            if (Policy && !Policy->TryGetBoolField(TEXT("registered_writes"), AllowWrites))
                Policy->TryGetBoolField(TEXT("writes"), AllowWrites);
            auto Result = P ? FCyUEMCPCoreModule::Get().Registry.Execute(Call->Operation,
                {Call->Request, Call->Workspace}, P.ToSharedRef(), AllowWrites)
                : FCyUEResult::Error(TEXT("InvalidParameters"), TEXT("Expected an object"));
            if (Result.Value) Reply->SetObjectField(TEXT("result"), Result.Value);
            else { auto E = MakeShared<FJsonObject>(); E->SetStringField(TEXT("code"), Result.Code); E->SetStringField(TEXT("message"), Result.Message); Reply->SetObjectField(TEXT("error"), E); }
            Call->Result = CyUEJson::Stringify(Reply);
        }
        Call->Done->Trigger();
    });
    while (!Call->Done->Wait(10)) {
        if (Runtime->bStopping.Load() || (Check && Check(Cancellation))) {
            // Once a synchronous game-thread handler starts, keep its workspace and runtime
            // reserved until it actually completes, including after HTTP cancellation.
            { FScopeLock State(&Call->StateMutex); if (Call->Started) continue; Call->Cancelled.Store(true); }
            const ANSICHAR* Message = "{\"error\":{\"code\":\"Cancelled\",\"message\":\"Native call cancelled before execution\"}}";
            int Length = FCStringAnsi::Strlen(Message); if (uint32(Length) >= Capacity) return -1;
            FMemory::Memcpy(Output, Message, Length); return Length;
        }
    }
    FTCHARToUTF8 UTF8(*Call->Result); if (uint32(UTF8.Length()) >= Capacity) return -1;
    FMemory::Memcpy(Output, UTF8.Get(), UTF8.Length()); return UTF8.Length();
}
TArray<TSharedPtr<FJsonValue>> MigrateProfiles() {
    FString Saved; GConfig->GetString(TEXT("CyUEMCP"), TEXT("ProfilesV1"), Saved, GEditorPerProjectIni);
    auto Old = CyUEJson::Parse(Saved); const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
    TArray<TSharedPtr<FJsonValue>> Result;
    if (Old && Old->TryGetArrayField(TEXT("profiles"), Rows)) for (auto V : *Rows) {
        auto P = V->AsObject(); if (!P) continue;
        FString Provider, Transport; P->TryGetStringField(TEXT("connector"), Provider); P->TryGetStringField(TEXT("transport"), Transport);
        if (Provider == TEXT("codex") && Transport != TEXT("app-server")) Provider = TEXT("codex-exec");
        if (Provider == TEXT("local")) Provider = TEXT("llama.cpp");
        if (Provider == TEXT("opencode")) Provider = TEXT("opencode-cli");
        P->SetStringField(TEXT("provider"), Provider);
        auto Settings = MakeShared<FJsonObject>(); FString Endpoint;
        if (P->TryGetStringField(TEXT("endpoint"), Endpoint) && !Endpoint.IsEmpty()) Settings->SetStringField(TEXT("base_url"), Endpoint);
        P->SetObjectField(TEXT("settings"), Settings); Result.Add(MakeShared<FJsonValueObject>(P));
        if (Provider == TEXT("llama.cpp")) {
            FString Server, Model, GPU; GConfig->GetString(TEXT("CyUEMCP"), TEXT("server"), Server, GEditorPerProjectIni); GConfig->GetString(TEXT("CyUEMCP"), TEXT("gguf"), Model, GEditorPerProjectIni); GConfig->GetString(TEXT("CyUEMCP"), TEXT("gpu"), GPU, GEditorPerProjectIni);
            P->SetStringField(TEXT("local_engine"), Server); P->SetStringField(TEXT("local_model"), Model); P->SetNumberField(TEXT("gpu_layers"), FCString::Atoi(*GPU));
        }
    }
    return Result;
}
}
bool FCyNativeRuntime::Start(FString& Error) {
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CyUEMCPSDK"));
    if (!Plugin) { Error = TEXT("Assistant plugin resources are unavailable"); return false; }
#if PLATFORM_WINDOWS
    const FString Path = Plugin->GetBaseDir() / TEXT("Source/ThirdParty/CyMCPSDK/Win64/CyUEModel.dll");
#elif PLATFORM_LINUX
    const FString Path = Plugin->GetBaseDir() / TEXT("Source/ThirdParty/CyMCPSDK/Linux/libCyUEModel.so");
#else
    Error = TEXT("The assistant requires a Windows or Linux Editor host."); return false;
#endif
#if PLATFORM_WINDOWS
    // Resolve the shared optional runtime next to this owning plugin's library.
    const FString NativeDirectory = FPaths::GetPath(Path);
    FPlatformProcess::PushDllDirectory(*NativeDirectory);
#endif
    Library = FPlatformProcess::GetDllHandle(*Path);
#if PLATFORM_WINDOWS
    FPlatformProcess::PopDllDirectory(*NativeDirectory);
#endif
    if (!Library) { Error = TEXT("Native CyMCPSDK/CyUI library missing. Build Scripts/BuildNative.ps1 and package the ThirdParty directory."); return false; }
#define CY_LOAD(Member, Name) Member = reinterpret_cast<decltype(Member)>(FPlatformProcess::GetDllExport(Library, TEXT(Name))); if (!Member) { Error = TEXT("Native ABI export missing: ") TEXT(Name); return false; }
    CY_LOAD(ABI, "cyue_abi_version"); CY_LOAD(Create, "cyue_service_create"); CY_LOAD(Destroy, "cyue_service_destroy");
    CY_LOAD(Command, "cyue_service_command"); CY_LOAD(Free, "cyue_string_free"); CY_LOAD(CreateView, "cyue_view_create");
    CY_LOAD(DestroyView, "cyue_view_destroy"); CY_LOAD(ViewCommand, "cyue_view_command"); CY_LOAD(Input, "cyue_view_input"); CY_LOAD(Frame, "cyue_view_frame");
#undef CY_LOAD
    if (ABI() != 1) { Error = TEXT("Native SDK ABI mismatch"); return false; }
    auto Config = MakeShared<FJsonObject>();
    // Project-local user storage isolates profiles/tasks from other projects and plugins.
    Config->SetStringField(TEXT("storage"), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CyUEMCPSDK/Native")));
    Config->SetStringField(TEXT("project"), FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
    Config->SetBoolField(TEXT("editor_defaults"), true);
    Config->SetStringField(TEXT("documentation_root"), FPaths::ConvertRelativePathToFull(FPaths::GetPath(Path) / TEXT("Documentation")));
    Config->SetArrayField(TEXT("operations"), FCyUEMCPCoreModule::Get().Registry.Describe());
    Config->SetArrayField(TEXT("profiles"), MigrateProfiles());
    FString AccessProfile;
    if (GConfig->GetString(TEXT("CyUEMCP.MCP"), TEXT("AccessProfile"), AccessProfile, GEditorIni))
        Config->SetStringField(TEXT("mcp_access_profile"), AccessProfile);
    ConnectionFile = FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("CyUEMCPSDK"), FString::Printf(TEXT("editor-%u.connection.json"), FPlatformProcess::GetCurrentProcessId()));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(ConnectionFile), true);
    Config->SetStringField(TEXT("connection_file"), ConnectionFile);
    auto Metadata = MakeShared<FJsonObject>();
    Metadata->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
    Metadata->SetStringField(TEXT("project"), FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()));
    Metadata->SetStringField(TEXT("plugin"), Plugin->GetName());
    Metadata->SetStringField(TEXT("plugin_display_name"), Plugin->GetDescriptor().FriendlyName.IsEmpty() ? Plugin->GetName() : Plugin->GetDescriptor().FriendlyName);
    Metadata->SetStringField(TEXT("plugin_version"), Plugin->GetDescriptor().VersionName);
    Metadata->SetStringField(TEXT("project_name"), FApp::GetProjectName());
    Metadata->SetStringField(TEXT("project_file"), FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()));
    Metadata->SetStringField(TEXT("project_directory"), FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
    Metadata->SetStringField(TEXT("engine_version"), FEngineVersion::Current().ToString());
    Metadata->SetStringField(TEXT("engine_root"), FPaths::ConvertRelativePathToFull(FPaths::RootDir()));
    Metadata->SetStringField(TEXT("engine_directory"), FPaths::ConvertRelativePathToFull(FPaths::EngineDir()));
    Metadata->SetStringField(TEXT("library"), FPaths::ConvertRelativePathToFull(Path));
    Config->SetObjectField(TEXT("connection_metadata"), Metadata);
    CyNativeHost Host{sizeof(CyNativeHost), 1, this, NativeInvoke}; char* NativeError = nullptr;
    FTCHARToUTF8 JSON(*CyUEJson::Stringify(Config)); Service = Create(JSON.Get(), &Host, &NativeError);
    if (NativeError) { Error = UTF8_TO_TCHAR(NativeError); Free(NativeError); }
    if (!Service) return false;
    auto Info = CyUEJson::Parse(Call(TEXT("{\"action\":\"info\"}")));
    if (!Info || !Info->HasField(TEXT("mcp_access_profile")) || !Info->HasField(TEXT("server_name")) || !Info->HasField(TEXT("auto_start"))) {
        Error = TEXT("Native integration 0.7.4 with MCP lifecycle controls is required. Rebuild the native library."); return false;
    }
    FString SDKVersion, SDKCommit;
    Info->TryGetStringField(TEXT("version"), SDKVersion);
    Info->TryGetStringField(TEXT("sdk_commit"), SDKCommit);
    UE_LOG(LogTemp, Display, TEXT("%s loaded CyMCPSDK %s (%s) from %s"),
        *Plugin->GetName(), *SDKVersion, *SDKCommit, *FPaths::ConvertRelativePathToFull(Path));
    return true;
}
void FCyNativeRuntime::BeginStop() { FScopeLock Lifetime(&CallbackMutex); bStopping.Store(true); }
FCyNativeRuntime::~FCyNativeRuntime() {
    BeginStop();
    if (!ConnectionFile.IsEmpty()) IFileManager::Get().Delete(*ConnectionFile);
    if (Service && Destroy) Destroy(Service);
    if (Library) FPlatformProcess::FreeDllHandle(Library);
}
FString FCyNativeRuntime::Call(const FString& JSON) { if (!Service) return TEXT("{}"); FTCHARToUTF8 InputJSON(*JSON); auto* Text = Command(Service, InputJSON.Get()); FString Result = UTF8_TO_TCHAR(Text); Free(Text); return Result; }
FString FCyNativeRuntime::CallView(void* View, const FString& JSON) { FTCHARToUTF8 InputJSON(*JSON); auto* Text = ViewCommand(View, InputJSON.Get()); FString Result = UTF8_TO_TCHAR(Text); Free(Text); return Result; }
void FCyNativeRuntime::RefreshOperations() { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("operations")); O->SetArrayField(TEXT("operations"), FCyUEMCPCoreModule::Get().Registry.Describe()); const FString JSON = CyUEJson::Stringify(O); if (JSON != LastOperations) { Call(JSON); LastOperations = JSON; } }
namespace {
void UnregisterEditorTools()
{
    CyUEEditorSupports::Unregister();
    CyUEPython::Unregister();
    CyUEReflectionTools::Unregister();
    CyUEBlueprintExtensions::Unregister();
    CyUEAssetTools::Unregister();
    CyUELevelTools::Unregister();
    CyUENiagaraTools::Unregister();
    CyUENiagaraExtensions::Unregister();
    CyUENiagaraGraphExtensions::Unregister();
    CyUEMaterialTools::Unregister();
    CyUEMaterialGraphExtensions::Unregister();
    CyUESpecializedTools::Unregister();
}
}

bool FCyUEBridgeModule::Start() {
    check(IsInGameThread()); if (Runtime) return true;
    UnregisterEditorTools();
    CyUEAssetTools::Register();
    CyUEReflectionTools::Register();
    CyUEBlueprintExtensions::Register();
    CyUELevelTools::Register();
    CyUENiagaraTools::Register();
    CyUENiagaraExtensions::Register();
    CyUENiagaraGraphExtensions::Register();
    CyUEMaterialTools::Register();
    CyUEMaterialGraphExtensions::Register();
    CyUESpecializedTools::Register();
    CyUEPython::Register();
    CyUEEditorSupports::Register();
    auto Candidate = MakeShared<FCyNativeRuntime, ESPMode::ThreadSafe>(); FString Error;
    if (!Candidate->Start(Error)) {
        UnregisterEditorTools();
        StartupError = Error;
        UE_LOG(LogTemp, Error, TEXT("CyUEMCP: %s"), *Error);
        return false;
    }
    Runtime = Candidate; StartupError.Empty(); return true;
}
void FCyUEBridgeModule::Stop() {
    if (Runtime) {
        Runtime->BeginStop();
        Runtime.Reset();
    }
    UnregisterEditorTools();
}
