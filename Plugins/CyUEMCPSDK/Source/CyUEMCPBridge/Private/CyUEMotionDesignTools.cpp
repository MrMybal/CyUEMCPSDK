#include "CyUESpecializedTools.h"

#if CYUE_WITH_MOTION_DESIGN
#include "AvaScene.h"
#include "AvaSequence.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "LevelUtils.h"
#include "MovieScene.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"
#include "ScopedTransaction.h"
#include "Tracks/MovieScene3DTransformTrack.h"

namespace CyUESpecializedTools
{
namespace
{
UObject* LoadedObject(const FString& Name)
{
    if (Name.StartsWith(TEXT("/")) && Name.Contains(TEXT(".")))
        if (auto* Object = FindObject<UObject>(nullptr, *Name))
            return Object;
    return Load(Name);
}

UWorld* EditorWorld()
{
    return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
}

FCyUEResult List(const FCyUEContext&, const FObject& Args)
{
    auto* World = EditorWorld();
    if (!World)
        return Fail(TEXT("No editor world is loaded."));
    auto Reply = MakeShared<FJsonObject>();
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    int32 Total = 0;
    FValues Rows;
    for (auto* Level : World->GetLevels())
    {
        auto* Scene = AAvaScene::GetScene(Level, false);
        if (!Scene || Total++ < Offset || Rows.Num() >= Limit)
            continue;
        auto Row = AssetInfo(Scene);
        Row->SetStringField(TEXT("level"), Level->GetPathName());
        FValues Sequences;
        for (UAvaSequence* Sequence : Scene->GetSequences())
        {
            if (!Sequence || Sequences.Num() >= 200)
                continue;
            auto Item = AssetInfo(Sequence);
            Item->SetStringField(TEXT("label"), Sequence->GetLabel().ToString());
            Push(Sequences, Item);
        }
        Row->SetArrayField(TEXT("sequences"), Sequences);
        Push(Rows, Row);
    }
    AddPage(Reply, TEXT("scenes"), MoveTemp(Rows), Total, Offset);
    return FCyUEResult::Ok(Reply);
}

void DescribeRange(const TRange<FFrameNumber>& Range, const FObject& Row)
{
    if (Range.HasLowerBound()) Row->SetNumberField(TEXT("start"), Range.GetLowerBoundValue().Value);
    if (Range.HasUpperBound()) Row->SetNumberField(TEXT("end"), Range.GetUpperBoundValue().Value);
}

FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* Sequence = Cast<UAvaSequence>(LoadedObject(S(Args, TEXT("asset"))));
    auto* Scene = Sequence ? Sequence->GetMovieScene() : nullptr;
    if (!Scene)
        return Fail(TEXT("Choose a Motion Design sequence from ue_motion_design_list."));
    auto Reply = AssetInfo(Sequence);
    Reply->SetStringField(TEXT("label"), Sequence->GetLabel().ToString());
    Reply->SetNumberField(TEXT("tickNumerator"), Scene->GetTickResolution().Numerator);
    Reply->SetNumberField(TEXT("tickDenominator"), Scene->GetTickResolution().Denominator);
    DescribeRange(Scene->GetPlaybackRange(), Reply);

    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    int32 Count = 0;
    FValues Tracks;
    auto DescribeTrack = [&](UMovieSceneTrack* Track, const FGuid& Binding)
    {
        if (!Track || Count++ < Offset || Tracks.Num() >= Limit)
            return;
        auto Row = AssetInfo(Track);
        Row->SetStringField(TEXT("track"), Track->GetName());
        if (Binding.IsValid())
            Row->SetStringField(TEXT("binding"), Id(Binding));
        FValues Sections;
        for (auto* Section : Track->GetAllSections())
        {
            if (!Section || Sections.Num() >= 200)
                continue;
            auto Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("section"), Section->GetName());
            Item->SetBoolField(TEXT("active"), Section->IsActive());
            Item->SetBoolField(TEXT("locked"), Section->IsLocked());
            DescribeRange(Section->GetRange(), Item);
            Push(Sections, Item);
        }
        Row->SetArrayField(TEXT("sections"), Sections);
        Push(Tracks, Row);
    };

