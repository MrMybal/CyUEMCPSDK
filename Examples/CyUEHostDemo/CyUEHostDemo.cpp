#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "CyUEAssistant.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Runtime/Launch/Resources/Version.h"
#include "ToolMenus.h"
#if ENGINE_MAJOR_VERSION >= 5
using FCyDemoTicker = FTSTicker;
using FCyDemoTickerHandle = FTSTicker::FDelegateHandle;
#else
using FCyDemoTicker = FTicker;
using FCyDemoTickerHandle = FDelegateHandle;
#endif
// Entry point owned by this example project, not registered globally by the SDK plugin.
class FCyUEHostDemoModule : public IModuleInterface
{
    FCyDemoTickerHandle OpenTicker;
    void OpenAssistant()
    {
        FCyAssistantContext Context;
        Context.Id = TEXT("CyUEHostDemo:Project"); Context.Label = TEXT("CyMCPSDK Assistant - Unreal Demo"); Context.Plugin = TEXT("CyUEMCP reference host");
        ICyUEAssistantModule::Get().OpenAssistant(Context);
        UE_LOG(LogTemp, Display, TEXT("CyUI manual demo assistant opened"));
    }
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        auto* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Window"));
        Menu->FindOrAddSection(TEXT("CyUEHostDemo")).AddMenuEntry(TEXT("CyUEHostDemo.Open"), FText::FromString(TEXT("CyUI Assistant Demo")),
            FText::FromString(TEXT("Open the full SDK assistant in this example project.")), FSlateIcon(), FUIAction(FExecuteAction::CreateRaw(this, &FCyUEHostDemoModule::OpenAssistant)));
    }
public:
    void StartupModule() override
    {
        if (IsRunningCommandlet()) return;
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FCyUEHostDemoModule::RegisterMenus));
        if (FParse::Param(FCommandLine::Get(), TEXT("CyAssistantDemo")))
            OpenTicker = FCyDemoTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float) {
                if (!GEditor || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetActiveTopLevelWindow()) return true;
                OpenAssistant(); return false;
            }), .1f);
    }
    void ShutdownModule() override
    {
        FCyDemoTicker::GetCoreTicker().RemoveTicker(OpenTicker); UToolMenus::UnRegisterStartupCallback(this); UToolMenus::UnregisterOwner(this);
    }
};
IMPLEMENT_MODULE(FCyUEHostDemoModule, CyUEHostDemo)
