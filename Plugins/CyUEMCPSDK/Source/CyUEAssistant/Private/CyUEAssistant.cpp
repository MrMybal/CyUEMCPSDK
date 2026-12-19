#include "CyUEAssistant.h"
#include "CyUEBridge.h"
#include "CyUECompatibility.h"
#include "Async/Async.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "Input/DragAndDrop.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Interfaces/IPluginManager.h"
#include "LevelEditorViewport.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Layout/WidgetPath.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "BlueprintEditorModule.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Interfaces/IMainFrameModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LevelEditor.h"
#include "Serialization/JsonSerializer.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Toolkits/IToolkitHost.h"
#endif
#if ENGINE_MAJOR_VERSION >= 5
using FCyUIVector = FVector2f;
#else
using FCyUIVector = FVector2D;
#endif
namespace {
TArray<TWeakPtr<SWindow>> AssistantWindows;
TWeakPtr<SWindow> LastEditorWindow;
bool SaveEditorPng(const FIntVector& Size, const TArray<FColor>& Pixels, const FString& Path) {
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 1
    TArray64<uint8> PNG;
    FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), PNG);
#else
    TArray<uint8> PNG;
    FImageUtils::CompressImageArray(Size.X, Size.Y, Pixels, PNG);
#endif
    return PNG.Num() > 0 && FFileHelper::SaveArrayToFile(PNG, *Path);
}
void ObserveEditorWindow(const TSharedPtr<SWindow>& Window) {
    if (!Window || Window->GetType() != EWindowType::Normal) return;
    if (Window->GetTag() == FName(TEXT("MCP.NativeAssistantWindow"))) return;
    AssistantWindows.RemoveAll([](const TWeakPtr<SWindow>& W) { return !W.IsValid(); });
    for (const auto& Weak : AssistantWindows) if (Weak.Pin() == Window) return;
    LastEditorWindow = Window;
}
struct FCyTexture {
    UTexture2D* Texture = nullptr;
    FSlateBrush Brush;
    ~FCyTexture() { if (Texture) Texture->RemoveFromRoot(); }
};
struct FCyDraw {
    TArray<CyNativeVertex> Vertices;
    uint64 Texture = 0;
    FSlateRect Clip;
};
class SCyNativeAssistant : public SLeafWidget
{
    TSharedPtr<FCyNativeRuntime, ESPMode::ThreadSafe> Runtime;
    void* View = nullptr;
    TMap<uint64, TSharedPtr<FCyTexture>> Textures;
    TSharedPtr<FSlateBrush> PluginIcon;
    TArray<FCyDraw> Draws;
    FCyAssistantContext Context;
    TFunction<FCyAssistantContext()> Resolver;
    FString LastContext;
    float Elapsed = 0;
    void Input(const TSharedRef<FJsonObject>& Value) { FTCHARToUTF8 JSON(*CyUEJson::Stringify(Value)); Runtime->Input(View, JSON.Get()); }
    void Position(const FGeometry& Geometry, const FPointerEvent& Event) {
        auto P = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()); auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("mouse")); O->SetNumberField(TEXT("x"), P.X); O->SetNumberField(TEXT("y"), P.Y); Input(O);
    }
    void Button(const FPointerEvent& Event, bool Down) {
        int Index = Event.GetEffectingButton() == EKeys::LeftMouseButton ? 0 : Event.GetEffectingButton() == EKeys::RightMouseButton ? 1 : 2;
        auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("button")); O->SetNumberField(TEXT("button"), Index); O->SetBoolField(TEXT("down"), Down); Input(O);
    }
    void Key(const FKeyEvent& Event, bool Down) {
        auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("key")); O->SetStringField(TEXT("key"), Event.GetKey().ToString()); O->SetBoolField(TEXT("down"), Down);
        O->SetBoolField(TEXT("ctrl"), Event.IsControlDown()); O->SetBoolField(TEXT("shift"), Event.IsShiftDown()); O->SetBoolField(TEXT("alt"), Event.IsAltDown()); O->SetBoolField(TEXT("super"), Event.IsCommandDown()); Input(O);
    }
    void CaptureEditor() {
        auto Window = LastEditorWindow.Pin();
        if (!Window) {
            auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("capture_error")); O->SetStringField(TEXT("message"), TEXT("Activate an Unreal editor window before taking a capture.")); Command(O); return;
        }
        TArray<FColor> Pixels; FIntVector Size;
        if (!FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Pixels, Size) || Size.X <= 0 || Size.Y <= 0) {
            auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("capture_error")); O->SetStringField(TEXT("message"), TEXT("Unreal could not capture the selected editor window.")); Command(O); return;
        }
        auto Stage = CyUEJson::Parse(Command(FString(TEXT("{\"action\":\"capture_directory\"}"))));
        FString Folder; if (!Stage || !Stage->TryGetStringField(TEXT("path"), Folder)) return;
        IFileManager::Get().MakeDirectory(*Folder, true);
        FString Path = Folder / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".png"));
        if (SaveEditorPng(Size, Pixels, Path)) {
            auto Info = MakeShared<FJsonObject>(); Info->SetStringField(TEXT("action"), TEXT("capture_info")); Info->SetStringField(TEXT("title"), Window->GetTitle().ToString());
            Info->SetStringField(TEXT("path"), Path); Info->SetNumberField(TEXT("width"), Size.X); Info->SetNumberField(TEXT("height"), Size.Y); Command(Info);
            auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("attach")); O->SetBoolField(TEXT("temporary"), true); O->SetArrayField(TEXT("files"), {MakeShared<FJsonValueString>(Path)}); Command(O);
        }
    }
    static void UpdateTexture(void* User, uint64_t Id, int W, int H, const unsigned char* RGBA) {
        auto& Self = *static_cast<SCyNativeAssistant*>(User);
        if (!RGBA || W <= 0 || H <= 0) { Self.Textures.Remove(Id); return; }
        if (W > 16384 || H > 16384) return;
        auto* Previous = Self.Textures.Find(Id);
        auto Item = Previous ? *Previous : MakeShared<FCyTexture>();
        const bool Create = !Item->Texture || Item->Texture->GetSizeX() != W || Item->Texture->GetSizeY() != H;
        if (Create) {
            if (Item->Texture) Item->Texture->RemoveFromRoot();
            Item->Texture = UTexture2D::CreateTransient(W, H, PF_R8G8B8A8); if (!Item->Texture) return;
            // Native RGBA frames contain display-encoded colors. Slate applies the output gamma.
            Item->Texture->AddToRoot(); Item->Texture->SRGB = true; Item->Texture->Filter = TF_Bilinear;
            Item->Brush.SetResourceObject(Item->Texture); Item->Brush.ImageSize = FVector2D(W, H);
        }
        if (!Create) {
            // Video frames update the existing GPU texture; no per-frame resource recreation.
            auto* Bytes = new uint8[SIZE_T(W) * H * 4]; FMemory::Memcpy(Bytes, RGBA, SIZE_T(W) * H * 4);
            auto* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, W, H);
            Item->Texture->UpdateTextureRegions(0, 1, Region, W * 4, 4, Bytes,
                [](uint8* Data, const FUpdateTextureRegion2D* Area) { delete[] Data; delete Area; });
            return;
        }
