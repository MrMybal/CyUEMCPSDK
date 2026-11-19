#include "CyUESpecializedTools.h"

#if CYUE_WITH_METASOUND
#include "Metasound.h"
#include "MetasoundAssetBase.h"
#include "MetasoundFrontendController.h"
#include "MetasoundFrontendLiteral.h"
#include "MetasoundFrontendSearchEngine.h"
#include "MetasoundSource.h"
#include "ScopedTransaction.h"
#if ENGINE_MINOR_VERSION >= 5
#include "Editor.h"
#include "MetasoundEditorSubsystem.h"
#endif

namespace CyUESpecializedTools
{
namespace
{
using namespace Metasound::Frontend;

FMetasoundAssetBase* MetaSound(UObject* Asset)
{
    if (auto* Source = Cast<UMetaSoundSource>(Asset))
        return Source;
    return Cast<UMetaSoundPatch>(Asset);
}

FGuid Guid(const FObject& Args, const TCHAR* Key)
{
    FGuid Value;
    FGuid::Parse(S(Args, Key), Value);
    return Value;
}

void DescribeLiteral(const FMetasoundFrontendLiteral* Literal, const FObject& Row)
{
    if (!Literal)
        return;
    float Number;
    int32 Integer;
    bool Boolean;
    FString Text;
    if (Literal->TryGet(Number)) Row->SetNumberField(TEXT("value"), Number);
    else if (Literal->TryGet(Integer)) Row->SetNumberField(TEXT("value"), Integer);
    else if (Literal->TryGet(Boolean)) Row->SetBoolField(TEXT("value"), Boolean);
    else if (Literal->TryGet(Text)) Row->SetStringField(TEXT("value"), Text.Left(1024));
}

FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* Asset = Load(S(Args, TEXT("asset")));
    const auto* Meta = MetaSound(Asset);
    if (!Meta)
        return Fail(TEXT("Expected a MetaSound Source or Patch."));
    auto Graph = Meta->GetRootGraphHandle();
    if (!Graph->IsValid())
        return Fail(TEXT("The MetaSound has no valid root graph."));

    auto Reply = AssetInfo(Asset);
    Reply->SetBoolField(TEXT("preset"), Graph->GetGraphPresetOptions().bIsPreset);
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    int32 Total = 0;
    FValues Rows;
    Graph->IterateConstNodes([&](FConstNodeHandle Node)
    {
        if (!Node->IsValid() || Total++ < Offset || Rows.Num() >= Limit)
            return;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("node"), Id(Node->GetID()));
        Row->SetStringField(TEXT("name"), Node->GetNodeName().ToString());
        const auto& Class = Node->GetClassMetadata().GetClassName();
        Row->SetStringField(TEXT("class"), Class.GetFullName().ToString());
        Row->SetNumberField(TEXT("classType"), static_cast<int32>(Node->GetClassMetadata().GetType()));

        FValues Inputs;
        for (auto Port : Node->GetConstInputs())
        {
            if (!Port->IsValid() || Inputs.Num() >= 200)
                continue;
            auto Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("pin"), Id(Port->GetID()));
            Item->SetStringField(TEXT("name"), Port->GetName().ToString());
            Item->SetStringField(TEXT("type"), Port->GetDataType().ToString());
            DescribeLiteral(Port->GetLiteral(), Item);
            auto Source = Port->GetConnectedOutput();
            if (Source->IsValid())
            {
                Item->SetStringField(TEXT("sourceNode"), Id(Source->GetOwningNode()->GetID()));
                Item->SetStringField(TEXT("sourcePin"), Id(Source->GetID()));
            }
            Push(Inputs, Item);
        }

