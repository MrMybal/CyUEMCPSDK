#include "CyUESpecializedTools.h"

#if CYUE_WITH_SOUND_CUE
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "ScopedTransaction.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeDelay.h"
#include "Sound/SoundNodeMixer.h"
#include "Sound/SoundNodeRandom.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundWave.h"

namespace CyUESpecializedTools
{
namespace
{
USoundNode* CueNode(USoundCue* Cue, const FString& Name)
{
    for (USoundNode* Node : Cue->AllNodes)
        if (Node && Node->GetOuter() == Cue && Name == Node->GetName())
            return Node;
    return nullptr;
}

UEdGraphPin* PinAt(UEdGraphNode* Node, EEdGraphPinDirection Direction, int32 Index = 0)
{
    if (Node && Index >= 0)
        for (auto* Pin : Node->Pins)
            if (Pin && Pin->Direction == Direction && Index-- == 0)
                return Pin;
    return nullptr;
}

UEdGraphNode* RootNode(UEdGraph* Graph)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (Node && Node->GetClass()->GetFName() == TEXT("SoundCueGraphNode_Root"))
            return Node;
    return nullptr;
}

FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* Cue = Cast<USoundCue>(Load(S(Args, TEXT("asset"))));
    if (!Cue)
        return Fail(TEXT("Expected a Sound Cue."));

    auto Reply = AssetInfo(Cue);
    Reply->SetNumberField(TEXT("volume"), Cue->VolumeMultiplier);
    Reply->SetNumberField(TEXT("pitch"), Cue->PitchMultiplier);
    Reply->SetStringField(TEXT("rootNode"), Cue->FirstNode ? Cue->FirstNode->GetName() : FString());
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    FValues Rows;
    for (int32 Index = Offset; Index < Cue->AllNodes.Num() && Rows.Num() < Limit; ++Index)
    {
        USoundNode* Node = Cue->AllNodes[Index];
        if (!Node)
            continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("node"), Node->GetName());
        Row->SetStringField(TEXT("class"), Node->GetClass()->GetPathName());
        if (auto* GraphNode = Node->GetGraphNode())
        {
            Row->SetNumberField(TEXT("x"), GraphNode->NodePosX);
            Row->SetNumberField(TEXT("y"), GraphNode->NodePosY);
        }
        if (auto* Wave = Cast<USoundNodeWavePlayer>(Node))
        {
            Row->SetBoolField(TEXT("looping"), Wave->bLooping);
            if (Wave->GetSoundWave())
                Row->SetStringField(TEXT("wave"), Wave->GetSoundWave()->GetPathName());
        }
        FValues Children;
        for (USoundNode* Child : Node->ChildNodes)
            Children.Add(MakeShared<FJsonValueString>(Child ? Child->GetName() : FString()));
        Row->SetArrayField(TEXT("inputs"), Children);
        Push(Rows, Row);
    }
    AddPage(Reply, TEXT("nodes"), MoveTemp(Rows), Cue->AllNodes.Num(), Offset);
    return FCyUEResult::Ok(Reply);
}

UClass* NodeClass(const FString& Kind)
{
    if (Kind == TEXT("wave_player")) return USoundNodeWavePlayer::StaticClass();
    if (Kind == TEXT("mixer")) return USoundNodeMixer::StaticClass();
    if (Kind == TEXT("random")) return USoundNodeRandom::StaticClass();
    if (Kind == TEXT("delay")) return USoundNodeDelay::StaticClass();
    return nullptr;
}

