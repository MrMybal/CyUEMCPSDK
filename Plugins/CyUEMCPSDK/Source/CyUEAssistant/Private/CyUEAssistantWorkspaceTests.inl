// Included inside the automation namespace in CyUEAssistant.cpp.
void WorkspaceScreenshot(FAutomationTestBase* Test, const TSharedPtr<SWindow>& Window, const TCHAR* Name) {
    TArray<FColor> Pixels; FIntVector Size;
    const bool Captured = FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Pixels, Size);
    Test->TestTrue(TEXT("SDK workspace screenshot captured"), Captured);
    if (Captured) { TArray<uint8> PNG; FImageUtils::CompressImageArray(Size.X, Size.Y, Pixels, PNG); Test->TestTrue(TEXT("SDK screenshot saved"), FFileHelper::SaveArrayToFile(PNG, *(FPaths::ProjectSavedDir() / Name))); }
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
            if (!MainWindow) { Test->AddError(TEXT("Main editor window unavailable")); return Finish(); }
            auto Tabs = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor")).GetLevelEditorTabManager();
            if (Tabs) ViewportTab = Tabs->TryInvokeTab(FName(TEXT("LevelEditorViewport")));
            if (!ViewportTab) { Test->AddError(TEXT("Level Editor viewport tab unavailable")); return Finish(); }
            ViewportTab->ActivateInParent(ETabActivationCause::SetDirectly);
            if (auto ViewportWindow = FSlateApplication::Get().FindWidgetWindow(ViewportTab.ToSharedRef())) MainWindow = ViewportWindow;
            MainWindow->BringToFront(true); Next();
        } else if (Stage == 3 && Elapsed > .3) {
            Test->TestTrue(TEXT("Level Editor viewport is visible"), ViewportTab->IsForeground());
            Test->TestTrue(TEXT("Focus tracker remembers the Level Editor"), LastEditorWindow.Pin() == MainWindow);
            WindowB->BringToFront(true); const bool Hovered = TestB->HoverCapture(); CaptureInputStage = Hovered ? 1 : 0;
            Test->TestTrue(TEXT("Capture control beside SDK Settings can be clicked"), Hovered); Next();
        } else if (Stage == 4 && Elapsed > .3 && B->GetArrayField(TEXT("attachments")).Num() == 1) {
            if (!CheckCapture(TEXT("CyUI-Capture-LevelEditor.png"), MainWindow)) return false;
            TestB->Command(FString(TEXT("{\"action\":\"draft\",\"text\":\"Here is the captured editor\"}"))); Next();
        } else if (Stage == 5 && Elapsed > .2) {
            TestB->Enter(); TestB->Enter(false); Next();
        } else if (Stage == 6 && !B->GetBoolField(TEXT("busy")) && B->GetArrayField(TEXT("messages")).Num() == 4 && Elapsed > .4) {
            Test->TestTrue(TEXT("Capture sent through the real SDK composer to the local demo"), B->GetArrayField(TEXT("messages"))[2]->AsObject()->GetArrayField(TEXT("attachments")).Num() == 1);
            WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Capture-Attachment.png"));
            auto Attachment = B->GetArrayField(TEXT("messages"))[2]->AsObject()->GetArrayField(TEXT("attachments"))[0]->AsObject();
            PreviewAttachmentId = Attachment->GetNumberField(TEXT("id")); Next();
        } else if (Stage == 7 && Elapsed > .4) {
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
        } else if (Stage == 8 && Elapsed > .8) {
            Test->TestTrue(TEXT("Focus tracker follows the Blueprint editor"), LastEditorWindow.Pin() == BlueprintWindow);
            WindowB->BringToFront(true); const bool Hovered = TestB->HoverCapture(); CaptureInputStage = Hovered ? 1 : 0;
            Test->TestTrue(TEXT("Blueprint captured using the actual status-row control"), Hovered); Next();
        } else if (Stage == 9 && Elapsed > .4 && B->GetArrayField(TEXT("attachments")).Num() == 1) {
            if (!CheckCapture(TEXT("CyUI-Capture-Blueprint.png"), BlueprintWindow)) return false;
            WorkspaceScreenshot(Test, WindowB, TEXT("CyUI-SDK-Blueprint-Draft.png"));
            auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("preview_attachment"));
            O->SetNumberField(TEXT("id"), PreviewAttachmentId); TestB->Command(O); Next();
        } else if (Stage == 10 && Elapsed > .4 && B->GetNumberField(TEXT("image_textures")) > 0) {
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
