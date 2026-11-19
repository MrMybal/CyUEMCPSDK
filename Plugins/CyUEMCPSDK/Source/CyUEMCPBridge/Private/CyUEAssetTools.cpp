#include "CyUEAssetTools.h"
#include "CyUERegistry.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/Kismet2NameValidators.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "UObject/UnrealType.h"
#include "Runtime/Launch/Resources/Version.h"

namespace {
const FName AssetToolsOwner(TEXT("CyUEMCPBridge.AssetTools"));
using FObject = TSharedRef<FJsonObject>;
using FValues = TArray<TSharedPtr<FJsonValue>>;
FString String(const FObject& P, const TCHAR* Key) { FString S; P->TryGetStringField(Key, S); return S; }
FCyUEResult Invalid(const FString& Message) { return FCyUEResult::Error(TEXT("InvalidParameters"), Message); }
void Push(FValues& A, const FObject& O) { A.Add(MakeShared<FJsonValueObject>(O)); }
FString Guid(const FGuid& Id) { return Id.ToString(EGuidFormats::DigitsWithHyphens); }
bool Integer(const FObject& P, const TCHAR* Key, int32 Default, int32 Min, int32 Max, int32& Out) {
    Out = Default; if (!P->HasField(Key)) return true;
    double N = 0; if (!P->TryGetNumberField(Key, N) || !FMath::IsFinite(N) || N < Min || N > Max || N != static_cast<int32>(N)) return false;
    Out = static_cast<int32>(N); return true;
}
bool Page(const FObject& P, int32& Offset, int32& Limit) { return Integer(P, TEXT("offset"), 0, 0, MAX_int32, Offset) && Integer(P, TEXT("limit"), 100, 1, 200, Limit); }
FString Validate(const FObject& Schema, const FObject& P) {
    // Python/C++ callers share the same checks even though they bypass SDK JSON validation.
    const auto Properties = Schema->GetObjectField(TEXT("properties"));
    for (const auto& Entry : P->Values) {
        const FString Key(*Entry.Key); // UE 5.8 stores JSON keys in shared strings.
        const TSharedPtr<FJsonObject>* Rule = nullptr;
        if (!Properties->TryGetObjectField(Key, Rule)) return TEXT("Unknown parameter: ") + Key;
        const FString Kind = (*Rule)->GetStringField(TEXT("type"));
        if ((Kind == TEXT("string") && Entry.Value->Type != EJson::String) || (Kind == TEXT("boolean") && Entry.Value->Type != EJson::Boolean) || (Kind == TEXT("integer") && Entry.Value->Type != EJson::Number)) return TEXT("Wrong parameter type: ") + Key;
        double Max = 0;
        if (Kind == TEXT("string") && (*Rule)->TryGetNumberField(TEXT("maxLength"), Max) && Entry.Value->AsString().Len() > Max) return TEXT("Parameter too long: ") + Key;
        if (Kind == TEXT("integer")) { int32 Number; if (!Integer(P, *Key, 0, (*Rule)->HasField(TEXT("minimum")) ? static_cast<int32>((*Rule)->GetNumberField(TEXT("minimum"))) : MIN_int32, (*Rule)->HasField(TEXT("maximum")) ? static_cast<int32>((*Rule)->GetNumberField(TEXT("maximum"))) : MAX_int32, Number)) return TEXT("Invalid integer: ") + Key; }
    }
    for (const auto& Required : Schema->GetArrayField(TEXT("required"))) if (!P->HasField(Required->AsString())) return TEXT("Missing parameter: ") + Required->AsString();
    return FString();
}
bool ObjectPath(const FString& Path) { return Path.Len() <= 1024 && Path.StartsWith(TEXT("/")) && !Path.Contains(TEXT("'")) && !Path.Contains(TEXT("\"")) && FPackageName::IsValidObjectPath(Path); }
UObject* Asset(const FString& Path) {
    if (!ObjectPath(Path)) return nullptr;
    auto* Object = FindObject<UObject>(nullptr, *Path);
    return Object ? Object : LoadObject<UObject>(nullptr, *Path);
}
FString AssetClass(const FAssetData& Data) {
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 1
    return Data.AssetClassPath.ToString();
#else
    return Data.AssetClass.ToString();
#endif
}
FObject AssetInfo(const FAssetData& Data) {
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("asset"), Data.ToSoftObjectPath().ToString());
    O->SetStringField(TEXT("name"), Data.AssetName.ToString()); O->SetStringField(TEXT("package"), Data.PackageName.ToString());
    O->SetStringField(TEXT("class"), AssetClass(Data)); return O;
}
IAssetRegistry& Assets() { return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get(); }
FCyUEResult Search(const FCyUEContext&, const FObject& P) {
    int32 Offset, Limit; if (!Page(P, Offset, Limit)) return Invalid(TEXT("offset must be nonnegative; limit must be 1..200."));
    FString Path = String(P, TEXT("path")); if (Path.IsEmpty()) Path = TEXT("/Game");
    if (!FPackageName::IsValidLongPackageName(Path)) return Invalid(TEXT("path must be a content folder such as /Game or /Engine/BasicShapes."));
    bool Recursive = true; if (P->HasField(TEXT("recursive")) && !P->TryGetBoolField(TEXT("recursive"), Recursive)) return Invalid(TEXT("recursive must be boolean."));
    FARFilter Filter; Filter.PackagePaths.Add(*Path); Filter.bRecursivePaths = Recursive;
    TArray<FAssetData> Found; Assets().GetAssets(Filter, Found);
    const FString Match = String(P, TEXT("filter")), Class = String(P, TEXT("class"));
    Found.RemoveAll([&](const FAssetData& D) { return (!Match.IsEmpty() && !D.AssetName.ToString().Contains(Match)) || (!Class.IsEmpty() && !AssetClass(D).Equals(Class) && !AssetClass(D).EndsWith(TEXT(".") + Class)); });
    Found.Sort([](const FAssetData& A, const FAssetData& B) { return A.ToSoftObjectPath().ToString() < B.ToSoftObjectPath().ToString(); });
    FValues Items; for (int32 I = Offset; I < Found.Num() && I - Offset < Limit; ++I) Push(Items, AssetInfo(Found[I]));
    auto O = MakeShared<FJsonObject>(); O->SetArrayField(TEXT("assets"), Items); O->SetNumberField(TEXT("total"), Found.Num());
    O->SetNumberField(TEXT("offset"), Offset); O->SetBoolField(TEXT("registryStillScanning"), Assets().IsLoadingAssets());
    return FCyUEResult::Ok(O);
}
FCyUEResult InspectAsset(const FCyUEContext&, const FObject& P) {
    int32 Offset, Limit; if (!Page(P, Offset, Limit)) return Invalid(TEXT("Invalid property pagination."));
    UObject* Object = Asset(String(P, TEXT("asset"))); if (!Object || !Object->IsAsset()) return FCyUEResult::Error(TEXT("AssetNotFound"), TEXT("Use a full top-level asset object path, e.g. /Game/Folder/Item.Item."));
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("asset"), Object->GetPathName()); O->SetStringField(TEXT("class"), Object->GetClass()->GetPathName());
    O->SetStringField(TEXT("package"), Object->GetOutermost()->GetName()); O->SetBoolField(TEXT("dirty"), Object->GetOutermost()->IsDirty());
    O->SetBoolField(TEXT("blueprint"), Object->IsA<UBlueprint>());
    for (const TCHAR* Key : {TEXT("dependencies"), TEXT("referencers")}) {
        TArray<FName> Names;
        if (FCString::Strcmp(Key, TEXT("dependencies")) == 0) Assets().GetDependencies(Object->GetOutermost()->GetFName(), Names);
        else Assets().GetReferencers(Object->GetOutermost()->GetFName(), Names);
        Names.Sort(FNameLexicalLess()); FValues Values;
        for (int32 I = 0; I < Names.Num() && I < 200; ++I) Values.Add(MakeShared<FJsonValueString>(Names[I].ToString()));
        O->SetArrayField(Key, Values); O->SetNumberField(FString(Key) + TEXT("Total"), Names.Num());
    }
    FValues Properties; int32 Total = 0;
    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It) {
        FProperty* Property = *It; if (!Property->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible)) continue;
        const int32 Index = Total++; if (Index < Offset || Index - Offset >= Limit) continue;
        auto Item = MakeShared<FJsonObject>(); Item->SetStringField(TEXT("name"), Property->GetName()); Item->SetStringField(TEXT("type"), Property->GetCPPType());
        Item->SetBoolField(TEXT("readOnly"), Property->HasAnyPropertyFlags(CPF_EditConst | CPF_BlueprintReadOnly));
        // Avoid recursively exporting arbitrary structures, bulk arrays or instanced subobjects.
        const bool Scalar = Property->ArrayDim == 1 && (CastField<FNumericProperty>(Property) || CastField<FBoolProperty>(Property) || CastField<FStrProperty>(Property) || CastField<FNameProperty>(Property) || CastField<FTextProperty>(Property) || CastField<FEnumProperty>(Property));
        if (auto* Reference = Property->ArrayDim == 1 ? CastField<FObjectPropertyBase>(Property) : nullptr) {
            auto* Value = Reference->GetObjectPropertyValue_InContainer(Object); Item->SetStringField(TEXT("value"), Value ? Value->GetPathName() : FString());
        } else if (Scalar) {
            FString Text; Property->ExportText_InContainer(0, Text, Object, Object, Object, PPF_None);
            Item->SetStringField(TEXT("value"), Text.Left(2048)); Item->SetBoolField(TEXT("valueTruncated"), Text.Len() > 2048);
        } else Item->SetBoolField(TEXT("valueOmitted"), true);
        Push(Properties, Item);
    }
    O->SetArrayField(TEXT("properties"), Properties); O->SetNumberField(TEXT("propertyTotal"), Total); O->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(O);
}
UBlueprint* Blueprint(const FObject& P) { return Cast<UBlueprint>(Asset(String(P, TEXT("asset")))); }
UEdGraph* Graph(UBlueprint* BP, const FString& Id) {
    TArray<UEdGraph*> Graphs; BP->GetAllGraphs(Graphs); UEdGraph* Match = nullptr;
    for (auto* G : Graphs) if (G && (Guid(G->GraphGuid).Equals(Id, ESearchCase::IgnoreCase) || G->GetName() == Id)) { if (Match) return nullptr; Match = G; }
    return Match;
}
FObject Type(const FEdGraphPinType& T) {
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("category"), T.PinCategory.ToString()); O->SetStringField(TEXT("subcategory"), T.PinSubCategory.ToString());
    O->SetStringField(TEXT("object"), T.PinSubCategoryObject.IsValid() ? T.PinSubCategoryObject->GetPathName() : FString());
    O->SetStringField(TEXT("container"), T.ContainerType == EPinContainerType::Array ? TEXT("array") : T.ContainerType == EPinContainerType::Set ? TEXT("set") : T.ContainerType == EPinContainerType::Map ? TEXT("map") : TEXT("none"));
    O->SetBoolField(TEXT("reference"), T.bIsReference); O->SetBoolField(TEXT("const"), T.bIsConst); return O;
}
FObject NodeInfo(UEdGraphNode* Node) {
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("node"), Guid(Node->NodeGuid)); O->SetStringField(TEXT("class"), Node->GetClass()->GetPathName());
    O->SetStringField(TEXT("title"), Node->GetNodeTitle(ENodeTitleType::ListView).ToString()); O->SetNumberField(TEXT("x"), Node->NodePosX); O->SetNumberField(TEXT("y"), Node->NodePosY);
    O->SetBoolField(TEXT("canDelete"), Node->CanUserDeleteNode()); O->SetStringField(TEXT("comment"), Node->NodeComment.Left(2048));
    FValues Pins;
    for (auto* Pin : Node->Pins) if (Pin) {
        auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("pin"), Guid(Pin->PinId)); V->SetStringField(TEXT("name"), Pin->PinName.ToString());
        V->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Input ? TEXT("input") : TEXT("output")); V->SetObjectField(TEXT("type"), Type(Pin->PinType));
        V->SetStringField(TEXT("default"), Pin->DefaultValue.Left(2048)); V->SetStringField(TEXT("defaultObject"), Pin->DefaultObject ? Pin->DefaultObject->GetPathName() : FString());
        V->SetStringField(TEXT("defaultText"), Pin->DefaultTextValue.ToString().Left(2048)); V->SetBoolField(TEXT("hidden"), Pin->bHidden); V->SetBoolField(TEXT("orphaned"), Pin->bOrphanedPin);
        FValues Links; for (auto* Other : Pin->LinkedTo) if (Other && Other->GetOwningNode()) { auto L = MakeShared<FJsonObject>(); L->SetStringField(TEXT("node"), Guid(Other->GetOwningNode()->NodeGuid)); L->SetStringField(TEXT("pin"), Guid(Other->PinId)); Push(Links, L); }
        V->SetArrayField(TEXT("links"), Links); Push(Pins, V);
    }
    O->SetArrayField(TEXT("pins"), Pins); return O;
}
FCyUEResult InspectBlueprint(const FCyUEContext&, const FObject& P) {
    auto* BP = Blueprint(P); if (!BP) return FCyUEResult::Error(TEXT("BlueprintNotFound"), TEXT("asset must identify a UBlueprint asset."));
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("asset"), BP->GetPathName()); O->SetBoolField(TEXT("dirty"), BP->GetOutermost()->IsDirty());
    O->SetStringField(TEXT("parentClass"), BP->ParentClass ? BP->ParentClass->GetPathName() : FString());
    O->SetStringField(TEXT("generatedClass"), BP->GeneratedClass ? BP->GeneratedClass->GetPathName() : FString()); O->SetNumberField(TEXT("status"), BP->Status);
    FValues GraphValues; TArray<UEdGraph*> Graphs; BP->GetAllGraphs(Graphs);
    for (auto* G : Graphs) if (G) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("graph"), Guid(G->GraphGuid)); V->SetStringField(TEXT("name"), G->GetName()); V->SetNumberField(TEXT("nodes"), G->Nodes.Num()); V->SetStringField(TEXT("schema"), G->GetSchema() ? G->GetSchema()->GetClass()->GetPathName() : FString()); Push(GraphValues, V); }
    FValues Variables; for (const auto& Var : BP->NewVariables) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("name"), Var.VarName.ToString()); V->SetObjectField(TEXT("type"), Type(Var.VarType)); V->SetStringField(TEXT("default"), Var.DefaultValue.Left(2048)); Push(Variables, V); }
    O->SetArrayField(TEXT("graphs"), GraphValues); O->SetArrayField(TEXT("variables"), Variables); return FCyUEResult::Ok(O);
}
FCyUEResult InspectGraph(const FCyUEContext&, const FObject& P) {
    int32 Offset, Limit; if (!Page(P, Offset, Limit)) return Invalid(TEXT("Invalid node pagination."));
    auto* BP = Blueprint(P); if (!BP) return FCyUEResult::Error(TEXT("BlueprintNotFound"), TEXT("Blueprint asset not found."));
    auto* G = Graph(BP, String(P, TEXT("graph"))); if (!G) return FCyUEResult::Error(TEXT("GraphNotFound"), TEXT("Use a graph GUID or an unambiguous graph name from ue_blueprint_inspect."));
    FValues Nodes; for (int32 I = Offset; I < G->Nodes.Num() && I - Offset < Limit; ++I) if (G->Nodes[I]) Push(Nodes, NodeInfo(G->Nodes[I]));
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("graph"), Guid(G->GraphGuid)); O->SetArrayField(TEXT("nodes"), Nodes); O->SetNumberField(TEXT("total"), G->Nodes.Num()); O->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(O);
}
FCyUEResult Functions(const FCyUEContext&, const FObject& P) {
    int32 Offset, Limit; if (!Page(P, Offset, Limit)) return Invalid(TEXT("Invalid function pagination."));
    const FString Path = String(P, TEXT("class")); if (!ObjectPath(Path)) return Invalid(TEXT("class must be a full class object path, e.g. /Script/Engine.KismetMathLibrary."));
    UClass* Class = LoadObject<UClass>(nullptr, *Path); if (!Class) return FCyUEResult::Error(TEXT("ClassNotFound"), Path);
    const FString Filter = String(P, TEXT("filter")); TArray<UFunction*> Found;
    for (TFieldIterator<UFunction> It(Class, EFieldIteratorFlags::IncludeSuper); It; ++It) if (It->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure) && !It->HasAnyFunctionFlags(FUNC_Delegate) && (Filter.IsEmpty() || It->GetName().Contains(Filter))) Found.Add(*It);
    Found.Sort([](const UFunction& A, const UFunction& B) { return A.GetPathName() < B.GetPathName(); }); FValues Values;
    for (int32 I = Offset; I < Found.Num() && I - Offset < Limit; ++I) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("function"), Found[I]->GetPathName()); V->SetStringField(TEXT("name"), Found[I]->GetName()); V->SetBoolField(TEXT("pure"), Found[I]->HasAnyFunctionFlags(FUNC_BlueprintPure)); V->SetBoolField(TEXT("static"), Found[I]->HasAnyFunctionFlags(FUNC_Static)); Push(Values, V); }
    auto O = MakeShared<FJsonObject>(); O->SetArrayField(TEXT("functions"), Values); O->SetNumberField(TEXT("total"), Found.Num()); O->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(O);
}
UEdGraphNode* Node(UEdGraph* G, const FString& Id) { FGuid Key; if (!FGuid::Parse(Id, Key)) return nullptr; for (UEdGraphNode* N : G->Nodes) if (N && N->NodeGuid == Key) return N; return nullptr; }
UEdGraphPin* Pin(UEdGraphNode* N, const FString& Id) { FGuid Key; if (!N || !FGuid::Parse(Id, Key)) return nullptr; for (auto* P : N->Pins) if (P && P->PinId == Key) return P; return nullptr; }
bool Identifier(const FString& S) {
    if (S.IsEmpty() || S.Len() > 64 || !(FChar::IsAlpha(S[0]) || S[0] == TEXT('_'))) return false;
    for (auto C : S) if (!FChar::IsAlnum(C) && C != TEXT('_')) return false;
    return true;
}
bool VariableType(const FString& Name, FEdGraphPinType& T) {
    if (Name == TEXT("bool")) T.PinCategory = UEdGraphSchema_K2::PC_Boolean;
    else if (Name == TEXT("int")) T.PinCategory = UEdGraphSchema_K2::PC_Int;
    else if (Name == TEXT("string")) T.PinCategory = UEdGraphSchema_K2::PC_String;
    else if (Name == TEXT("name")) T.PinCategory = UEdGraphSchema_K2::PC_Name;
    else if (Name == TEXT("float")) {
#if ENGINE_MAJOR_VERSION >= 5
        T.PinCategory = UEdGraphSchema_K2::PC_Real; T.PinSubCategory = UEdGraphSchema_K2::PC_Double;
#else
        T.PinCategory = UEdGraphSchema_K2::PC_Float;
#endif
    } else return false;
    return true;
}
FCyUEResult Edit(const FCyUEContext&, const FObject& P) {
    auto* BP = Blueprint(P); if (!BP) return FCyUEResult::Error(TEXT("BlueprintNotFound"), TEXT("Blueprint asset not found."));
    if (BP->BlueprintType != BPTYPE_Normal || BP->bBeingCompiled) return FCyUEResult::Error(TEXT("UnsupportedBlueprint"), TEXT("Editing requires an ordinary, non-compiling Blueprint (not a macro library, interface or level script)."));
    const FString Action = String(P, TEXT("action")), Name = String(P, TEXT("name"));
    const bool AddGraph = Action == TEXT("add_function"), AddVariable = Action == TEXT("add_variable");
    const bool AddCall = Action == TEXT("add_call"), AddGet = Action == TEXT("add_get"), AddSet = Action == TEXT("add_set");
    const bool Move = Action == TEXT("move_node"), Remove = Action == TEXT("remove_node"), Connect = Action == TEXT("connect"), Disconnect = Action == TEXT("disconnect"), Default = Action == TEXT("set_default");
    if (!(AddGraph || AddVariable || AddCall || AddGet || AddSet || Move || Remove || Connect || Disconnect || Default)) return Invalid(TEXT("Unsupported graph action."));
    int32 X, Y; if (!Integer(P, TEXT("x"), 0, -1000000, 1000000, X) || !Integer(P, TEXT("y"), 0, -1000000, 1000000, Y)) return Invalid(TEXT("x/y must be integers in -1000000..1000000."));
    UEdGraph* G = nullptr; const UEdGraphSchema_K2* Schema = nullptr; UEdGraphNode* N = nullptr; UEdGraphPin *A = nullptr, *B = nullptr; UFunction* Function = nullptr; FEdGraphPinType NewType;
    if (AddGraph || AddVariable) {
        if (!Identifier(Name) || FName(*Name).IsNone()) return Invalid(TEXT("name must be a new Blueprint identifier (1..64 letters, digits or underscores)."));
        FKismetNameValidator Validator(BP); const auto Validation = Validator.IsValid(Name);
        if (Validation != EValidatorResult::Ok) return Invalid(INameValidatorInterface::GetErrorString(Name, Validation));
        if (AddVariable && !VariableType(String(P, TEXT("type")), NewType)) return Invalid(TEXT("Variable type must be bool, int, float, string or name."));
    } else {
        G = Graph(BP, String(P, TEXT("graph"))); if (!G) return FCyUEResult::Error(TEXT("GraphNotFound"), TEXT("Graph not found or name ambiguous."));
        Schema = Cast<UEdGraphSchema_K2>(G->GetSchema());
        // Animation/Control Rig schemas may derive from K2 but require their own node APIs.
        if (!Schema || Schema->GetClass() != UEdGraphSchema_K2::StaticClass() || !G->bEditable) return FCyUEResult::Error(TEXT("UnsupportedGraph"), TEXT("Only editable graphs using the standard Blueprint K2 schema are supported; specialized derived schemas require their own tools."));
        if (AddCall) {
            const FString Path = String(P, TEXT("function"));
            if (Path.Len() > 1024 || !Path.StartsWith(TEXT("/")) || !Path.Contains(TEXT(":"))) return Invalid(TEXT("Use a reflected function path returned by ue_blueprint_functions."));
            Function = LoadObject<UFunction>(nullptr, *Path);
            if (!Function || !Function->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure) || Function->HasAnyFunctionFlags(FUNC_Delegate)) return Invalid(TEXT("Function must exist and be Blueprint callable or pure."));
            if (!Schema->CanFunctionBeUsedInGraph(BP->SkeletonGeneratedClass, Function, G, UEdGraphSchema_K2::FT_Imperative | UEdGraphSchema_K2::FT_Pure | UEdGraphSchema_K2::FT_Const | UEdGraphSchema_K2::FT_Protected, false)) return Invalid(TEXT("This function cannot be used in the selected graph."));
        } else if (AddGet || AddSet) {
            UClass* Class = BP->SkeletonGeneratedClass;
            auto* Property = Class && Identifier(Name) ? FindFProperty<FProperty>(Class, *Name) : nullptr;
            if (!Property || !Property->HasAnyPropertyFlags(CPF_BlueprintVisible) || (AddSet && Property->HasAnyPropertyFlags(CPF_BlueprintReadOnly))) return Invalid(TEXT("name must identify a visible self variable (writable for add_set)."));
        } else {
            N = Node(G, String(P, TEXT("node"))); if (!N) return FCyUEResult::Error(TEXT("NodeNotFound"), TEXT("Use a node GUID from ue_blueprint_graph."));
            if (Remove && !N->CanUserDeleteNode()) return Invalid(TEXT("This node is required by the graph and cannot be deleted."));
            if (Connect || Disconnect || Default) {
                A = Pin(N, String(P, TEXT("pin"))); if (!A || A->bOrphanedPin) return FCyUEResult::Error(TEXT("PinNotFound"), TEXT("Use a current, non-orphaned pin GUID from ue_blueprint_graph."));
                if (Default) {
                    const FString Value = String(P, TEXT("value"));
                    if (!P->HasTypedField<EJson::String>(TEXT("value")) || Value.Len() > 4096 || A->Direction != EGPD_Input || A->LinkedTo.Num() || A->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec || A->bDefaultValueIsIgnored || A->bDefaultValueIsReadOnly) return Invalid(TEXT("value must be a string <=4096 characters for an unlinked data input with an editable default."));
                    if (A->PinType.PinCategory == UEdGraphSchema_K2::PC_Object || A->PinType.PinCategory == UEdGraphSchema_K2::PC_Class || A->PinType.PinCategory == UEdGraphSchema_K2::PC_Text) return Invalid(TEXT("Object, class and localized text defaults require their typed Unreal APIs; set_default supports literal values."));
                    const FString Error = Schema->IsPinDefaultValid(A, Value, nullptr, FText::GetEmpty()); if (!Error.IsEmpty()) return FCyUEResult::Error(TEXT("InvalidPinDefault"), Error);
                } else {
                    B = Pin(Node(G, String(P, TEXT("targetNode"))), String(P, TEXT("targetPin")));
                    if (!B || B == A || B->bOrphanedPin) return FCyUEResult::Error(TEXT("PinNotFound"), TEXT("A distinct target pin in the same graph is required."));
                    if (Disconnect && !A->LinkedTo.Contains(B)) return Invalid(TEXT("These pins are not connected."));
                    if (Connect) {
                        if (A->LinkedTo.Contains(B)) return Invalid(TEXT("These pins are already connected."));
                        bool Replace = false; if (P->HasField(TEXT("replaceLinks")) && !P->TryGetBoolField(TEXT("replaceLinks"), Replace)) return Invalid(TEXT("replaceLinks must be boolean."));
                        const auto Reply = Schema->CanCreateConnection(A, B);
                        const bool Breaks = Reply.Response == CONNECT_RESPONSE_BREAK_OTHERS_A || Reply.Response == CONNECT_RESPONSE_BREAK_OTHERS_B || Reply.Response == CONNECT_RESPONSE_BREAK_OTHERS_AB;
                        if (Reply.Response != CONNECT_RESPONSE_MAKE && !(Replace && Breaks)) return FCyUEResult::Error(TEXT("ConnectionRefused"), Reply.Message.ToString() + TEXT(" Implicit conversion nodes are not inserted; replacing existing links requires replaceLinks=true."));
                    }
                }
            }
        }
    }
    // Validation above precedes the transaction. Record all affected graph objects/pins,
    // including endpoints whose links the K2 schema may replace. Never save a package here.
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "EditBlueprintGraph", "Edit Blueprint graph via MCP")); BP->Modify();
    if (G) { G->Modify(); for (UEdGraphNode* Existing : G->Nodes) if (Existing) { Existing->Modify(); for (auto* ExistingPin : Existing->Pins) if (ExistingPin) ExistingPin->Modify(); } }
    bool Structural = true;
    if (AddVariable) {
        if (!FBlueprintEditorUtils::AddMemberVariable(BP, *Name, NewType)) { Transaction.Cancel(); return FCyUEResult::Error(TEXT("EditFailed"), TEXT("Unreal refused the variable.")); }
    } else if (AddGraph) {
        G = FBlueprintEditorUtils::CreateNewGraph(BP, *Name, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass()); G->SetFlags(RF_Transactional);
        FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, G, true, nullptr);
    } else if (AddCall) {
        FGraphNodeCreator<UK2Node_CallFunction> Creator(*G); auto* Call = Creator.CreateNode(); Call->SetFromFunction(Function); Creator.Finalize(); N = Call;
    } else if (AddGet) {
        FGraphNodeCreator<UK2Node_VariableGet> Creator(*G); auto* Get = Creator.CreateNode(); Get->VariableReference.SetSelfMember(*Name); Creator.Finalize(); N = Get;
    } else if (AddSet) {
        FGraphNodeCreator<UK2Node_VariableSet> Creator(*G); auto* Set = Creator.CreateNode(); Set->VariableReference.SetSelfMember(*Name); Creator.Finalize(); N = Set;
    } else if (Remove) { FBlueprintEditorUtils::RemoveNode(BP, N, true); N = nullptr; }
    else if (Connect) {
        if (!Schema->TryCreateConnection(A, B)) { Transaction.Cancel(); return FCyUEResult::Error(TEXT("EditFailed"), TEXT("K2 refused the prevalidated connection.")); }
    } else if (Disconnect) Schema->BreakSinglePinLink(A, B);
    else if (Default) { Schema->TrySetDefaultValue(*A, String(P, TEXT("value"))); Structural = false; }
    else if (Move) Structural = false;
    if (N && (AddCall || AddGet || AddSet || Move)) { N->NodePosX = X; N->NodePosY = Y; }
    if (G) G->NotifyGraphChanged();
    if (Structural && !AddVariable && !AddGraph) FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    else if (!Structural) FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("asset"), BP->GetPathName()); O->SetStringField(TEXT("action"), Action); O->SetBoolField(TEXT("saved"), false);
    O->SetBoolField(TEXT("dirty"), BP->GetOutermost()->IsDirty()); O->SetBoolField(TEXT("requiresCompile"), true);
    if (G) O->SetStringField(TEXT("graph"), Guid(G->GraphGuid)); if (N) O->SetObjectField(TEXT("node"), NodeInfo(N)); return FCyUEResult::Ok(O);
}
FCyUEResult Compile(const FCyUEContext&, const FObject& P) {
    auto* BP = Blueprint(P); if (!BP) return FCyUEResult::Error(TEXT("BlueprintNotFound"), TEXT("Blueprint asset not found."));
    if (BP->bBeingCompiled) return FCyUEResult::Error(TEXT("BlueprintBusy"), TEXT("Blueprint is already compiling."));
    FCompilerResultsLog Log; Log.bSilentMode = true;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipSave, &Log);
    FValues Messages; for (int32 I = 0; I < Log.Messages.Num() && I < 200; ++I) { auto M = MakeShared<FJsonObject>(); M->SetNumberField(TEXT("severity"), static_cast<int32>(Log.Messages[I]->GetSeverity())); M->SetStringField(TEXT("message"), Log.Messages[I]->ToText().ToString().Left(4096)); Push(Messages, M); }
    auto O = MakeShared<FJsonObject>(); O->SetBoolField(TEXT("success"), Log.NumErrors == 0 && BP->Status != BS_Error); O->SetNumberField(TEXT("errors"), Log.NumErrors); O->SetNumberField(TEXT("warnings"), Log.NumWarnings);
    O->SetArrayField(TEXT("diagnostics"), Messages); O->SetNumberField(TEXT("diagnosticTotal"), Log.Messages.Num()); O->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(O);
}
}

