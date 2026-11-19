#include "CyUEMaterialTools.h"
#include "CyUEEditorToolSupport.h"

#if CYUE_WITH_MATERIAL_EDITOR
#include "Algo/Find.h"
#include "Editor.h"
#include "Engine/Texture.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"

namespace CyUEMaterialTools
{
namespace
{
using namespace CyUEEditorToolSupport;

const FName Owner(TEXT("CyUEMCPBridge.MaterialTools"));

struct FRootInput
{
    const TCHAR* Name;
    EMaterialProperty Property;
};

const FRootInput RootInputs[] = {
    {TEXT("base_color"), MP_BaseColor},
    {TEXT("metallic"), MP_Metallic},
    {TEXT("specular"), MP_Specular},
    {TEXT("roughness"), MP_Roughness},
    {TEXT("emissive_color"), MP_EmissiveColor},
    {TEXT("opacity"), MP_Opacity},
    {TEXT("opacity_mask"), MP_OpacityMask},
    {TEXT("normal"), MP_Normal},
    {TEXT("world_position_offset"), MP_WorldPositionOffset},
    {TEXT("ambient_occlusion"), MP_AmbientOcclusion},
    {TEXT("material_attributes"), MP_MaterialAttributes},
};

// UE4 stores the array on the material. UE5 exposes a view of its editor data.
template <typename T>
auto Expressions(T* Material, int) -> decltype(Material->GetExpressions())
{
    return Material->GetExpressions();
}

template <typename T>
auto Expressions(T* Material, long) -> decltype((Material->Expressions))
{
    return Material->Expressions;
}

template <typename T>
auto IsNested(const T* Node, int) -> decltype(bool(Node->SubgraphExpression))
{
    return Node->SubgraphExpression != nullptr;
}

bool IsNested(const UMaterialExpression*, long)
{
    return false;
}

bool IsGraphNode(UMaterial* Material, UMaterialExpression* Node)
{
    return IsValid(Node) && Node->GetOuter() == Material && !IsNested(Node, 0);
}

UMaterialExpression* FindNode(UMaterial* Material, const FString& Name)
{
    for (UMaterialExpression* Node : Expressions(Material, 0))
    {
        if (IsGraphNode(Material, Node) && Node->GetName() == Name)
            return Node;
    }
    return nullptr;
}

FString EditRefusal(UMaterialInterface* Asset)
{
    if (!GEditor || GEditor->PlayWorld || GEditor->bIsSimulatingInEditor)
        return TEXT("Material editing requires an idle Unreal editor.");

    if (Asset->GetOutermost()->HasAnyPackageFlags(PKG_Cooked)
        || Asset->GetPathName().StartsWith(TEXT("/Engine/")))
        return TEXT("Use an editable material in the project or one of its plugins.");

    auto* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
    if (Editors && Editors->FindEditorForAsset(Asset, false))
        return TEXT("Close the asset editor before editing the material through this tool. Apply any pending changes first.");

    return {};
}

int32 PageLimit(const FObject& Args)
{
    return Args->HasField(TEXT("limit")) ? Args->GetIntegerField(TEXT("limit")) : 50;
}

FValues ColorValue(const FLinearColor& Color)
{
    return {MakeShared<FJsonValueNumber>(Color.R), MakeShared<FJsonValueNumber>(Color.G),
        MakeShared<FJsonValueNumber>(Color.B), MakeShared<FJsonValueNumber>(Color.A)};
}

FLinearColor ReadColor(const FObject& Args)
{
    const auto& Color = Args->GetArrayField(TEXT("color"));
    return FLinearColor(Color[0]->AsNumber(), Color[1]->AsNumber(), Color[2]->AsNumber(), Color[3]->AsNumber());
}

struct FNodeKind
{
    const TCHAR* Name;
    UClass* (*Class)();
};

const FNodeKind NodeKinds[] = {
    {TEXT("constant"), &UMaterialExpressionConstant::StaticClass},
    {TEXT("scalar_parameter"), &UMaterialExpressionScalarParameter::StaticClass},
    {TEXT("vector_parameter"), &UMaterialExpressionVectorParameter::StaticClass},
    {TEXT("add"), &UMaterialExpressionAdd::StaticClass},
    {TEXT("multiply"), &UMaterialExpressionMultiply::StaticClass},
};

const FNodeKind* KindFor(UClass* Class)
{
    for (const auto& Kind : NodeKinds)
        if (Kind.Class() == Class)
            return &Kind;
    return nullptr;
}

UClass* ClassFor(const FString& Name)
{
    for (const auto& Kind : NodeKinds)
        if (Name == Kind.Name)
            return Kind.Class();
    return nullptr;
}

void DescribeLink(UMaterial* Material, FExpressionInput* Input, const FObject& Row)
{
    if (Input && IsGraphNode(Material, Input->Expression))
    {
        Row->SetStringField(TEXT("sourceNode"), Input->Expression->GetName());
        Row->SetNumberField(TEXT("sourceOutput"), Input->OutputIndex);
    }
    Row->SetBoolField(TEXT("connected"), Input && Input->Expression != nullptr);
}

FObject DescribeNode(UMaterial* Material, UMaterialExpression* Node)
{
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("node"), Node->GetName());
    Row->SetStringField(TEXT("class"), Node->GetClass()->GetPathName());
    Row->SetNumberField(TEXT("x"), Node->MaterialExpressionEditorX);
    Row->SetNumberField(TEXT("y"), Node->MaterialExpressionEditorY);
    if (const auto* Kind = KindFor(Node->GetClass()))
    {
        Row->SetStringField(TEXT("kind"), Kind->Name);
        if (auto* Constant = Cast<UMaterialExpressionConstant>(Node))
            Row->SetNumberField(TEXT("value"), Constant->R);
        else if (auto* Scalar = Cast<UMaterialExpressionScalarParameter>(Node))
        {
            Row->SetStringField(TEXT("parameter"), Scalar->ParameterName.ToString());
            Row->SetNumberField(TEXT("value"), Scalar->DefaultValue);
        }
        else if (auto* Vector = Cast<UMaterialExpressionVectorParameter>(Node))
        {
            Row->SetStringField(TEXT("parameter"), Vector->ParameterName.ToString());
            Row->SetArrayField(TEXT("color"), ColorValue(Vector->DefaultValue));
        }
    }

