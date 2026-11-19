#include "CyUESpecializedTools.h"

#if CYUE_WITH_CONTROL_RIG
#if __has_include("ControlRigEditorAsset.h")
#include "ControlRigEditorAsset.h"
#include "ControlRigRuntimeAsset.h"
#endif
#if __has_include("ControlRigBlueprintLegacy.h")
#include "ControlRigBlueprintLegacy.h"
#else
#include "ControlRigBlueprint.h"
#endif
#include "RigVMModel/RigVMController.h"
#include "RigVMModel/RigVMGraph.h"
#include "RigVMModel/RigVMLink.h"
#include "RigVMModel/RigVMNode.h"
#include "RigVMModel/RigVMPin.h"
#include "Units/RigUnit.h"

namespace CyUESpecializedTools
{
namespace
{
#if __has_include("ControlRigEditorAsset.h")
using FRigAsset = IRigVMEditorAssetInterface;

FRigAsset* RigEditorAsset(UObject* Object)
{
    if (auto* Runtime = Cast<UControlRigRuntimeAsset>(Object))
        return Cast<UControlRigEditorAsset>(Runtime->GetEditorOnlyData());
    if (auto* EditorAsset = Cast<UControlRigEditorAsset>(Object))
        return EditorAsset;
    return Cast<UControlRigBlueprint>(Object);
}
#else
using FRigAsset = UControlRigBlueprint;

FRigAsset* RigEditorAsset(UObject* Object)
{
    return Cast<UControlRigBlueprint>(Object);
}
#endif

TArray<URigVMGraph*> Models(FRigAsset* Rig)
{
#if ENGINE_MAJOR_VERSION == 4
    return Rig->Model ? TArray<URigVMGraph*>{Rig->Model} : TArray<URigVMGraph*>{};
#else
    return Rig->GetAllModels();
#endif
}

URigVMGraph* FindModel(FRigAsset* Rig, const FString& Name)
{
    if (Name.IsEmpty())
    {
#if ENGINE_MAJOR_VERSION == 4
        return Rig->Model;
#else
        return Rig->GetDefaultModel();
#endif
    }
    URigVMGraph* Found = nullptr;
    for (auto* Model : Models(Rig))
    {
        if (!Model || (Model->GetName() != Name && Model->GetPathName() != Name))
            continue;
        if (Found)
            return nullptr;
        Found = Model;
    }
    return Found;
}

void DescribePin(URigVMPin* Pin, FValues& Rows)
{
    if (!Pin || Rows.Num() >= 200)
        return;
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("pin"), Pin->GetPinPath());
    Row->SetStringField(TEXT("type"), Pin->GetCPPType());
    Row->SetNumberField(TEXT("direction"), static_cast<int32>(Pin->GetDirection()));
    Row->SetStringField(TEXT("default"), Pin->GetDefaultValue().Left(1024));
    Push(Rows, Row);
    for (auto* Child : Pin->GetSubPins())
        DescribePin(Child, Rows);
}

FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* Asset = Load(S(Args, TEXT("asset")));
    auto* Rig = RigEditorAsset(Asset);
    auto* Model = Rig ? FindModel(Rig, S(Args, TEXT("graph"))) : nullptr;
    if (!Model)
        return Fail(TEXT("Expected a Control Rig and an existing RigVM graph."));
    auto Reply = AssetInfo(Asset);
    FValues Graphs;
    for (auto* Other : Models(Rig))
        if (Other && Graphs.Num() < 200)
            Graphs.Add(MakeShared<FJsonValueString>(Other->GetPathName()));
    Reply->SetArrayField(TEXT("graphs"), Graphs);
    Reply->SetStringField(TEXT("graph"), Model->GetPathName());
    const auto& Nodes = Model->GetNodes();
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    FValues Rows;
    for (int32 Index = Offset; Index < Nodes.Num() && Rows.Num() < Limit; ++Index)
    {
        auto* Node = Nodes[Index];
        if (!Node)
            continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("node"), Node->GetName());
        Row->SetStringField(TEXT("class"), Node->GetClass()->GetPathName());
        Row->SetNumberField(TEXT("x"), Node->GetPosition().X);
        Row->SetNumberField(TEXT("y"), Node->GetPosition().Y);
        FValues Pins;
        for (auto* Pin : Node->GetPins())
            DescribePin(Pin, Pins);
        Row->SetArrayField(TEXT("pins"), Pins);
        Push(Rows, Row);
    }
    FValues Links;
    for (auto* Link : Model->GetLinks())
    {
        if (!Link || !Link->GetSourcePin() || !Link->GetTargetPin() || Links.Num() >= 200)
            continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("source"), Link->GetSourcePin()->GetPinPath());
        Row->SetStringField(TEXT("target"), Link->GetTargetPin()->GetPinPath());
        Push(Links, Row);
    }
    Reply->SetArrayField(TEXT("links"), Links);
    Reply->SetNumberField(TEXT("totalLinks"), Model->GetLinks().Num());
    AddPage(Reply, TEXT("nodes"), MoveTemp(Rows), Nodes.Num(), Offset);
    return FCyUEResult::Ok(Reply);
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* Asset = Load(S(Args, TEXT("asset")));
    auto* Rig = RigEditorAsset(Asset);
    auto* Model = Rig ? FindModel(Rig, S(Args, TEXT("graph"))) : nullptr;
    if (!Model)
        return Fail(TEXT("Expected a Control Rig and an existing RigVM graph."));
    const auto Problem = EditProblem(Asset);
    if (!Problem.IsEmpty())
        return Fail(Problem);
