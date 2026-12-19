#include "CyUEBridge.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "ISettingsModule.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "PluginDescriptor.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"

namespace {
FName SettingsKey() {
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CyUEMCPSDK"));
    return FName(*(Plugin.IsValid() ? Plugin->GetName() + TEXT(".MCP") : FString(TEXT("CyUEMCPSDK.MCP"))));
}
FString StatusField(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name) {
    FString Value; if (Object) Object->TryGetStringField(Name, Value); return Value;
}
}
void FCyUEBridgeModule::StartupModule() { if (!IsRunningCommandlet()) RegisterMcpSettingsPage(); }
void FCyUEBridgeModule::ShutdownModule() { UnregisterMcpSettingsPage(); Stop(); }
FCyUEMcpServerStatus FCyUEBridgeModule::GetMcpServerStatus() const {
    FCyUEMcpServerStatus Status;
    if (!Runtime) { if (!StartupError.IsEmpty()) { Status.State = TEXT("error"); Status.LastError = StartupError; } return Status; }
    auto Info = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"mcp_status\"}")));
    if (!Info || Info->HasField(TEXT("error"))) { Status.State = TEXT("error"); Status.LastError = TEXT("Cannot read MCP server status."); return Status; }
    Info->TryGetBoolField(TEXT("running"), Status.Running); Info->TryGetBoolField(TEXT("auto_start"), Status.AutoStart);
    Status.State = StatusField(Info, TEXT("state")); Status.Name = StatusField(Info, TEXT("server_name"));
    Status.Url = StatusField(Info, TEXT("url")); Status.LastError = StatusField(Info, TEXT("last_error"));
    if (Status.LastError.IsEmpty()) Status.LastError = StartupError;
    Status.Plugin = StatusField(Info, TEXT("plugin")); Status.ProjectName = StatusField(Info, TEXT("project_name"));
    Status.ProjectFile = StatusField(Info, TEXT("project_file")); Status.EngineVersion = StatusField(Info, TEXT("engine_version"));
    Status.EngineRoot = StatusField(Info, TEXT("engine_root")); Status.EngineDirectory = StatusField(Info, TEXT("engine_directory"));
    return Status;
}
bool FCyUEBridgeModule::SetMcpAutoStart(bool Enabled) {
    if (!Start()) return false;
    auto Request = MakeShared<FJsonObject>(); Request->SetStringField(TEXT("action"), TEXT("mcp_auto_start")); Request->SetBoolField(TEXT("enabled"), Enabled);
    auto Reply = CyUEJson::Parse(Runtime->Call(CyUEJson::Stringify(Request)));
    const bool Ok = Reply && !Reply->HasField(TEXT("error"));
    StartupError = Ok ? FString() : TEXT("Cannot save MCP startup preference."); return Ok;
}
bool FCyUEBridgeModule::StartMcpServer() {
    if (!Start()) return false;
    auto Reply = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"mcp_start\"}")));
    const bool Ok = Reply && !Reply->HasField(TEXT("error"));
    StartupError = Ok ? FString() : TEXT("Cannot start MCP server. Check the native library and connection-file permissions."); return Ok;
}
bool FCyUEBridgeModule::StopMcpServer() {
    if (!Runtime) return true;
    auto Reply = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"mcp_stop\"}")));
    const bool Ok = Reply && !Reply->HasField(TEXT("error"));
    StartupError = Ok ? FString() : TEXT("Cannot stop MCP server."); return Ok;
}
TSharedPtr<FSlateBrush> FCyUEBridgeModule::GetPluginIcon() {
    if (auto Icon = PluginIcon.Pin()) return Icon;
    // EmbedEditor resolves this to the owning plugin, whose artwork is optional.
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CyUEMCPSDK"));
    if (!Plugin) return nullptr;
    const FString Path = Plugin->GetBaseDir() / TEXT("Resources/Icon128.png");
    if (!FPaths::FileExists(Path)) return nullptr;
    auto Icon = MakeShared<FSlateDynamicImageBrush>(FName(*Path), FVector2D(40, 40));
    PluginIcon = Icon;
    return Icon;
}
TSharedRef<SWidget> FCyUEBridgeModule::CreateMcpSettingsWidget() {
    TSharedRef<SWidget> Logo = SNullWidget::NullWidget;
    if (auto Icon = GetPluginIcon()) {
        Logo = SNew(SBox).Padding(FMargin(0, 0, 12, 0))
            [ SNew(SImage).Image_Lambda([Icon]() -> const FSlateBrush* { return Icon.Get(); }) ];
    }
    return SNew(SBorder).Padding(12)
    [ SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
      [ SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ Logo ]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
        [ SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
          [ SNew(SCheckBox)
            .IsChecked_Lambda([this] { return GetMcpServerStatus().AutoStart ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
            .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { SetMcpAutoStart(State == ECheckBoxState::Checked); })
            [ SNew(STextBlock).Text(NSLOCTEXT("CyMCPSettings", "AutoStart", "Start MCP automatically with the Editor")) ] ]
          + SVerticalBox::Slot().AutoHeight()
          [ SNew(STextBlock).Text(NSLOCTEXT("CyMCPSettings", "NextLaunch", "This preference applies at the next launch. Start and Stop act immediately; the assistant stays available.")).AutoWrapText(true) ] ] ]
      + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
      [ SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
        [ SNew(SButton).Text(NSLOCTEXT("CyMCPSettings", "Start", "Start MCP server"))
          .IsEnabled_Lambda([this] { return !GetMcpServerStatus().Running; })
          .OnClicked_Lambda([this] { StartMcpServer(); return FReply::Handled(); }) ]
        + SHorizontalBox::Slot().AutoWidth()
        [ SNew(SButton).Text(NSLOCTEXT("CyMCPSettings", "Stop", "Stop MCP server"))
          .IsEnabled_Lambda([this] { return GetMcpServerStatus().Running; })
          .OnClicked_Lambda([this] { StopMcpServer(); return FReply::Handled(); }) ] ]
      + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
      [ SNew(STextBlock).Text_Lambda([this] { auto S = GetMcpServerStatus(); return FText::FromString(TEXT("MCP: ") + S.State + (S.LastError.IsEmpty() ? FString() : TEXT(" — ") + S.LastError)); }).AutoWrapText(true) ]
      + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
      [ SNew(SEditableTextBox).IsReadOnly(true).Text_Lambda([this] { return FText::FromString(GetMcpServerStatus().Url); })
        .HintText(NSLOCTEXT("CyMCPSettings", "NoEndpoint", "No active MCP endpoint")) ]
      + SVerticalBox::Slot().AutoHeight()
      [ SNew(STextBlock).Text_Lambda([this] {
          auto S = GetMcpServerStatus();
          return FText::FromString(S.Name + TEXT("\nPlugin: ") + S.Plugin + TEXT("\nProject: ") + S.ProjectName + TEXT("\nProject file: ") + S.ProjectFile
              + TEXT("\nUnreal: ") + S.EngineVersion + TEXT("\nEngine root: ") + S.EngineRoot + TEXT("\nEngine directory: ") + S.EngineDirectory);
        }).AutoWrapText(true) ] ];
}
void FCyUEBridgeModule::SetMcpSettingsPageEnabled(bool Enabled) {
    bMcpSettingsPageEnabled = Enabled;
    if (Enabled) RegisterMcpSettingsPage(); else UnregisterMcpSettingsPage();
}
void FCyUEBridgeModule::RegisterMcpSettingsPage() {
    if (!bMcpSettingsPageEnabled) return;
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CyUEMCPSDK"));
    auto* Settings = FModuleManager::LoadModulePtr<ISettingsModule>(TEXT("Settings"));
    if (!Plugin.IsValid() || !Settings) return;
    McpSettingsWidget = CreateMcpSettingsWidget();
    Settings->RegisterSettings(TEXT("Project"), TEXT("Plugins"), SettingsKey(),
        FText::FromString(Plugin->GetDescriptor().FriendlyName + TEXT(" — MCP")),
        NSLOCTEXT("CyMCPSettings", "Description", "MCP server startup, controls and instance identity for this plugin and project."), McpSettingsWidget.ToSharedRef());
}
void FCyUEBridgeModule::UnregisterMcpSettingsPage() {
    if (auto* Settings = FModuleManager::GetModulePtr<ISettingsModule>(TEXT("Settings")))
        Settings->UnregisterSettings(TEXT("Project"), TEXT("Plugins"), SettingsKey());
    McpSettingsWidget.Reset();
}
