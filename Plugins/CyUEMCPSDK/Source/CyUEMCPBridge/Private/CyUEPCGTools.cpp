#include "CyUESpecializedTools.h"

#if CYUE_WITH_PCG
#include "Elements/PCGDensityFilter.h"
#include "PCGEdge.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "PCGSettings.h"
#include "ScopedTransaction.h"

namespace CyUESpecializedTools
{
namespace
{
UPCGNode* FindNode(UPCGGraph* Graph, const FString& Name)
{
    if (Name == Graph->GetInputNode()->GetName()) return Graph->GetInputNode();
    if (Name == Graph->GetOutputNode()->GetName()) return Graph->GetOutputNode();
    for (auto* Node : Graph->GetNodes())
        if (Node && Node->GetName() == Name)
            return Node;
    return nullptr;
}

bool Linked(const UPCGPin* Source, const UPCGPin* Target)
{
    for (const UPCGEdge* Edge : Source->Edges)
        if (Edge && Edge->GetOtherPin(Source) == Target)
            return true;
    return false;
}

bool WouldCycle(UPCGNode* Source, UPCGNode* Target)
{
    TArray<UPCGNode*> Pending{Target};
    TSet<UPCGNode*> Visited;
    while (Pending.Num())
    {
        auto* Next = Pending.Pop();
        if (Next == Source || Visited.Num() >= 10000)
            return true;
        if (!Next || Visited.Contains(Next))
            continue;
        Visited.Add(Next);
        for (const UPCGPin* Pin : Next->GetOutputPins())
            if (Pin)
                for (const UPCGEdge* Edge : Pin->Edges)
                    if (const auto* Other = Edge ? Edge->GetOtherPin(Pin) : nullptr)
                        Pending.Add(Other->Node);
    }
    return false;
}

FObject NodeInfo(UPCGNode* Node)
{
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("node"), Node->GetName());
    if (auto* Settings = Node->GetSettings())
    {
        Row->SetStringField(TEXT("settingsClass"), Settings->GetClass()->GetPathName());
        if (auto* Density = Cast<UPCGDensityFilterSettings>(Settings))
        {
            Row->SetNumberField(TEXT("lower"), Density->LowerBound);
            Row->SetNumberField(TEXT("upper"), Density->UpperBound);
            Row->SetBoolField(TEXT("invert"), Density->bInvertFilter);
        }
    }
    int32 X = 0, Y = 0;
    Node->GetNodePosition(X, Y);
    Row->SetNumberField(TEXT("x"), X);
    Row->SetNumberField(TEXT("y"), Y);
    const auto Ports = [](const auto& Pins)
    {
        FValues Rows;
        for (const UPCGPin* Pin : Pins)
        {
            if (!Pin || Rows.Num() == 200)
                continue;
            auto Port = MakeShared<FJsonObject>();
            Port->SetStringField(TEXT("pin"), Pin->Properties.Label.ToString());
            FValues Links;
            for (const UPCGEdge* Edge : Pin->Edges)
            {
                const auto* Other = Edge ? Edge->GetOtherPin(Pin) : nullptr;
                if (!Other || !Other->Node || Links.Num() >= 200)
                    continue;
                auto Link = MakeShared<FJsonObject>();
                Link->SetStringField(TEXT("node"), Other->Node->GetName());
                Link->SetStringField(TEXT("pin"), Other->Properties.Label.ToString());
                Push(Links, Link);
            }
            Port->SetArrayField(TEXT("links"), Links);
            Push(Rows, Port);
        }
        return Rows;
    };
    Row->SetArrayField(TEXT("inputs"), Ports(Node->GetInputPins()));
    Row->SetArrayField(TEXT("outputs"), Ports(Node->GetOutputPins()));
    return Row;
}

FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* Graph = Cast<UPCGGraph>(Load(S(Args, TEXT("asset"))));
    if (!Graph)
        return Fail(TEXT("Expected a PCG Graph asset."));
    auto Reply = AssetInfo(Graph);
    Reply->SetObjectField(TEXT("input"), NodeInfo(Graph->GetInputNode()));
    Reply->SetObjectField(TEXT("output"), NodeInfo(Graph->GetOutputNode()));
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    const auto& Nodes = Graph->GetNodes();
    FValues Rows;
    for (int32 Index = Offset; Index < Nodes.Num() && Rows.Num() < Limit; ++Index)
        if (Nodes[Index])
            Push(Rows, NodeInfo(Nodes[Index]));
    AddPage(Reply, TEXT("nodes"), MoveTemp(Rows), Nodes.Num(), Offset);
    return FCyUEResult::Ok(Reply);
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* Graph = Cast<UPCGGraph>(Load(S(Args, TEXT("asset"))));
    if (!Graph)
        return Fail(TEXT("Expected a PCG Graph, rather than a graph instance."));
    const auto Problem = EditProblem(Graph, true);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    const FString Action = S(Args, TEXT("action"));
    const bool Add = Action == TEXT("add_node");
    auto* Node = Add ? nullptr : FindNode(Graph, S(Args, TEXT("node")));
    if (!Add && !Node)
        return Fail(TEXT("Choose a node from PCG inspection."));
    if (Action == TEXT("remove_node") && !Graph->GetNodes().Contains(Node))
        return Fail(TEXT("Graph input and output nodes cannot be removed."));
    if (Action == TEXT("move_node") && (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y"))))
        return Fail(TEXT("Supply x and y."));

    UClass* Class = nullptr;
    if (Add)
    {
        const FString Name = S(Args, TEXT("settingsClass"));
        Class = Path(Name) ? LoadClass<UPCGSettings>(nullptr, *Name) : nullptr;
        if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
            return Fail(TEXT("Supply a concrete PCGSettings class object path, for example /Script/PCG.PCGDensityFilterSettings."));
    }

    UPCGNode* Target = nullptr;
    UPCGPin* SourcePin = nullptr;
    UPCGPin* TargetPin = nullptr;
    const bool Connection = Action == TEXT("connect") || Action == TEXT("disconnect");
    if (Connection)
    {
        Target = FindNode(Graph, S(Args, TEXT("targetNode")));
        SourcePin = Node->GetOutputPin(FName(*S(Args, TEXT("pin"))));
        TargetPin = Target ? Target->GetInputPin(FName(*S(Args, TEXT("targetPin")))) : nullptr;
        if (!SourcePin || !TargetPin)
            return Fail(TEXT("Use existing output and input labels from PCG inspection."));
        const bool Connected = Linked(SourcePin, TargetPin);
        if (Action == TEXT("connect"))
        {
            if (Connected)
                return FCyUEResult::Ok(AssetInfo(Graph));
            if (!SourcePin->IsCompatible(TargetPin) || !SourcePin->CanConnect(TargetPin)
                || !TargetPin->CanConnect(SourcePin) || WouldCycle(Node, Target))
                return Fail(TEXT("PCG pins are incompatible, full, or would form a cycle. Disconnect an existing edge explicitly."));
        }
        else if (!Connected)
            return Fail(TEXT("This edge does not exist."));
    }

    UPCGDensityFilterSettings* Filter = nullptr;
    double Lower = 0, Upper = 0;
    if (Action == TEXT("set_density"))
    {
        Filter = Cast<UPCGDensityFilterSettings>(Node->GetSettings());
        if (!Filter || !Filter->IsIn(Node))
            return Fail(TEXT("Choose a Density Filter with settings owned by this node."));
        Lower = Filter->LowerBound;
        Upper = Filter->UpperBound;
        Args->TryGetNumberField(TEXT("lower"), Lower);
        Args->TryGetNumberField(TEXT("upper"), Upper);
        if (Lower > Upper || (!Args->HasField(TEXT("lower")) && !Args->HasField(TEXT("upper")) && !Args->HasField(TEXT("invert"))))
            return Fail(TEXT("Provide density bounds in increasing order or invert."));
    }

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "PCGEdit", "Edit PCG graph"));
    Modify(Graph);
    if (Add)
    {
        UPCGSettings* Settings = nullptr;
        Node = Graph->AddNodeOfType(Class, Settings);
        if (!Node)
        {
            Transaction.Cancel();
            return Fail(TEXT("PCG failed to create the node."));
        }
        Node->SetNodePosition(Int(Args, TEXT("x")), Int(Args, TEXT("y")));
    }
    else if (Action == TEXT("remove_node"))
    {
        Graph->RemoveNode(Node);
        Node = nullptr;
    }
    else if (Action == TEXT("move_node"))
    {
        Modify(Node);
        Node->SetNodePosition(Int(Args, TEXT("x")), Int(Args, TEXT("y")));
    }
    else if (Connection)
    {
        if (Action == TEXT("connect"))
            Graph->AddEdge(Node, SourcePin->Properties.Label, Target, TargetPin->Properties.Label);
        else
            Graph->RemoveEdge(Node, SourcePin->Properties.Label, Target, TargetPin->Properties.Label);
        if (Linked(SourcePin, TargetPin) != (Action == TEXT("connect")))
        {
            Transaction.Cancel();
            return Fail(TEXT("PCG refused the requested edge change."));
        }
    }
    else if (Filter)
    {
        Modify(Filter);
        Filter->LowerBound = Lower;
        Filter->UpperBound = Upper;
        if (Args->HasField(TEXT("invert"))) Filter->bInvertFilter = B(Args, TEXT("invert"));
        Filter->PostEditChange();
    }