    FValues Inputs;
    for (int32 Index = 0; Index < 200; ++Index)
    {
        auto* Input = Node->GetInput(Index);
        if (!Input)
            break;
        auto Port = MakeShared<FJsonObject>();
        Port->SetNumberField(TEXT("index"), Index);
        Port->SetStringField(TEXT("name"), Node->GetInputName(Index).ToString());
        DescribeLink(Material, Input, Port);
        Push(Inputs, Port);
    }

    FValues Outputs;
    const auto& NodeOutputs = Node->GetOutputs();
    for (int32 Index = 0; Index < FMath::Min(NodeOutputs.Num(), 200); ++Index)
    {
        auto Port = MakeShared<FJsonObject>();
        Port->SetNumberField(TEXT("index"), Index);
        Port->SetStringField(TEXT("name"), NodeOutputs[Index].OutputName.ToString());
        Push(Outputs, Port);
    }

    Row->SetArrayField(TEXT("inputs"), Inputs);
    Row->SetArrayField(TEXT("outputs"), Outputs);
    return Row;
}

FCyUEResult InspectGraph(const FCyUEContext&, const FObject& Args)
{
    auto* Material = Cast<UMaterial>(Load(S(Args, TEXT("material"))));
    if (!Material)
        return Fail(TEXT("Expected a base Material asset path. Use the instance tool for Material Instances."));

    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("material"), Material->GetPathName());
    Result->SetBoolField(TEXT("dirty"), Material->GetOutermost()->IsDirty());