namespace CyUEAssetTools {
void Register() {
    auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    auto Add = [&](const TCHAR* Id, const TCHAR* Description, const FString& Properties, const TCHAR* Required, bool Mutates, bool Undo, FCyUEHandler Handler) {
        auto D = MakeShared<FJsonObject>(); D->SetStringField(TEXT("id"), Id); D->SetStringField(TEXT("description"), Description);
        D->SetObjectField(TEXT("inputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\",\"properties\":{") + Properties + TEXT("},\"required\":[") + Required + TEXT("],\"additionalProperties\":false}")));
        D->SetObjectField(TEXT("outputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\"}")));
        auto Effects = MakeShared<FJsonObject>(); Effects->SetBoolField(TEXT("modifiesProject"), Mutates); Effects->SetBoolField(TEXT("undoSupported"), Undo); Effects->SetBoolField(TEXT("savesToDisk"), false);
        Effects->SetStringField(TEXT("saveBehavior"), Mutates ? TEXT("In-memory editor change only; never auto-saves. Integrated assets survive task cleanup.") : TEXT("No project edits; inspection may load the requested asset."));
        D->SetObjectField(TEXT("x-cy-unreal"), Effects); const auto Schema = D->GetObjectField(TEXT("inputSchema")).ToSharedRef(); FString Error;
        if (!Registry.Register(AssetToolsOwner, D, Mutates, [Schema, Handler](const FCyUEContext& Context, const FObject& P) { const FString Error = Validate(Schema, P); return Error.IsEmpty() ? Handler(Context, P) : Invalid(Error); }, Error)) UE_LOG(LogTemp, Error, TEXT("CyUE asset tools: %s"), *Error);
    };
    const FString S = TEXT("{\"type\":\"string\",\"maxLength\":1024}"), AssetProperty = TEXT("\"asset\":") + S, GraphProperty = AssetProperty + TEXT(",\"graph\":") + S;
    const FString Pagination = TEXT("\"offset\":{\"type\":\"integer\",\"minimum\":0},\"limit\":{\"type\":\"integer\",\"minimum\":1,\"maximum\":200}");
    Add(TEXT("ue_assets_search"), TEXT("Search AssetRegistry without loading assets. Folder, name filter, class path/name and pagination; registry scanning state is reported."), TEXT("\"path\":") + S + TEXT(",\"filter\":") + S + TEXT(",\"class\":") + S + TEXT(",\"recursive\":{\"type\":\"boolean\"},") + Pagination, TEXT(""), false, false, Search);
    Add(TEXT("ue_asset_inspect"), TEXT("Load one asset and inspect its class, dirty state, package dependency/referencer lists (first 200) and paged visible properties. Scalar values are capped; bulk/structured values are omitted. Registry references describe known package dependencies, not every live in-memory reference."), AssetProperty + TEXT(",") + Pagination, TEXT("\"asset\""), false, false, InspectAsset);
    Add(TEXT("ue_blueprint_inspect"), TEXT("Inspect Blueprint parent/generated class, status, declared variables and all graph identifiers. Does not edit or save."), AssetProperty, TEXT("\"asset\""), false, false, InspectBlueprint);
    Add(TEXT("ue_blueprint_graph"), TEXT("Inspect paged nodes, pin GUIDs/types/defaults and links in a Blueprint graph. Refresh identifiers after structural edits or compilation."), GraphProperty + TEXT(",") + Pagination, TEXT("\"asset\",\"graph\""), false, false, InspectGraph);
    Add(TEXT("ue_blueprint_functions"), TEXT("Discover Blueprint callable/pure functions of a reflected class, including inherited functions. Use returned function paths with add_call; availability is checked against the target graph."), TEXT("\"class\":") + S + TEXT(",\"filter\":") + S + TEXT(",") + Pagination, TEXT("\"class\""), false, false, Functions);
    const FString Actions = TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"add_function\",\"add_variable\",\"add_call\",\"add_get\",\"add_set\",\"move_node\",\"remove_node\",\"connect\",\"disconnect\",\"set_default\"]}");
    Add(TEXT("ue_blueprint_edit"), TEXT("Transactional edit of ordinary Blueprint K2 graphs; never saves. add_function(name), add_variable(name,type:bool/int/float/string/name); graph actions: add_call(function), add_get/add_set(name), move_node/remove_node(node GUID), set_default(node,pin,value string), connect/disconnect(node,pin,targetNode,targetPin GUIDs). x/y are optional node coordinates (move defaults to 0,0). K2 validates types/defaults. No implicit conversion nodes; replacing links requires replaceLinks=true. New function graphs have no parameters. Compile explicitly after editing. Undo is available through Unreal's editor."), GraphProperty + TEXT(",") + Actions + TEXT(",\"name\":") + S + TEXT(",\"type\":") + S + TEXT(",\"function\":") + S + TEXT(",\"node\":") + S + TEXT(",\"pin\":") + S + TEXT(",\"targetNode\":") + S + TEXT(",\"targetPin\":") + S + TEXT(",\"value\":{\"type\":\"string\",\"maxLength\":4096},\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"replaceLinks\":{\"type\":\"boolean\"}"), TEXT("\"asset\",\"action\""), true, true, Edit);
    Add(TEXT("ue_blueprint_compile"), TEXT("Compile a Blueprint in memory with SkipSave and return actual compiler errors/warnings. success=false means compilation failed; diagnostics remain in the result. Compilation may reconstruct nodes/instances and is not guaranteed undoable. No automatic rollback."), AssetProperty, TEXT("\"asset\""), true, false, Compile);
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(AssetToolsOwner); }
}