#if ENGINE_MAJOR_VERSION >= 5
        auto& Mip = Item->Texture->GetPlatformData()->Mips[0];
#else
        auto& Mip = Item->Texture->PlatformData->Mips[0];
#endif
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE); FMemory::Memcpy(Data, RGBA, SIZE_T(W) * H * 4); Mip.BulkData.Unlock(); Item->Texture->UpdateResource();
        Self.Textures.Add(Id, Item);
    }
    static void CacheDraw(void* User, const CyNativeDraw* Native) {
        auto& Self = *static_cast<SCyNativeAssistant*>(User);
        // UE4 uses 16-bit Slate indices. Split triangles without losing ImGui's VtxOffset.
        for (uint32 Start = 0; Start < Native->index_count; Start += 60000) {
            FCyDraw Item; Item.Texture = Native->texture; Item.Clip = FSlateRect(Native->clip_left, Native->clip_top, Native->clip_right, Native->clip_bottom);
            const uint32 End = FMath::Min(Start + 60000, Native->index_count);
            Item.Vertices.Reserve(End - Start);
            for (uint32 N = Start; N < End; ++N) if (Native->indices[N] < Native->vertex_count) Item.Vertices.Add(Native->vertices[Native->indices[N]]);
            Self.Draws.Add(MoveTemp(Item));
        }
    }