    const int32 Offset = Args->HasField(TEXT("offset")) ? Args->GetIntegerField(TEXT("offset")) : 0;
    const int32 Limit = PageLimit(Args);
    FValues Nodes;
    int32 Total = 0;
    for (UMaterialExpression* Node : Expressions(Material, 0))
    {
        if (IsGraphNode(Material, Node) && Total++ >= Offset && Nodes.Num() < Limit)
            Push(Nodes, DescribeNode(Material, Node));
    }

    FValues Roots;
    for (const auto& Root : RootInputs)
    {
        auto* Input = Material->GetExpressionInputForProperty(Root.Property);
        if (!Input)
            continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("property"), Root.Name);
        Row->SetBoolField(TEXT("active"), Material->IsPropertyActiveInEditor(Root.Property));
        DescribeLink(Material, Input, Row);
        Push(Roots, Row);
    }

    Result->SetNumberField(TEXT("total"), Total);
    Result->SetNumberField(TEXT("offset"), Offset);
    Result->SetArrayField(TEXT("nodes"), Nodes);
    Result->SetArrayField(TEXT("rootInputs"), Roots);
    return FCyUEResult::Ok(Result);
}

FObject EditResult(UMaterialInterface* Asset)
{
    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("asset"), Asset->GetPathName());
    Result->SetBoolField(TEXT("dirty"), Asset->GetOutermost()->IsDirty());
    Result->SetBoolField(TEXT("saved"), false);
    return Result;
}

FString ValidateParameterName(UMaterial* Material, const FString& Name)
{
    if (Name.IsEmpty() || FName(*Name).IsNone() || Name.TrimStartAndEnd() != Name)
        return TEXT("Supply a nonempty parameter name without leading or trailing whitespace.");
    for (UMaterialExpression* Node : Expressions(Material, 0))
    {
        if (IsValid(Node) && Node->HasAParameterName() && Node->GetParameterName() == FName(*Name))
            return TEXT("This material already has a parameter with that name.");
    }
    return {};
}

bool IsScalar(UClass* Class)
{
    return Class == UMaterialExpressionConstant::StaticClass()
        || Class == UMaterialExpressionScalarParameter::StaticClass();
}

void SetNodeValue(UMaterialExpression* Node, const FObject& Args)
{
    if (auto* Constant = Cast<UMaterialExpressionConstant>(Node))
        Constant->R = Args->GetNumberField(TEXT("value"));
    else if (auto* Scalar = Cast<UMaterialExpressionScalarParameter>(Node))
        Scalar->DefaultValue = Args->GetNumberField(TEXT("value"));
    else if (auto* Vector = Cast<UMaterialExpressionVectorParameter>(Node))
        Vector->DefaultValue = ReadColor(Args);
}

FCyUEResult AddNode(UMaterial* Material, const FObject& Args)
{
    UClass* Class = ClassFor(S(Args, TEXT("kind")));
    if (!Class)
        return Fail(TEXT("Use constant, scalar_parameter, vector_parameter, add or multiply."));

    const bool Scalar = IsScalar(Class);
    const bool Vector = Class == UMaterialExpressionVectorParameter::StaticClass();
    const bool Parameter = Vector || Class == UMaterialExpressionScalarParameter::StaticClass();
    if (Scalar != Args->HasField(TEXT("value")) || Vector != Args->HasField(TEXT("color"))
        || Parameter != Args->HasField(TEXT("parameter")))
        return Fail(TEXT("A constant needs value; scalar_parameter needs parameter and value; vector_parameter needs parameter and color."));

    const FString Name = S(Args, TEXT("parameter"));
    if (Parameter)
    {
        const auto Error = ValidateParameterName(Material, Name);
        if (!Error.IsEmpty())
            return Fail(Error);
    }

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialAddNode", "Add material expression"));
    Material->SetFlags(RF_Transactional);
    Material->Modify();
    auto* Node = UMaterialEditingLibrary::CreateMaterialExpression(Material, Class,
        Args->HasField(TEXT("x")) ? Args->GetIntegerField(TEXT("x")) : 0,
        Args->HasField(TEXT("y")) ? Args->GetIntegerField(TEXT("y")) : 0);
    if (!Node)
    {
        Transaction.Cancel();
        return FCyUEResult::Error(TEXT("MaterialEditFailed"), TEXT("Unreal could not create the material expression."));
    }

    Node->Modify();
    if (Parameter)
    {
        Node->SetParameterName(FName(*Name));
        Material->BuildEditorParameterList();
    }
    SetNodeValue(Node, Args);
    Material->PostEditChange();
    auto Result = EditResult(Material);
    Result->SetObjectField(TEXT("node"), DescribeNode(Material, Node));
    return FCyUEResult::Ok(Result);
}

