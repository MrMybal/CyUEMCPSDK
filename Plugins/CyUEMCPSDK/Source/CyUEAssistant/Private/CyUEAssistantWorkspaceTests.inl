// Included inside the automation namespace in CyUEAssistant.cpp.
void WorkspaceScreenshot(FAutomationTestBase* Test, const TSharedPtr<SWindow>& Window, const TCHAR* Name) {
    TArray<FColor> Pixels; FIntVector Size;
    const bool Captured = FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Pixels, Size);
    Test->TestTrue(TEXT("SDK workspace screenshot captured"), Captured);
    if (Captured) Test->TestTrue(TEXT("SDK screenshot saved"), SaveEditorPng(Size, Pixels, FPaths::ProjectSavedDir() / Name));
}
class FCyWorkspaceWait : public IAutomationLatentCommand {
    FAutomationTestBase* Test;
    int Stage = 0;
    double Started = FPlatformTime::Seconds(), Changed = Started;
    TSharedPtr<SWindow> MainWindow, BlueprintWindow;
    TSharedPtr<SDockTab> ViewportTab;
    double DiscoveryReady = 0;
    int CaptureInputStage = 0;
    double PreviewAttachmentId = 0;
    TSharedPtr<IBlueprintEditor> BlueprintEditor;
    UBlueprint* Blueprint = nullptr;
    void Next() { ++Stage; Changed = FPlatformTime::Seconds(); }
    bool Finish() {
        if (Blueprint) Blueprint->GetOutermost()->SetDirtyFlag(false);
        if (BlueprintWindow && BlueprintWindow != MainWindow) BlueprintWindow->RequestDestroyWindow();
        BlueprintEditor.Reset(); if (Blueprint) Blueprint->RemoveFromRoot(); Blueprint = nullptr;
        if (WindowA) WindowA->RequestDestroyWindow(); TestA.Reset(); WindowA.Reset();
        if (WindowB) WindowB->RequestDestroyWindow(); TestB.Reset(); WindowB.Reset(); return true;
    }
    bool CheckCapture(const TCHAR* Filename, const TSharedPtr<SWindow>& Source) {
        auto Capture = CyUEJson::Parse(TestB->Command(FString(TEXT("{\"action\":\"capture_state\"}"))));
        FString Path, Title;
        if (!Capture || !Capture->TryGetStringField(TEXT("path"), Path)) return false;
        Capture->TryGetStringField(TEXT("title"), Title);
        Test->TestEqual(TEXT("Capture uses the actual editor window title"), Title, Source->GetTitle().ToString());
        Test->TestTrue(TEXT("Capture file exists"), IFileManager::Get().FileExists(*Path));
        Test->TestTrue(TEXT("Capture has real dimensions"), Capture->GetNumberField(TEXT("width")) > 200 && Capture->GetNumberField(TEXT("height")) > 100);
        Test->TestEqual(TEXT("Capture artifact copied"), IFileManager::Get().Copy(*(FPaths::ProjectSavedDir() / Filename), *Path, true), uint32(COPY_OK));
        return true;
    }
public:
    explicit FCyWorkspaceWait(FAutomationTestBase* In) : Test(In) { MainWindow = FModuleManager::LoadModuleChecked<IMainFrameModule>(TEXT("MainFrame")).GetParentWindow(); }
    bool Update() override {
        if (FPlatformTime::Seconds() - Started > 75) { Test->AddError(FString::Printf(TEXT("SDK workspace stage %d timed out"), Stage)); return Finish(); }
        const double Elapsed = FPlatformTime::Seconds() - Changed;
        if (CaptureInputStage == 1 && Elapsed > .1) { TestB->ClickCapture(true); CaptureInputStage = 2; return false; }
        if (CaptureInputStage == 2 && Elapsed > .2) { TestB->ClickCapture(false); CaptureInputStage = 0; return false; }
        auto A = CyUEJson::Parse(TestA->Command(FString(TEXT("{\"action\":\"state\"}"))));
        auto B = CyUEJson::Parse(TestB->Command(FString(TEXT("{\"action\":\"state\"}"))));
        if (!A || !B) return false;
        if (Stage == 0 && TestA->GeometryCount() && TestB->GeometryCount()) {
            Test->TestTrue(TEXT("Installed upstream workspace is active"), A->GetBoolField(TEXT("upstream_workspace")));
            TestA->Command(FString(TEXT("{\"action\":\"settings\",\"page\":1}"))); TestA->Command(FString(TEXT("{\"action\":\"detect\"}")));
            TestB->Command(FString(TEXT("{\"action\":\"provider\",\"id\":\"demo\"}"))); TestB->Command(FString(TEXT("{\"action\":\"send\",\"text\":\"Show native Markdown\"}"))); Next();
        } else if (Stage == 1 && !B->GetBoolField(TEXT("busy")) && B->GetArrayField(TEXT("messages")).Num() == 2 && Elapsed > .5) {
            auto Detection = CyUEJson::Parse(TestA->Command(FString(TEXT("{\"action\":\"discovery_state\"}"))));
            if (!Detection || Detection->GetBoolField(TEXT("busy"))) return false;
            if (DiscoveryReady == 0) { DiscoveryReady = FPlatformTime::Seconds(); return false; }
            if (FPlatformTime::Seconds() - DiscoveryReady < .3) return false;
            Test->TestTrue(TEXT("Real SDK provider discovery returned entries"), Detection->GetNumberField(TEXT("count")) > 0);
            WorkspaceScreenshot(Test, WindowA, TEXT("CyUI-SDK-Providers.png")); WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Chat.png"));
            TestA->Command(FString(TEXT("{\"action\":\"settings\",\"page\":2}"))); Next();
        } else if (Stage == 2 && Elapsed > .2) {
            WorkspaceScreenshot(Test, WindowA, TEXT("CyUI-SDK-Logs.png"));
            TestA->Command(FString(TEXT("{\"action\":\"settings\",\"page\":4}"))); Next();
        } else if (Stage == 3 && Elapsed > .2) {
            Test->TestEqual(TEXT("SDK Local MCP opens in Unreal"), A->GetIntegerField(TEXT("page")), 4);
            WorkspaceScreenshot(Test, WindowA, TEXT("CyUI-SDK-LocalMCP.png"));
            if (!MainWindow) { Test->AddError(TEXT("Main editor window unavailable")); return Finish(); }
            auto Tabs = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor")).GetLevelEditorTabManager();
            if (Tabs) ViewportTab = Tabs->TryInvokeTab(FName(TEXT("LevelEditorViewport")));
            if (!ViewportTab) { Test->AddError(TEXT("Level Editor viewport tab unavailable")); return Finish(); }
            ViewportTab->ActivateInParent(ETabActivationCause::SetDirectly);
            if (auto ViewportWindow = FSlateApplication::Get().FindWidgetWindow(ViewportTab.ToSharedRef())) MainWindow = ViewportWindow;
            MainWindow->BringToFront(true); Next();
        } else if (Stage == 4 && Elapsed > .3) {
            Test->TestTrue(TEXT("Level Editor viewport is visible"), ViewportTab->IsForeground());
            Test->TestTrue(TEXT("Focus tracker remembers the Level Editor"), LastEditorWindow.Pin() == MainWindow);
            WindowB->BringToFront(true); const bool Hovered = TestB->HoverCapture(); CaptureInputStage = Hovered ? 1 : 0;
            Test->TestTrue(TEXT("Capture control beside SDK Settings can be clicked"), Hovered); Next();
        } else if (Stage == 5 && Elapsed > .3 && B->GetArrayField(TEXT("attachments")).Num() == 1) {
            if (!CheckCapture(TEXT("CyUI-Capture-LevelEditor.png"), MainWindow)) return false;
            TestB->Command(FString(TEXT("{\"action\":\"draft\",\"text\":\"Here is the captured editor\"}"))); Next();
        } else if (Stage == 6 && Elapsed > .2) {
            TestB->Enter(); TestB->Enter(false); Next();
        } else if (Stage == 7 && !B->GetBoolField(TEXT("busy")) && B->GetArrayField(TEXT("messages")).Num() == 4 && Elapsed > .4) {
            Test->TestTrue(TEXT("Capture sent through the real SDK composer to the local demo"), B->GetArrayField(TEXT("messages"))[2]->AsObject()->GetArrayField(TEXT("attachments")).Num() == 1);
            WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Capture-Attachment.png"));
            auto Attachment = B->GetArrayField(TEXT("messages"))[2]->AsObject()->GetArrayField(TEXT("attachments"))[0]->AsObject();
            PreviewAttachmentId = Attachment->GetNumberField(TEXT("id")); Next();
        } else if (Stage == 8 && Elapsed > .4) {
            const FString Name = TEXT("CyUECaptureBlueprint_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
            auto* Package = CreatePackage(*(TEXT("/Temp/") + Name)); Package->SetFlags(RF_Transient);
            Blueprint = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), Package, FName(*Name), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
            if (!Blueprint) { Test->AddError(TEXT("Cannot create transient Blueprint fixture")); return Finish(); }
            Blueprint->SetFlags(RF_Transient); Blueprint->AddToRoot(); Package->SetDirtyFlag(false);
            BlueprintEditor = FModuleManager::LoadModuleChecked<FBlueprintEditorModule>(TEXT("Kismet")).CreateBlueprintEditor(EToolkitMode::Standalone, TSharedPtr<IToolkitHost>(), Blueprint, false);
            if (Blueprint->UbergraphPages.Num()) BlueprintEditor->OpenGraphAndBringToFront(Blueprint->UbergraphPages[0], true);
            BlueprintWindow = FSlateApplication::Get().FindWidgetWindow(BlueprintEditor->GetToolkitHost()->GetParentWidget());
            if (!BlueprintWindow) { Test->AddError(TEXT("Blueprint window unavailable")); return Finish(); }
            BlueprintWindow->BringToFront(true); Next();
        } else if (Stage == 9 && Elapsed > .8) {
            Test->TestTrue(TEXT("Focus tracker follows the Blueprint editor"), LastEditorWindow.Pin() == BlueprintWindow);
            // The viewport already tests pointer input on the capture button. Keep Blueprint focus
            // while exercising the same capture event so a second OS focus switch cannot drop input.
            TestB->Command(FString(TEXT("{\"action\":\"capture\"}"))); Next();
        } else if (Stage == 10 && Elapsed > .4 && B->GetArrayField(TEXT("attachments")).Num() == 1) {
            if (!CheckCapture(TEXT("CyUI-Capture-Blueprint.png"), BlueprintWindow)) return false;
            WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Blueprint-Draft.png"));
            auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("preview_attachment"));
            O->SetNumberField(TEXT("id"), PreviewAttachmentId); TestB->Command(O); Next();
        } else if (Stage == 11 && Elapsed > .4 && B->GetNumberField(TEXT("image_textures")) > 0) {
            WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Image-Zoom.png"));
            WindowA->RequestDestroyWindow(); TestA.Reset(); WindowA.Reset();
            Test->TestTrue(TEXT("Other SDK context survives"), TestB.IsValid()); return Finish();
        }
        return false;
    }
};
} // anonymous namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyNativeCyUI, "CyUEMCP.Assistant.NativeCyUI", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyNativeCyUI::RunTest(const FString&) { BeginNativeTest(this, false); return true; }
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyNativeLive, "CyUEMCP.Assistant.LiveConversation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyNativeLive::RunTest(const FString&) { BeginNativeTest(this, true); return true; }
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCySDKWorkspace, "CyUEMCP.Assistant.SDKWorkspace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCySDKWorkspace::RunTest(const FString&) {
    FCyAssistantContext A; A.Id = TEXT("sdk-test:A"); A.Label = TEXT("CyMCPSDK Providers - Unreal"); A.AutomaticConnection = false;
    FCyAssistantContext B; B.Id = TEXT("sdk-test:B"); B.Label = TEXT("CyMCPSDK Chat - Unreal"); B.AutomaticConnection = false;
    TestA = SNew(SCyNativeAssistant).Context(A); TestB = SNew(SCyNativeAssistant).Context(B);
    WindowA = SNew(SWindow).Title(FText::FromString(A.Label)).ClientSize(FVector2D(920, 680))[TestA.ToSharedRef()];
    WindowB = SNew(SWindow).Title(FText::FromString(B.Label)).ClientSize(FVector2D(920, 680))[TestB.ToSharedRef()];
    WindowA->SetTag(FName(TEXT("MCP.NativeAssistantWindow"))); WindowB->SetTag(FName(TEXT("MCP.NativeAssistantWindow")));
    AssistantWindows.Add(WindowA); AssistantWindows.Add(WindowB);
    FSlateApplication::Get().AddWindow(WindowA.ToSharedRef()); FSlateApplication::Get().AddWindow(WindowB.ToSharedRef());
    AddCommand(new FCyWorkspaceWait(this)); return true;
}

