#include "CyUEBridge.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "HAL/FileManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "ImageUtils.h"
#include "ISettingsModule.h"
#include "ISettingsContainer.h"
#include "ISettingsCategory.h"
#include "ISettingsSection.h"
#include "Interfaces/IPluginManager.h"
namespace {
class FCyUEMcpSettingsCapture : public IAutomationLatentCommand {
    FAutomationTestBase* Test; TSharedPtr<SWindow> Window; int Frames = 0;
public:
    FCyUEMcpSettingsCapture(FAutomationTestBase* InTest, TSharedPtr<SWindow> InWindow) : Test(InTest), Window(InWindow) {}
    bool Update() override {
        if (++Frames < 15) return false;
        TArray<FColor> Pixels; FIntVector Size;
        const bool Captured = FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Pixels, Size);
        Test->TestTrue(TEXT("Common native MCP settings are rendered"), Captured && Pixels.Num() > 0);
        if (Captured && Pixels.Num() > 0) {
            TArray<uint8> PNG; FImageUtils::CompressImageArray(Size.X, Size.Y, Pixels, PNG);
            FFileHelper::SaveArrayToFile(PNG, *(FPaths::ProjectSavedDir() / TEXT("Automation/CyUEMcpSettings.png")));
        }
        Window->RequestDestroyWindow(); return true;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyUEMcpSettingsTest, "CyUEMCP.MCPSettings.Lifecycle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyUEMcpSettingsTest::RunTest(const FString&) {
    auto& Bridge = FCyUEBridgeModule::Get(); if (!Bridge.Start()) { AddError(TEXT("Cannot initialize native runtime")); return false; }
    const auto Before = Bridge.GetMcpServerStatus();
    const FString Preference = FPaths::ProjectSavedDir() / TEXT("CyUEMCPSDK/Native/mcp_lifecycle.json");
    TArray<uint8> Previous; const bool HadPreference = FFileHelper::LoadFileToArray(Previous, *Preference);
    const auto Permissions = Bridge.GetRuntime()->Call(TEXT("{\"action\":\"permissions\"}"));
    TestTrue(TEXT("Save disabled next-launch setting"), Bridge.SetMcpAutoStart(false));
    TestEqual(TEXT("Changing startup setting preserves live state"), Bridge.GetMcpServerStatus().Running, Before.Running);
    TestTrue(TEXT("Stop the listener"), Bridge.StopMcpServer());
    TestFalse(TEXT("Stopped state"), Bridge.GetMcpServerStatus().Running);
    TestTrue(TEXT("Runtime remains initialized for chat"), Bridge.Start());
    auto Widget = Bridge.CreateMcpSettingsWidget();
    TestFalse(TEXT("Opening shared settings does not restart MCP"), Bridge.GetMcpServerStatus().Running);
    TestTrue(TEXT("Manual start"), Bridge.StartMcpServer());
    const auto Active = Bridge.GetMcpServerStatus();
    TestTrue(TEXT("Server name contains actual project"), Active.Name.Contains(Active.ProjectName) && !Active.ProjectName.IsEmpty());
    TestTrue(TEXT("Engine metadata is available"), !Active.EngineVersion.IsEmpty() && !Active.EngineRoot.IsEmpty() && !Active.EngineDirectory.IsEmpty());
    TestTrue(TEXT("Project identity is available"), !Active.Plugin.IsEmpty() && !Active.ProjectFile.IsEmpty());
    TestEqual(TEXT("Lifecycle controls preserve permissions"), Bridge.GetRuntime()->Call(TEXT("{\"action\":\"permissions\"}")), Permissions);
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CyUEMCPSDK"));
    auto* Settings = FModuleManager::GetModulePtr<ISettingsModule>(TEXT("Settings"));
    auto Container = Settings ? Settings->GetContainer(TEXT("Project")) : nullptr;
    auto Category = Container.IsValid() ? Container->GetCategory(TEXT("Plugins")) : nullptr;
    auto Section = Category.IsValid() && Plugin.IsValid() ? Category->GetSection(FName(*(Plugin->GetName() + TEXT(".MCP")))) : nullptr;
    TestTrue(TEXT("Owning plugin has its common Project Settings section"), Section.IsValid() && Section->GetCustomWidget().IsValid());
    Bridge.SetMcpAutoStart(Before.AutoStart);
    if (HadPreference) FFileHelper::SaveArrayToFile(Previous, *Preference); else IFileManager::Get().Delete(*Preference);
    if (!Before.Running) Bridge.StopMcpServer();
    if (FParse::Param(FCommandLine::Get(), TEXT("CyUEMcpSettingsScreenshot"))) {
        IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Automation")), true);
        auto Window = SNew(SWindow).Title(NSLOCTEXT("CyMCPSettings", "TestTitle", "MCP server settings")).ClientSize(FVector2D(820, 420))[Widget];
        FSlateApplication::Get().AddWindow(Window);
        AddCommand(new FCyUEMcpSettingsCapture(this, Window));
    }
    return !HasAnyErrors();
}
#endif
