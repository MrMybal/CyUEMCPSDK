#include "CyUEEditorSupports.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEBridge.h"
#include "Async/Async.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/EngineVersion.h"
#if CYUE_WITH_ENGINE_PYTHON
#include "IPythonScriptPlugin.h"
#endif

namespace CyUEEditorSupports {
namespace {
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.Supports"));
struct FSupport { const TCHAR* Id; const TCHAR* Name; int32 Minimum; const TCHAR* Plugin; const TCHAR* Module; bool Implemented; bool Compiled; const TCHAR* Scope; };
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 6
const TCHAR* CascadePlugin = TEXT("Cascade");
#else
const TCHAR* CascadePlugin = TEXT("");
#endif
const FSupport Supports[] = {
    {TEXT("assets"),TEXT("Assets"),427,TEXT(""),TEXT("AssetRegistry"),true,true,TEXT("Generic asset search, metadata and bounded property inspection")},
    {TEXT("blueprint"),TEXT("Blueprint K2"),427,TEXT(""),TEXT("BlueprintGraph"),true,true,TEXT("Blueprint inspection and standard K2 graph editing")},
    {TEXT("levels"),TEXT("Levels"),427,TEXT(""),TEXT("UnrealEd"),true,true,TEXT("Current editor world, classic sublevels, explicit map lifecycle/save")},
    {TEXT("actors"),TEXT("Actors/components"),427,TEXT(""),TEXT("UnrealEd"),true,true,TEXT("Loaded editor actors, transforms, hierarchy and supported properties")},
    {TEXT("python"),TEXT("Unreal embedded Python"),427,TEXT("PythonScriptPlugin"),TEXT(""),true,CYUE_WITH_ENGINE_PYTHON != 0,TEXT("Trusted engine Python; no external interpreter")},
    {TEXT("niagara"),TEXT("Niagara"),427,TEXT("Niagara"),TEXT(""),true,CYUE_WITH_NIAGARA != 0,TEXT("System/instance parameters, script modules/inputs, native compilation")},
    {TEXT("pcg"),TEXT("PCG"),502,TEXT("PCG"),TEXT(""),true,CYUE_WITH_PCG != 0,TEXT("PCG nodes, pin links and Density Filter settings")},
    {TEXT("anim_graph"),TEXT("AnimGraph"),427,TEXT(""),TEXT("AnimGraph"),true,CYUE_WITH_ANIM_GRAPH != 0,TEXT("Pose graph nodes, native pin links, Sequence Players and compile diagnostics")},
    {TEXT("metasound"),TEXT("MetaSound"),500,TEXT("Metasound"),TEXT(""),true,CYUE_WITH_METASOUND != 0,TEXT("Root MetaSound graph, DSP processing nodes, pin links and scalar defaults")},
    {TEXT("cascade"),TEXT("Cascade"),427,CascadePlugin,TEXT("Cascade"),true,CYUE_WITH_CASCADE != 0,TEXT("Cascade emitter LODs, timing, enabled flags and Lifetime modules")},
    {TEXT("sound_cue"),TEXT("SoundCue"),427,TEXT(""),TEXT("AudioEditor"),true,CYUE_WITH_SOUND_CUE != 0,TEXT("Sound Cue graph structure, wave players and mix")},
    {TEXT("material"),TEXT("Material"),427,TEXT(""),TEXT("MaterialEditor"),true,CYUE_WITH_MATERIAL_EDITOR != 0,TEXT("Top-level Material graph inspection, basic edits and native recompile")},
    {TEXT("material_instance"),TEXT("MaterialInstance"),427,TEXT(""),TEXT("MaterialEditor"),true,CYUE_WITH_MATERIAL_EDITOR != 0,TEXT("Inspect inherited parameters and edit global scalar, vector and texture overrides")},
    {TEXT("animation"),TEXT("Animation"),427,TEXT(""),TEXT("Persona"),true,true,TEXT("Animation timeline notify and rate tools")},
    {TEXT("control_rig"),TEXT("ControlRig"),427,TEXT("ControlRig"),TEXT(""),true,CYUE_WITH_CONTROL_RIG != 0,TEXT("RigVM graph, unit nodes, links, pin defaults and compile request")},
    {TEXT("motion_design"),TEXT("MotionDesign"),504,TEXT("Avalanche"),TEXT(""),true,CYUE_WITH_MOTION_DESIGN != 0,TEXT("Loaded Motion Design scenes, sequence creation and transform tracks and keys")}
};
TMap<FString,bool> Preferences;
FString ConfigPath() { return FPaths::ProjectSavedDir() / TEXT("CyUEMCPSDK/Supports.json"); }
int32 Version() { return ENGINE_MAJOR_VERSION * 100 + ENGINE_MINOR_VERSION; }
const FSupport* Find(const FString& Id) { for (const auto& S : Supports) if (Id == S.Id) return &S; return nullptr; }
TSharedPtr<IPlugin> Plugin(const FSupport& S) {
    auto P = *S.Plugin ? IPluginManager::Get().FindPlugin(S.Plugin) : TSharedPtr<IPlugin>();
    if (!P && FString(S.Id) == TEXT("motion_design")) P = IPluginManager::Get().FindPlugin(TEXT("MotionDesign")); return P;
}
bool Requested(const FSupport& S) { const bool* P = Preferences.Find(S.Id); return P ? *P : S.Implemented; }
FString Reason(const FSupport& S) {
    if (Version() < S.Minimum || !((ENGINE_MAJOR_VERSION == 4 && ENGINE_MINOR_VERSION == 27) || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION <= 8))) return TEXT("EngineVersionUnsupported: this support is outside its stock UE version range.");
    if (*S.Plugin) { auto P = Plugin(S); if (!P) return TEXT("PluginMissing: required engine plugin is not installed."); if (!P->IsEnabled()) return TEXT("PluginDisabled: enable the engine plugin and rebuild/restart."); }
    else if (*S.Module && !FModuleManager::Get().ModuleExists(S.Module)) return TEXT("EngineModuleMissing: the required editor module is unavailable in this engine build.");
    if (!S.Implemented) return TEXT("AdapterNotImplemented: compatibility is detected; dedicated tools have not been implemented.");
    if (!S.Compiled) return TEXT("AdapterNotCompiled: rebuild this integration with its engine plugin enabled.");
    if (!Requested(S)) return TEXT("SupportDisabled: disabled in this integration's preferences.");
#if CYUE_WITH_ENGINE_PYTHON
    if (FString(S.Id) == TEXT("python")) { auto* P = IPythonScriptPlugin::Get(); if (!P || !P->IsPythonAvailable()) return TEXT("PythonInterpreterUnavailable: Unreal's embedded interpreter is disabled/unavailable."); }
#endif
    return FString();
}
FString Policy(const FString& Support, const FString& Operation) {
    if (Operation == TEXT("ue_python_status") || Operation == TEXT("ue_niagara_status") || Operation == TEXT("ue_get_context")) return FString();
    auto* S = Find(Support); return S ? Reason(*S) : TEXT("SupportUnknown");
}
FObject State(const FSupport& S) {
    auto O = MakeShared<FJsonObject>(); auto P = Plugin(S); const FString R = Reason(S);
    O->SetStringField(TEXT("id"), S.Id); O->SetStringField(TEXT("name"), S.Name); O->SetStringField(TEXT("scope"), S.Scope);
    O->SetBoolField(TEXT("implemented"), S.Implemented); O->SetBoolField(TEXT("adapterCompiled"), S.Compiled); O->SetBoolField(TEXT("requestedEnabled"), Requested(S));
    O->SetBoolField(TEXT("versionEligible"), Version() >= S.Minimum && Version() <= 508 && (ENGINE_MAJOR_VERSION == 5 || Version() == 427));
    O->SetStringField(TEXT("minimumEngine"), FString::Printf(TEXT("%d.%d"), S.Minimum / 100, S.Minimum % 100)); O->SetStringField(TEXT("maximumEngine"), TEXT("5.8"));
    O->SetStringField(TEXT("plugin"), P ? P->GetName() : S.Plugin); O->SetBoolField(TEXT("pluginRequired"), *S.Plugin != 0); O->SetBoolField(TEXT("pluginInstalled"), P.IsValid()); O->SetBoolField(TEXT("pluginEnabled"), P && P->IsEnabled());
    O->SetStringField(TEXT("engineModule"), S.Module); O->SetBoolField(TEXT("engineModulePresent"), !*S.Module || FModuleManager::Get().ModuleExists(S.Module));
    O->SetBoolField(TEXT("available"), R.IsEmpty()); O->SetStringField(TEXT("reason"), R); return O;
}
FCyUEResult List(const FCyUEContext&, const FObject&) { auto O = MakeShared<FJsonObject>(); FValues A; for (const auto& S : Supports) Push(A, State(S)); O->SetArrayField(TEXT("supports"), A); O->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString()); O->SetStringField(TEXT("sourceCompatibility"), TEXT("One Editor module source for UE 4.27 and 5.0 through 5.8, with version/plugin guards")); O->SetStringField(TEXT("binaryCompatibility"), TEXT("Rebuild for each Unreal version/platform; DLLs are not interchangeable")); return FCyUEResult::Ok(O); }
FCyUEResult Configure(const FCyUEContext&, const FObject& P) {
    const FString Id = S(P, TEXT("support")); const auto* Feature = Find(Id); if (!Feature) return Fail(TEXT("Unknown support id; use ue_supports_list."));
    auto Updated = Preferences; Updated.Add(Id, B(P, TEXT("enabled"))); auto JSON = MakeShared<FJsonObject>(); for (const auto& Entry : Updated) JSON->SetBoolField(Entry.Key, Entry.Value);
    const FString Path = ConfigPath(); if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true) || !FFileHelper::SaveStringToFile(CyUEJson::Stringify(JSON), *Path)) return FCyUEResult::Error(TEXT("SupportConfigSaveFailed"), TEXT("Could not persist this integration's support preferences.")); Preferences = MoveTemp(Updated);
    // Do not mutate registry handlers while one is executing. Stable entries have
    // immediate call-time policies; update the SDK's visible catalogue after return.
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime(); TWeakPtr<FCyNativeRuntime,ESPMode::ThreadSafe> Weak = Runtime;
    AsyncTask(ENamedThreads::GameThread, [Weak] { if (auto R = Weak.Pin()) if (!R->bStopping.Load()) R->RefreshOperations(); });
    auto O = State(*Feature); O->SetBoolField(TEXT("saved"), true); O->SetBoolField(TEXT("newConversationRequired"), true); return FCyUEResult::Ok(O);
}
}
bool IsAvailable(const TCHAR* Id) { const auto* S = Find(Id); return S && Reason(*S).IsEmpty(); }
void Register() {
    using namespace CyUEEditorToolSupport; Preferences.Empty(); FString Text; if (FFileHelper::LoadFileToString(Text, *ConfigPath())) if (auto JSON = CyUEJson::Parse(Text)) for (const auto& Entry : JSON->Values) { bool Enabled; if (Entry.Value->TryGetBool(Enabled)) Preferences.Add(FString(*Entry.Key), Enabled); }
    auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.AssetTools"), [](const FString& Op) { return Policy(Op.StartsWith(TEXT("ue_blueprint_")) ? TEXT("blueprint") : TEXT("assets"), Op); });
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.LevelTools"), [](const FString& Op) { return Policy(Op.StartsWith(TEXT("ue_level")) ? TEXT("levels") : TEXT("actors"), Op); });
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.NiagaraTools"), [](const FString& Op) { return Policy(TEXT("niagara"), Op); });
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.MaterialTools"), [](const FString& Op)
    {
        return Policy(Op.StartsWith(TEXT("ue_material_instance_")) ? TEXT("material_instance") : TEXT("material"), Op);
    });
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.SpecializedTools"), [](const FString& Op)
    {
        const TCHAR* Domains[] = {TEXT("pcg"), TEXT("anim_graph"), TEXT("metasound"), TEXT("cascade"),
            TEXT("sound_cue"), TEXT("animation"), TEXT("control_rig"), TEXT("motion_design")};
        for (const auto* Domain : Domains)
            if (Op.StartsWith(FString(TEXT("ue_")) + Domain + TEXT("_")))
                return Policy(Domain, Op);
        return FString(TEXT("SupportUnknown"));
    });
    Registry.SetOwnerAvailability(TEXT("CyUEMCPBridge.Python"), [](const FString& Op) { return Policy(TEXT("python"), Op); });
    Registry.SetOwnerAvailability(TEXT("CyUEMCP"), [](const FString& Op) { return Policy(TEXT("actors"), Op); });
    Add(Owner, TEXT("ue_supports_list"), TEXT("Report this integration's per-domain implementation, UE version range, compiled adapter, engine plugin/module state and enable preference. Unimplemented domains are explicitly unavailable. Does not enable engine plugins or install anything."), TEXT(""), TEXT(""), false, false, false, List);
    Add(Owner, TEXT("ue_support_set_enabled"), TEXT("Persist a support's enable preference for this integration only. Disabled/unavailable dedicated tools are hidden from the MCP catalog and refused at invocation, including old conversations. Does not grant editor write permission, install/enable engine plugins, implement missing adapters or rebuild binaries. New provider conversations are needed to refresh advertised tools. Trusted engine Python/native APIs remain ordinary engine access, not sandboxed by these feature flags."), TEXT("\"support\":{\"type\":\"string\",\"maxLength\":64},\"enabled\":{\"type\":\"boolean\"}"), TEXT("\"support\",\"enabled\""), true, false, true, Configure, TEXT("Persists per-integration support preferences under Saved. Does not save project assets or support Undo."));
}
void Unregister() {
    if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) { auto& R = FCyUEMCPCoreModule::Get().Registry; R.UnregisterOwner(Owner); for (auto Name : {TEXT("CyUEMCPBridge.AssetTools"),TEXT("CyUEMCPBridge.LevelTools"),TEXT("CyUEMCPBridge.NiagaraTools"),TEXT("CyUEMCPBridge.MaterialTools"),TEXT("CyUEMCPBridge.SpecializedTools"),TEXT("CyUEMCPBridge.Python"),TEXT("CyUEMCP")}) R.SetOwnerAvailability(Name, {}); }
    Preferences.Empty();
}
}
