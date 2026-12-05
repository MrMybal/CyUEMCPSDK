#include "CyUEBridge.h"
#include "CyUEEditorSupports.h"
#include "CyUESpecializedTools.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimSequenceFactory.h"
#include "Factories/Factory.h"
#include "Kismet2/KismetEditorUtilities.h"
#if CYUE_WITH_ANIM_GRAPH
#include "AnimationGraphSchema.h"
#include "EdGraph/EdGraph.h"
#endif
#if CYUE_WITH_CASCADE
#include "Particles/ParticleLODLevel.h"
#include "Particles/ParticleSpriteEmitter.h"
#include "Particles/ParticleSystem.h"
#endif
#if CYUE_WITH_SOUND_CUE
#include "Sound/SoundCue.h"
#include "Sound/SoundNode.h"
#endif
#if CYUE_WITH_PCG
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#endif
#if CYUE_WITH_MOTION_DESIGN
#include "AvaSequence.h"
#include "GameFramework/Actor.h"
#include "MovieScene.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#endif

namespace
{
using namespace CyUESpecializedTools;

struct FSpecializedFixture
{
    UPackage* Package;

    explicit FSpecializedFixture(bool RegisteredAsset = false)
    {
        const FString Path = (RegisteredAsset ? TEXT("/Game/CyUESpecializedTest_") : TEXT("/Temp/CyUESpecializedTest_"))
            + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Package = CreatePackage(*Path);
        if (!RegisteredAsset)
            Package->SetFlags(RF_Transient);
        Package->AddToRoot();
    }

    ~FSpecializedFixture()
    {
        Package->SetDirtyFlag(false);
        Package->RemoveFromRoot();
    }

    template <typename T> T* Make(const TCHAR* Name)
    {
        return NewObject<T>(Package, FName(Name), RF_Public | RF_Transient | RF_Transactional);
    }