bool EnsureEditor()
{
    if (!USoundCue::GetSoundCueAudioEditor())
    {
        FModuleManager::Get().LoadModulePtr<IModuleInterface>(TEXT("AudioEditor"));
        if (auto* GraphClass = FindObject<UClass>(nullptr, TEXT("/Script/AudioEditor.SoundCueGraph")))
            GraphClass->GetDefaultObject();
    }
    return USoundCue::GetSoundCueAudioEditor().IsValid();
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* Cue = Cast<USoundCue>(Load(S(Args, TEXT("asset"))));
    if (!Cue)
        return Fail(TEXT("Expected a Sound Cue."));
    const auto Problem = EditProblem(Cue, true);
    if (!Problem.IsEmpty())
        return Fail(Problem);

    const auto Action = S(Args, TEXT("action"));
    if (Action == TEXT("set_mix"))
    {
        if (!Args->HasField(TEXT("volume")) && !Args->HasField(TEXT("pitch")))
            return Fail(TEXT("Supply volume or pitch."));
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "SoundCueMix", "Set Sound Cue mix"));
        Modify(Cue);
        if (Args->HasField(TEXT("volume"))) Cue->VolumeMultiplier = Args->GetNumberField(TEXT("volume"));
        if (Args->HasField(TEXT("pitch"))) Cue->PitchMultiplier = Args->GetNumberField(TEXT("pitch"));
        Cue->PostEditChange();
        return Edited(Cue);
    }

    const auto Kind = S(Args, TEXT("kind"));
    const bool AddNode = Action == TEXT("add_node");
    auto* Class = AddNode ? NodeClass(Kind) : nullptr;
    if (AddNode && !Class)
        return Fail(TEXT("Choose wave_player, mixer, random or delay."));

    auto* Node = AddNode ? nullptr : CueNode(Cue, S(Args, TEXT("node")));
    const bool Link = Action == TEXT("connect") || Action == TEXT("disconnect");
    if (!AddNode && !Node)
        return Fail(TEXT("Choose an existing node from Sound Cue inspection."));
    auto* Wave = Cast<USoundWave>(Load(S(Args, TEXT("wave"))));
    if ((Class == USoundNodeWavePlayer::StaticClass() || Action == TEXT("set_wave")) && !Wave)
        return Fail(TEXT("Choose a Sound Wave asset."));
    if (Action == TEXT("set_wave") && !Node->IsA<USoundNodeWavePlayer>())
        return Fail(TEXT("Choose a Wave Player node."));
    if (Action == TEXT("move_node") && (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y"))))
        return Fail(TEXT("Supply x and y."));
    if (!EnsureEditor())
        return Fail(TEXT("The Audio Editor graph implementation is unavailable."));

    UEdGraph* Graph = Cue->GetGraph();
    UEdGraphNode* EditorNode = Node ? Node->GetGraphNode() : nullptr;
    if (!AddNode && (!Graph || !EditorNode || EditorNode->GetGraph() != Graph))
        return Fail(TEXT("The node is missing its Sound Cue editor graph."));
    UEdGraphPin* Output = nullptr;
    UEdGraphPin* Input = nullptr;
    if (Link)
    {
        auto* Parent = CueNode(Cue, S(Args, TEXT("parent")));
        auto* Destination = B(Args, TEXT("root")) ? RootNode(Graph) : Parent ? Parent->GetGraphNode() : nullptr;
        Output = PinAt(EditorNode, EGPD_Output);
        Input = PinAt(Destination, EGPD_Input, Int(Args, TEXT("input")));
        if (!Output || !Input)
            return Fail(TEXT("Choose a source node and an existing input on its parent or cue root."));
        if (Action == TEXT("connect"))
        {
            if (Input->LinkedTo.Contains(Output))
                return FCyUEResult::Ok(AssetInfo(Cue));
            const auto Response = Graph->GetSchema()->CanCreateConnection(Output, Input);
            if (Response.Response == CONNECT_RESPONSE_DISALLOW)
                return Fail(Response.Message.ToString());
        }
        else if (!Input->LinkedTo.Contains(Output))
            return Fail(TEXT("The nodes are not linked on this input."));
    }

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "SoundCueGraph", "Edit Sound Cue graph"));
    Modify(Cue);
    if (!Graph)
    {
        Cue->CreateGraph();
        Graph = Cue->GetGraph();
    }
    Modify(Graph);
    if (AddNode)
    {
        Node = Cue->ConstructSoundNode<USoundNode>(Class, false);
        EditorNode = Node->GetGraphNode();
        if (auto* Player = Cast<USoundNodeWavePlayer>(Node))
        {
            Player->SetSoundWave(Wave);
            Player->bLooping = B(Args, TEXT("looping"));
        }
        EditorNode->NodePosX = Int(Args, TEXT("x"));
        EditorNode->NodePosY = Int(Args, TEXT("y"));
    }
    else if (Action == TEXT("set_wave"))
    {
        auto* Player = static_cast<USoundNodeWavePlayer*>(Node);
        Modify(Player);
        Player->SetSoundWave(Wave);
        if (Args->HasField(TEXT("looping")))
            Player->bLooping = B(Args, TEXT("looping"));
    }
    else if (Action == TEXT("move_node"))
    {
        Modify(EditorNode);
        EditorNode->NodePosX = Int(Args, TEXT("x"));
        EditorNode->NodePosY = Int(Args, TEXT("y"));
    }
    else if (Action == TEXT("remove_node"))
    {
        Modify(EditorNode);
        Modify(Node);
        Graph->GetSchema()->BreakNodeLinks(*EditorNode);
        Graph->RemoveNode(EditorNode);
        Cue->AllNodes.Remove(Node);
        Node = nullptr;
    }
    else if (Link)
    {
        Modify(EditorNode);
        Modify(Input->GetOwningNode());
        if (Action == TEXT("disconnect"))
            Graph->GetSchema()->BreakSinglePinLink(Output, Input);
        else if (!Graph->GetSchema()->TryCreateConnection(Output, Input))
        {
            Transaction.Cancel();
            return Fail(TEXT("Sound Cue schema refused the connection."));
        }
    }

    Cue->CompileSoundNodesFromGraphNodes();
    Cue->PostEditChange();
    Graph->NotifyGraphChanged();
    auto Reply = Edited(Cue);
    if (Node)
        Reply.Value->SetStringField(TEXT("node"), Node->GetName());
    return Reply;
}
}

void RegisterSoundCue()
{
    RegisterRead(TEXT("ue_sound_cue_inspect"), TEXT("Inspect Sound Cue nodes, wave assets, connections and volume/pitch."), Paging(), Inspect);
    RegisterEdit(TEXT("ue_sound_cue_edit"), TEXT("Add/remove/move a Sound Cue node, assign a wave, connect/disconnect a node or change the cue's mix."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"add_node\",\"remove_node\",\"move_node\",\"set_wave\",\"connect\",\"disconnect\",\"set_mix\"]},")
        TEXT("\"kind\":{\"type\":\"string\",\"enum\":[\"wave_player\",\"mixer\",\"random\",\"delay\"]},\"node\":")
        + Str() + TEXT(",\"parent\":") + Str() + TEXT(",\"wave\":") + Str() + TEXT(",\"input\":") + IndexField
        + TEXT(",\"looping\":{\"type\":\"boolean\"},\"root\":{\"type\":\"boolean\"},\"volume\":{\"type\":\"number\",\"minimum\":0,\"maximum\":10},")
          TEXT("\"pitch\":{\"type\":\"number\",\"minimum\":0.01,\"maximum\":10},") + Coordinates,
        Edit, TEXT(",\"action\""));
}
}
#else
void CyUESpecializedTools::RegisterSoundCue() {}
#endif
