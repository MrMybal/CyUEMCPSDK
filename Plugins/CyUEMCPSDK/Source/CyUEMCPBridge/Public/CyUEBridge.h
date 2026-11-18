#pragma once
#include "CoreMinimal.h"
#include "CyNativeABI.h"
#include "CyUERegistry.h"
#include "Modules/ModuleInterface.h"
#include "Modules/ModuleManager.h"
/** One native SDK service per editor; views keep it alive through orderly shutdown. */
class CYUEMCPBRIDGE_API FCyNativeRuntime : public TSharedFromThis<FCyNativeRuntime, ESPMode::ThreadSafe>
{
public:
    void* Library = nullptr;
    void* Service = nullptr;
    TAtomic<bool> bStopping{false};
    FCriticalSection CallbackMutex;
    void BeginStop();
    FString ConnectionFile;
    FString LastOperations;
    decltype(&cyue_abi_version) ABI = nullptr;
    decltype(&cyue_service_create) Create = nullptr;
    decltype(&cyue_service_destroy) Destroy = nullptr;
    decltype(&cyue_service_command) Command = nullptr;
    decltype(&cyue_string_free) Free = nullptr;
    decltype(&cyue_view_create) CreateView = nullptr;
    decltype(&cyue_view_destroy) DestroyView = nullptr;
    decltype(&cyue_view_command) ViewCommand = nullptr;
    decltype(&cyue_view_input) Input = nullptr;
    decltype(&cyue_view_frame) Frame = nullptr;
    ~FCyNativeRuntime();
    bool Start(FString& Error);
    FString Call(const FString& JSON);
    FString CallView(void* View, const FString& JSON);
    void RefreshOperations();
};
class CYUEMCPBRIDGE_API FCyUEBridgeModule : public IModuleInterface
{
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime;
public:
    bool Start();
    void Stop();
    virtual void ShutdownModule() override { Stop(); }
    FString GetConnectionFile() const { return Runtime ? Runtime->ConnectionFile : FString(); }
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> GetRuntime() const { return Runtime; }
    static FCyUEBridgeModule& Get() { return FModuleManager::LoadModuleChecked<FCyUEBridgeModule>("CyUEMCPBridge"); }
};