namespace {
class FCyChatToolWait : public IAutomationLatentCommand {
    FAutomationTestBase* Test;
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime;
    TSharedPtr<SCyNativeAssistant> View;
    TSharedPtr<SWindow> Window;
    UWorld* World;
    TWeakObjectPtr<AActor> Actor;
    bool PreviousWrites, WasDirty;
    int Stage = 0;
    double Started = FPlatformTime::Seconds();

    void Writes(bool Enabled) {
        Runtime->Call(Enabled ? TEXT("{\"action\":\"writes\",\"enabled\":true}") :
                                TEXT("{\"action\":\"writes\",\"enabled\":false}"));
    }
    void Send(const FString& Text) {
        auto Request = MakeShared<FJsonObject>();
        Request->SetStringField(TEXT("action"), TEXT("send"));
        Request->SetStringField(TEXT("text"), Text);
        View->Command(Request);
    }
    bool Finish() {
        Writes(PreviousWrites);
        if (Actor.IsValid()) World->DestroyActor(Actor.Get());
        World->GetOutermost()->SetDirtyFlag(WasDirty);
        Window->RequestDestroyWindow();
        View.Reset();
        Window.Reset();
        return true;
    }
public:
    FCyChatToolWait(FAutomationTestBase* In, TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> InRuntime,
                    UWorld* InWorld, AActor* InActor, bool InWasDirty, bool InWrites)
        : Test(In), Runtime(MoveTemp(InRuntime)), World(InWorld), Actor(InActor), PreviousWrites(InWrites), WasDirty(InWasDirty) {
        FCyAssistantContext Context;
        Context.Id = TEXT("sdk-test:tool");
        Context.Label = TEXT("Local Chat Lab fixture");
        Context.AutomaticConnection = false;
        View = SNew(SCyNativeAssistant).Context(Context);
        Window = SNew(SWindow).Title(FText::FromString(Context.Label)).ClientSize(FVector2D(920, 680))[View.ToSharedRef()];
        Window->SetTag(FName(TEXT("MCP.NativeAssistantWindow")));
        AssistantWindows.Add(Window);
        FSlateApplication::Get().AddWindow(Window.ToSharedRef());
        View->Command(FString(TEXT("{\"action\":\"new_chat\",\"profile\":\"cyue-sdk-upgrade-fixture\"}")));
    }
    bool Update() override {
        if (!Actor.IsValid() || FPlatformTime::Seconds() - Started > 55) {
            Test->AddError(FString::Printf(TEXT("Local Chat Lab fixture timed out at stage %d"), Stage));
            return Finish();
        }
        const auto State = CyUEJson::Parse(View->Command(FString(TEXT("{\"action\":\"state\"}"))));
        if (!State || !State->HasField(TEXT("messages"))) return false;
        const auto& Messages = State->GetArrayField(TEXT("messages"));
        const bool Busy = State->GetBoolField(TEXT("busy"));
        const FString Latest = Messages.Num() ? Messages.Last()->AsObject()->GetStringField(TEXT("text")) : FString();
        const FString Error = State->GetStringField(TEXT("error_message"));
        if (Stage < 4 && !Busy && !Error.IsEmpty()) {
            Test->AddError(FString::Printf(TEXT("Local provider failed at stage %d: %s"), Stage, *Error));
            return Finish();
        }
        if (Stage == 0 && View->GeometryCount()) {
            Writes(false);
            Send(TEXT("CYUE_FIXTURE_ACTOR=") + Actor->GetPathName());
            ++Stage;
        } else if (Stage == 1 && !Busy && Messages.Num() >= 2) {
            const auto Policy = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
            const bool ProfileAllowsEdits = Policy && Policy->GetBoolField(TEXT("registered_writes"));
            Test->TestTrue(TEXT("On-demand chat follows the selected profile"),
                Latest.Contains(ProfileAllowsEdits ? TEXT("CYUE_CHAT_TOOL_OK") : TEXT("CYUE_CHAT_TOOL_DENIED")));
            Test->TestEqual(TEXT("The selected profile governs the real actor change"), Actor->GetActorLabel(),
                FString(ProfileAllowsEdits ? TEXT("CYUE_CHAT_MUTATED") : TEXT("CYUE_CHAT_ORIGINAL")));
            Writes(true);
            Send(TEXT("CYUE_FIXTURE_ACTOR=") + Actor->GetPathName());
            ++Stage;
        } else if (Stage == 2 && !Busy && Messages.Num() >= 4) {
            Test->TestTrue(TEXT("Chat searched, described and called the actual Unreal operation"), Latest.Contains(TEXT("CYUE_CHAT_TOOL_OK")));
            Test->TestEqual(TEXT("Authorized chat tool changed the real actor"), Actor->GetActorLabel(), FString(TEXT("CYUE_CHAT_MUTATED")));
            Send(TEXT("CYUE_FIXTURE_STREAM"));
            ++Stage;
        } else if (Stage == 3 && Busy && Latest.Contains(TEXT("CYUE_STREAM_PARTIAL"))) {
            Test->TestFalse(TEXT("First streamed text arrived before completion"), Latest.Contains(TEXT("CYUE_STREAM_COMPLETE")));
            View->Command(FString(TEXT("{\"action\":\"cancel\"}")));
            ++Stage;
        } else if (Stage == 4 && !Busy) {
            Test->TestEqual(TEXT("Chat cancellation interrupts the active turn"), State->GetStringField(TEXT("phase")), FString(TEXT("interrupted")));
            Test->TestFalse(TEXT("A cancelled chat does not receive the final delta"), Latest.Contains(TEXT("CYUE_STREAM_COMPLETE")));
            return Finish();
        }
        return false;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyChatToolUpgrade, "CyUEMCP.Assistant.SDKToolRoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCyChatToolUpgrade::RunTest(const FString&) {
    FString Endpoint;
    if (!FParse::Value(FCommandLine::Get(), TEXT("CyUEChatFixture="), Endpoint)) {
        AddInfo(TEXT("Provide the local CyUEEditorCheck chat fixture to exercise streaming and Unreal tools."));
        return true;
    }
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime();
    auto* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!Runtime || !World || !Endpoint.StartsWith(TEXT("http://127.0.0.1:"))) {
        AddError(TEXT("Local Chat Lab test requires the Editor and a loopback fixture."));
        return false;
    }
    TArray<TSharedPtr<FJsonValue>> Profiles;
    const FString ProfilesJson = Runtime->Call(TEXT("{\"action\":\"profiles\"}"));
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ProfilesJson), Profiles);
    bool Found = false;
    for (const auto& Value : Profiles) {
        auto Profile = Value->AsObject();
        if (!Profile || Profile->GetStringField(TEXT("id")) != TEXT("cyue-sdk-upgrade-fixture")) continue;
        Found = Profile->GetStringField(TEXT("provider")) == TEXT("openai-compatible") &&
                Profile->GetObjectField(TEXT("settings"))->GetStringField(TEXT("base_url")) == Endpoint &&
                Profile->GetStringField(TEXT("api_key_env")).IsEmpty();
    }
    if (!Found) { AddError(TEXT("No matching offline fixture profile")); return false; }
    const auto Permissions = CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}")));
    const bool WasDirty = World->GetOutermost()->IsDirty();
    auto* Actor = World->SpawnActor<AActor>();
    if (!Actor || !Permissions) { AddError(TEXT("Cannot prepare the chat actor fixture")); return false; }
    Actor->SetActorLabel(TEXT("CYUE_CHAT_ORIGINAL"));
    AddCommand(new FCyChatToolWait(this, Runtime, World, Actor, WasDirty, Permissions->GetBoolField(TEXT("writes"))));
    return true;
}