// Material expressions point upstream. Reject loops before applying the new input.
bool CanConnect(UMaterialExpression* Source, UMaterialExpression* Target)
{
    TArray<UMaterialExpression*> Pending{Source};
    TSet<UMaterialExpression*> Seen;
    while (Pending.Num() > 0)
    {
        auto* Node = Pending.Pop();
        if (Node == Target || Seen.Num() >= 10000)
            return false;
        if (Seen.Contains(Node))
            continue;
        Seen.Add(Node);
        for (int32 Index = 0; auto* Input = Node->GetInput(Index); ++Index)
        {
            if (IsValid(Input->Expression) && !Seen.Contains(Input->Expression))
                Pending.Add(Input->Expression);
        }
    }
    return true;
}

FCyUEResult EditLink(UMaterial* Material, const FObject& Args, bool Connect)
{
    FExpressionInput* Input = nullptr;
    UMaterialExpression* Target = nullptr;
    const FString Property = S(Args, TEXT("property"));
    if (!Property.IsEmpty())
    {
        if (Args->HasField(TEXT("node")) || Args->HasField(TEXT("input")))
            return Fail(TEXT("Use a material property or a node/input pair."));
        for (const auto& Root : RootInputs)
        {
            if (Property == Root.Name && Material->IsPropertyActiveInEditor(Root.Property))
                Input = Material->GetExpressionInputForProperty(Root.Property);
        }
    }
    else if (Args->HasField(TEXT("input")))
    {
        Target = FindNode(Material, S(Args, TEXT("node")));
        if (Target)
            Input = Target->GetInput(Args->GetIntegerField(TEXT("input")));
    }
    if (!Input)
        return Fail(TEXT("Choose an active material property or a top-level node and input from ue_material_inspect."));

    UMaterialExpression* Source = nullptr;
    int32 Output = 0;
    if (Connect)
    {
        Source = FindNode(Material, S(Args, TEXT("sourceNode")));
        if (!Args->HasField(TEXT("sourceOutput")))
            return Fail(TEXT("Choose a sourceOutput index from ue_material_inspect."));
        Output = Args->GetIntegerField(TEXT("sourceOutput"));
        if (!Source || !Source->GetOutputs().IsValidIndex(Output))
            return Fail(TEXT("Choose a sourceNode and sourceOutput from the same material."));
        if (Target && !CanConnect(Source, Target))
            return Fail(TEXT("The connection would form a graph cycle or exceeds the traversal limit."));
    }

    if (Input->Expression != Source || (Source && Input->OutputIndex != Output))
    {
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialEditConnection", "Edit material connection"));
        Material->SetFlags(RF_Transactional);
        Material->Modify();
        if (Target)
        {
            Target->SetFlags(RF_Transactional);
            Target->Modify();
        }
        if (Source)
            Input->Connect(Output, Source);
        else
            Input->Expression = nullptr;
        Material->PostEditChange();
    }

    auto Result = EditResult(Material);
    DescribeLink(Material, Input, Result);
    return FCyUEResult::Ok(Result);
}