    auto Reply = Edited(Graph);
    if (Node)
        Reply.Value->SetObjectField(TEXT("node"), NodeInfo(Node));
    return Reply;
}
}

void RegisterPCG()
{
    RegisterRead(TEXT("ue_pcg_inspect"), TEXT("Inspect PCG graph nodes, settings, ports and edges."), Paging(), Inspect);
    const FString Bound = TEXT("{\"type\":\"number\",\"minimum\":0,\"maximum\":1}");
    RegisterEdit(TEXT("ue_pcg_edit"), TEXT("Add, move or remove PCG nodes, connect or disconnect edges, and adjust Density Filter bounds."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"add_node\",\"remove_node\",\"move_node\",\"connect\",\"disconnect\",\"set_density\"]},")
        TEXT("\"node\":") + Str() + TEXT(",\"settingsClass\":") + Str() + TEXT(",\"targetNode\":") + Str()
        + TEXT(",\"pin\":") + Str() + TEXT(",\"targetPin\":") + Str() + TEXT(",\"lower\":") + Bound + TEXT(",\"upper\":") + Bound
        + TEXT(",\"invert\":{\"type\":\"boolean\"},") + Coordinates, Edit, TEXT(",\"action\""));
}
}
#else
void CyUESpecializedTools::RegisterPCG() {}
#endif