    UObject* MakeAsset(const TCHAR* Module, const TCHAR* FactoryPath, const TCHAR* Name)
    {
        FModuleManager::Get().LoadModulePtr<IModuleInterface>(Module);
        auto* Class = FindObject<UClass>(nullptr, FactoryPath);
        auto* Factory = Class ? NewObject<UFactory>(GetTransientPackage(), Class) : nullptr;
        const EObjectFlags Lifetime = Package->HasAnyFlags(RF_Transient) ? RF_Transient : RF_Standalone;
        return Factory ? Factory->FactoryCreateNew(Factory->GetSupportedClass(), Package, FName(Name),
            RF_Public | RF_Transactional | Lifetime, nullptr, GWarn) : nullptr;
    }
};

FCyUEResult Run(FAutomationTestBase& Test, const TCHAR* Tool, UObject* Asset, const TCHAR* Json, bool Writes = true)
{
    auto Args = CyUEJson::Parse(Json).ToSharedRef();
    Args->SetStringField(TEXT("asset"), Asset->GetPathName());
    auto Reply = FCyUEMCPCoreModule::Get().Registry.Execute(Tool, {}, Args, Writes);
    if (!Reply.Value)
        Test.AddError(FString(Tool) + TEXT(" returned ") + Reply.Code + TEXT(": ") + Reply.Message);
    return Reply;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyAnimationFamilyTest, "CyUEMCP.Specialized.Animation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyAnimationFamilyTest::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start())
        return false;
    FSpecializedFixture Fixture;
    auto* SourceSkeleton = LoadObject<USkeleton>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube_Skeleton.SkeletalCube_Skeleton"));
    if (!TestNotNull(TEXT("Engine skeletal cube fixture"), SourceSkeleton))
        return false;
    auto* Skeleton = DuplicateObject<USkeleton>(SourceSkeleton, Fixture.Package, TEXT("Skeleton"));
    UFactory* Factory = NewObject<UAnimSequenceFactory>();
    static_cast<UAnimSequenceFactory*>(Factory)->TargetSkeleton = Skeleton;
    auto* Animation = Cast<UAnimSequence>(Factory->FactoryCreateNew(UAnimSequence::StaticClass(), Fixture.Package,
        TEXT("Animation"), RF_Public | RF_Transient | RF_Transactional, nullptr, GWarn));
    if (!TestNotNull(TEXT("Animation factory fixture"), Animation))
        return false;
#if ENGINE_MAJOR_VERSION == 4
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
    if (!TestNotNull(TEXT("Legacy skeletal cube mesh"), Mesh) || !Animation->CreateAnimation(Mesh))
        return false;
#endif
    const auto Notify = Run(*this, TEXT("ue_animation_edit"), Animation,
        TEXT("{\"action\":\"add_notify\",\"name\":\"CyTestNotify\",\"time\":0}"));
    if (!Notify.Value)
        return false;
    auto State = Run(*this, TEXT("ue_animation_inspect"), Animation, TEXT("{}"), false);
    TestTrue(TEXT("Named notify was inserted into the engine timeline"), State.Value && Animation->Notifies.Num() == 1
        && Animation->Notifies[0].NotifyName == TEXT("CyTestNotify"));
    const auto Rate = Run(*this, TEXT("ue_animation_edit"), Animation, TEXT("{\"action\":\"set_rate\",\"rate\":1.5}"));
    TestTrue(TEXT("Rate changes really affect the animation"), Rate.Value && Animation->RateScale == 1.5f);
    GEditor->UndoTransaction();
    TestEqual(TEXT("Undo restored the animation rate"), Animation->RateScale, 1.0f);

#if CYUE_WITH_ANIM_GRAPH
    if (CyUEEditorSupports::IsAvailable(TEXT("anim_graph")))
    {
        auto* Blueprint = Cast<UAnimBlueprint>(FKismetEditorUtilities::CreateBlueprint(UAnimInstance::StaticClass(), Fixture.Package,
            TEXT("AnimationBlueprint"), BPTYPE_Normal, UAnimBlueprint::StaticClass(), UAnimBlueprintGeneratedClass::StaticClass()));
        if (!TestNotNull(TEXT("Animation Blueprint fixture"), Blueprint))
            return false;
        Blueprint->TargetSkeleton = Skeleton;
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        UEdGraph* Graph = nullptr;
        for (auto* Candidate : Graphs)
            if (Candidate && Candidate->GetSchema() && Candidate->GetSchema()->IsA<UAnimationGraphSchema>())
                Graph = Candidate;
        if (!TestNotNull(TEXT("Native pose graph"), Graph))
            return false;
        const int32 OldCount = Graph->Nodes.Num();
        const FString Fields = FString::Printf(TEXT("{\"action\":\"add_sequence_player\",\"graph\":\"%s\",\"sequence\":\"%s\"}"),
            *Graph->GetPathName(), *Animation->GetPathName());
        const auto Edited = Run(*this, TEXT("ue_anim_graph_edit"), Blueprint, *Fields);
        TestTrue(TEXT("Sequence Player was added to the real pose graph"), Edited.Value && Graph->Nodes.Num() == OldCount + 1);
        GEditor->UndoTransaction();
        TestEqual(TEXT("Undo removed the new Sequence Player"), Graph->Nodes.Num(), OldCount);
        auto Args = MakeShared<FJsonObject>(); Args->SetStringField(TEXT("asset"), Blueprint->GetPathName()); Args->SetStringField(TEXT("graph"), Graph->GraphGuid.ToString(EGuidFormats::DigitsWithHyphens)); Args->SetStringField(TEXT("kind"), TEXT("state_machine")); Args->SetStringField(TEXT("name"), TEXT("Movement"));
        auto Machine = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_blueprint_node_add"), {}, Args, true);
        TestTrue(TEXT("Native state machine node creates its nested graph"), Machine.Value && Machine.Value->GetArrayField(TEXT("subgraphs")).Num() == 1);
        if (Machine.Value && Machine.Value->GetArrayField(TEXT("subgraphs")).Num()) {
            Args->SetStringField(TEXT("graph"), Machine.Value->GetArrayField(TEXT("subgraphs"))[0]->AsObject()->GetStringField(TEXT("graph"))); Args->SetStringField(TEXT("kind"), TEXT("state")); Args->SetStringField(TEXT("name"), TEXT("Idle"));
            auto AddedState = FCyUEMCPCoreModule::Get().Registry.Execute(TEXT("ue_blueprint_node_add"), {}, Args, true);
            TestTrue(TEXT("Native animation state creates its pose subgraph"), AddedState.Value && AddedState.Value->GetArrayField(TEXT("subgraphs")).Num() == 1);
        }
    }
#endif
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyParticleSoundFamilyTest, "CyUEMCP.Specialized.CascadeAndSoundCue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyParticleSoundFamilyTest::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start())
        return false;
    FSpecializedFixture Fixture;
#if CYUE_WITH_CASCADE
    if (CyUEEditorSupports::IsAvailable(TEXT("cascade")))
    {
        auto* System = Fixture.Make<UParticleSystem>(TEXT("ParticleSystem"));
        UParticleEmitter* Emitter = NewObject<UParticleSpriteEmitter>(System, NAME_None, RF_Transactional);
        System->Emitters.Add(Emitter);
        Emitter->CreateLODLevel(0, true);
        if (!TestNotNull(TEXT("Cascade LOD fixture"), Emitter->GetLODLevel(0)))
            return false;
        const int32 OldCount = Emitter->GetLODLevel(0)->Modules.Num();
        auto Edited = Run(*this, TEXT("ue_cascade_edit"), System, TEXT("{\"action\":\"add_lifetime\",\"emitter\":0,\"seconds\":3}"));
        auto State = Run(*this, TEXT("ue_cascade_inspect"), System, TEXT("{\"emitter\":0}"), false);
        TestTrue(TEXT("Lifetime module was inserted into the actual LOD"), Edited.Value && State.Value
            && State.Value->GetIntegerField(TEXT("total")) == OldCount + 1);
        GEditor->UndoTransaction();
        TestEqual(TEXT("Undo removed the Lifetime module"), Emitter->GetLODLevel(0)->Modules.Num(), OldCount);
    }
#endif
#if CYUE_WITH_SOUND_CUE
    if (CyUEEditorSupports::IsAvailable(TEXT("sound_cue")))
    {
        auto* Cue = Fixture.Make<USoundCue>(TEXT("SoundCue"));
        auto Node = Run(*this, TEXT("ue_sound_cue_edit"), Cue, TEXT("{\"action\":\"add_node\",\"kind\":\"mixer\"}"));
        if (!Node.Value)
            return false;
        const FString Args = FString::Printf(TEXT("{\"action\":\"connect\",\"node\":\"%s\",\"root\":true}"),
            *Node.Value->GetStringField(TEXT("node")));
        auto Linked = Run(*this, TEXT("ue_sound_cue_edit"), Cue, *Args);
        TestTrue(TEXT("Sound Cue output is compiled from its authored link"), Linked.Value && Cue->FirstNode
            && Cue->FirstNode->GetName() == Node.Value->GetStringField(TEXT("node")));
        GEditor->UndoTransaction();
        TestNull(TEXT("Undo removed the root connection"), static_cast<USoundNode*>(Cue->FirstNode));
    }
#endif
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyOptionalGraphFamilyTest, "CyUEMCP.Specialized.OptionalGraphs",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyOptionalGraphFamilyTest::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start())
        return false;
    FSpecializedFixture Fixture;
#if CYUE_WITH_PCG
    if (CyUEEditorSupports::IsAvailable(TEXT("pcg")))
    {
        auto* Graph = Fixture.Make<UPCGGraph>(TEXT("PCGGraph"));
        const auto Added = Run(*this, TEXT("ue_pcg_edit"), Graph,
            TEXT("{\"action\":\"add_node\",\"settingsClass\":\"/Script/PCG.PCGDensityFilterSettings\"}"));
        if (!Added.Value)
            return false;
        const FString Node = Added.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("node"));
        const FString Bounds = FString::Printf(TEXT("{\"action\":\"set_density\",\"node\":\"%s\",\"lower\":0.1,\"upper\":0.9}"), *Node);
        auto Result = Run(*this, TEXT("ue_pcg_edit"), Graph, *Bounds);
        TestTrue(TEXT("PCG node owns the changed Density Filter values"), Result.Value && FMath::IsNearlyEqual(
            Result.Value->GetObjectField(TEXT("node"))->GetNumberField(TEXT("lower")), 0.1, 0.0001));
        auto View = Run(*this, TEXT("ue_pcg_inspect"), Graph, TEXT("{}"), false);
        TestTrue(TEXT("PCG graph really contains the added node"), View.Value && Graph->GetNodes().Num() == 1);
        auto Downstream = Run(*this, TEXT("ue_pcg_edit"), Graph,
            TEXT("{\"action\":\"add_node\",\"settingsClass\":\"/Script/PCG.PCGDensityFilterSettings\"}"));
        if (!Downstream.Value || Graph->GetNodes().Num() != 2)
            return false;
        auto* Output = Graph->GetNodes()[0]->GetOutputPins()[0].Get();
        auto* Input = Graph->GetNodes()[1]->GetInputPins()[0].Get();
        const FString Wire = FString::Printf(TEXT("{\"action\":\"connect\",\"node\":\"%s\",\"pin\":\"%s\",\"targetNode\":\"%s\",\"targetPin\":\"%s\"}"),
            *Node, *Output->Properties.Label.ToString(), *Graph->GetNodes()[1]->GetName(), *Input->Properties.Label.ToString());
        auto Linked = Run(*this, TEXT("ue_pcg_edit"), Graph, *Wire);
        TestTrue(TEXT("PCG wire connects the real graph pins"), Linked.Value && Input->EdgeCount() == 1);
        GEditor->UndoTransaction();
        TestEqual(TEXT("Undo restores an unconnected PCG input"), Input->EdgeCount(), 0);
    }