FCyUEResult EditGraph(const FCyUEContext&, const FObject& Args)
{
    auto* Material = Cast<UMaterial>(Load(S(Args, TEXT("material"))));
    if (!Material)
        return Fail(TEXT("Expected a base Material asset path."));
    const auto Error = EditRefusal(Material);
    if (!Error.IsEmpty())
        return Fail(Error);

    const auto Action = S(Args, TEXT("action"));
    if (Action == TEXT("add_node"))
        return AddNode(Material, Args);
    if (Action == TEXT("connect") || Action == TEXT("disconnect"))
        return EditLink(Material, Args, Action == TEXT("connect"));

    auto* Node = FindNode(Material, S(Args, TEXT("node")));
    if (!Node)
        return Fail(TEXT("Choose a top-level node from ue_material_inspect."));

    if (Action == TEXT("move_node"))
    {
        if (!Args->HasField(TEXT("x")) || !Args->HasField(TEXT("y")))
            return Fail(TEXT("Moving a node requires x and y."));
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialMoveNode", "Move material expression"));
        Node->SetFlags(RF_Transactional);
        Node->Modify();
        Node->MaterialExpressionEditorX = Args->GetIntegerField(TEXT("x"));
        Node->MaterialExpressionEditorY = Args->GetIntegerField(TEXT("y"));
        Material->MarkPackageDirty();
    }
    else if (Action == TEXT("set_value"))
    {
        auto* Class = Node->GetClass();
        const bool Scalar = IsScalar(Class);
        const bool Vector = Class == UMaterialExpressionVectorParameter::StaticClass();
        if ((!Scalar && !Vector) || Scalar != Args->HasField(TEXT("value")) || Vector != Args->HasField(TEXT("color")))
            return Fail(TEXT("Use value for a constant or scalar parameter, or color for a vector parameter."));
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialSetValue", "Set material expression value"));
        Material->SetFlags(RF_Transactional);
        Material->Modify();
        Node->SetFlags(RF_Transactional);
        Node->Modify();
        SetNodeValue(Node, Args);
        Material->PostEditChange();
    }
    else if (Action == TEXT("remove_node"))
    {
        if (!KindFor(Node->GetClass()))
            return Fail(TEXT("Removal is limited to supported basic expression kinds."));
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialRemoveNode", "Remove material expression"));
        Material->SetFlags(RF_Transactional);
        Material->Modify();
        Node->SetFlags(RF_Transactional);
        Node->Modify();
        for (UMaterialExpression* Other : Expressions(Material, 0))
        {
            if (!IsValid(Other) || Other == Node)
                continue;
            for (int32 Index = 0; auto* Input = Other->GetInput(Index); ++Index)
            {
                if (Input->Expression == Node)
                {
                    Other->SetFlags(RF_Transactional);
                    Other->Modify();
                }
            }
        }
        UMaterialEditingLibrary::DeleteMaterialExpression(Material, Node);
        Material->PostEditChange();
        return FCyUEResult::Ok(EditResult(Material));
    }
    else
        return Fail(TEXT("Unsupported material graph action."));

    auto Result = EditResult(Material);
    Result->SetObjectField(TEXT("node"), DescribeNode(Material, Node));
    return FCyUEResult::Ok(Result);
}

FCyUEResult Recompile(const FCyUEContext&, const FObject& Args)
{
    auto* Material = Cast<UMaterial>(Load(S(Args, TEXT("material"))));
    if (!Material)
        return Fail(TEXT("Expected a base Material asset path."));
    const auto Error = EditRefusal(Material);
    if (!Error.IsEmpty())
        return Fail(Error);
    FValues Diagnostics;
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8
    for (const auto& Message : UMaterialEditingLibrary::RecompileMaterial(Material))
        Diagnostics.Add(MakeShared<FJsonValueString>(Message));
#else
    UMaterialEditingLibrary::RecompileMaterial(Material);
#endif
    auto Result = EditResult(Material);
    Result->SetBoolField(TEXT("compileRequested"), true);
    Result->SetBoolField(TEXT("immediateDiagnosticsAvailable"), ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8);
    Result->SetArrayField(TEXT("diagnostics"), Diagnostics);
    return FCyUEResult::Ok(Result);
}

