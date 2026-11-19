#include "CyUESpecializedTools.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimTypes.h"
#include "Animation/Skeleton.h"
#include "ScopedTransaction.h"

#if CYUE_WITH_ANIM_GRAPH
#include "AnimationGraphSchema.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/CompilerResultsLog.h"
#endif

namespace CyUESpecializedTools
{
namespace
{
FCyUEResult InspectAnimation(const FCyUEContext&, const FObject& Args)
{
    auto* Sequence = Cast<UAnimSequenceBase>(Load(S(Args, TEXT("asset"))));
    if (!Sequence)
        return Fail(TEXT("Expected an Animation Sequence, Montage or other AnimSequenceBase asset."));

    auto Reply = AssetInfo(Sequence);
    Reply->SetNumberField(TEXT("length"), Sequence->GetPlayLength());
    Reply->SetNumberField(TEXT("rateScale"), Sequence->RateScale);
    if (Sequence->GetSkeleton())
        Reply->SetStringField(TEXT("skeleton"), Sequence->GetSkeleton()->GetPathName());
    FValues Tracks;
    for (int32 Index = 0; Index < FMath::Min(Sequence->AnimNotifyTracks.Num(), 200); ++Index)
        Tracks.Add(MakeShared<FJsonValueString>(Sequence->AnimNotifyTracks[Index].TrackName.ToString()));
    Reply->SetArrayField(TEXT("notifyTracks"), Tracks);

    FValues Notifies;
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    for (int32 Index = Offset; Index < Sequence->Notifies.Num() && Notifies.Num() < Limit; ++Index)
    {
        const auto& Notify = Sequence->Notifies[Index];
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("notify"), Id(Notify.Guid));
        Row->SetNumberField(TEXT("index"), Index);
        Row->SetStringField(TEXT("name"), Notify.NotifyName.ToString());
        Row->SetNumberField(TEXT("time"), Notify.GetTime());
        Row->SetNumberField(TEXT("duration"), Notify.GetDuration());
        Row->SetNumberField(TEXT("track"), Notify.TrackIndex);
        Row->SetBoolField(TEXT("namedNotify"), Notify.Notify == nullptr && Notify.NotifyStateClass == nullptr);
        Push(Notifies, Row);
    }
    AddPage(Reply, TEXT("notifies"), MoveTemp(Notifies), Sequence->Notifies.Num(), Offset);
    return FCyUEResult::Ok(Reply);
}

FCyUEResult EditAnimation(const FCyUEContext&, const FObject& Args)
{
    auto* Sequence = Cast<UAnimSequenceBase>(Load(S(Args, TEXT("asset"))));
    if (!Sequence)
        return Fail(TEXT("Expected an animation asset with a notify timeline."));
    const auto Problem = EditProblem(Sequence, true);
    if (!Problem.IsEmpty())
        return Fail(Problem);

    const auto Action = S(Args, TEXT("action"));
    if (Action == TEXT("set_rate"))
    {
        if (!Args->HasField(TEXT("rate")))
            return Fail(TEXT("Supply rate."));
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "AnimationRate", "Set animation rate"));
        Modify(Sequence);
        Sequence->RateScale = Args->GetNumberField(TEXT("rate"));
        Sequence->PostEditChange();
        return Edited(Sequence);
    }

    const bool AddNotify = Action == TEXT("add_notify");
    FGuid NotifyId;
    int32 Index = INDEX_NONE;
    if (!AddNotify)
    {
        FGuid::Parse(S(Args, TEXT("notify")), NotifyId);
        if (NotifyId.IsValid())
            Index = Sequence->Notifies.IndexOfByPredicate([&](const FAnimNotifyEvent& Event) { return Event.Guid == NotifyId; });
        if (Index == INDEX_NONE)
            return Fail(TEXT("Supply the notify GUID from a recent inspection."));
        const auto& Event = Sequence->Notifies[Index];
        if (Event.Notify || Event.NotifyStateClass)
            return Fail(TEXT("Move and removal are limited to named timeline notifies."));
    }

    const bool HasTime = Action != TEXT("remove_notify");
    double Time = 0;
    const int32 Track = Int(Args, TEXT("track"), AddNotify ? 0 : Sequence->Notifies[Index].TrackIndex);
    if (HasTime && (!Args->TryGetNumberField(TEXT("time"), Time) || Time > Sequence->GetPlayLength()
        || (Track != 0 && !Sequence->AnimNotifyTracks.IsValidIndex(Track))))
        return Fail(TEXT("Choose a valid notify track and time within the animation."));

    const FName Name(*S(Args, TEXT("name")));
    if (AddNotify && Name.IsNone())
        return Fail(TEXT("Supply the name of the timeline notify."));

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "AnimationNotify", "Edit animation notify"));
    Modify(Sequence);
    if (AddNotify)
    {
        Index = Sequence->Notifies.AddDefaulted();
        NotifyId = FGuid::NewGuid();
        Sequence->Notifies[Index].NotifyName = Name;
        Sequence->Notifies[Index].Guid = NotifyId;
    }
    if (HasTime)
    {
        if (Sequence->AnimNotifyTracks.Num() == 0)
            Sequence->AnimNotifyTracks.Add(FAnimNotifyTrack(TEXT("1"), FLinearColor::White));
        auto& Event = Sequence->Notifies[Index];
        Event.Link(Sequence, Time);
        Event.TrackIndex = Track;
        Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Sequence->CalculateOffsetForNotify(Time));
    }
    else
        Sequence->Notifies.RemoveAt(Index);

    Sequence->SortNotifies();
    Sequence->RefreshCacheData();
    Sequence->PostEditChange();
    auto Reply = Edited(Sequence);
    Reply.Value->SetStringField(TEXT("notify"), Id(NotifyId));
    return Reply;
}

