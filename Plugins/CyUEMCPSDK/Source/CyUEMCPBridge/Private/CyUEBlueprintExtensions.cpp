// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUEBlueprintExtensions.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEReflectionTools.h"
#include "CyUEEditorSupports.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/Kismet2NameValidators.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_MacroInstance.h"
#include "K2Node.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_Knot.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Tunnel.h"
#if CYUE_WITH_ANIM_GRAPH
#include "AnimGraphNode_StateMachine.h"
#include "AnimStateNode.h"
#include "AnimStateConduitNode.h"
#include "AnimationStateMachineSchema.h"
#include "AnimationGraphSchema.h"
#endif
#include "ScopedTransaction.h"
#include "UObject/UnrealType.h"

namespace CyUEBlueprintExtensions
{
namespace
{
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.BlueprintExtensions"));
bool Identifier(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len() > 64 || FName(*Name).IsNone() || !(FChar::IsAlpha(Name[0]) || Name[0] == TEXT('_'))) return false;
    for (TCHAR C : Name) if (!FChar::IsAlnum(C) && C != TEXT('_')) return false;
    return true;
}
bool NewName(UBlueprint* BP, const FString& Name, FString& Error)
{
    if (!Identifier(Name)) { Error = TEXT("Use a 1..64 character identifier."); return false; }
    FKismetNameValidator Validator(BP); const auto Result = Validator.IsValid(Name);
    if (Result != EValidatorResult::Ok) { Error = INameValidatorInterface::GetErrorString(Name, Result); return false; }
    return true;
}
bool PinType(const TSharedPtr<FJsonValue>& Value, FEdGraphPinType& Out, FString& Error, bool Terminal = false)
{
    if (!Value) { Error = TEXT("A pin type is required."); return false; }
    FString Category, Path, Container;
    TSharedPtr<FJsonObject> Spec;
    if (Value->Type == EJson::String) Category = Value->AsString();
    else if (Value->Type == EJson::Object) {
        Spec = Value->AsObject(); Category = S(Spec.ToSharedRef(), TEXT("category")); Path = S(Spec.ToSharedRef(), TEXT("object")); Container = S(Spec.ToSharedRef(), TEXT("container"));
        for (const auto& Entry : Spec->Values) if (FString(Entry.Key) != TEXT("category") && FString(Entry.Key) != TEXT("object") && FString(Entry.Key) != TEXT("container") && FString(Entry.Key) != TEXT("valueType")) { Error = TEXT("Unknown type field: ") + FString(Entry.Key); return false; }
    } else { Error = TEXT("Type must be a builtin name or a {category,object,container,valueType} object."); return false; }
    if (Category == TEXT("bool")) Out.PinCategory = UEdGraphSchema_K2::PC_Boolean;
    else if (Category == TEXT("int")) Out.PinCategory = UEdGraphSchema_K2::PC_Int;
    else if (Category == TEXT("int64")) Out.PinCategory = UEdGraphSchema_K2::PC_Int64;
    else if (Category == TEXT("byte")) Out.PinCategory = UEdGraphSchema_K2::PC_Byte;
    else if (Category == TEXT("string")) Out.PinCategory = UEdGraphSchema_K2::PC_String;
    else if (Category == TEXT("name")) Out.PinCategory = UEdGraphSchema_K2::PC_Name;
    else if (Category == TEXT("text")) Out.PinCategory = UEdGraphSchema_K2::PC_Text;
    else if (Category == TEXT("float") || Category == TEXT("double")) {
#if ENGINE_MAJOR_VERSION >= 5
        Out.PinCategory = UEdGraphSchema_K2::PC_Real; Out.PinSubCategory = Category == TEXT("float") ? UEdGraphSchema_K2::PC_Float : UEdGraphSchema_K2::PC_Double;
#else
        if (Category == TEXT("double")) { Error = TEXT("Blueprint double pins require UE5."); return false; }
        Out.PinCategory = UEdGraphSchema_K2::PC_Float;
#endif
    } else if (Category == TEXT("vector") || Category == TEXT("rotator") || Category == TEXT("transform") || Category == TEXT("color")) {
        Out.PinCategory = UEdGraphSchema_K2::PC_Struct;
        if (Category == TEXT("vector")) Out.PinSubCategoryObject = TBaseStructure<FVector>::Get();
        else if (Category == TEXT("rotator")) Out.PinSubCategoryObject = TBaseStructure<FRotator>::Get();
        else if (Category == TEXT("transform")) Out.PinSubCategoryObject = TBaseStructure<FTransform>::Get();
        else Out.PinSubCategoryObject = TBaseStructure<FLinearColor>::Get();
    } else if (Category == TEXT("struct")) {
        auto* Struct = Cast<UScriptStruct>(Load(Path)); if (!Struct || !UEdGraphSchema_K2::IsAllowableBlueprintVariableType(Struct)) { Error = TEXT("object must identify a Blueprint-usable struct."); return false; }
        Out.PinCategory = UEdGraphSchema_K2::PC_Struct; Out.PinSubCategoryObject = Struct;
    } else if (Category == TEXT("enum")) {
        auto* Enum = Cast<UEnum>(Load(Path)); if (!Enum) { Error = TEXT("object must identify an enum."); return false; }
        Out.PinCategory = UEdGraphSchema_K2::PC_Byte; Out.PinSubCategoryObject = Enum;
    } else if (Category == TEXT("object") || Category == TEXT("class") || Category == TEXT("interface") || Category == TEXT("soft_object") || Category == TEXT("soft_class")) {
        auto* Class = Cast<UClass>(Load(Path));
        if (!Class || (Category == TEXT("interface") && !Class->HasAnyClassFlags(CLASS_Interface))) { Error = TEXT("object must identify a compatible class/interface."); return false; }
        Out.PinCategory = Category == TEXT("class") ? UEdGraphSchema_K2::PC_Class : Category == TEXT("interface") ? UEdGraphSchema_K2::PC_Interface : Category == TEXT("soft_object") ? UEdGraphSchema_K2::PC_SoftObject : Category == TEXT("soft_class") ? UEdGraphSchema_K2::PC_SoftClass : UEdGraphSchema_K2::PC_Object;
        Out.PinSubCategoryObject = Class;
    } else { Error = TEXT("Unsupported Blueprint pin category."); return false; }
    if (Container.IsEmpty() || Container == TEXT("none")) return true;
    if (Terminal) { Error = TEXT("Nested containers require a user struct."); return false; }
    if (Container == TEXT("array")) Out.ContainerType = EPinContainerType::Array;
    else if (Container == TEXT("set")) Out.ContainerType = EPinContainerType::Set;
    else if (Container == TEXT("map")) {
        FEdGraphPinType ValueType;
        if (!Spec || !PinType(Spec->TryGetField(TEXT("valueType")), ValueType, Error, true)) return false;
        Out.ContainerType = EPinContainerType::Map;
        Out.PinValueType.TerminalCategory = ValueType.PinCategory; Out.PinValueType.TerminalSubCategory = ValueType.PinSubCategory; Out.PinValueType.TerminalSubCategoryObject = ValueType.PinSubCategoryObject;
    } else { Error = TEXT("container must be none, array, set or map."); return false; }
    if ((Container == TEXT("map") || Container == TEXT("set")) && (Out.PinCategory == UEdGraphSchema_K2::PC_Text || Out.PinCategory == UEdGraphSchema_K2::PC_Interface)) { Error = TEXT("This key/element type has no supported Blueprint hash."); return false; }
    return true;
}
struct FParameter { FString Name, Default; FEdGraphPinType Type; };
bool Parameters(const FObject& Args, const TCHAR* Key, TArray<FParameter>& Out, TSet<FString>& Names, FString& Error)
{
    const FValues* Rows = nullptr; if (!Args->HasField(Key)) return true;
    if (!Args->TryGetArrayField(Key, Rows) || Rows->Num() > 64) { Error = TEXT("Function parameters must be an array of at most 64 items."); return false; }
    for (const auto& Row : *Rows) {
        if (Row->Type != EJson::Object) { Error = TEXT("Each parameter needs name and type."); return false; }
        auto O = Row->AsObject().ToSharedRef(); FParameter P; P.Name = S(O, TEXT("name")); P.Default = S(O, TEXT("default"));
        for (const auto& Field : O->Values) if (FString(Field.Key) != TEXT("name") && FString(Field.Key) != TEXT("type") && FString(Field.Key) != TEXT("default")) { Error = TEXT("Unknown parameter field: ") + FString(Field.Key); return false; }
        if (O->HasField(TEXT("default")) && (!O->HasTypedField<EJson::String>(TEXT("default")) || P.Default.Len() > 65536)) { Error = TEXT("Parameter default must be bounded Unreal default-value text."); return false; }
        if (!Identifier(P.Name) || P.Name == TEXT("self") || P.Name == TEXT("execute") || P.Name == TEXT("then") || Names.Contains(P.Name.ToLower()) || !PinType(O->TryGetField(TEXT("type")), P.Type, Error)) { if (Error.IsEmpty()) Error = TEXT("Parameter names must be distinct valid identifiers."); return false; }
        Names.Add(P.Name.ToLower()); Out.Add(P);
    }
    return true;
}
UEdGraph* Graph(UBlueprint* BP, const FString& Name)
{
    TArray<UEdGraph*> All; BP->GetAllGraphs(All);
    for (auto* G : All) if (G && (G->GetName() == Name || Id(G->GraphGuid) == Name)) return G;
    return nullptr;
}
FCyUEResult Create(const FCyUEContext&, const FObject& Args)
{
    const FString Path = S(Args, TEXT("path")), Kind = S(Args, TEXT("kind"));
    if (!Path.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Path) || FPackageName::DoesPackageExist(Path) || FindPackage(nullptr, *Path)) return Fail(TEXT("Use a new /Game/ package path; existing packages are never overwritten."));
    UClass* Parent = S(Args, TEXT("parent")).IsEmpty() ? AActor::StaticClass() : Cast<UClass>(Load(S(Args, TEXT("parent"))));
    EBlueprintType Type = BPTYPE_Normal;
    if (Kind == TEXT("function_library")) { Type = BPTYPE_FunctionLibrary; Parent = UBlueprintFunctionLibrary::StaticClass(); }
    else if (Kind == TEXT("interface")) { Type = BPTYPE_Interface; Parent = UInterface::StaticClass(); }
    else if (Kind == TEXT("macro_library")) Type = BPTYPE_MacroLibrary;
    if (!Parent || (Type == BPTYPE_Normal && !FKismetEditorUtilities::CanCreateBlueprintOfClass(Parent))) return Fail(TEXT("parent must be a Blueprintable class."));
    if (!GEditor || GEditor->PlayWorld) return Fail(TEXT("Stop PIE before creating Blueprints."));
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "BlueprintCreate", "Create Blueprint asset"));
    UPackage* Package = CreatePackage(*Path);
    auto* BP = FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(*FPackageName::GetLongPackageAssetName(Path)), Type, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    if (!BP) { Transaction.Cancel(); return FCyUEResult::Error(TEXT("AssetCreationFailed"), TEXT("Unreal refused Blueprint creation.")); }
    BP->SetFlags(RF_Public | RF_Standalone | RF_Transactional); BP->Modify(); FAssetRegistryModule::AssetCreated(BP); BP->MarkPackageDirty();
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("asset"), BP->GetPathName()); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresCompile"), true); return FCyUEResult::Ok(Result);
}
FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* BP = Cast<UBlueprint>(Load(S(Args, TEXT("asset"))));
    if (!BP || BP->bBeingCompiled || BP->GetOutermost()->HasAnyPackageFlags(PKG_Cooked) || BP->GetPathName().StartsWith(TEXT("/Engine/"))) return Fail(TEXT("Choose an editable, non-compiling project/plugin Blueprint."));
    if (!GEditor || GEditor->PlayWorld || GEditor->bIsSimulatingInEditor) return Fail(TEXT("Stop PIE/simulation before structural Blueprint editing."));
    const FString Action = S(Args, TEXT("action")), Name = S(Args, TEXT("name")), New = S(Args, TEXT("newName")); FString Error;
    FEdGraphPinType Type; int32 VariableIndex = INDEX_NONE;
    for (int32 I = 0; I < BP->NewVariables.Num(); ++I) if (BP->NewVariables[I].VarName == FName(*Name)) VariableIndex = I;
    UEdGraph* G = nullptr; UClass* Interface = nullptr; TArray<FParameter> Inputs, Outputs;
    if (Action == TEXT("add_variable")) {
        if (BP->BlueprintType == BPTYPE_Interface || BP->BlueprintType == BPTYPE_FunctionLibrary || !NewName(BP, Name, Error) || !PinType(Args->TryGetField(TEXT("type")), Type, Error)) return Fail(Error.IsEmpty() ? TEXT("This Blueprint type cannot own member variables.") : Error);
    } else if (Action == TEXT("rename_variable") || Action == TEXT("remove_variable") || Action == TEXT("set_variable_type") || Action == TEXT("set_variable_default")) {
        if (VariableIndex == INDEX_NONE) return Fail(TEXT("name must identify a variable declared on this Blueprint, not an inherited member."));
        if (Action == TEXT("rename_variable") && !NewName(BP, New, Error)) return Fail(Error);
        if (Action == TEXT("set_variable_type") && !PinType(Args->TryGetField(TEXT("type")), Type, Error)) return Fail(Error);
        if (Action == TEXT("set_variable_default") && (!Args->HasTypedField<EJson::String>(TEXT("default")) || S(Args, TEXT("default")).Len() > 65536)) return Fail(TEXT("default must be bounded Unreal default-value text."));
    } else if (Action == TEXT("add_function") || Action == TEXT("add_macro")) {
        if (!NewName(BP, Name, Error)) return Fail(Error);
        if (Action == TEXT("add_macro") && BP->BlueprintType != BPTYPE_Normal && BP->BlueprintType != BPTYPE_MacroLibrary) return Fail(TEXT("Macros require a normal Blueprint or macro library."));
        TSet<FString> Names;
        if (!Parameters(Args, TEXT("inputs"), Inputs, Names, Error) || !Parameters(Args, TEXT("outputs"), Outputs, Names, Error)) return Fail(Error);
    } else if (Action == TEXT("rename_graph") || Action == TEXT("remove_graph")) {
        G = Graph(BP, S(Args, TEXT("graph")));
        if (!G || !(BP->FunctionGraphs.Contains(G) || BP->MacroGraphs.Contains(G))) return Fail(TEXT("Choose a user function or macro graph, not an event/construction/interface graph."));
        if (Action == TEXT("rename_graph") && !NewName(BP, New, Error)) return Fail(Error);
    } else if (Action == TEXT("set_signature")) {
        G = Graph(BP, S(Args, TEXT("graph")));
        if (!G || !(BP->FunctionGraphs.Contains(G) || BP->MacroGraphs.Contains(G)) || !Args->HasField(TEXT("inputs")) || !Args->HasField(TEXT("outputs"))) return Fail(TEXT("Choose a declared function/macro graph and provide both inputs and outputs (empty arrays remove a direction)."));
        TSet<FString> Names; if (!Parameters(Args, TEXT("inputs"), Inputs, Names, Error) || !Parameters(Args, TEXT("outputs"), Outputs, Names, Error)) return Fail(Error);
    } else if (Action == TEXT("implement_interface") || Action == TEXT("remove_interface")) {
        Interface = Cast<UClass>(Load(S(Args, TEXT("interface"))));
        if (!Interface || !Interface->HasAnyClassFlags(CLASS_Interface) || BP->BlueprintType != BPTYPE_Normal) return Fail(TEXT("interface must identify an interface class and asset an ordinary Blueprint."));
        bool Exists = false; for (const auto& I : BP->ImplementedInterfaces) Exists |= I.Interface == Interface;
        if (Exists == (Action == TEXT("implement_interface"))) return Fail(TEXT("Interface is already implemented, or is not implemented for removal."));
    } else return Fail(TEXT("Unsupported Blueprint member action."));
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "BlueprintMembers", "Edit Blueprint members and signatures")); BP->Modify(); if (G) G->Modify();
    if (Action == TEXT("add_variable")) {
        if (!FBlueprintEditorUtils::AddMemberVariable(BP, *Name, Type, S(Args, TEXT("default")))) { Transaction.Cancel(); return Fail(TEXT("Unreal refused the variable type/default.")); }
    } else if (Action == TEXT("rename_variable")) FBlueprintEditorUtils::RenameMemberVariable(BP, *Name, *New);
    else if (Action == TEXT("remove_variable")) FBlueprintEditorUtils::RemoveMemberVariable(BP, *Name);
    else if (Action == TEXT("set_variable_type")) FBlueprintEditorUtils::ChangeMemberVariableType(BP, *Name, Type);
    else if (Action == TEXT("set_variable_default")) BP->NewVariables[VariableIndex].DefaultValue = S(Args, TEXT("default"));
    else if (Action == TEXT("add_function") || Action == TEXT("add_macro")) {
        G = FBlueprintEditorUtils::CreateNewGraph(BP, *Name, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass()); G->SetFlags(RF_Transactional);
        if (Action == TEXT("add_macro")) {
            FBlueprintEditorUtils::AddMacroGraph(BP, G, true, nullptr);
            TArray<UK2Node_Tunnel*> Tunnels; G->GetNodesOfClass(Tunnels);
            for (auto* Tunnel : Tunnels) {
                const auto& Params = Tunnel->bCanHaveOutputs ? Inputs : Outputs;
                for (const auto& P : Params) if (!Tunnel->CreateUserDefinedPin(*P.Name, P.Type, Tunnel->bCanHaveOutputs ? EGPD_Output : EGPD_Input, false)) return FCyUEResult::Error(TEXT("SignatureFailed"), TEXT("Macro tunnel pin creation failed; inspect or undo the graph."));
            }
        }
        else {
            FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, G, true, nullptr);
            TArray<UK2Node_FunctionEntry*> Entries; G->GetNodesOfClass(Entries);
            if (Entries.Num() != 1) return FCyUEResult::Error(TEXT("SignatureFailed"), TEXT("Function entry missing; graph remains available for inspection/Undo."));
            auto* Entry = Entries[0]; Entry->Modify();
            for (const auto& P : Inputs) {
                auto* Pin = Entry->CreateUserDefinedPin(*P.Name, P.Type, EGPD_Output, false);
                if (!Pin) return FCyUEResult::Error(TEXT("SignatureFailed"), TEXT("Input pin creation failed; inspect or undo the graph."));
                if (!P.Default.IsEmpty()) { for (const auto& UserPin : Entry->UserDefinedPins) if (UserPin->PinName == FName(*P.Name)) Entry->ModifyUserDefinedPinDefaultValue(UserPin, P.Default); }
            }
            if (Outputs.Num()) { auto* Result = FBlueprintEditorUtils::FindOrCreateFunctionResultNode(Entry); Result->Modify(); for (const auto& P : Outputs) if (!Result->CreateUserDefinedPin(*P.Name, P.Type, EGPD_Input, false)) return FCyUEResult::Error(TEXT("SignatureFailed"), TEXT("Output pin creation failed; inspect or undo the graph.")); }
        }
    } else if (Action == TEXT("set_signature")) {
        TArray<UK2Node_EditablePinBase*> InputNodes, OutputNodes;
        if (BP->MacroGraphs.Contains(G)) {
            TArray<UK2Node_Tunnel*> Tunnels; G->GetNodesOfClass(Tunnels); for (auto* Tunnel : Tunnels) { if (Tunnel->bCanHaveOutputs) InputNodes.Add(Tunnel); if (Tunnel->bCanHaveInputs) OutputNodes.Add(Tunnel); }
        } else {
            TArray<UK2Node_FunctionEntry*> Entries; G->GetNodesOfClass(Entries); for (auto* Entry : Entries) InputNodes.Add(Entry);
            TArray<UK2Node_FunctionResult*> Results; G->GetNodesOfClass(Results); for (auto* Result : Results) OutputNodes.Add(Result);
            if (InputNodes.Num() == 1 && OutputNodes.Num() == 0 && Outputs.Num()) OutputNodes.Add(FBlueprintEditorUtils::FindOrCreateFunctionResultNode(InputNodes[0]));
        }
        if (InputNodes.Num() != 1) return Fail(TEXT("The graph has no editable primary signature entry."));
        auto ReplacePins = [&](const TArray<UK2Node_EditablePinBase*>& Nodes, const TArray<FParameter>& Params, EEdGraphPinDirection Direction) {
            for (auto* Node : Nodes) {
                Node->Modify(); for (auto* P : Node->Pins) if (P) P->Modify(); const auto Old = Node->UserDefinedPins;
                for (const auto& P : Old) Node->RemoveUserDefinedPinByName(P->PinName);
                for (const auto& P : Params) {
                    if (!Node->CreateUserDefinedPin(*P.Name, P.Type, Direction, false)) return false;
                    if (!P.Default.IsEmpty()) for (const auto& UserPin : Node->UserDefinedPins) if (UserPin->PinName == FName(*P.Name)) Node->ModifyUserDefinedPinDefaultValue(UserPin, P.Default);
                }
            }
            return true;
        };
        if (!ReplacePins(InputNodes, Inputs, EGPD_Output) || !ReplacePins(OutputNodes, Outputs, EGPD_Input)) return FCyUEResult::Error(TEXT("SignatureFailed"), TEXT("Unreal refused part of the signature; inspect or Undo the graph."));
    } else if (Action == TEXT("rename_graph")) FBlueprintEditorUtils::RenameGraph(G, New);
    else if (Action == TEXT("remove_graph")) { FBlueprintEditorUtils::RemoveGraph(BP, G); G = nullptr; }
    else if (Action == TEXT("implement_interface")) {
#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 1
        if (!FBlueprintEditorUtils::ImplementNewInterface(BP, Interface->GetClassPathName())) { Transaction.Cancel(); return Fail(TEXT("Unreal refused the interface.")); }
    } else if (Action == TEXT("remove_interface")) FBlueprintEditorUtils::RemoveInterface(BP, Interface->GetClassPathName(), B(Args, TEXT("preserveFunctions"), true));