public:
    SLATE_BEGIN_ARGS(SCyNativeAssistant) {} SLATE_ARGUMENT(FCyAssistantContext, Context) SLATE_ARGUMENT(TFunction<FCyAssistantContext()>, Resolver) SLATE_END_ARGS()
    void Construct(const FArguments& Args) {
        Context = Args._Context; Resolver = Args._Resolver;
        if (!FCyUEBridgeModule::Get().Start()) return;
        Runtime = FCyUEBridgeModule::Get().GetRuntime();
        PluginIcon = FCyUEBridgeModule::Get().GetPluginIcon();
        auto Initial = MakeShared<FJsonObject>(); Initial->SetBoolField(TEXT("automatic"), Context.AutomaticConnection);
        Initial->SetBoolField(TEXT("plugin_icon"), PluginIcon.IsValid());
        FTCHARToUTF8 InitialJSON(*CyUEJson::Stringify(Initial));
        char* Error = nullptr; View = Runtime->CreateView(Runtime->Service, InitialJSON.Get(), &Error);
        if (Error) { UE_LOG(LogTemp, Error, TEXT("CyUI: %s"), UTF8_TO_TCHAR(Error)); Runtime->Free(Error); }
        SetCanTick(true);
    }
    ~SCyNativeAssistant() { if (View && Runtime) Runtime->DestroyView(View); }
    FString Command(const TSharedRef<FJsonObject>& O) { return View ? Runtime->CallView(View, CyUEJson::Stringify(O)) : TEXT("{}"); }
    FString Command(const FString& JSON) { return View ? Runtime->CallView(View, JSON) : TEXT("{}"); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(920, 680); }
    bool SupportsKeyboardFocus() const override { return true; }
    void Tick(const FGeometry& Geometry, const double, const float Delta) override {
        if (!View || Runtime->bStopping.Load()) return;
        ObserveEditorWindow(FSlateApplication::Get().GetActiveTopLevelWindow());
        const auto C = Resolver ? Resolver() : Context;
        auto Data = MakeShared<FJsonObject>(); Data->SetStringField(TEXT("id"), C.Id); Data->SetStringField(TEXT("label"), C.Label); Data->SetStringField(TEXT("plugin"), C.Plugin); Data->SetStringField(TEXT("asset"), C.Asset); Data->SetStringField(TEXT("file"), C.File);
        const FString Serialized = CyUEJson::Stringify(Data);
        if (LastContext != Serialized) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("context")); O->SetObjectField(TEXT("context"), Data); Command(O); LastContext = Serialized; }
        Draws.Reset(); const auto Size = Geometry.GetLocalSize(); Runtime->Frame(View, Size.X, Size.Y, Delta, UpdateTexture, CacheDraw, this);
        auto Events = CyUEJson::Parse(Command(FString(TEXT("{\"action\":\"events\"}")))); const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
        if (Events && Events->TryGetArrayField(TEXT("events"), Items)) for (auto Event : *Items) {
            auto O = Event->AsObject(); FString Action; if (!O || !O->TryGetStringField(TEXT("action"), Action)) continue;
            if (Action == TEXT("captureEditor")) CaptureEditor();
            if (Action == TEXT("openLink")) { FString URL; if (O->TryGetStringField(TEXT("url"), URL) && (URL.StartsWith(TEXT("https://")) || URL.StartsWith(TEXT("http://")))) FPlatformProcess::LaunchURL(*URL, nullptr, nullptr); }
        }
        // Host registry changes are reconciled without a second server or spawner.
        Elapsed += Delta; if (Elapsed > 1.f) { Runtime->RefreshOperations(); Elapsed = 0; }
    }
    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override {
        for (const auto& Draw : Draws) {
            const auto* Texture = Textures.Find(Draw.Texture);
            const FSlateBrush* Brush = Draw.Texture == CY_NATIVE_PLUGIN_ICON_TEXTURE ? PluginIcon.Get() : (Texture ? &(*Texture)->Brush : nullptr);
            if (!Brush) continue;
            auto Min = Geometry.LocalToAbsolute(FVector2D(Draw.Clip.Left, Draw.Clip.Top)); auto Max = Geometry.LocalToAbsolute(FVector2D(Draw.Clip.Right, Draw.Clip.Bottom));
            Out.PushClip(FSlateClippingZone(FSlateRect(Min.X, Min.Y, Max.X, Max.Y)));
            TArray<FSlateVertex> Verts; TArray<SlateIndex> Indices; Verts.Reserve(Draw.Vertices.Num()); Indices.Reserve(Draw.Vertices.Num());
            for (const auto& V : Draw.Vertices) {
                const FColor Color(V.rgba & 255, (V.rgba >> 8) & 255, (V.rgba >> 16) & 255, (V.rgba >> 24) & 255);
                Indices.Add(SlateIndex(Verts.Num())); Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(), FCyUIVector(V.x, V.y), FCyUIVector(V.u, V.v), Color));
            }
            FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Brush), Verts, Indices, nullptr, 0, 0); Out.PopClip();
        }
        return Layer + 1;
    }
    FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override { if (View) Position(G, E); return FReply::Handled(); }
    FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override { if (View) { Position(G, E); Button(E, true); } return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this)); }
    FReply OnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override { return OnMouseButtonDown(G, E); }
    FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override { if (View) { Position(G, E); Button(E, false); } return FReply::Handled().ReleaseMouseCapture(); }
    FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& E) override { if (View) { Position(G, E); auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("wheel")); O->SetNumberField(TEXT("y"), E.GetWheelDelta()); Input(O); } return FReply::Handled(); }
    FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override { if (View) Key(E, true); return FReply::Handled(); }
    FReply OnKeyUp(const FGeometry&, const FKeyEvent& E) override { if (View) Key(E, false); return FReply::Handled(); }
    FReply OnKeyChar(const FGeometry&, const FCharacterEvent& E) override { if (View && E.GetCharacter() >= 32) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("text")); O->SetStringField(TEXT("text"), FString::Chr(E.GetCharacter())); Input(O); } return FReply::Handled(); }
    void OnFocusLost(const FFocusEvent&) override { if (View) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("focus")); O->SetBoolField(TEXT("focused"), false); Input(O); } }
    FReply OnFocusReceived(const FGeometry&, const FFocusEvent&) override { if (View) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("focus")); O->SetBoolField(TEXT("focused"), true); Input(O); } return FReply::Handled(); }
    FReply OnDragOver(const FGeometry&, const FDragDropEvent& E) override { return E.GetOperationAs<FAssetDragDropOp>() || E.GetOperationAs<FExternalDragOperation>() ? FReply::Handled() : FReply::Unhandled(); }
    FReply OnDrop(const FGeometry&, const FDragDropEvent& E) override {
        if (auto Assets = E.GetOperationAs<FAssetDragDropOp>()) {
            for (const auto& Asset : Assets->GetAssets()) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("asset")); auto Ref = MakeShared<FJsonObject>(); Ref->SetStringField(TEXT("path"), Asset.ToSoftObjectPath().ToString()); Ref->SetStringField(TEXT("name"), Asset.AssetName.ToString());
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 1
                Ref->SetStringField(TEXT("class"), Asset.AssetClassPath.ToString());
#else
                Ref->SetStringField(TEXT("class"), Asset.AssetClass.ToString());
#endif
                O->SetObjectField(TEXT("reference"), Ref); Command(O); }
            return FReply::Handled();
        }
        if (auto Files = E.GetOperationAs<FExternalDragOperation>()) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("action"), TEXT("attach")); TArray<TSharedPtr<FJsonValue>> Paths; for (const auto& F : Files->GetFiles()) Paths.Add(MakeShared<FJsonValueString>(F)); O->SetArrayField(TEXT("files"), Paths); Command(O); return FReply::Handled(); }
        return FReply::Unhandled();
    }