#if CYUE_WITH_ANIM_GRAPH
bool IsAnimGraph(UEdGraph* Graph)
{
    return Graph && Graph->GetSchema() && Graph->GetSchema()->IsA<UAnimationGraphSchema>();
}

UEdGraph* FindGraph(UAnimBlueprint* Blueprint, const FString& Name)
{
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UEdGraph* Match = nullptr;
    for (auto* Graph : Graphs)
    {
        if (!IsAnimGraph(Graph) || (Name != Graph->GetPathName() && Name != Graph->GetName()))
            continue;
        if (Match)
            return nullptr;
        Match = Graph;
    }
    return Match;
}

UEdGraphNode* FindNode(UEdGraph* Graph, const FString& Key)
{
    FGuid Guid;
    if (!FGuid::Parse(Key, Guid) || !Guid.IsValid())
        return nullptr;
    for (UEdGraphNode* Node : Graph->Nodes)
        if (Node && Node->NodeGuid == Guid)
            return Node;
    return nullptr;
}

UEdGraphPin* FindPin(UEdGraphNode* Node, const FString& Key)
{
    FGuid Guid;
    if (!Node || !FGuid::Parse(Key, Guid))
        return nullptr;
    for (auto* Pin : Node->Pins)
        if (Pin && Pin->PinId == Guid && !Pin->bOrphanedPin)
            return Pin;
    return nullptr;
}

FCyUEResult InspectAnimGraph(const FCyUEContext&, const FObject& Args)
{
    auto* Blueprint = Cast<UAnimBlueprint>(Load(S(Args, TEXT("asset"))));
    if (!Blueprint)
        return Fail(TEXT("Expected an Animation Blueprint."));
    const FString GraphName = S(Args, TEXT("graph"));
    auto Reply = AssetInfo(Blueprint);
    if (Blueprint->TargetSkeleton)
        Reply->SetStringField(TEXT("skeleton"), Blueprint->TargetSkeleton->GetPathName());
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    FValues Rows;
    if (GraphName.IsEmpty())
    {
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        int32 Total = 0;
        for (auto* Graph : Graphs)
        {
            if (!Graph || !Graph->GetSchema())
                continue;
            if (Total++ < Offset || Rows.Num() >= Limit)
                continue;
            auto Row = MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("graph"), Graph->GetPathName());
            Row->SetStringField(TEXT("schema"), Graph->GetSchema()->GetClass()->GetName());
            Row->SetBoolField(TEXT("poseGraphEditable"), IsAnimGraph(Graph));
            Push(Rows, Row);
        }
        AddPage(Reply, TEXT("graphs"), MoveTemp(Rows), Total, Offset);
        return FCyUEResult::Ok(Reply);
    }

    auto* Graph = FindGraph(Blueprint, GraphName);
    if (!Graph)
        return Fail(TEXT("Choose an unambiguous pose graph from graph inspection."));
    Reply->SetStringField(TEXT("graph"), Graph->GetPathName());
    for (int32 Index = Offset; Index < Graph->Nodes.Num() && Rows.Num() < Limit; ++Index)
    {
        UEdGraphNode* Node = Graph->Nodes[Index];
        if (!Node)
            continue;
        auto Row = AssetInfo(Node);
        Row->SetStringField(TEXT("node"), Id(Node->NodeGuid));
        Row->SetStringField(TEXT("title"), Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
        Row->SetNumberField(TEXT("x"), Node->NodePosX);
        Row->SetNumberField(TEXT("y"), Node->NodePosY);
        FValues Pins;
        for (auto* Pin : Node->Pins)
        {
            if (!Pin || Pin->bOrphanedPin || Pins.Num() >= 200)
                continue;
            auto Port = MakeShared<FJsonObject>();
            Port->SetStringField(TEXT("pin"), Id(Pin->PinId));
            Port->SetStringField(TEXT("name"), Pin->PinName.ToString());
            Port->SetStringField(TEXT("category"), Pin->PinType.PinCategory.ToString());
            Port->SetBoolField(TEXT("output"), Pin->Direction == EGPD_Output);
            FValues Links;
            for (auto* Linked : Pin->LinkedTo)
            {
                if (!Linked || !Linked->GetOwningNode() || Links.Num() >= 200)
                    continue;
                auto Link = MakeShared<FJsonObject>();
                Link->SetStringField(TEXT("node"), Id(Linked->GetOwningNode()->NodeGuid));
                Link->SetStringField(TEXT("pin"), Id(Linked->PinId));
                Push(Links, Link);
            }
            Port->SetArrayField(TEXT("links"), Links);
            Push(Pins, Port);
        }
        Row->SetArrayField(TEXT("pins"), Pins);
        Push(Rows, Row);
    }
    AddPage(Reply, TEXT("nodes"), MoveTemp(Rows), Graph->Nodes.Num(), Offset);
    return FCyUEResult::Ok(Reply);
}