enum class EParameterKind { Scalar, Vector, Texture };
struct FParameterType
{
    const TCHAR* Name;
    EParameterKind Kind;
};

const FParameterType ParameterTypes[] = {
    {TEXT("scalar"), EParameterKind::Scalar},
    {TEXT("vector"), EParameterKind::Vector},
    {TEXT("texture"), EParameterKind::Texture},
};

void GetParameterInfos(UMaterialInterface* Asset, EParameterKind Kind, TArray<FMaterialParameterInfo>& Infos)
{
    TArray<FGuid> Ids;
    switch (Kind)
    {
    case EParameterKind::Scalar: Asset->GetAllScalarParameterInfo(Infos, Ids); break;
    case EParameterKind::Vector: Asset->GetAllVectorParameterInfo(Infos, Ids); break;
    case EParameterKind::Texture: Asset->GetAllTextureParameterInfo(Infos, Ids); break;
    }
}

bool HasLocalOverride(const UMaterialInstanceConstant* Instance, EParameterKind Kind, const FMaterialParameterInfo& Info)
{
    const auto Matches = [&Info](const auto& Value) { return Value.ParameterInfo == Info; };
    switch (Kind)
    {
    case EParameterKind::Scalar: return Instance->ScalarParameterValues.ContainsByPredicate(Matches);
    case EParameterKind::Vector: return Instance->VectorParameterValues.ContainsByPredicate(Matches);
    case EParameterKind::Texture: return Instance->TextureParameterValues.ContainsByPredicate(Matches);
    }
    return false;
}

FObject DescribeParameter(UMaterialInstanceConstant* Instance, const FParameterType& Type, const FMaterialParameterInfo& Info)
{
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("parameter"), Info.Name.ToString());
    Row->SetStringField(TEXT("type"), Type.Name);
    Row->SetStringField(TEXT("association"), Info.Association == EMaterialParameterAssociation::GlobalParameter
        ? TEXT("global") : Info.Association == EMaterialParameterAssociation::LayerParameter ? TEXT("layer") : TEXT("blend"));
    Row->SetNumberField(TEXT("index"), Info.Index);
    const FHashedMaterialParameterInfo Key(Info);
    switch (Type.Kind)
    {
    case EParameterKind::Scalar:
    {
        float Value;
        if (Instance->GetScalarParameterValue(Key, Value))
            Row->SetNumberField(TEXT("value"), Value);
        break;
    }
    case EParameterKind::Vector:
    {
        FLinearColor Color;
        if (Instance->GetVectorParameterValue(Key, Color))
            Row->SetArrayField(TEXT("color"), ColorValue(Color));
        break;
    }
    case EParameterKind::Texture:
    {
        UTexture* Texture = nullptr;
        if (Instance->GetTextureParameterValue(Key, Texture) && Texture)
            Row->SetStringField(TEXT("texture"), Texture->GetPathName());
        break;
    }
    }
    Row->SetBoolField(TEXT("overridden"), HasLocalOverride(Instance, Type.Kind, Info));
    return Row;
}

FCyUEResult InspectInstance(const FCyUEContext&, const FObject& Args)
{
    auto* Instance = Cast<UMaterialInstanceConstant>(Load(S(Args, TEXT("instance"))));
    if (!Instance)
        return Fail(TEXT("Expected a MaterialInstanceConstant asset path."));

    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("instance"), Instance->GetPathName());
    if (Instance->Parent)
        Result->SetStringField(TEXT("parent"), Instance->Parent->GetPathName());

    const int32 Offset = Args->HasField(TEXT("offset")) ? Args->GetIntegerField(TEXT("offset")) : 0;
    const int32 Limit = PageLimit(Args);
    const FString Filter = S(Args, TEXT("filter"));
    int32 Total = 0;
    FValues Rows;
    for (const auto& Type : ParameterTypes)
    {
        TArray<FMaterialParameterInfo> Infos;
        GetParameterInfos(Instance, Type.Kind, Infos);
        for (const auto& Info : Infos)
        {
            if (Info.Name.ToString().Contains(Filter) && Total++ >= Offset && Rows.Num() < Limit)
                Push(Rows, DescribeParameter(Instance, Type, Info));
        }
    }
    Result->SetNumberField(TEXT("total"), Total);
    Result->SetNumberField(TEXT("offset"), Offset);
    Result->SetArrayField(TEXT("parameters"), Rows);
    return FCyUEResult::Ok(Result);
}