    FValues Bindings;
    for (auto* Track : Scene->GetTracks())
        DescribeTrack(Track, FGuid());
    for (const auto& Binding : Scene->GetBindings())
    {
        if (Bindings.Num() < 200)
        {
            auto Row = MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("binding"), Id(Binding.GetObjectGuid()));
            Row->SetStringField(TEXT("name"), Binding.GetName());
            Push(Bindings, Row);
        }
        for (auto* Track : Binding.GetTracks())
            DescribeTrack(Track, Binding.GetObjectGuid());
    }
    Reply->SetArrayField(TEXT("bindings"), Bindings);
    AddPage(Reply, TEXT("tracks"), MoveTemp(Tracks), Count, Offset);
    return FCyUEResult::Ok(Reply);
}

FCyUEResult CreateSequence(UObject* Object, const FObject& Args)
{
    auto* SceneActor = Cast<AAvaScene>(Object);
    const FName Label(*S(Args, TEXT("label")));
    if (!SceneActor || SceneActor->GetWorld() != EditorWorld() || FLevelUtils::IsLevelLocked(SceneActor->GetLevel()) || Label.IsNone())
        return Fail(TEXT("Choose a loaded, unlocked Motion Design scene and a label."));
    for (UAvaSequence* Existing : SceneActor->GetSequences())
        if (Existing && Existing->GetLabel() == Label)
            return Fail(TEXT("The scene already contains a sequence with that label."));

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MotionCreateSequence", "Create Motion Design sequence"));
    Modify(SceneActor);
    auto* Sequence = NewObject<UAvaSequence>(SceneActor, NAME_None, RF_Transactional);
    Sequence->Initialize();
    Sequence->SetLabel(Label);
    if (!SceneActor->AddSequence(Sequence))
    {
        Transaction.Cancel();
        return Fail(TEXT("The Motion Design scene refused the new sequence."));
    }
    return Edited(Sequence);
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* Object = LoadedObject(S(Args, TEXT("asset")));
    if (!Object)
        return Fail(TEXT("Choose a Motion Design scene or sequence."));
    const auto Problem = EditProblem(Object);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    const auto Action = S(Args, TEXT("action"));
    if (Action == TEXT("create_sequence"))
        return CreateSequence(Object, Args);

    auto* Sequence = Cast<UAvaSequence>(Object);
    auto* Scene = Sequence ? Sequence->GetMovieScene() : nullptr;
    if (!Scene || Scene->IsReadOnly())
        return Fail(TEXT("Choose a writable Motion Design sequence."));
    auto* Level = Sequence->GetTypedOuter<ULevel>();
    if (Level && (FLevelUtils::IsLevelLocked(Level) || Level->GetWorld() != EditorWorld()))
        return Fail(TEXT("The sequence must belong to an unlocked level in the current editor world."));

    int32 Start = Int(Args, TEXT("start"));
    int32 End = Int(Args, TEXT("end"));
    const bool Range = Action == TEXT("set_playback_range") || Action == TEXT("set_section_range") || Action == TEXT("add_transform_section");
    if (Range && (!Args->HasField(TEXT("start")) || !Args->HasField(TEXT("end")) || Start >= End))
        return Fail(TEXT("Supply an increasing start/end in sequence tick frames."));

    FGuid Binding;
    FGuid::Parse(S(Args, TEXT("binding")), Binding);
    if (Action == TEXT("add_transform_section") && (!Binding.IsValid() || !Scene->FindBinding(Binding)))
        return Fail(TEXT("Choose an existing object binding GUID."));
    UMovieSceneTrack* Track = nullptr;
    UMovieSceneSection* Section = nullptr;
    if (Action == TEXT("set_section_range") || Action == TEXT("set_section_active") || Action == TEXT("set_transform_key"))
    {
        const auto* ObjectBinding = Scene->FindBinding(Binding);
        if (Binding.IsValid() && !ObjectBinding)
            return Fail(TEXT("The specified object binding does not exist."));
        const auto& Tracks = ObjectBinding ? ObjectBinding->GetTracks() : Scene->GetTracks();
        for (auto* Candidate : Tracks)
            if (Candidate && Candidate->GetName() == S(Args, TEXT("track")))
                Track = Candidate;
        if (Track)
            for (auto* Candidate : Track->GetAllSections())
                if (Candidate && Candidate->GetName() == S(Args, TEXT("section")))
                    Section = Candidate;
        if (!Section || Section->IsLocked())
            return Fail(TEXT("Choose an existing unlocked track section from inspection."));
        if (Action == TEXT("set_section_active") && !Args->HasField(TEXT("active")))
            return Fail(TEXT("Supply active."));
    }

    FMovieSceneDoubleChannel* Channel = nullptr;
    if (Action == TEXT("set_transform_key"))
    {
        if (!Track->IsA<UMovieScene3DTransformTrack>() || !Args->HasField(TEXT("frame"))
            || !Args->HasField(TEXT("channel")) || !Args->HasField(TEXT("value")))
            return Fail(TEXT("Choose a 3D Transform section and provide channel, frame and value."));
        Channel = Section->GetChannelProxy().GetChannel<FMovieSceneDoubleChannel>(Int(Args, TEXT("channel")));
        if (!Channel || !Section->GetRange().Contains(FFrameNumber(Int(Args, TEXT("frame")))))
            return Fail(TEXT("Choose an available transform channel and a frame inside the section."));
    }

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MotionEditSequence", "Edit Motion Design sequence"));
    Modify(Sequence);
    Modify(Scene);
    if (Section)
        Modify(Section);
    if (Action == TEXT("set_playback_range"))
        Scene->SetPlaybackRange(FFrameNumber(Start), End - Start);
    else if (Action == TEXT("set_section_range"))
        Section->SetRange(TRange<FFrameNumber>(FFrameNumber(Start), FFrameNumber(End)));
    else if (Action == TEXT("set_section_active"))
        Section->SetIsActive(B(Args, TEXT("active")));
    else if (Channel)
    {
        FMovieSceneDoubleValue Value(Args->GetNumberField(TEXT("value")));
        Value.InterpMode = RCIM_Linear;
        Channel->GetData().UpdateOrAddKey(FFrameNumber(Int(Args, TEXT("frame"))), Value);
        Section->MarkAsChanged();
    }
    else if (Action == TEXT("add_transform_section"))
    {
        Track = Scene->FindTrack<UMovieScene3DTransformTrack>(Binding);
        if (!Track)
            Track = Scene->AddTrack<UMovieScene3DTransformTrack>(Binding);
        if (!Track)
        {
            Transaction.Cancel();
            return Fail(TEXT("The object binding refused a transform track."));
        }
        Modify(Track);
        Section = Track->CreateNewSection();
        Section->SetFlags(RF_Transactional);
        Section->SetRange(TRange<FFrameNumber>(FFrameNumber(Start), FFrameNumber(End)));
        Track->AddSection(*Section);
    }

    auto Reply = Edited(Sequence);
    if (Section)
    {
        Reply.Value->SetStringField(TEXT("track"), Track->GetName());
        Reply.Value->SetStringField(TEXT("section"), Section->GetName());
    }
    return Reply;
}
}