#else
        if (!FBlueprintEditorUtils::ImplementNewInterface(BP, Interface->GetFName())) { Transaction.Cancel(); return Fail(TEXT("Unreal refused the interface.")); }
    } else if (Action == TEXT("remove_interface")) FBlueprintEditorUtils::RemoveInterface(BP, Interface->GetFName(), B(Args, TEXT("preserveFunctions"), true));
#endif
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("asset"), BP->GetPathName()); Result->SetStringField(TEXT("action"), Action); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresCompile"), true); if (G) Result->SetStringField(TEXT("graph"), Id(G->GraphGuid));
    return FCyUEResult::Ok(Result);
}
FCyUEResult NodeAdd(const FCyUEContext&, const FObject& Args)
{
    auto* BP = Cast<UBlueprint>(Load(S(Args, TEXT("asset")))); auto* G = BP ? Graph(BP, S(Args, TEXT("graph"))) : nullptr;
    if (!G || !G->bEditable || BP->bBeingCompiled || BP->GetPathName().StartsWith(TEXT("/Engine/")) || !GEditor || GEditor->PlayWorld) return Fail(TEXT("Choose an editable Blueprint graph outside PIE."));
    const FString Kind = S(Args, TEXT("kind")); UClass* NodeClass = nullptr; UObject* Referenced = nullptr; UEdGraph* Macro = nullptr;
    if (Kind == TEXT("branch")) NodeClass = UK2Node_IfThenElse::StaticClass();
    else if (Kind == TEXT("sequence")) NodeClass = UK2Node_ExecutionSequence::StaticClass();
    else if (Kind == TEXT("reroute")) NodeClass = UK2Node_Knot::StaticClass();
    else if (Kind == TEXT("custom_event")) { FString Error; if (!NewName(BP, S(Args, TEXT("name")), Error)) return Fail(Error); NodeClass = UK2Node_CustomEvent::StaticClass(); }
    else if (Kind == TEXT("make_struct") || Kind == TEXT("break_struct")) { Referenced = Load(S(Args, TEXT("type"))); if (!Cast<UScriptStruct>(Referenced)) return Fail(TEXT("type must identify a struct.")); NodeClass = Kind == TEXT("make_struct") ? UK2Node_MakeStruct::StaticClass() : UK2Node_BreakStruct::StaticClass(); }
    else if (Kind == TEXT("cast")) { Referenced = Load(S(Args, TEXT("type"))); if (!Cast<UClass>(Referenced)) return Fail(TEXT("type must identify a class.")); NodeClass = UK2Node_DynamicCast::StaticClass(); }
    else if (Kind == TEXT("macro")) { auto* OwnerBP = Cast<UBlueprint>(Load(S(Args, TEXT("macroAsset")))); Macro = OwnerBP ? Graph(OwnerBP, S(Args, TEXT("macroGraph"))) : nullptr; if (!Macro || !OwnerBP->MacroGraphs.Contains(Macro)) return Fail(TEXT("Choose a macro graph from a Blueprint/macro library.")); NodeClass = UK2Node_MacroInstance::StaticClass(); }
#if CYUE_WITH_ANIM_GRAPH
    else if (Kind == TEXT("state_machine")) { if (!G->GetSchema()->IsA<UAnimationGraphSchema>()) return Fail(TEXT("State machines belong in animation pose graphs.")); NodeClass = UAnimGraphNode_StateMachine::StaticClass(); }
    else if (Kind == TEXT("state") || Kind == TEXT("conduit")) { if (!G->GetSchema()->IsA<UAnimationStateMachineSchema>()) return Fail(TEXT("States and conduits belong inside a state machine graph.")); NodeClass = Kind == TEXT("state") ? UAnimStateNode::StaticClass() : UAnimStateConduitNode::StaticClass(); }
#endif
    if (!NodeClass) return Fail(TEXT("Unsupported node kind or unavailable animation adapter."));
    if (NodeClass->IsChildOf(UK2Node::StaticClass()) && Kind != TEXT("state_machine") && G->GetSchema()->GetClass() != UEdGraphSchema_K2::StaticClass()) return Fail(TEXT("These K2 nodes require a standard K2 graph; animation states use their typed kinds."));
    if ((Kind == TEXT("state_machine") || Kind == TEXT("state") || Kind == TEXT("conduit")) && !CyUEEditorSupports::IsAvailable(TEXT("anim_graph"))) return Fail(TEXT("Animation graph support is disabled/unavailable."));
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "BlueprintNodeAdd", "Add native Blueprint graph node")); BP->Modify(); G->Modify();
    TArray<UEdGraph*> PreviousGraphs; BP->GetAllGraphs(PreviousGraphs);
    auto* Node = NewObject<UEdGraphNode>(G, NodeClass, NAME_None, RF_Transactional);
    if (auto* Struct = Cast<UK2Node_StructOperation>(Node)) Struct->StructType = CastChecked<UScriptStruct>(Referenced);
    if (auto* CastNode = Cast<UK2Node_DynamicCast>(Node)) CastNode->TargetType = CastChecked<UClass>(Referenced);
    if (auto* MacroNode = Cast<UK2Node_MacroInstance>(Node)) MacroNode->SetMacroGraph(Macro);
    if (auto* Event = Cast<UK2Node_CustomEvent>(Node)) Event->CustomFunctionName = *S(Args, TEXT("name"));
    if (!Node->IsCompatibleWithGraph(G)) { Transaction.Cancel(); return Fail(TEXT("The native node is incompatible with this graph.")); }
    G->AddNode(Node, false, false); Node->CreateNewGuid();
    Node->PostPlacedNewNode(); Node->AllocateDefaultPins(); Node->NodePosX = Args->HasField(TEXT("x")) ? Args->GetIntegerField(TEXT("x")) : 0; Node->NodePosY = Args->HasField(TEXT("y")) ? Args->GetIntegerField(TEXT("y")) : 0;
    if (!S(Args, TEXT("name")).IsEmpty() && !Cast<UK2Node_CustomEvent>(Node)) Node->OnRenameNode(S(Args, TEXT("name")));
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP); G->NotifyGraphChanged();
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("node"), Id(Node->NodeGuid)); Result->SetStringField(TEXT("object"), Node->GetPathName()); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresCompile"), true);
    TArray<UEdGraph*> CurrentGraphs; BP->GetAllGraphs(CurrentGraphs);
    FValues Subgraphs; for (auto* Sub : CurrentGraphs) if (Sub && !PreviousGraphs.Contains(Sub)) { auto R = MakeShared<FJsonObject>(); R->SetStringField(TEXT("graph"), Id(Sub->GraphGuid)); R->SetStringField(TEXT("object"), Sub->GetPathName()); Push(Subgraphs, R); } Result->SetArrayField(TEXT("subgraphs"), Subgraphs); return FCyUEResult::Ok(Result);
}
FCyUEResult GraphEdit(const FCyUEContext&, const FObject& Args)
{
    auto* BP = Cast<UBlueprint>(Load(S(Args, TEXT("asset")))); auto* G = BP ? Graph(BP, S(Args, TEXT("graph"))) : nullptr;
    if (!G || !G->bEditable || BP->bBeingCompiled || BP->GetOutermost()->HasAnyPackageFlags(PKG_Cooked) || BP->GetPathName().StartsWith(TEXT("/Engine/")) || !GEditor || GEditor->PlayWorld || GEditor->bIsSimulatingInEditor) return Fail(TEXT("Choose an editable Blueprint graph outside PIE/simulation."));
    UEdGraphNode* Node = nullptr; UEdGraphNode* Other = nullptr; UEdGraphPin* Pin = nullptr; UEdGraphPin* Target = nullptr;
    for (UEdGraphNode* N : G->Nodes) if (N) { if (Id(N->NodeGuid) == S(Args, TEXT("node"))) Node = N; if (Id(N->NodeGuid) == S(Args, TEXT("targetNode"))) Other = N; }
    if (!Node) return Fail(TEXT("Choose a node GUID from graph inspection."));
    const FString Action = S(Args, TEXT("action"));
    if (Action == TEXT("remove_node")) { if (!Node->CanUserDeleteNode()) return Fail(TEXT("This required graph node cannot be deleted.")); }
    else if (Action != TEXT("move_node")) {
        for (auto* P : Node->Pins) if (P && (Id(P->PinId) == S(Args, TEXT("pin")) || P->PinName.ToString() == S(Args, TEXT("pin")))) Pin = P;
        if (!Pin || Pin->bOrphanedPin) return Fail(TEXT("Choose a current pin GUID/name."));
        if (Action == TEXT("set_default")) {
            if (Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() || Pin->bDefaultValueIsReadOnly || Pin->bDefaultValueIsIgnored) return Fail(TEXT("Choose an unlinked editable input."));
            const FString Problem = G->GetSchema()->IsPinDefaultValid(Pin, S(Args, TEXT("value")), nullptr, FText::GetEmpty()); if (!Problem.IsEmpty()) return Fail(Problem);
        } else if (Action == TEXT("connect") || Action == TEXT("disconnect")) {
            if (Other) for (auto* P : Other->Pins) if (P && (Id(P->PinId) == S(Args, TEXT("targetPin")) || P->PinName.ToString() == S(Args, TEXT("targetPin")))) Target = P;
            if (!Target || Target == Pin || Target->bOrphanedPin) return Fail(TEXT("Choose a distinct target pin in this graph."));
            if (Action == TEXT("connect")) { auto Response = G->GetSchema()->CanCreateConnection(Pin, Target); const bool Breaks = Response.Response == CONNECT_RESPONSE_BREAK_OTHERS_A || Response.Response == CONNECT_RESPONSE_BREAK_OTHERS_B || Response.Response == CONNECT_RESPONSE_BREAK_OTHERS_AB;
                if (Response.Response != CONNECT_RESPONSE_MAKE && Response.Response != CONNECT_RESPONSE_MAKE_WITH_CONVERSION_NODE && !(Breaks && B(Args, TEXT("replaceLinks")))) return Fail(Response.Message.ToString());
            } else if (!Pin->LinkedTo.Contains(Target)) return Fail(TEXT("Pins are not connected."));
        } else return Fail(TEXT("Unsupported graph action."));
    }
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "BlueprintGraphSchemaEdit", "Edit Blueprint graph through its schema")); BP->Modify(); G->Modify(); for (UEdGraphNode* N : G->Nodes) if (N) { N->Modify(); for (auto* P : N->Pins) if (P) P->Modify(); }
    if (Action == TEXT("move_node")) { if (Args->HasField(TEXT("x"))) Node->NodePosX = Args->GetIntegerField(TEXT("x")); if (Args->HasField(TEXT("y"))) Node->NodePosY = Args->GetIntegerField(TEXT("y")); }
    else if (Action == TEXT("remove_node")) FBlueprintEditorUtils::RemoveNode(BP, Node, true);
    else if (Action == TEXT("connect")) { if (!G->GetSchema()->TryCreateConnection(Pin, Target)) return Fail(TEXT("The native graph schema refused the connection.")); }
    else if (Action == TEXT("disconnect")) G->GetSchema()->BreakSinglePinLink(Pin, Target);
    else G->GetSchema()->TrySetDefaultValue(*Pin, S(Args, TEXT("value")));
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP); G->NotifyGraphChanged(); auto Result = MakeShared<FJsonObject>(); Result->SetBoolField(TEXT("saved"), false); Result->SetBoolField(TEXT("requiresCompile"), true); return FCyUEResult::Ok(Result);
}
}
void Register()
{
    using namespace CyUEEditorToolSupport;
    Add(Owner, TEXT("ue_blueprint_node_add"), TEXT("Add native typed graph nodes: K2 branch, sequence, reroute, custom_event(name), make_struct/break_struct(type path), cast(type class), macro(macroAsset/macroGraph); animation state_machine, state and conduit when compiled. Returns node GUID/object and created subgraphs. Inspect graphs and use ue_blueprint_graph_edit for wiring. Records a transaction, requires compile, no save."),
        TEXT("\"asset\":") + Str() + TEXT(",\"graph\":") + Str() + TEXT(",\"kind\":{\"type\":\"string\",\"enum\":[\"branch\",\"sequence\",\"reroute\",\"custom_event\",\"make_struct\",\"break_struct\",\"cast\",\"macro\",\"state_machine\",\"state\",\"conduit\"]},\"name\":") + Str() + TEXT(",\"type\":") + Str() + TEXT(",\"macroAsset\":") + Str() + TEXT(",\"macroGraph\":") + Str() + TEXT(",\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000}"), TEXT("\"asset\",\"graph\",\"kind\""), true, true, false, NodeAdd);
    Add(Owner, TEXT("ue_blueprint_graph_edit"), TEXT("Edit any editable graph owned by a Blueprint through its actual native schema, including K2, animation pose, state machine and transition rules: connect/disconnect pins, set textual input defaults, move/remove nodes. Pin GUIDs or exact names accepted. Native schema can create conversion/transition nodes. Replacing occupied links requires replaceLinks. Compile separately; no save."),
        TEXT("\"asset\":") + Str() + TEXT(",\"graph\":") + Str() + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"connect\",\"disconnect\",\"set_default\",\"move_node\",\"remove_node\"]},\"node\":") + Str() + TEXT(",\"pin\":") + Str() + TEXT(",\"targetNode\":") + Str() + TEXT(",\"targetPin\":") + Str() + TEXT(",\"value\":{\"type\":\"string\",\"maxLength\":65536},\"replaceLinks\":{\"type\":\"boolean\"},\"x\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000},\"y\":{\"type\":\"integer\",\"minimum\":-1000000,\"maximum\":1000000}"), TEXT("\"asset\",\"graph\",\"action\",\"node\""), true, true, false, GraphEdit);
    Add(Owner, TEXT("ue_blueprint_create"), TEXT("Create a new unsaved Blueprint asset in /Game: ordinary Blueprint, function library, interface or macro library. Optional parent class for ordinary/macro Blueprints. Never overwrites packages. Compile and save explicitly; created project assets are not task temporary files."),
        TEXT("\"path\":") + Str() + TEXT(",\"parent\":") + Str() + TEXT(",\"kind\":{\"type\":\"string\",\"enum\":[\"normal\",\"function_library\",\"interface\",\"macro_library\"]}"), TEXT("\"path\""), true, false, false, Create, TEXT("Creates a persistent project-owned unsaved asset; task cleanup preserves it. Asset creation has no guaranteed Undo; no disk save."));
    Add(Owner, TEXT("ue_blueprint_members_edit"), TEXT("Edit Blueprint members: add/rename/remove variables, set type/default text; add functions with typed inputs/outputs; add macros; rename/remove user function/macro graphs; implement/remove interfaces. Types are builtin names or {category,object,container,valueType}. Supports structs/enums/object/class/interface/soft references and array/set/map. Structural editor transactions; compile separately to validate defaults/signatures. No save."),
        TEXT("\"asset\":") + Str() + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"add_variable\",\"rename_variable\",\"remove_variable\",\"set_variable_type\",\"set_variable_default\",\"add_function\",\"add_macro\",\"set_signature\",\"rename_graph\",\"remove_graph\",\"implement_interface\",\"remove_interface\"]},\"name\":") + Str() + TEXT(",\"newName\":") + Str() + TEXT(",\"type\":{},\"default\":{\"type\":\"string\",\"maxLength\":65536},\"graph\":") + Str() + TEXT(",\"interface\":") + Str() + TEXT(",\"preserveFunctions\":{\"type\":\"boolean\"},\"inputs\":{\"type\":\"array\",\"maxItems\":64},\"outputs\":{\"type\":\"array\",\"maxItems\":64}"),
        TEXT("\"asset\",\"action\""), true, true, false, Edit, TEXT("Structural editor transactions; changes can invalidate existing graph references. No automatic compile/save."));
    FCyUEMCPCoreModule::Get().Registry.SetOwnerAvailability(Owner, [](const FString&) { return CyUEEditorSupports::IsAvailable(TEXT("blueprint")) ? FString() : TEXT("Blueprint support is disabled/unavailable."); });
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