FCyUEResult EditInstanceParameter(const FCyUEContext&, const FObject& Args)
{
    auto* Instance = Cast<UMaterialInstanceConstant>(Load(S(Args, TEXT("instance"))));
    if (!Instance || !Instance->Parent)
        return Fail(TEXT("Expected a MaterialInstanceConstant asset with a parent."));
    const auto Error = EditRefusal(Instance);
    if (!Error.IsEmpty())
        return Fail(Error);

    const auto TypeName = S(Args, TEXT("type"));
    const auto* Type = Algo::FindByPredicate(ParameterTypes, [&TypeName](const FParameterType& Candidate)
    {
        return TypeName == Candidate.Name;
    });
    if (!Type)
        return Fail(TEXT("Use scalar, vector or texture."));

    const FString Name = S(Args, TEXT("parameter"));
    const FMaterialParameterInfo Key(FName(*Name), EMaterialParameterAssociation::GlobalParameter, INDEX_NONE);
    TArray<FMaterialParameterInfo> Infos;
    GetParameterInfos(Instance->Parent, Type->Kind, Infos);
    if (!Infos.Contains(Key))
        return Fail(TEXT("The parent does not expose a global parameter with this name and type."));

    const bool Scalar = Type->Kind == EParameterKind::Scalar;
    const bool Vector = Type->Kind == EParameterKind::Vector;
    const bool Texture = Type->Kind == EParameterKind::Texture;
    const bool Set = S(Args, TEXT("action")) == TEXT("set");
    if ((Set && Scalar) != Args->HasField(TEXT("value")) || (Set && Vector) != Args->HasField(TEXT("color"))
        || (Set && Texture) != Args->HasField(TEXT("texture")))
    {
        if (!Set)
            return Fail(TEXT("Reset uses only instance, action, type and parameter."));
        return Fail(TEXT("Provide value for scalar, color for vector, or a texture asset path for texture."));
    }

    UTexture* NewTexture = nullptr;
    if (Set && Texture)
    {
        NewTexture = Cast<UTexture>(Load(S(Args, TEXT("texture"))));
        UTexture* Default = nullptr;
        if (!NewTexture || !Instance->Parent->GetTextureParameterValue(FHashedMaterialParameterInfo(Key), Default)
            || !Default || Default->GetMaterialType() != NewTexture->GetMaterialType()
            || Default->VirtualTextureStreaming != NewTexture->VirtualTextureStreaming)
            return Fail(TEXT("Choose a texture with the same material type and virtual texture mode as the inherited texture."));
    }

    if (Set || HasLocalOverride(Instance, Type->Kind, Key))
    {
        FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "MaterialInstanceParameter", "Edit material instance parameter"));
        Instance->SetFlags(RF_Transactional);
        Instance->Modify();
        if (Set)
        {
            switch (Type->Kind)
            {
            case EParameterKind::Scalar: Instance->SetScalarParameterValueEditorOnly(Key, Args->GetNumberField(TEXT("value"))); break;
            case EParameterKind::Vector: Instance->SetVectorParameterValueEditorOnly(Key, ReadColor(Args)); break;
            case EParameterKind::Texture: Instance->SetTextureParameterValueEditorOnly(Key, NewTexture); break;
            }
        }
        else
        {
            const auto Matches = [&Key](const auto& Value) { return Value.ParameterInfo == Key; };
            switch (Type->Kind)
            {
            case EParameterKind::Scalar: Instance->ScalarParameterValues.RemoveAll(Matches); break;
            case EParameterKind::Vector: Instance->VectorParameterValues.RemoveAll(Matches); break;
            case EParameterKind::Texture: Instance->TextureParameterValues.RemoveAll(Matches); break;
            }
        }
        UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
    }

    auto Result = EditResult(Instance);
    Result->SetObjectField(TEXT("override"), DescribeParameter(Instance, *Type, Key));
    return FCyUEResult::Ok(Result);
}
}