#endif
#if CYUE_WITH_METASOUND
    if (CyUEEditorSupports::IsAvailable(TEXT("metasound")))
    {
        // The native registry expands template nodes only for editor assets. Keep this
        // fixture unsaved in its own uniquely named package rather than RF_Transient.
        FSpecializedFixture MetaFixture(true);
        auto* Meta = MetaFixture.MakeAsset(TEXT("MetasoundEditor"), TEXT("/Script/MetasoundEditor.MetaSoundSourceFactory"), TEXT("MetaSound"));
        if (!TestNotNull(TEXT("MetaSound factory fixture"), Meta))
            return false;
        auto Before = Run(*this, TEXT("ue_metasound_inspect"), Meta, TEXT("{}"), false);
        if (!Before.Value)
            return false;
        const auto Node = Run(*this, TEXT("ue_metasound_edit"), Meta,
            TEXT("{\"action\":\"add_node\",\"namespace\":\"UE\",\"name\":\"Sine\",\"variant\":\"Audio\"}"));
        auto After = Run(*this, TEXT("ue_metasound_inspect"), Meta, TEXT("{}"), false);
        TestTrue(TEXT("A native DSP node was added to the frontend document"), Node.Value && After.Value
            && After.Value->GetIntegerField(TEXT("total")) == Before.Value->GetIntegerField(TEXT("total")) + 1);
    }