void RegisterMotionDesign()
{
    Add(Owner, TEXT("ue_motion_design_list"), TEXT("List Motion Design scenes and sequences in loaded editor levels."),
        Paging(), TEXT(""), false, false, false, List, TEXT("Read only."));
    RegisterRead(TEXT("ue_motion_design_inspect"), TEXT("Inspect a Motion Design sequence, its tick rate, bindings, tracks and sections."), Paging(), Inspect);
    const FString Frame = TEXT("{\"type\":\"integer\",\"minimum\":-1000000000,\"maximum\":1000000000}");
    RegisterEdit(TEXT("ue_motion_design_edit"), TEXT("Create a sequence in a Motion Design scene, edit playback/section ranges and activation, add transform sections or set keys in tick frames."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"create_sequence\",\"set_playback_range\",\"set_section_range\",\"set_section_active\",\"add_transform_section\",\"set_transform_key\"]},")
        TEXT("\"label\":") + Str() + TEXT(",\"binding\":") + Str() + TEXT(",\"track\":") + Str() + TEXT(",\"section\":") + Str()
        + TEXT(",\"start\":") + Frame + TEXT(",\"end\":") + Frame + TEXT(",\"frame\":") + Frame
        + TEXT(",\"active\":{\"type\":\"boolean\"},\"channel\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":8},")
          TEXT("\"value\":{\"type\":\"number\",\"minimum\":-1000000000,\"maximum\":1000000000}"),
        Edit, TEXT(",\"action\""));
}
}
#else
void CyUESpecializedTools::RegisterMotionDesign() {}
#endif