#if ENGINE_MAJOR_VERSION == 4
    auto* Controller = Rig->Controller;
#else
    auto* Controller = Rig->GetController(Model);
#endif
    if (!Controller)
        return Fail(TEXT("The RigVM controller is unavailable."));

    const auto Action = S(Args, TEXT("action"));
    const FString NodeName = S(Args, TEXT("node"));
    FString Created;
    bool Changed = false;
    if (Action == TEXT("add_unit"))
    {
        const auto StructPath = S(Args, TEXT("unit"));
        auto* Unit = Path(StructPath) ? LoadObject<UScriptStruct>(nullptr, *StructPath) : nullptr;
        if (!Unit || Unit == FRigUnit::StaticStruct() || !Unit->IsChildOf(FRigUnit::StaticStruct()))
            return Fail(TEXT("Choose a reflected Control Rig unit struct."));
        const FVector2D Position(Int(Args, TEXT("x")), Int(Args, TEXT("y")));
#if ENGINE_MAJOR_VERSION == 4
        auto* Node = Controller->AddStructNode(Unit, TEXT("Execute"), Position, NodeName, true);
#else
        auto* Node = Controller->AddUnitNodeFromStructPath(StructPath, TEXT("Execute"), Position, NodeName, true);
#endif
        Changed = Node != nullptr;
        if (Node)
            Created = Node->GetName();
    }
    else if (Action == TEXT("remove_node") || Action == TEXT("move_node"))
    {
        auto* Node = Model->FindNodeByName(FName(*NodeName));
        if (!Node)
            return Fail(TEXT("Choose a node from the selected RigVM graph."));
        if (Action == TEXT("remove_node"))
            Changed = Controller->RemoveNodeByName(Node->GetFName(), true);
        else
        {
            if (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y")))
                return Fail(TEXT("Supply x and y."));
            Changed = Controller->SetNodePositionByName(Node->GetFName(), FVector2D(Int(Args, TEXT("x")), Int(Args, TEXT("y"))), true);
        }
    }
    else if (Action == TEXT("set_pin"))
    {
        const auto PinPath = S(Args, TEXT("pin"));
        if (!Model->FindPin(PinPath) || !Args->HasField(TEXT("value")))
            return Fail(TEXT("Choose a pin from this model and its typed default text."));
        Changed = Controller->SetPinDefaultValue(PinPath, S(Args, TEXT("value")), false, true);
    }
    else
    {
        const auto Source = S(Args, TEXT("pin"));
        const auto Destination = S(Args, TEXT("targetPin"));
        if (!Model->FindPin(Source) || !Model->FindPin(Destination) || Source == Destination)
            return Fail(TEXT("Choose two distinct pins in the selected RigVM graph."));
        Changed = Action == TEXT("connect") ? Controller->AddLink(Source, Destination, true)
            : Controller->BreakLink(Source, Destination, true);
    }
    if (!Changed)
        return Fail(TEXT("RigVM refused the change or it would have no effect."));
    auto Reply = Edited(Asset);
    if (!Created.IsEmpty())
        Reply.Value->SetStringField(TEXT("node"), Created);
    return Reply;
}

FCyUEResult Compile(const FCyUEContext&, const FObject& Args)
{
    auto* Asset = Load(S(Args, TEXT("asset")));
    auto* Rig = RigEditorAsset(Asset);
    if (!Rig)
        return Fail(TEXT("Expected a Control Rig."));
    const auto Problem = EditProblem(Asset);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    Rig->RecompileVM();
    auto Reply = AssetInfo(Asset);
    Reply->SetBoolField(TEXT("compileRequested"), true);
    Reply->SetBoolField(TEXT("saved"), false);
    return FCyUEResult::Ok(Reply);
}
}

void RegisterControlRig()
{
    RegisterRead(TEXT("ue_control_rig_inspect"), TEXT("Inspect Control Rig VM graphs, nodes, pins, defaults and links."),
        TEXT("\"graph\":") + Str() + TEXT(",") + Paging(), Inspect);
    RegisterEdit(TEXT("ue_control_rig_edit"), TEXT("Use the RigVM controller to add a reflected rig unit, remove/move a node, set a pin default, or connect/disconnect pins."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"add_unit\",\"remove_node\",\"move_node\",\"set_pin\",\"connect\",\"disconnect\"]},")
        TEXT("\"graph\":") + Str() + TEXT(",\"node\":") + Str() + TEXT(",\"unit\":") + Str()
        + TEXT(",\"pin\":") + Str() + TEXT(",\"targetPin\":") + Str() + TEXT(",\"value\":") + Str() + TEXT(",") + Coordinates,
        Edit, TEXT(",\"action\""), true, TEXT("RigVM controller undo actions. Marks the rig dirty without saving."));
    RegisterEdit(TEXT("ue_control_rig_compile"), TEXT("Request Control Rig VM compilation."), {}, Compile,
        TEXT(""), false, TEXT("Compiler update without automatic save or an Undo guarantee."));
}
}
#else
void CyUESpecializedTools::RegisterControlRig() {}
#endif