void Register()
{
    using namespace CyUEEditorToolSupport;
    const FString Material = TEXT("\"material\":") + Str();
    const FString Instance = TEXT("\"instance\":") + Str();
    const FString ValueFields = TEXT(",\"value\":{\"type\":\"number\",\"minimum\":-1000000000,\"maximum\":1000000000},")
        TEXT("\"color\":{\"type\":\"array\",\"minItems\":4,\"maxItems\":4,\"items\":{\"type\":\"number\",\"minimum\":-1000000000,\"maximum\":1000000000}}");
    Add(Owner, TEXT("ue_material_inspect"), TEXT("Inspect top-level expressions and root inputs in a base Material. Node and pin indexes identify later edits."),
        Material + TEXT(",") + Paging(), TEXT("\"material\""), false, false, false, InspectGraph, TEXT("Read only."));
    Add(Owner, TEXT("ue_material_edit"), TEXT("Add a basic expression, set its constant/parameter default, move/remove it, or connect/disconnect its pins and active root properties. Close the Material asset editor first. No automatic save."),
        Material + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"add_node\",\"move_node\",\"set_value\",\"remove_node\",\"connect\",\"disconnect\"]},")
        TEXT("\"kind\":{\"type\":\"string\",\"enum\":[\"constant\",\"scalar_parameter\",\"vector_parameter\",\"add\",\"multiply\"]},")
        TEXT("\"node\":{\"type\":\"string\",\"maxLength\":256},\"parameter\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":128},")
        TEXT("\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},")
        TEXT("\"property\":{\"type\":\"string\",\"maxLength\":64},\"sourceNode\":{\"type\":\"string\",\"maxLength\":256},")
        TEXT("\"input\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":199},\"sourceOutput\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":199}") + ValueFields,
        TEXT("\"material\",\"action\""), true, true, false, EditGraph);
    Add(Owner, TEXT("ue_material_recompile"), TEXT("Request a native Material recompile and return immediate diagnostics if supported by the engine. Compilation can finish later."),
        Material, TEXT("\"material\""), true, false, false, Recompile, TEXT("Can mark the material dirty. Does not save; shader compilation is not undoable."));
    Add(Owner, TEXT("ue_material_instance_inspect"), TEXT("Inspect parent and effective scalar, vector and texture parameters on a material instance. Includes override state and layer association."),
        Instance + TEXT(",\"filter\":") + Str() + TEXT(",") + Paging(), TEXT("\"instance\""), false, false, false, InspectInstance, TEXT("Read only."));
    Add(Owner, TEXT("ue_material_instance_edit"), TEXT("Set or reset a local scalar, RGBA vector or compatible texture override for an existing global parameter on a MaterialInstanceConstant. Close its asset editor first."),
        Instance + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"set\",\"reset\"]},")
        TEXT("\"parameter\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":128},\"type\":{\"type\":\"string\",\"enum\":[\"scalar\",\"vector\",\"texture\"]},\"texture\":")
        + Str() + ValueFields, TEXT("\"instance\",\"action\",\"parameter\",\"type\""), true, true, false, EditInstanceParameter);
}

void Unregister()
{
    if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore")))
        FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner);
}
}

#else
void CyUEMaterialTools::Register() {}
void CyUEMaterialTools::Unregister() {}
#endif