FCyUEResult EditAnimGraph(const FCyUEContext&, const FObject& Args)
{
    auto* Blueprint = Cast<UAnimBlueprint>(Load(S(Args, TEXT("asset"))));
    auto* Graph = Blueprint ? FindGraph(Blueprint, S(Args, TEXT("graph"))) : nullptr;
    if (!Graph)
        return Fail(TEXT("Expected an Animation Blueprint and a pose graph."));
    const auto Problem = EditProblem(Blueprint);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    const auto Action = S(Args, TEXT("action"));
    const bool Adds = Action == TEXT("add_sequence_player");
    auto* Node = Adds ? nullptr : FindNode(Graph, S(Args, TEXT("node")));
    if (!Adds && !Node)
        return Fail(TEXT("Supply a node GUID from the selected graph."));

    UAnimSequence* Animation = nullptr;
    if (Adds || Action == TEXT("set_sequence"))
    {
        Animation = Cast<UAnimSequence>(Load(S(Args, TEXT("sequence"))));
        if (!Animation || !Blueprint->TargetSkeleton || Animation->GetSkeleton() != Blueprint->TargetSkeleton)
            return Fail(TEXT("Choose an Animation Sequence using the Animation Blueprint's target skeleton."));
    }

    const UEdGraphSchema* Schema = Graph->GetSchema();
    UEdGraphPin* Source = nullptr;
    UEdGraphPin* Target = nullptr;
    const bool Wires = Action == TEXT("connect") || Action == TEXT("disconnect");
    if (Wires)
    {
        Source = FindPin(Node, S(Args, TEXT("pin")));
        Target = FindPin(FindNode(Graph, S(Args, TEXT("targetNode"))), S(Args, TEXT("targetPin")));
        if (!Source || !Target || Source->Direction != EGPD_Output || Target->Direction != EGPD_Input)
            return Fail(TEXT("Supply an output and an input in the same graph."));
        if (Action == TEXT("connect"))
        {
            const auto Response = Schema->CanCreateConnection(Source, Target);
            if (Response.Response == CONNECT_RESPONSE_DISALLOW)
                return Fail(Response.Message.ToString());
        }
        else if (!Source->LinkedTo.Contains(Target))
            return Fail(TEXT("The pins are not linked."));
    }
    if (Action == TEXT("set_sequence") && !Node->IsA<UAnimGraphNode_SequencePlayer>())
        return Fail(TEXT("Choose a Sequence Player node."));
    if (Action == TEXT("remove_node") && !Node->IsA<UAnimGraphNode_SequencePlayer>())
        return Fail(TEXT("Removal is limited to Sequence Player nodes."));
    if (Action == TEXT("move_node") && (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y"))))
        return Fail(TEXT("Supply x and y."));

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "AnimGraphEdit", "Edit animation pose graph"));
    Modify(Blueprint);
    Modify(Graph);
    if (Node)
        Modify(Node);
    if (Adds)
    {
        FGraphNodeCreator<UAnimGraphNode_SequencePlayer> Creator(*Graph);
        UAnimGraphNode_AssetPlayerBase* Player = Creator.CreateNode(false);
        Player->SetAnimationAsset(Animation);
        Player->NodePosX = Int(Args, TEXT("x"));
        Player->NodePosY = Int(Args, TEXT("y"));
        Creator.Finalize();
        Node = Player;
    }
    else if (Action == TEXT("set_sequence"))
        static_cast<UAnimGraphNode_AssetPlayerBase*>(Node)->SetAnimationAsset(Animation);
    else if (Action == TEXT("move_node"))
    {
        Node->NodePosX = Int(Args, TEXT("x"));
        Node->NodePosY = Int(Args, TEXT("y"));
    }
    else if (Action == TEXT("remove_node"))
    {
        FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
        Node = nullptr;
    }
    else if (Wires)
    {
        Modify(Target->GetOwningNode());
        if (Action == TEXT("disconnect"))
            Schema->BreakSinglePinLink(Source, Target);
        else if (!Schema->TryCreateConnection(Source, Target))
        {
            Transaction.Cancel();
            return Fail(TEXT("Animation graph schema refused the connection."));
        }
    }

    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    Graph->NotifyGraphChanged();
    auto Reply = Edited(Blueprint);
    if (Node)
        Reply.Value->SetStringField(TEXT("node"), Id(Node->NodeGuid));
    return Reply;
}