#if WITH_DEV_AUTOMATION_TESTS
    int32 GeometryCount() const { return Draws.Num(); }
    bool HoverCapture() {
        FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::Mouse);
        auto Bounds = CyUEJson::Parse(Command(FString(TEXT("{\"action\":\"capture_control\"}"))));
        if (!Bounds || !Bounds->HasField(TEXT("x"))) return false;
        const FVector2D Point(Bounds->GetNumberField(TEXT("x")) + Bounds->GetNumberField(TEXT("width")) / 2,
                             Bounds->GetNumberField(TEXT("y")) + Bounds->GetNumberField(TEXT("height")) / 2);
        FSlateApplication::Get().SetCursorPos(GetCachedGeometry().LocalToAbsolute(Point));
        auto Move = MakeShared<FJsonObject>(); Move->SetStringField(TEXT("type"), TEXT("mouse"));
        Move->SetNumberField(TEXT("x"), Bounds->GetNumberField(TEXT("x")) + Bounds->GetNumberField(TEXT("width")) / 2);
        Move->SetNumberField(TEXT("y"), Bounds->GetNumberField(TEXT("y")) + Bounds->GetNumberField(TEXT("height")) / 2); Input(Move); return true;
    }
    bool ClickCapture(bool Down) {
        if (Down && !HoverCapture()) return false;
        auto Click = MakeShared<FJsonObject>(); Click->SetStringField(TEXT("type"), TEXT("button"));
        Click->SetNumberField(TEXT("button"), 0); Click->SetBoolField(TEXT("down"), Down); Input(Click); return true;
    }
    void Enter(bool Down = true) { auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), TEXT("key")); O->SetStringField(TEXT("key"), TEXT("Enter")); O->SetBoolField(TEXT("down"), Down); Input(O); }