        FValues Outputs;
        for (auto Port : Node->GetConstOutputs())
        {
            if (!Port->IsValid() || Outputs.Num() >= 200)
                continue;
            auto Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("pin"), Id(Port->GetID()));
            Item->SetStringField(TEXT("name"), Port->GetName().ToString());
            Item->SetStringField(TEXT("type"), Port->GetDataType().ToString());
            Push(Outputs, Item);
        }
        Row->SetArrayField(TEXT("inputs"), Inputs);
        Row->SetArrayField(TEXT("outputs"), Outputs);
        Push(Rows, Row);
    });
    AddPage(Reply, TEXT("nodes"), MoveTemp(Rows), Total, Offset);
    return FCyUEResult::Ok(Reply);
}

bool ReadLiteral(FName Type, const FObject& Args, FMetasoundFrontendLiteral& Literal)
{
    const auto* Input = Args->Values.Find(TEXT("value"));
    if (!Input || !Input->IsValid())
        return false;

    const auto& Value = **Input;
    if (Type == TEXT("Bool") && Value.Type == EJson::Boolean)
        Literal.Set(Value.AsBool());
    else if (Type == TEXT("String") && Value.Type == EJson::String && Value.AsString().Len() <= 1024)
        Literal.Set(Value.AsString());
    else if (Value.Type == EJson::Number)
    {
        const double Number = Value.AsNumber();
        if (!FMath::IsFinite(Number) || FMath::Abs(Number) > 1000000000.0)
            return false;
        if (Type == TEXT("Float"))
            Literal.Set(static_cast<float>(Number));
        else if (Type == TEXT("Int32") && Number == static_cast<int32>(Number))
            Literal.Set(static_cast<int32>(Number));
        else
            return false;
    }
    else
        return false;
    return true;
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* Asset = Load(S(Args, TEXT("asset")));
    auto* Meta = MetaSound(Asset);
    if (!Meta)
        return Fail(TEXT("Expected a MetaSound Source or Patch."));
    if (!Asset->IsAsset())
        return Fail(TEXT("Choose a MetaSound asset from the Content Browser. Runtime graph instances are not editable here."));
    const auto Problem = EditProblem(Asset, true);
    if (!Problem.IsEmpty())
        return Fail(Problem);

    auto Graph = Meta->GetRootGraphHandle();
    if (!Graph->IsValid() || Graph->GetGraphPresetOptions().bIsPreset)
        return Fail(TEXT("Choose an editable MetaSound graph, rather than a preset."));
#if ENGINE_MINOR_VERSION >= 5
    auto* Subsystem = GEditor->GetEditorSubsystem<UMetaSoundEditorSubsystem>();
    if (!Subsystem)
        return Fail(TEXT("The MetaSound editor subsystem is unavailable."));
#endif

    const auto Action = S(Args, TEXT("action"));
    const bool Add = Action == TEXT("add_node");
    auto Node = Graph->GetNodeWithID(Guid(Args, TEXT("node")));
    if (!Add && !Node->IsValid())
        return Fail(TEXT("Choose a valid node GUID from inspection."));
    if (Action == TEXT("remove_node") && Node->GetClassMetadata().GetType() != EMetasoundFrontendClassType::External)
        return Fail(TEXT("Removal is limited to standard processing nodes."));

    FMetasoundFrontendClass NodeClass;
    if (Add)
    {
        const FName Name(*S(Args, TEXT("name")));
        const FMetasoundFrontendClassName Key(FName(*S(Args, TEXT("namespace"))), Name, FName(*S(Args, TEXT("variant"))));
        if (Name.IsNone() || !ISearchEngine::Get().FindClassWithHighestVersion(Key, NodeClass)
            || NodeClass.Metadata.GetType() != EMetasoundFrontendClassType::External)
            return Fail(TEXT("Supply the namespace, name and variant of a registered external MetaSound node class."));
    }

    const bool Connect = Action == TEXT("connect");
    const bool Disconnect = Action == TEXT("disconnect");
    const bool SetDefault = Action == TEXT("set_default");
    const bool ClearDefault = Action == TEXT("clear_default");
    FMetasoundFrontendLiteral Literal;
    auto Input = Node->GetInputWithID(Guid(Args, TEXT("pin")));
    auto Source = Graph->GetNodeWithID(Guid(Args, TEXT("sourceNode")));
    auto Output = Source->GetOutputWithID(Guid(Args, TEXT("sourcePin")));
    if (Connect || Disconnect || SetDefault || ClearDefault)
    {
        if (!Input->IsValid())
            return Fail(TEXT("Choose a valid input pin GUID."));
        const bool Connected = Input->GetConnectedOutput()->IsValid();
        if (Connect && (!Output->IsValid() || Source->GetID() == Node->GetID()
            || Connected || Input->GetDataType() != Output->GetDataType()))
            return Fail(TEXT("Choose a compatible output on a distinct node and an unconnected input."));
        if (Disconnect && !Connected)
            return Fail(TEXT("The chosen input is not connected."));
        if ((SetDefault || ClearDefault) && Connected)
            return Fail(TEXT("Disconnect the input before adjusting its default."));
        if (SetDefault && !ReadLiteral(Input->GetDataType(), Args, Literal))
            return Fail(TEXT("Use a primitive literal matching the pin type: Float, Int32, Bool or String."));
    }
    if (Action == TEXT("move_node") && (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y"))))
        return Fail(TEXT("Supply x and y."));

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MetaSoundEdit", "Edit MetaSound graph"));
    Modify(Asset);
    bool Changed = true;
    if (Add)
    {
        Node = Graph->AddNode(NodeClass.Metadata);
        Changed = Node->IsValid();
    }
    else if (Action == TEXT("remove_node"))
        Changed = Graph->RemoveNode(*Node);
    else if (Connect)
        Changed = Input->Connect(*Output);
    else if (Disconnect)
        Changed = Input->Disconnect();
    else if (SetDefault)
        Input->SetLiteral(Literal);
    else if (ClearDefault)
        Changed = Input->ClearLiteral();

    if (Changed && (Add || Action == TEXT("move_node")))
    {
        auto Style = Node->GetNodeStyle();
        const FVector2D Position(Int(Args, TEXT("x")), Int(Args, TEXT("y")));
        if (Style.Display.Locations.IsEmpty())
            Style.Display.Locations.Add(FGuid::NewGuid(), Position);
        else
            for (auto& Location : Style.Display.Locations)
                Location.Value = Position;
        Node->SetNodeStyle(Style);
    }
    if (!Changed)
    {
        Transaction.Cancel();
        return Fail(TEXT("MetaSound frontend refused the operation."));
    }

#if ENGINE_MINOR_VERSION >= 5
    Subsystem->RegisterGraphWithFrontend(*Asset, true);
#else
    Meta->RegisterGraphWithFrontend();
#endif
    auto Reply = Edited(Asset);
    if (Add)
        Reply.Value->SetStringField(TEXT("node"), Id(Node->GetID()));
    return Reply;
}
}

void RegisterMetaSound()
{
    RegisterRead(TEXT("ue_metasound_inspect"), TEXT("Inspect the root MetaSound graph nodes, connections and primitive input defaults."), Paging(), Inspect);
    RegisterEdit(TEXT("ue_metasound_edit"), TEXT("Add a registered MetaSound processing node, move/remove nodes, connect inputs or edit primitive defaults."),
        TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"add_node\",\"remove_node\",\"move_node\",\"connect\",\"disconnect\",\"set_default\",\"clear_default\"]},")
        TEXT("\"node\":") + Str() + TEXT(",\"pin\":") + Str() + TEXT(",\"sourceNode\":") + Str() + TEXT(",\"sourcePin\":") + Str()
        + TEXT(",\"namespace\":") + Str() + TEXT(",\"name\":") + Str() + TEXT(",\"variant\":") + Str()
        + TEXT(",\"value\":{},") + Coordinates, Edit, TEXT(",\"action\""));
}
}
#else
void CyUESpecializedTools::RegisterMetaSound() {}
#endif