#endif
#if CYUE_WITH_CONTROL_RIG
    if (CyUEEditorSupports::IsAvailable(TEXT("control_rig")))
    {
#if __has_include("ControlRigEditorAsset.h")
        const TCHAR* Factory = TEXT("/Script/ControlRigEditor.ControlRigAssetFactory");
#else
        const TCHAR* Factory = TEXT("/Script/ControlRigEditor.ControlRigBlueprintFactory");
#endif
        auto* Rig = Fixture.MakeAsset(TEXT("ControlRigEditor"), Factory, TEXT("ControlRig"));
        if (!TestNotNull(TEXT("Control Rig factory fixture"), Rig))
            return false;
        auto Before = Run(*this, TEXT("ue_control_rig_inspect"), Rig, TEXT("{}"), false);
        if (!Before.Value)
            return false;
        auto Moved = Run(*this, TEXT("ue_control_rig_edit"), Rig,
            TEXT("{\"action\":\"add_unit\",\"unit\":\"/Script/ControlRig.RigUnit_GetTransform\",\"node\":\"CyGetTransform\",\"x\":200,\"y\":80}"));
        auto After = Run(*this, TEXT("ue_control_rig_inspect"), Rig, TEXT("{}"), false);
        TestTrue(TEXT("RigVM controller added the real unit"), Moved.Value && After.Value
            && After.Value->GetIntegerField(TEXT("total")) == Before.Value->GetIntegerField(TEXT("total")) + 1);
    }
#endif
#if CYUE_WITH_MOTION_DESIGN
    if (CyUEEditorSupports::IsAvailable(TEXT("motion_design")))
    {
        auto* Sequence = Fixture.Make<UAvaSequence>(TEXT("MotionSequence"));
        Sequence->Initialize();
        auto* Scene = Sequence->GetMovieScene();
        if (!TestNotNull(TEXT("Motion Design sequence has a MovieScene"), Scene))
            return false;
        const FGuid Binding = Scene->AddPossessable(TEXT("TestBinding"), AActor::StaticClass());
        const FString Args = FString::Printf(TEXT("{\"action\":\"add_transform_section\",\"binding\":\"%s\",\"start\":0,\"end\":100}"), *Id(Binding));
        auto Section = Run(*this, TEXT("ue_motion_design_edit"), Sequence, *Args);
        if (!Section.Value)
            return false;
        const FString Key = FString::Printf(TEXT("{\"action\":\"set_transform_key\",\"binding\":\"%s\",\"track\":\"%s\",\"section\":\"%s\",\"channel\":0,\"frame\":20,\"value\":42}"),
            *Id(Binding), *Section.Value->GetStringField(TEXT("track")), *Section.Value->GetStringField(TEXT("section")));
        auto Keyed = Run(*this, TEXT("ue_motion_design_edit"), Sequence, *Key);
        auto View = Run(*this, TEXT("ue_motion_design_inspect"), Sequence, TEXT("{}"), false);
        const auto* Bound = Scene->FindBinding(Binding);
        const auto* Track = Bound && Bound->GetTracks().Num() == 1 ? Bound->GetTracks()[0] : nullptr;
        auto* TimelineSection = Track && Track->GetAllSections().Num() == 1 ? Track->GetAllSections()[0] : nullptr;
        auto* Channel = TimelineSection
            ? TimelineSection->GetChannelProxy().GetChannel<FMovieSceneDoubleChannel>(0) : nullptr;
        double Value = 0;
        TestTrue(TEXT("Motion Design timeline received the actual transform key"), Keyed.Value && View.Value && Channel
            && Channel->GetNumKeys() == 1 && Channel->Evaluate(FFrameTime(20), Value) && Value == 42);
    }
#endif
    return !HasAnyErrors();
}
#endif