#endif
};
}
class FCyUEAssistantModule : public ICyUEAssistantModule
{
    TArray<TWeakPtr<SWindow>> Windows;
    FDelegateHandle FocusHandle;
public:
    void StartupModule() override {
        if (!IsRunningCommandlet() && FSlateApplication::IsInitialized()) {
            ObserveEditorWindow(FSlateApplication::Get().GetActiveTopLevelWindow());
            FocusHandle = FSlateApplication::Get().OnFocusChanging().AddLambda([](const FFocusEvent&, const FWeakWidgetPath&, const TSharedPtr<SWidget>&, const FWidgetPath& NewPath, const TSharedPtr<SWidget>&) {
                if (NewPath.IsValid()) ObserveEditorWindow(NewPath.GetWindow());
            });
        }
    }
    TSharedRef<SWidget> CreateAssistant(const FCyAssistantContext& C, TFunction<FCyAssistantContext()> Resolver = {}) override { return SNew(SCyNativeAssistant).Context(C).Resolver(Resolver); }
    void OpenAssistant(const FCyAssistantContext& C, TFunction<FCyAssistantContext()> Resolver = {}) override {
        ObserveEditorWindow(FSlateApplication::Get().GetActiveTopLevelWindow());
        auto Window = SNew(SWindow).Title(FText::FromString(C.Label.IsEmpty() ? TEXT("Assistant") : C.Label)).ClientSize(FVector2D(920, 680))[CreateAssistant(C, Resolver)];
        Window->SetTag(FName(TEXT("MCP.NativeAssistantWindow")));
        Windows.Add(Window); AssistantWindows.Add(Window); FSlateApplication::Get().AddWindow(Window);
    }
    void ShutdownModule() override { if (FSlateApplication::IsInitialized()) FSlateApplication::Get().OnFocusChanging().Remove(FocusHandle); for (auto Weak : Windows) if (auto W = Weak.Pin()) W->RequestDestroyWindow(); Windows.Reset(); AssistantWindows.Reset(); LastEditorWindow.Reset(); }
};
IMPLEMENT_MODULE(FCyUEAssistantModule, CyUEAssistant)
#if WITH_DEV_AUTOMATION_TESTS
namespace {
TSharedPtr<SCyNativeAssistant> TestA, TestB;
TSharedPtr<SWindow> WindowA, WindowB;
class FCyUIWait : public IAutomationLatentCommand {
    FAutomationTestBase* Test; double Start; bool Live; bool Sent = false;
public:
    FCyUIWait(FAutomationTestBase* In, bool InLive) : Test(In), Start(FPlatformTime::Seconds()), Live(InLive) {}
    bool Update() override {
        auto StateA = CyUEJson::Parse(TestA->Command(FString(TEXT("{\"action\":\"state\"}"))));
        if (!Sent && TestA->GeometryCount() > 0 && TestB->GeometryCount() > 0) {
            Test->TestTrue(TEXT("Real CyUI geometry in both Slate views"), true);
            TestA->Command(FString(TEXT("{\"action\":\"draft\",\"text\":\"Reply exactly CYUE_CPP_NATIVE_CHAT_OK and nothing else.\"}")));
            TestB->Command(FString(TEXT("{\"action\":\"draft\",\"text\":\"independent draft B\"}")));
            if (Live) { TestA->Enter(); TestA->Enter(false); } Sent = true;
        }
        bool Done = Sent && !Live;
        if (Live && StateA && StateA->HasField(TEXT("messages"))) {
            const auto& Messages = StateA->GetArrayField(TEXT("messages"));
            if (Messages.Num() >= 2) { auto M = Messages.Last()->AsObject(); FString Text; bool Busy = true; StateA->TryGetBoolField(TEXT("busy"), Busy); if (!Busy && M && M->TryGetStringField(TEXT("text"), Text) && Text.Contains(TEXT("CYUE_CPP_NATIVE_CHAT_OK"))) Done = true; }
        }
        if (!Done && FPlatformTime::Seconds() - Start < (Live ? 120 : 30)) return false;
        Test->TestTrue(TEXT("Native CyUI test completed"), Done);
        TArray<FColor> Pixels; FIntVector Size;
        if (FSlateApplication::Get().TakeScreenshot(WindowA.ToSharedRef(), Pixels, Size)) {
            const FString Path = FPaths::ProjectSavedDir() / (Live ? TEXT("CyUI-Live.png") : TEXT("CyUI-Native.png")); SaveEditorPng(Size, Pixels, Path);
        }
        auto B = CyUEJson::Parse(TestB->Command(FString(TEXT("{\"action\":\"state\"}"))));
        FString Draft; if (B) B->TryGetStringField(TEXT("draft"), Draft); Test->TestEqual(TEXT("Independent draft"), Draft, FString(TEXT("independent draft B")));
        WindowA->RequestDestroyWindow(); TestA.Reset(); WindowA.Reset();
        Test->TestTrue(TEXT("Other context remains alive"), TestB.IsValid());
        WindowB->RequestDestroyWindow(); TestB.Reset(); WindowB.Reset(); return true;
    }
};
void BeginNativeTest(FAutomationTestBase* Test, bool Live) {
    FCyAssistantContext A; A.Id = TEXT("test:A"); A.Label = TEXT("CyUI native assistant A");
    FCyAssistantContext B; B.Id = TEXT("test:B"); B.Label = TEXT("CyUI native assistant B");
    A.AutomaticConnection = B.AutomaticConnection = Live;
    TestA = SNew(SCyNativeAssistant).Context(A); TestB = SNew(SCyNativeAssistant).Context(B);
    WindowA = SNew(SWindow).Title(FText::FromString(A.Label)).ClientSize(FVector2D(920, 680))[TestA.ToSharedRef()];
    WindowB = SNew(SWindow).Title(FText::FromString(B.Label)).ClientSize(FVector2D(920, 680))[TestB.ToSharedRef()];
    WindowA->SetTag(FName(TEXT("MCP.NativeAssistantWindow"))); WindowB->SetTag(FName(TEXT("MCP.NativeAssistantWindow")));
    AssistantWindows.Add(WindowA); AssistantWindows.Add(WindowB);
    FSlateApplication::Get().AddWindow(WindowA.ToSharedRef()); FSlateApplication::Get().AddWindow(WindowB.ToSharedRef());
    Test->AddCommand(new FCyUIWait(Test, Live));
}
#include "CyUEAssistantWorkspaceTests.inl"
#endif