FCyUEResult CompileAnimGraph(const FCyUEContext&, const FObject& Args)
{
    auto* Blueprint = Cast<UAnimBlueprint>(Load(S(Args, TEXT("asset"))));
    if (!Blueprint)
        return Fail(TEXT("Expected an Animation Blueprint."));
    const auto Problem = EditProblem(Blueprint);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave, &Log);
    auto Reply = AssetInfo(Blueprint);
    Reply->SetBoolField(TEXT("success"), Log.NumErrors == 0 && Blueprint->Status != BS_Error);
    Reply->SetNumberField(TEXT("errors"), Log.NumErrors);
    Reply->SetNumberField(TEXT("warnings"), Log.NumWarnings);
    FValues Messages;
    for (const auto& Message : Log.Messages)
    {
        if (Messages.Num() == 200)
            break;
        Messages.Add(MakeShared<FJsonValueString>(Message->ToText().ToString()));
    }
    Reply->SetArrayField(TEXT("messages"), Messages);
    Reply->SetBoolField(TEXT("saved"), false);
    return FCyUEResult::Ok(Reply);
}
#endif
}

void RegisterAnimation()
{
    RegisterRead(TEXT("ue_animation_inspect"), TEXT("Inspect animation duration, skeleton, rate and timeline notifies."), Paging(), InspectAnimation);
    RegisterEdit(TEXT("ue_animation_edit"), TEXT("Set rate or add, move or remove a named timeline notify. Use time in seconds and a notify GUID."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"set_rate\",\"add_notify\",\"move_notify\",\"remove_notify\"]},")
        TEXT("\"rate\":{\"type\":\"number\",\"minimum\":-100,\"maximum\":100},\"time\":{\"type\":\"number\",\"minimum\":0},")
        TEXT("\"notify\":{\"type\":\"string\",\"maxLength\":64},\"name\":{\"type\":\"string\",\"maxLength\":128},\"track\":")
        + FString(IndexField), EditAnimation, TEXT(",\"action\""));
#if CYUE_WITH_ANIM_GRAPH
    RegisterRead(TEXT("ue_anim_graph_inspect"), TEXT("List Animation Blueprint graphs and inspect nodes, pins and links in a selected pose graph."),
        TEXT("\"graph\":") + Str() + TEXT(",") + Paging(), InspectAnimGraph);
    RegisterEdit(TEXT("ue_anim_graph_edit"), TEXT("Add, retarget or remove a Sequence Player; move nodes or wire pins through the Animation Graph schema."),
        TEXT("\"graph\":") + Str() + TEXT(",\"sequence\":") + Str()
        + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"add_sequence_player\",\"set_sequence\",\"move_node\",\"remove_node\",\"connect\",\"disconnect\"]},")
        + TEXT("\"node\":") + Str() + TEXT(",\"pin\":") + Str() + TEXT(",\"targetNode\":") + Str()
        + TEXT(",\"targetPin\":") + Str() + TEXT(",") + Coordinates, EditAnimGraph, TEXT(",\"graph\",\"action\""));
    RegisterEdit(TEXT("ue_anim_graph_compile"), TEXT("Compile an Animation Blueprint and return compiler diagnostics."), {}, CompileAnimGraph,
        TEXT(""), false, TEXT("Compiler update without automatic save or an Undo guarantee."));
#endif
}
}
