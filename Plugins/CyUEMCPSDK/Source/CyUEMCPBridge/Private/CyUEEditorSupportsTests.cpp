#include "CyUEBridge.h"
#include "CyUEEditorSupports.h"
#include "CyUEEditorToolSupport.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCySupportPolicy, "CyUEMCP.Supports.Registry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCySupportPolicy::RunTest(const FString&) {
    FCyUERegistry Registry; int32 Effects = 0; bool Enabled = false; auto D = MakeShared<FJsonObject>(); D->SetStringField(TEXT("id"), TEXT("fixture_write")); D->SetObjectField(TEXT("inputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\"}"))); D->SetObjectField(TEXT("outputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\"}"))); FString Error;
    Registry.Register(TEXT("fixture"), D, true, [&](const FCyUEContext&, const TSharedRef<FJsonObject>&) { ++Effects; return FCyUEResult::Ok(MakeShared<FJsonObject>()); }, Error);
    Registry.SetOwnerAvailability(TEXT("fixture"), [&](const FString&) { return Enabled ? FString() : FString(TEXT("Plugin/version/support unavailable")); });
    TestEqual(TEXT("Unavailable adapter hidden from catalogue"), Registry.Describe().Num(), 0); TestEqual(TEXT("Stale calls are refused before effects"), Registry.Execute(TEXT("fixture_write"), {}, MakeShared<FJsonObject>(), true).Code, FString(TEXT("SupportUnavailable"))); TestEqual(TEXT("Blocked callback did not execute"), Effects, 0);
    Enabled = true; TestEqual(TEXT("Enabled adapter advertised"), Registry.Describe().Num(), 1); TestEqual(TEXT("Activation does not grant write permission"), Registry.Execute(TEXT("fixture_write"), {}, MakeShared<FJsonObject>(), false).Code, FString(TEXT("AccessDenied"))); TestTrue(TEXT("Authorized enabled operation executes"), Registry.Execute(TEXT("fixture_write"), {}, MakeShared<FJsonObject>(), true).Value.IsValid()); TestEqual(TEXT("Exactly one effect"), Effects, 1); Registry.UnregisterOwner(TEXT("fixture")); TestEqual(TEXT("Owner shutdown removes operation"), Registry.Describe().Num(), 0); return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCySupportsNative, "CyUEMCP.Supports.Activation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCySupportsNative::RunTest(const FString&) {
    using namespace CyUEEditorToolSupport; if (!FCyUEBridgeModule::Get().Start()) return false; auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    const FString Path = FPaths::ProjectSavedDir() / TEXT("CyUEMCPSDK/Supports.json"); const bool Existed = IFileManager::Get().FileExists(*Path); FString Previous; if (Existed) FFileHelper::LoadFileToString(Previous, *Path);
    auto List = [&] { return Registry.Execute(TEXT("ue_supports_list"), {}, MakeShared<FJsonObject>(), false); };
    auto Configure = [&](const TCHAR* Id, bool Enabled) { auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("support"), Id); P->SetBoolField(TEXT("enabled"), Enabled); return Registry.Execute(TEXT("ue_support_set_enabled"), {}, P, true); };
    auto Initial = List(); if (!Initial.Value) return false; TestTrue(TEXT("Actual support inventory recorded"), FFileHelper::SaveStringToFile(CyUEJson::Stringify(Initial.Value.ToSharedRef()), *(FPaths::ProjectSavedDir() / TEXT("CyEditorSupports.json")))); bool BeforeActors = true, BeforePcg = false; int32 FutureCount = 0;
    for (const auto& Item : Initial.Value->GetArrayField(TEXT("supports"))) { auto O = Item->AsObject(); if (O->GetStringField(TEXT("id")) == TEXT("actors")) BeforeActors = O->GetBoolField(TEXT("requestedEnabled")); if (O->GetStringField(TEXT("id")) == TEXT("pcg")) BeforePcg = O->GetBoolField(TEXT("requestedEnabled")); if (!O->GetBoolField(TEXT("implemented"))) { ++FutureCount; TestFalse(TEXT("Unimplemented adapters never claim availability"), O->GetBoolField(TEXT("available"))); } }
    struct FRestore { FCyUERegistry* R; FString Path, Previous; bool Existed, Actors, Pcg; ~FRestore() { for (auto Pair : {TPair<FString,bool>(TEXT("actors"), Actors), TPair<FString,bool>(TEXT("pcg"), Pcg)}) { auto P = MakeShared<FJsonObject>(); P->SetStringField(TEXT("support"), Pair.Key); P->SetBoolField(TEXT("enabled"), Pair.Value); R->Execute(TEXT("ue_support_set_enabled"), {}, P, true); } if (Existed) FFileHelper::SaveStringToFile(Previous, *Path); else IFileManager::Get().Delete(*Path, false, true); } } Restore{&Registry, Path, Previous, Existed, BeforeActors, BeforePcg};
    TestEqual(TEXT("All requested domains have native adapters"), FutureCount, 0); auto Disabled = Configure(TEXT("actors"), false); TestTrue(TEXT("Support preference persisted"), Disabled.Value && Disabled.Value->GetBoolField(TEXT("saved")));
    TSet<FString> Catalog;
    for (const auto& Item : Registry.Describe())
        Catalog.Add(Item->AsObject()->GetStringField(TEXT("id")));
    for (const TCHAR* Domain : {TEXT("pcg"), TEXT("anim_graph"), TEXT("metasound"), TEXT("cascade"),
        TEXT("sound_cue"), TEXT("animation"), TEXT("control_rig"), TEXT("motion_design")})
    {
        TestEqual(FString::Printf(TEXT("Inspection follows support availability for %s"), Domain),
            Catalog.Contains(FString(TEXT("ue_")) + Domain + TEXT("_inspect")), CyUEEditorSupports::IsAvailable(Domain));
    }
    auto Blocked = Registry.Execute(TEXT("ue_actors_list"), {}, MakeShared<FJsonObject>(), false); TestEqual(TEXT("Disabled real actor tools reject stale direct calls"), Blocked.Code, FString(TEXT("SupportUnavailable")));
    bool Advertised = false; for (const auto& Item : Registry.Describe()) if (Item->AsObject()->GetStringField(TEXT("id")) == TEXT("ue_actors_list")) Advertised = true; TestFalse(TEXT("Disabled real actor tool removed from catalogue"), Advertised);
    FString Saved; FFileHelper::LoadFileToString(Saved, *Path); auto Stored = CyUEJson::Parse(Saved); TestTrue(TEXT("Actual preferences file records disabled state"), Stored && !Stored->GetBoolField(TEXT("actors")));
    auto Reenabled = Configure(TEXT("actors"), true); TestTrue(TEXT("Actor adapter reenabled"), Reenabled.Value && Reenabled.Value->GetBoolField(TEXT("available"))); TestTrue(TEXT("Reenabled native actor inspection executes"), Registry.Execute(TEXT("ue_actors_list"), {}, MakeShared<FJsonObject>(), false).Value.IsValid());
    auto PCG = Configure(TEXT("pcg"), true);
    TestTrue(TEXT("PCG is advertised only when its engine, plugin and adapter are ready"), PCG.Value && PCG.Value->GetBoolField(TEXT("implemented"))
        && PCG.Value->GetBoolField(TEXT("available")) == (PCG.Value->GetBoolField(TEXT("versionEligible"))
           && PCG.Value->GetBoolField(TEXT("pluginEnabled")) && PCG.Value->GetBoolField(TEXT("adapterCompiled"))));
    TestTrue(TEXT("A single source does not promise one binary"), Initial.Value->GetStringField(TEXT("binaryCompatibility")).Contains(TEXT("not interchangeable"))); return !HasAnyErrors();
}
#endif
