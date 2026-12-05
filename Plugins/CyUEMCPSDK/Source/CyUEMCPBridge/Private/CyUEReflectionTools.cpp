// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyUEReflectionTools.h"
#include "CyUEEditorToolSupport.h"
#include "CyUEBridge.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "LevelUtils.h"
#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "ScopedTransaction.h"
#include "UObject/FieldIterator.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/StructOnScope.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Misc/DefaultValueHelper.h"
#include "Runtime/Launch/Resources/Version.h"

namespace CyUEReflectionTools
{
namespace
{
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.Reflection"));
constexpr int32 MaxDepth = 12, MaxElements = 4096, MaxString = 262144;
constexpr double MaxExactInteger = 9007199254740991.0;
thread_local int32 ReadBudget = 0;
thread_local int32 WriteBudget = 0;
FString CallUnavailable(UFunction* Function)
{
    if (!Function->GetTypedOuter<UClass>()) return TEXT("Standalone function/delegate signatures have no target class and cannot be invoked as object methods.");
    if (Function->HasAnyFunctionFlags(FUNC_Exec) || Function->GetName().Contains(TEXT("ConsoleCommand"))) return TEXT("Console/exec entry points are not exposed by the reflection call tool.");
    if (Function->GetOutermost()->GetName() == TEXT("/Script/PythonScriptPlugin")) return TEXT("Use the existing task-owned ue_python_execute tool for trusted Python execution.");
    if (Function->HasAnyFunctionFlags(FUNC_Delegate | FUNC_Net) || Function->HasMetaData(TEXT("Latent"))) return TEXT("Latent, delegate and network/RPC calls need a dedicated asynchronous adapter.");
    return FString();
}

template <typename T> FObject Metadata(T* Field)
{
    auto Result = MakeShared<FJsonObject>();
    // Include useful documentation/typing metadata without assuming it exists in cooked builds.
    for (const TCHAR* Key : {TEXT("ToolTip"), TEXT("ShortToolTip"), TEXT("DisplayName"), TEXT("Category"),
        TEXT("Keywords"), TEXT("DeprecatedFunction"), TEXT("DeprecationMessage"), TEXT("WorldContext"),
        TEXT("DefaultToSelf"), TEXT("Latent"), TEXT("LatentInfo"), TEXT("AdvancedDisplay"), TEXT("Units"),
        TEXT("ClampMin"), TEXT("ClampMax"), TEXT("UIMin"), TEXT("UIMax"), TEXT("EditCondition"),
        TEXT("AllowAbstract"), TEXT("AllowedClasses"), TEXT("Bitmask"), TEXT("BitmaskEnum")})
        if (Field->HasMetaData(Key)) Result->SetStringField(Key, Field->GetMetaData(Key).Left(8192));
    return Result;
}
FString Kind(UObject* Object)
{
    return Object->IsA<UClass>() ? TEXT("class") : Object->IsA<UFunction>() ? TEXT("function")
        : Object->IsA<UScriptStruct>() ? TEXT("struct") : Object->IsA<UEnum>() ? TEXT("enum") : TEXT("object");
}
FObject Identity(UObject* Object)
{
    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("name"), Object->GetName());
    Result->SetStringField(TEXT("path"), Object->GetPathName());
    Result->SetStringField(TEXT("kind"), Kind(Object));
    Result->SetStringField(TEXT("module"), Object->GetOutermost()->GetName());
    if (auto* Field = Cast<UField>(Object)) {
        Result->SetStringField(TEXT("description"), Field->GetToolTipText().ToString().Left(8192));
        Result->SetObjectField(TEXT("metadata"), Metadata(Field));
    }
    return Result;
}
bool Page(const FObject& Args, int32& Offset, int32& Limit)
{
    Offset = Args->HasField(TEXT("offset")) ? Args->GetIntegerField(TEXT("offset")) : 0;
    Limit = Args->HasField(TEXT("limit")) ? Args->GetIntegerField(TEXT("limit")) : 100;
    return Offset >= 0 && Limit > 0 && Limit <= 200;
}
UObject* Resolve(const FString& Path)
{
    if (Path.IsEmpty() || Path.Len() > 1024 || !Path.StartsWith(TEXT("/")) || Path.Contains(TEXT("'")) || Path.Contains(TEXT("\""))) return nullptr;
    UObject* Object = FindObject<UObject>(nullptr, *Path);
    if (!Object && FPackageName::IsValidObjectPath(Path)) Object = LoadObject<UObject>(nullptr, *Path);
    if (!Object && Path.Contains(TEXT(":"))) {
        FString ClassPath, Member; Path.Split(TEXT(":"), &ClassPath, &Member);
        if (FPackageName::IsValidObjectPath(ClassPath)) if (auto* Class = LoadObject<UClass>(nullptr, *ClassPath)) Object = Class->FindFunctionByName(*Member);
    }
    return IsValid(Object) ? Object : nullptr;
}
UStruct* ResolveType(const FString& Path)
{
    if (auto* BP = Cast<UBlueprint>(Resolve(Path))) return BP->GeneratedClass;
    return Cast<UStruct>(Resolve(Path));
}
UObject* Target(const FObject& Args)
{
    UObject* Object = Resolve(S(Args, TEXT("object")));
    if (B(Args, TEXT("classDefault"))) {
        if (auto* BP = Cast<UBlueprint>(Object)) Object = BP->GeneratedClass;
        auto* Class = Cast<UClass>(Object);
        return Class ? Class->GetDefaultObject() : nullptr;
    }
    return Object;
}
bool Editable(UObject* Object, FString& Error)
{
    if (!IsValid(Object) || !GEditor || GEditor->PlayWorld || GEditor->bIsSimulatingInEditor) { Error = TEXT("An editor object outside PIE/simulation is required."); return false; }
    if (Object->GetOutermost()->HasAnyPackageFlags(PKG_Cooked) || Object->GetPathName().StartsWith(TEXT("/Engine/")) || Object->GetPathName().StartsWith(TEXT("/Script/"))) {
        Error = TEXT("Engine/cooked/native default objects are read only. Choose a project/plugin asset or instance."); return false;
    }
    AActor* Actor = Cast<AActor>(Object); if (auto* Component = Cast<UActorComponent>(Object)) Actor = Component->GetOwner();
    if (Actor && !Object->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) {
        auto* World = GEditor->GetEditorWorldContext().World();
        if (Actor->GetWorld() != World || Actor->IsTemplate() || FLevelUtils::IsLevelLocked(Actor->GetLevel())) { Error = TEXT("Choose an actor/component in an unlocked editor level."); return false; }
    }
    if (!(Object->IsAsset() || Actor || Object->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Object->GetTypedOuter<UBlueprint>())) {
        Error = TEXT("Only assets, editor actors/components, Blueprint defaults and owned asset subobjects are editable.");
        UObject* Outer = Object->GetOuter();
        while (Outer) { if (Outer->IsAsset()) { Error.Empty(); return true; } Outer = Outer->GetOuter(); }
        return false;
    }
    return true;
}
bool Writable(FProperty* Property, UObject* Object, FString& Error)
{
    if (!Property->HasAnyPropertyFlags(CPF_Edit) || Property->HasAnyPropertyFlags(CPF_EditConst | CPF_InstancedReference | CPF_ContainsInstancedReference)) {
        Error = TEXT("The property must be editor-editable, not read only, and contain no instanced object ownership."); return false;
    }
    const bool Default = Object->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject);
    if (Property->HasAnyPropertyFlags(Default ? CPF_DisableEditOnTemplate : CPF_DisableEditOnInstance)) { Error = TEXT("This property is not editable on this instance/default object."); return false; }
    return true;
}
struct FValueStorage
{
    FProperty* Property;
    void* Data;
    explicit FValueStorage(FProperty* In) : Property(In), Data(FMemory::Malloc(In->GetSize(), In->GetMinAlignment())) { Property->InitializeValue(Data); }
    ~FValueStorage() { Property->DestroyValue(Data); FMemory::Free(Data); }
};
struct FLocation { FProperty* Root = nullptr; FProperty* Property = nullptr; void* Data = nullptr; TArray<FProperty*> Chain; };
bool Locate(UObject* Object, const FString& Path, FLocation& Out, FString& Error)
{
    if (Path.IsEmpty() || Path.Len() > 1024) { Error = TEXT("A property path is required."); return false; }
    TArray<FString> Parts; Path.ParseIntoArray(Parts, TEXT("."), false);
    if (Parts.Num() > MaxDepth) { Error = TEXT("Property path is too deep."); return false; }
    UStruct* Type = Object->GetClass(); void* Container = Object;
    for (int32 I = 0; I < Parts.Num(); ++I) {
        FString Name = Parts[I]; int32 Index = INDEX_NONE, Bracket;
        if (Name.FindChar(TEXT('['), Bracket)) {
            if (!Name.EndsWith(TEXT("]"))) { Error = TEXT("Invalid array index."); return false; }
            const FString Digits = Name.Mid(Bracket + 1, Name.Len() - Bracket - 2);
            if (Digits.IsEmpty() || !Digits.IsNumeric() || Digits.Len() > 8) { Error = TEXT("Array indexes must be nonnegative integers."); return false; }
            for (TCHAR C : Digits) if (!FChar::IsDigit(C)) { Error = TEXT("Invalid array index."); return false; }
            Index = FCString::Atoi(*Digits); Name = Name.Left(Bracket);
        }
        if (Name.Len() >= NAME_SIZE) { Error = TEXT("Property name exceeds Unreal's name limit."); return false; }
        FProperty* Property = FindFProperty<FProperty>(Type, *Name);
        if (!Property) { Error = TEXT("Property not found: ") + Name; return false; }
        if (!Out.Root) Out.Root = Property;
        Out.Chain.Add(Property);
        void* Data = Property->ContainerPtrToValuePtr<void>(Container);
        if (auto* Array = CastField<FArrayProperty>(Property)) {
            if (Index != INDEX_NONE) { FScriptArrayHelper Helper(Array, Data); if (!Helper.IsValidIndex(Index)) { Error = TEXT("Array index out of bounds."); return false; } Data = Helper.GetRawPtr(Index); Property = Array->Inner; }
        } else if (Index != INDEX_NONE) {
            if (Index >= Property->ArrayDim) { Error = TEXT("Fixed array index out of bounds."); return false; }
            Data = Property->ContainerPtrToValuePtr<void>(Container, Index);
        } else if (Property->ArrayDim != 1) { Error = TEXT("Select a fixed array element with [index]."); return false; }
        Out.Property = Property; Out.Data = Data;
        if (I + 1 < Parts.Num()) {
            auto* Struct = CastField<FStructProperty>(Property);
            if (!Struct) { Error = TEXT("Nested paths may cross structs and array elements, not UObject references."); return false; }
            Type = Struct->Struct; Container = Data;
        }
    }
    return true;
}
FObject Schema(FProperty* Property, int32 Depth)
{
    auto Result = MakeShared<FJsonObject>();
    if (Depth > 5) { Result->SetStringField(TEXT("type"), TEXT("object")); Result->SetBoolField(TEXT("x-cy-depth-limited"), true); return Result; }
    auto* ByteEnum = CastField<FByteProperty>(Property);
    if (CastField<FBoolProperty>(Property)) Result->SetStringField(TEXT("type"), TEXT("boolean"));
    else if (auto* Enum = CastField<FEnumProperty>(Property)) {
        Result->SetStringField(TEXT("type"), TEXT("string")); FValues Values;
        for (int32 I = 0; I < Enum->GetEnum()->NumEnums() && I < 200; ++I) Values.Add(MakeShared<FJsonValueString>(Enum->GetEnum()->GetNameStringByIndex(I)));
        Result->SetArrayField(TEXT("enum"), Values);
    } else if (ByteEnum && ByteEnum->Enum) {
        Result->SetStringField(TEXT("type"), TEXT("string")); FValues Values;
        for (int32 I = 0; I < ByteEnum->Enum->NumEnums() && I < 200; ++I) Values.Add(MakeShared<FJsonValueString>(ByteEnum->Enum->GetNameStringByIndex(I)));
        Result->SetArrayField(TEXT("enum"), Values);
    } else if (auto* Number = CastField<FNumericProperty>(Property)) Result->SetStringField(TEXT("type"), Number->IsInteger() ? TEXT("integer") : TEXT("number"));
    else if (auto* Array = CastField<FArrayProperty>(Property)) { Result->SetStringField(TEXT("type"), TEXT("array")); Result->SetObjectField(TEXT("items"), Schema(Array->Inner, Depth + 1)); }
    else if (auto* Set = CastField<FSetProperty>(Property)) { Result->SetStringField(TEXT("type"), TEXT("array")); Result->SetBoolField(TEXT("uniqueItems"), true); Result->SetObjectField(TEXT("items"), Schema(Set->ElementProp, Depth + 1)); }
    else if (auto* Map = CastField<FMapProperty>(Property)) {
        Result->SetStringField(TEXT("type"), TEXT("array")); auto Entry = MakeShared<FJsonObject>(), Fields = MakeShared<FJsonObject>();
        Entry->SetStringField(TEXT("type"), TEXT("object")); Fields->SetObjectField(TEXT("key"), Schema(Map->KeyProp, Depth + 1)); Fields->SetObjectField(TEXT("value"), Schema(Map->ValueProp, Depth + 1));
        Entry->SetObjectField(TEXT("properties"), Fields); Entry->SetArrayField(TEXT("required"), {MakeShared<FJsonValueString>(TEXT("key")), MakeShared<FJsonValueString>(TEXT("value"))}); Result->SetObjectField(TEXT("items"), Entry);
    } else if (auto* Struct = CastField<FStructProperty>(Property)) {
        Result->SetStringField(TEXT("type"), TEXT("object")); auto Fields = MakeShared<FJsonObject>(); int32 Count = 0;
        for (TFieldIterator<FProperty> It(Struct->Struct); It && Count++ < 200; ++It) Fields->SetObjectField(It->GetName(), Schema(*It, Depth + 1));
        Result->SetObjectField(TEXT("properties"), Fields); Result->SetBoolField(TEXT("additionalProperties"), false);
    } else if (CastField<FStrProperty>(Property) || CastField<FNameProperty>(Property) || CastField<FTextProperty>(Property) || CastField<FObjectPropertyBase>(Property) || CastField<FSoftObjectProperty>(Property) || CastField<FInterfaceProperty>(Property)) Result->SetStringField(TEXT("type"), TEXT("string"));
    else { Result->SetBoolField(TEXT("x-cy-unsupported"), true); }
    if (auto* Number = CastField<FNumericProperty>(Property)) if (Number->IsInteger() && !Number->IsEnum() && Property->GetSize() / Property->ArrayDim == 8) {
        Result->RemoveField(TEXT("type")); auto Numeric = MakeShared<FJsonObject>(), Decimal = MakeShared<FJsonObject>(); Numeric->SetStringField(TEXT("type"), TEXT("integer")); Decimal->SetStringField(TEXT("type"), TEXT("string")); Decimal->SetStringField(TEXT("pattern"), TEXT("^-?[0-9]+$"));
        Result->SetArrayField(TEXT("anyOf"), {MakeShared<FJsonValueObject>(Numeric), MakeShared<FJsonValueObject>(Decimal)});
    }
    if (CastField<FObjectPropertyBase>(Property) || CastField<FInterfaceProperty>(Property)) Result->SetArrayField(TEXT("type"), {MakeShared<FJsonValueString>(TEXT("string")), MakeShared<FJsonValueString>(TEXT("null"))});
    if (Property->ArrayDim > 1) Result->SetNumberField(TEXT("x-cy-fixed-array-size"), Property->ArrayDim);
    Result->SetStringField(TEXT("x-cy-cpp-type"), Property->GetCPPType());
    return Result;
}
}

TSharedRef<FJsonObject> DescribeProperty(FProperty* Property, int32 Depth)
{
    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("name"), Property->GetName()); Result->SetStringField(TEXT("type"), Property->GetCPPType());
    Result->SetStringField(TEXT("owner"), Property->GetOwnerStruct() ? Property->GetOwnerStruct()->GetPathName() : FString());
    Result->SetStringField(TEXT("description"), Property->GetToolTipText().ToString().Left(8192));
    Result->SetObjectField(TEXT("metadata"), Metadata(Property)); Result->SetObjectField(TEXT("schema"), Schema(Property, Depth));
    Result->SetBoolField(TEXT("editorVisible"), Property->HasAnyPropertyFlags(CPF_Edit));
    Result->SetBoolField(TEXT("blueprintVisible"), Property->HasAnyPropertyFlags(CPF_BlueprintVisible));
    Result->SetBoolField(TEXT("readOnly"), Property->HasAnyPropertyFlags(CPF_EditConst));
    Result->SetBoolField(TEXT("blueprintReadOnly"), Property->HasAnyPropertyFlags(CPF_BlueprintReadOnly));
    Result->SetBoolField(TEXT("input"), Property->HasAnyPropertyFlags(CPF_Parm) && !Property->HasAnyPropertyFlags(CPF_ReturnParm) && (!Property->HasAnyPropertyFlags(CPF_OutParm) || Property->HasAnyPropertyFlags(CPF_ReferenceParm | CPF_ConstParm)));
    Result->SetBoolField(TEXT("output"), Property->HasAnyPropertyFlags(CPF_OutParm) && !Property->HasAnyPropertyFlags(CPF_ConstParm));
    Result->SetBoolField(TEXT("return"), Property->HasAnyPropertyFlags(CPF_ReturnParm));
    Result->SetBoolField(TEXT("reference"), Property->HasAnyPropertyFlags(CPF_ReferenceParm));
    Result->SetBoolField(TEXT("const"), Property->HasAnyPropertyFlags(CPF_ConstParm));
    if (auto* Reference = CastField<FObjectPropertyBase>(Property)) Result->SetStringField(TEXT("objectClass"), Reference->PropertyClass->GetPathName());
    if (auto* Struct = CastField<FStructProperty>(Property)) Result->SetStringField(TEXT("struct"), Struct->Struct->GetPathName());
    return Result;
}
TSharedRef<FJsonObject> DescribeFunction(UFunction* Function)
{
    auto Result = Identity(Function); Result->SetStringField(TEXT("function"), Function->GetPathName());
    Result->SetBoolField(TEXT("pure"), Function->HasAnyFunctionFlags(FUNC_BlueprintPure));
    Result->SetBoolField(TEXT("static"), Function->HasAnyFunctionFlags(FUNC_Static));
    Result->SetBoolField(TEXT("callable"), Function->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure));
    Result->SetBoolField(TEXT("event"), Function->HasAnyFunctionFlags(FUNC_Event));
    Result->SetBoolField(TEXT("latent"), Function->HasMetaData(TEXT("Latent")));
    UClass* OwnerClass = Function->GetTypedOuter<UClass>();
    Result->SetStringField(TEXT("owner"), OwnerClass ? OwnerClass->GetPathName() : Function->GetOuter()->GetPathName());
    auto Inputs = MakeShared<FJsonObject>(), Outputs = MakeShared<FJsonObject>(); FValues Parameters, Required;
    for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) {
        auto P = DescribeProperty(*It); const FString Name = It->GetName(), DefaultKey = TEXT("CPP_Default_") + Name;
        const bool Input = P->GetBoolField(TEXT("input"));
        if (Input) {
            Inputs->SetObjectField(Name, Schema(*It, 0));
            if (Function->HasMetaData(*DefaultKey)) P->SetStringField(TEXT("defaultText"), Function->GetMetaData(*DefaultKey));
            else Required.Add(MakeShared<FJsonValueString>(Name));
        }
        if (P->GetBoolField(TEXT("output")) || P->GetBoolField(TEXT("return"))) Outputs->SetObjectField(Name, Schema(*It, 0));
        Push(Parameters, P);
    }
    Result->SetArrayField(TEXT("parameters"), Parameters);
    auto InputSchema = MakeShared<FJsonObject>(); InputSchema->SetStringField(TEXT("type"), TEXT("object"));
    InputSchema->SetObjectField(TEXT("properties"), Inputs); InputSchema->SetArrayField(TEXT("required"), Required); InputSchema->SetBoolField(TEXT("additionalProperties"), false);
    Result->SetObjectField(TEXT("inputSchema"), InputSchema);
    auto OutputSchema = MakeShared<FJsonObject>(); OutputSchema->SetStringField(TEXT("type"), TEXT("object")); OutputSchema->SetObjectField(TEXT("properties"), Outputs);
    Result->SetObjectField(TEXT("outputSchema"), OutputSchema);
    const FString Unavailable = CallUnavailable(Function); Result->SetBoolField(TEXT("directCallSupported"), Unavailable.IsEmpty());
    if (!Unavailable.IsEmpty()) Result->SetStringField(TEXT("directCallUnavailableReason"), Unavailable);
    return Result;
}

TSharedPtr<FJsonValue> ReadValue(FProperty* Property, const void* Data, FString& Error, int32 Depth)
{
    if (Depth == 0) ReadBudget = 16384;
    if (--ReadBudget < 0) { Error = TEXT("Value exceeds the total 16384-field/element budget; read a narrower property path."); return nullptr; }
    if (Depth > MaxDepth) { Error = TEXT("Value exceeds the maximum nesting depth."); return nullptr; }
    if (auto* Boolean = CastField<FBoolProperty>(Property)) return MakeShared<FJsonValueBoolean>(Boolean->GetPropertyValue(Data));
    UEnum* Enum = nullptr; FNumericProperty* EnumNumber = nullptr;
    if (auto* E = CastField<FEnumProperty>(Property)) { Enum = E->GetEnum(); EnumNumber = E->GetUnderlyingProperty(); }
    auto* ByteEnum = CastField<FByteProperty>(Property); if (ByteEnum && ByteEnum->Enum) { Enum = ByteEnum->Enum; EnumNumber = ByteEnum; }
    if (Enum) {
        const int64 Raw = EnumNumber->GetSignedIntPropertyValue(Data); const FString Name = Enum->GetNameStringByValue(Raw);
        if (Name.IsEmpty()) { Error = FString::Printf(TEXT("Enum value %lld has no declared entry in %s."), Raw, *Enum->GetPathName()); return nullptr; }
        return MakeShared<FJsonValueString>(Name);
    }
    if (auto* Number = CastField<FNumericProperty>(Property)) {
        if (Number->IsInteger()) {
            const FString Text = Number->GetNumericPropertyValueToString(Data); const double N = FCString::Atod(*Text);
            return FMath::Abs(N) > MaxExactInteger ? StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueString>(Text)) : StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueNumber>(N));
        }
        const double N = Number->GetFloatingPointPropertyValue(Data); if (!FMath::IsFinite(N)) { Error = TEXT("Nonfinite floating point values cannot be represented in JSON."); return nullptr; }
        return MakeShared<FJsonValueNumber>(N);
    }
    if (auto* Text = CastField<FStrProperty>(Property)) { const auto V = Text->GetPropertyValue(Data); if (V.Len() > MaxString) { Error = TEXT("String exceeds the value size limit."); return nullptr; } return MakeShared<FJsonValueString>(V); }
    if (auto* Name = CastField<FNameProperty>(Property)) return MakeShared<FJsonValueString>(Name->GetPropertyValue(Data).ToString());
    if (auto* Text = CastField<FTextProperty>(Property)) return MakeShared<FJsonValueString>(Text->GetPropertyValue(Data).ToString());
    if (auto* Soft = CastField<FSoftObjectProperty>(Property)) return MakeShared<FJsonValueString>(Soft->GetPropertyValue(Data).ToSoftObjectPath().ToString());
    if (auto* Interface = CastField<FInterfaceProperty>(Property)) {
        auto* Object = Interface->GetPropertyValuePtr(Data)->GetObject();
        return Object ? StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueString>(Object->GetPathName())) : StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueNull>());
    }
    if (auto* Reference = CastField<FObjectPropertyBase>(Property)) {
        auto* Object = Reference->GetObjectPropertyValue(Data);
        return Object ? StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueString>(Object->GetPathName())) : StaticCastSharedRef<FJsonValue>(MakeShared<FJsonValueNull>());
    }
    FValues Values;
    if (auto* Array = CastField<FArrayProperty>(Property)) {
        FScriptArrayHelper H(Array, Data); if (H.Num() > MaxElements) { Error = TEXT("Array exceeds 4096 elements; select an individual [index]."); return nullptr; }
        for (int32 I = 0; I < H.Num(); ++I) { auto V = ReadValue(Array->Inner, H.GetRawPtr(I), Error, Depth + 1); if (!V) return nullptr; Values.Add(V); }
        return MakeShared<FJsonValueArray>(Values);
    }
    if (auto* Set = CastField<FSetProperty>(Property)) {
        FScriptSetHelper H(Set, Data); if (H.Num() > MaxElements) { Error = TEXT("Set exceeds 4096 elements."); return nullptr; }
        for (int32 I = 0; I < H.GetMaxIndex(); ++I) if (H.IsValidIndex(I)) { auto V = ReadValue(Set->ElementProp, H.GetElementPtr(I), Error, Depth + 1); if (!V) return nullptr; Values.Add(V); }
        return MakeShared<FJsonValueArray>(Values);
    }
    if (auto* Map = CastField<FMapProperty>(Property)) {
        FScriptMapHelper H(Map, Data); if (H.Num() > MaxElements) { Error = TEXT("Map exceeds 4096 entries."); return nullptr; }
        for (int32 I = 0; I < H.GetMaxIndex(); ++I) if (H.IsValidIndex(I)) {
            auto K = ReadValue(Map->KeyProp, H.GetKeyPtr(I), Error, Depth + 1), V = ReadValue(Map->ValueProp, H.GetValuePtr(I), Error, Depth + 1); if (!K || !V) return nullptr;
            auto Entry = MakeShared<FJsonObject>(); Entry->SetField(TEXT("key"), K); Entry->SetField(TEXT("value"), V); Push(Values, Entry);
        }
        return MakeShared<FJsonValueArray>(Values);
    }
    if (auto* Struct = CastField<FStructProperty>(Property)) {
        auto Object = MakeShared<FJsonObject>(); int32 Count = 0;
        for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It) {
            if (++Count > MaxElements) { Error = TEXT("Struct has too many fields."); return nullptr; }
            if (It->ArrayDim != 1) { Error = TEXT("Fixed arrays within structs require an explicit property path."); return nullptr; }
            auto V = ReadValue(*It, It->ContainerPtrToValuePtr<void>(Data), Error, Depth + 1); if (!V) return nullptr; Object->SetField(It->GetName(), V);
        }
        return MakeShared<FJsonValueObject>(Object);
    }
    Error = TEXT("Unsupported reflected value type: ") + Property->GetCPPType(); return nullptr;
}

bool WriteValue(FProperty* Property, void* Data, const TSharedPtr<FJsonValue>& Value, FString& Error, int32 Depth)
{
    if (Depth == 0) WriteBudget = 16384;
    if (--WriteBudget < 0) { Error = TEXT("Value exceeds the total 16384-field/element budget."); return false; }
    if (!Value || Depth > MaxDepth) { Error = TEXT("Invalid value or nesting depth."); return false; }
    auto Bad = [&](const TCHAR* Expected) { Error = FString(TEXT("Expected ")) + Expected + TEXT(" for ") + Property->GetName(); return false; };
    if (auto* Boolean = CastField<FBoolProperty>(Property)) { if (Value->Type != EJson::Boolean) return Bad(TEXT("a boolean")); Boolean->SetPropertyValue(Data, Value->AsBool()); return true; }
    UEnum* Enum = nullptr; FNumericProperty* EnumNumber = nullptr;
    if (auto* E = CastField<FEnumProperty>(Property)) { Enum = E->GetEnum(); EnumNumber = E->GetUnderlyingProperty(); }
    auto* ByteEnum = CastField<FByteProperty>(Property); if (ByteEnum && ByteEnum->Enum) { Enum = ByteEnum->Enum; EnumNumber = ByteEnum; }
    if (Enum) {
        if (Value->Type != EJson::String || Value->AsString().Len() >= NAME_SIZE) return Bad(TEXT("an enum entry name"));
        const int32 Index = Enum->GetIndexByNameString(Value->AsString()); if (Index == INDEX_NONE) return Bad(TEXT("a valid enum entry name"));
        EnumNumber->SetIntPropertyValue(Data, Enum->GetValueByIndex(Index)); return true;
    }
    if (auto* Number = CastField<FNumericProperty>(Property)) {
        if (!Number->IsInteger()) {
            if (Value->Type != EJson::Number || !FMath::IsFinite(Value->AsNumber()) || (Property->GetSize() / Property->ArrayDim == 4 && FMath::Abs(Value->AsNumber()) > 3.402823466e38)) return Bad(TEXT("a finite representable number"));
            Number->SetFloatingPointPropertyValue(Data, Value->AsNumber()); return true;
        }
        FString Text;
        if (Value->Type == EJson::String) Text = Value->AsString();
        else if (Value->Type == EJson::Number && FMath::IsFinite(Value->AsNumber()) && FMath::Abs(Value->AsNumber()) <= MaxExactInteger && FMath::FloorToDouble(Value->AsNumber()) == Value->AsNumber()) Text = FString::Printf(TEXT("%.0f"), Value->AsNumber());
        else return Bad(TEXT("an exact integer (use a decimal string for 64-bit values)"));
        const bool Unsigned = CastField<FByteProperty>(Property) || CastField<FUInt16Property>(Property) || CastField<FUInt32Property>(Property) || CastField<FUInt64Property>(Property);
        const int32 Bits = Property->GetSize() / Property->ArrayDim * 8;
        const bool Negative = Text.StartsWith(TEXT("-")); FString Digits = Negative ? Text.Mid(1) : Text;
        if (Digits.IsEmpty() || Digits.Len() > 20 || (Unsigned && Negative)) return Bad(TEXT("an integer in the property's range"));
        uint64 N = 0; const uint64 Max = Unsigned ? (Bits == 64 ? MAX_uint64 : (uint64(1) << Bits) - 1) : (uint64(1) << (Bits - 1)) - (Negative ? 0 : 1);
        for (TCHAR C : Digits) { if (!FChar::IsDigit(C) || N > (Max - uint64(C - TEXT('0'))) / 10) return Bad(TEXT("an integer in the property's range")); N = N * 10 + uint64(C - TEXT('0')); }
        Number->SetIntPropertyValue(Data, Negative ? uint64(0) - N : N); return true;
    }
    if (auto* Text = CastField<FStrProperty>(Property)) { if (Value->Type != EJson::String || Value->AsString().Len() > MaxString) return Bad(TEXT("a bounded string")); Text->SetPropertyValue(Data, Value->AsString()); return true; }
    if (auto* Name = CastField<FNameProperty>(Property)) { if (Value->Type != EJson::String || Value->AsString().Len() >= NAME_SIZE) return Bad(TEXT("a name shorter than Unreal's NAME_SIZE limit")); Name->SetPropertyValue(Data, *Value->AsString()); return true; }
    if (auto* Text = CastField<FTextProperty>(Property)) { if (Value->Type != EJson::String || Value->AsString().Len() > MaxString) return Bad(TEXT("a bounded text string")); Text->SetPropertyValue(Data, FText::FromString(Value->AsString())); return true; }
    if (auto* Soft = CastField<FSoftObjectProperty>(Property)) {
        if (Value->Type != EJson::String && Value->Type != EJson::Null) return Bad(TEXT("a soft object path or null"));
        const FString Path = Value->Type == EJson::Null ? FString() : Value->AsString();
        if (Path.Len() > 1024) return Bad(TEXT("a bounded soft object path"));
        if (!Path.IsEmpty() && !FSoftObjectPath(Path).IsValid()) return Bad(TEXT("a valid soft object path"));
        Soft->SetPropertyValue(Data, FSoftObjectPtr(FSoftObjectPath(Path))); return true;
    }
    if (auto* Interface = CastField<FInterfaceProperty>(Property)) {
        UObject* Object = Value->Type == EJson::String ? Resolve(Value->AsString()) : nullptr;
        if (Value->Type != EJson::Null && (!Object || !Object->GetClass()->ImplementsInterface(Interface->InterfaceClass))) return Bad(TEXT("an object implementing the declared interface, or null"));
        auto* Target = Interface->GetPropertyValuePtr(Data); Target->SetObject(Object); Target->SetInterface(Object ? Object->GetInterfaceAddress(Interface->InterfaceClass) : nullptr); return true;
    }
    if (auto* Reference = CastField<FObjectPropertyBase>(Property)) {
        if (Property->HasAnyPropertyFlags(CPF_InstancedReference)) return Bad(TEXT("a non-instanced object reference"));
        UObject* Object = Value->Type == EJson::String ? Resolve(Value->AsString()) : nullptr;
        if (Value->Type != EJson::Null && (!Object || !Object->IsA(Reference->PropertyClass))) return Bad(TEXT("a compatible object path or null"));
        if (auto* ClassProperty = CastField<FClassProperty>(Property)) { auto* Class = Cast<UClass>(Object); if (Object && (!Class || !Class->IsChildOf(ClassProperty->MetaClass))) return Bad(TEXT("a compatible class path")); }
        Reference->SetObjectPropertyValue(Data, Object); return true;
    }
    if (auto* Struct = CastField<FStructProperty>(Property)) {
        if (Value->Type != EJson::Object) return Bad(TEXT("a struct object with reflected field names"));
        for (const auto& Entry : Value->AsObject()->Values) {
            if (FString(Entry.Key).Len() >= NAME_SIZE) return Bad(TEXT("a bounded struct field name"));
            auto* Child = FindFProperty<FProperty>(Struct->Struct, *FString(Entry.Key));
            if (!Child || Child->ArrayDim != 1 || Child->HasAnyPropertyFlags(CPF_EditConst | CPF_InstancedReference | CPF_ContainsInstancedReference)) return Bad(TEXT("writable struct fields"));
            if (!WriteValue(Child, Child->ContainerPtrToValuePtr<void>(Data), Entry.Value, Error, Depth + 1)) return false;
        }
        return true;
    }
    const FValues* Values = nullptr; if (!Value->TryGetArray(Values) || Values->Num() > MaxElements) return Bad(TEXT("an array of at most 4096 entries"));
    if (auto* Array = CastField<FArrayProperty>(Property)) {
        FScriptArrayHelper H(Array, Data); H.Resize(Values->Num());
        for (int32 I = 0; I < Values->Num(); ++I) if (!WriteValue(Array->Inner, H.GetRawPtr(I), (*Values)[I], Error, Depth + 1)) return false;
        return true;
    }
    if (auto* Set = CastField<FSetProperty>(Property)) {
        FScriptSetHelper H(Set, Data); H.EmptyElements();
        for (const auto& V : *Values) {
            int32 Index = H.AddDefaultValue_Invalid_NeedsRehash();
            if (!WriteValue(Set->ElementProp, H.GetElementPtr(Index), V, Error, Depth + 1)) return false;
            for (int32 I = 0; I < Index; ++I) if (H.IsValidIndex(I) && Set->ElementProp->Identical(H.GetElementPtr(I), H.GetElementPtr(Index))) return Bad(TEXT("unique set entries"));
        }
        H.Rehash(); return true;
    }
    if (auto* Map = CastField<FMapProperty>(Property)) {
        FScriptMapHelper H(Map, Data); H.EmptyValues();
        for (const auto& V : *Values) {
            if (V->Type != EJson::Object || !V->AsObject()->HasField(TEXT("key")) || !V->AsObject()->HasField(TEXT("value")) || V->AsObject()->Values.Num() != 2) return Bad(TEXT("map entries containing key and value"));
            int32 Index = H.AddDefaultValue_Invalid_NeedsRehash();
            if (!WriteValue(Map->KeyProp, H.GetKeyPtr(Index), V->AsObject()->TryGetField(TEXT("key")), Error, Depth + 1) || !WriteValue(Map->ValueProp, H.GetValuePtr(Index), V->AsObject()->TryGetField(TEXT("value")), Error, Depth + 1)) return false;
            for (int32 I = 0; I < Index; ++I) if (H.IsValidIndex(I) && Map->KeyProp->Identical(H.GetKeyPtr(I), H.GetKeyPtr(Index))) return Bad(TEXT("unique map keys"));
        }
        H.Rehash(); return true;
    }
    return Bad(TEXT("a supported reflected type (delegates and owned objects are not serialized)"));
}

namespace
{
FCyUEResult Search(const FCyUEContext&, const FObject& Args)
{
    int32 Offset, Limit; if (!Page(Args, Offset, Limit)) return Fail(TEXT("Invalid pagination."));
    const FString Filter = S(Args, TEXT("filter")), Module = S(Args, TEXT("module")), Requested = S(Args, TEXT("kind"));
    auto* Base = S(Args, TEXT("base")).IsEmpty() ? nullptr : Cast<UClass>(ResolveType(S(Args, TEXT("base"))));
    if (!S(Args, TEXT("base")).IsEmpty() && !Base) return Fail(TEXT("base must identify a loaded/loadable class."));
    TArray<UField*> Found;
    for (TObjectIterator<UField> It; It; ++It) {
        if (!IsValid(*It) || !(It->IsA<UClass>() || It->IsA<UScriptStruct>() || It->IsA<UEnum>())) continue;
        const FString K = Kind(*It);
        if ((!Requested.IsEmpty() && K != Requested) || (!Filter.IsEmpty() && !It->GetName().Contains(Filter)) || (!Module.IsEmpty() && !It->GetOutermost()->GetName().Contains(Module))) continue;
        if (Base) { auto* C = Cast<UClass>(*It); if (!C || !C->IsChildOf(Base)) continue; }
        if (auto* C = Cast<UClass>(*It)) if (C->HasAnyClassFlags(CLASS_NewerVersionExists) || C->GetName().StartsWith(TEXT("SKEL_")) || C->GetName().StartsWith(TEXT("REINST_"))) continue;
        Found.Add(*It);
    }
    Found.Sort([](const UField& A, const UField& B) { return A.GetPathName() < B.GetPathName(); });
    FValues Rows; for (int32 I = Offset; I < Found.Num() && I - Offset < Limit; ++I) {
        auto R = Identity(Found[I]); if (auto* C = Cast<UClass>(Found[I])) { R->SetStringField(TEXT("parent"), C->GetSuperClass() ? C->GetSuperClass()->GetPathName() : FString()); R->SetBoolField(TEXT("abstract"), C->HasAnyClassFlags(CLASS_Abstract)); }
        Push(Rows, R);
    }
    auto Result = MakeShared<FJsonObject>(); Result->SetArrayField(TEXT("types"), Rows); Result->SetNumberField(TEXT("total"), Found.Num()); Result->SetNumberField(TEXT("offset"), Offset);
    Result->SetStringField(TEXT("scope"), TEXT("Currently loaded reflected types. Use ue_assets_search for unloaded Blueprint/struct/enum assets; describe an explicit asset path to load it."));
    return FCyUEResult::Ok(Result);
}
FCyUEResult Describe(const FCyUEContext&, const FObject& Args)
{
    UObject* Field = Resolve(S(Args, TEXT("path")));
    if (auto* BP = Cast<UBlueprint>(Field)) Field = BP->GeneratedClass;
    if (!Field) return FCyUEResult::Error(TEXT("TypeNotFound"), TEXT("Use a reflected type/function path or compiled Blueprint asset."));
    if (auto* Function = Cast<UFunction>(Field)) return FCyUEResult::Ok(DescribeFunction(Function));
    auto Result = Identity(Field); int32 Offset, Limit; if (!Page(Args, Offset, Limit)) return Fail(TEXT("Invalid pagination."));
    if (auto* Enum = Cast<UEnum>(Field)) {
        FValues Rows; for (int32 I = Offset; I < Enum->NumEnums() && I - Offset < Limit; ++I) { auto R = MakeShared<FJsonObject>(); R->SetStringField(TEXT("name"), Enum->GetNameStringByIndex(I)); R->SetStringField(TEXT("value"), FString::Printf(TEXT("%lld"), Enum->GetValueByIndex(I))); R->SetStringField(TEXT("description"), Enum->GetToolTipTextByIndex(I).ToString()); Push(Rows, R); }
        Result->SetArrayField(TEXT("entries"), Rows); Result->SetNumberField(TEXT("total"), Enum->NumEnums());
    } else if (auto* Type = Cast<UStruct>(Field)) {
        Result->SetStringField(TEXT("parent"), Type->GetSuperStruct() ? Type->GetSuperStruct()->GetPathName() : FString());
        FValues Properties, Functions; int32 PTotal = 0, FTotal = 0; const FString Filter = S(Args, TEXT("filter"));
        const auto Flags = B(Args, TEXT("inherited"), true) ? EFieldIteratorFlags::IncludeSuper : EFieldIteratorFlags::ExcludeSuper;
        for (TFieldIterator<FProperty> It(Type, Flags); It; ++It) if (Filter.IsEmpty() || It->GetName().Contains(Filter)) { const int32 I = PTotal++; if (I >= Offset && I - Offset < Limit) Push(Properties, DescribeProperty(*It)); }
        if (auto* Class = Cast<UClass>(Type)) for (TFieldIterator<UFunction> It(Class, Flags); It; ++It) if (Filter.IsEmpty() || It->GetName().Contains(Filter)) { const int32 I = FTotal++; if (I >= Offset && I - Offset < Limit) Push(Functions, DescribeFunction(*It)); }
        Result->SetArrayField(TEXT("properties"), Properties); Result->SetNumberField(TEXT("propertyTotal"), PTotal); Result->SetArrayField(TEXT("functions"), Functions); Result->SetNumberField(TEXT("functionTotal"), FTotal);
    } else return Fail(TEXT("path must identify a class, struct, enum or UFunction."));
    Result->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(Result);
}
FCyUEResult Properties(const FCyUEContext&, const FObject& Args)
{
    UObject* Object = Target(Args); UStruct* Type = Object ? Object->GetClass() : ResolveType(S(Args, TEXT("type")));
    if (!Type) return Fail(TEXT("Supply object (optionally classDefault) or a reflected type path."));
    int32 Offset, Limit; if (!Page(Args, Offset, Limit)) return Fail(TEXT("Invalid pagination."));
    const FString Filter = S(Args, TEXT("filter")); FValues Rows; int32 Total = 0;
    const auto Flags = B(Args, TEXT("inherited"), true) ? EFieldIteratorFlags::IncludeSuper : EFieldIteratorFlags::ExcludeSuper;
    for (TFieldIterator<FProperty> It(Type, Flags); It; ++It) {
        if ((!Filter.IsEmpty() && !It->GetName().Contains(Filter)) || (B(Args, TEXT("editorOnly"), true) && !It->HasAnyPropertyFlags(CPF_Edit))) continue;
        const int32 I = Total++; if (I < Offset || I - Offset >= Limit) continue;
        auto Row = DescribeProperty(*It);
        if (Object && B(Args, TEXT("values"), true)) {
            FString Error; auto Value = It->ArrayDim == 1 ? ReadValue(*It, It->ContainerPtrToValuePtr<void>(Object), Error) : nullptr;
            if (Value) Row->SetField(TEXT("value"), Value); else Row->SetStringField(TEXT("valueUnavailable"), Error.IsEmpty() ? TEXT("Select fixed-array elements by index.") : Error);
            FString EditError; Row->SetBoolField(TEXT("editableByTool"), Editable(Object, EditError) && Writable(*It, Object, EditError));
        }
        Push(Rows, Row);
    }
    auto Result = MakeShared<FJsonObject>(); Result->SetArrayField(TEXT("properties"), Rows); Result->SetNumberField(TEXT("total"), Total); Result->SetNumberField(TEXT("offset"), Offset); Result->SetStringField(TEXT("type"), Type->GetPathName());
    if (Object) Result->SetStringField(TEXT("object"), Object->GetPathName());
    return FCyUEResult::Ok(Result);
}
FCyUEResult Call(const FCyUEContext&, const FObject& Args)
{
    // Arbitrary reflected calls have script-like side effects and always require explicit approval,
    // including Free/Token-only profiles and direct registry/Python callers.
    auto Runtime = FCyUEBridgeModule::Get().GetRuntime();
    auto Permissions = Runtime ? CyUEJson::Parse(Runtime->Call(TEXT("{\"action\":\"permissions\"}"))) : nullptr;
    if (!Permissions || !Permissions->GetBoolField(TEXT("writes"))) return FCyUEResult::Error(TEXT("AccessDenied"), TEXT("Enable Unreal modification permission before invoking reflected functions."));
    UObject* Object = Target(Args); UFunction* Function = nullptr;
    const FString Name = S(Args, TEXT("function"));
    if (!Name.StartsWith(TEXT("/")) && Name.Len() >= NAME_SIZE) return Fail(TEXT("Function name exceeds Unreal's name limit."));
    if (Object && !Name.StartsWith(TEXT("/"))) Function = Object->FindFunction(*Name);
    else Function = Cast<UFunction>(Resolve(Name));
    if (!Function) return Fail(TEXT("function must be a reflected function path, or a method name with object."));
    const FString Unavailable = CallUnavailable(Function); if (!Unavailable.IsEmpty()) return Fail(Unavailable);
    UClass* OwnerClass = Function->GetTypedOuter<UClass>();
    if (!OwnerClass) return Fail(TEXT("The function has no owning class."));
    if (Function->HasAnyFunctionFlags(FUNC_Static) && !Object) Object = OwnerClass->GetDefaultObject();
    if (!IsValid(Object) || !Object->IsA(OwnerClass)) return Fail(TEXT("A compatible target object is required for instance functions."));
    const TSharedPtr<FJsonObject>* Inputs = nullptr; if (Args->HasField(TEXT("arguments")) && !Args->TryGetObjectField(TEXT("arguments"), Inputs)) return Fail(TEXT("arguments must be a named object."));
    auto Values = Inputs ? *Inputs : MakeShared<FJsonObject>(); FStructOnScope Storage(Function);
    for (const auto& Entry : Values->Values) {
        if (FString(Entry.Key).Len() >= NAME_SIZE) return Fail(TEXT("Argument name exceeds Unreal's name limit."));
        auto* P = FindFProperty<FProperty>(Function, *FString(Entry.Key));
        if (!P || !P->HasAnyPropertyFlags(CPF_Parm) || P->HasAnyPropertyFlags(CPF_ReturnParm) || (P->HasAnyPropertyFlags(CPF_OutParm) && !P->HasAnyPropertyFlags(CPF_ReferenceParm | CPF_ConstParm))) return Fail(TEXT("Unknown or output-only argument: ") + FString(Entry.Key));
    }
    for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) {
        if (It->ArrayDim != 1) return Fail(TEXT("Fixed array parameters are not supported."));
        const bool Input = !It->HasAnyPropertyFlags(CPF_ReturnParm) && (!It->HasAnyPropertyFlags(CPF_OutParm) || It->HasAnyPropertyFlags(CPF_ReferenceParm | CPF_ConstParm));
        if (!Input) continue;
        void* Data = It->ContainerPtrToValuePtr<void>(Storage.GetStructMemory()); const auto V = Values->TryGetField(It->GetName()); FString Error;
        if (V) { if (!WriteValue(*It, Data, V, Error)) return Fail(It->GetName() + TEXT(": ") + Error); }
        else {
            const FString Key = TEXT("CPP_Default_") + It->GetName();
            if (!Function->HasMetaData(*Key)) return Fail(TEXT("Missing argument: ") + It->GetName());
            const FString Default = Function->GetMetaData(*Key);
#if ENGINE_MAJOR_VERSION >= 5
            if (!Default.IsEmpty() && !It->ImportText_Direct(*Default, Data, Object, PPF_None)) return Fail(TEXT("Cannot parse default for ") + It->GetName());
#else
            if (!Default.IsEmpty() && !It->ImportText(*Default, Data, PPF_None, Object)) return Fail(TEXT("Cannot parse default for ") + It->GetName());
#endif
        }
    }
    Object->ProcessEvent(Function, Storage.GetStructMemory());
    auto Result = MakeShared<FJsonObject>(), Outputs = MakeShared<FJsonObject>();
    for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) if (It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm) && !It->HasAnyPropertyFlags(CPF_ConstParm)) {
        FString Error; auto V = ReadValue(*It, It->ContainerPtrToValuePtr<void>(Storage.GetStructMemory()), Error);
        if (!V) return FCyUEResult::Error(TEXT("ResultSerializationFailed"), Error + TEXT(" The function already ran; no rollback was performed."));
        Outputs->SetField(It->GetName(), V);
    }
    Result->SetObjectField(TEXT("outputs"), Outputs); Result->SetStringField(TEXT("function"), Function->GetPathName()); Result->SetStringField(TEXT("object"), Object->GetPathName());
    Result->SetStringField(TEXT("saveBehavior"), TEXT("Function-controlled effects; no automatic save, transaction, rollback or hard timeout."));
    return FCyUEResult::Ok(Result);
}
}

FCyUEResult GetProperty(const FCyUEContext&, const FObject& Args)
{
    UObject* Object = Target(Args); if (!Object) return FCyUEResult::Error(TEXT("ObjectNotFound"), TEXT("Use a loaded/loadable object path, or classDefault with a class/Blueprint."));
    FLocation At; FString Error; if (!Locate(Object, S(Args, TEXT("property")), At, Error)) return Fail(Error);
    auto V = ReadValue(At.Property, At.Data, Error); if (!V) return FCyUEResult::Error(TEXT("ValueUnsupported"), Error);
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("object"), Object->GetPathName()); Result->SetStringField(TEXT("property"), S(Args, TEXT("property"))); Result->SetField(TEXT("value"), V); Result->SetObjectField(TEXT("descriptor"), DescribeProperty(At.Property));
    return FCyUEResult::Ok(Result);
}
FCyUEResult SetProperty(const FCyUEContext&, const FObject& Args)
{
    UObject* Object = Target(Args); FString Error;
    if (!Editable(Object, Error)) return FCyUEResult::Error(TEXT("ObjectUnavailable"), Error);
    FLocation At; if (!Locate(Object, S(Args, TEXT("property")), At, Error)) return Fail(Error);
    for (auto* P : At.Chain) if (!Writable(P, Object, Error)) return Fail(Error);
    FValueStorage Copy(At.Property); At.Property->CopySingleValue(Copy.Data, At.Data);
    if (!WriteValue(At.Property, Copy.Data, Args->TryGetField(TEXT("value")), Error)) return Fail(Error);
    auto Before = ReadValue(At.Property, At.Data, Error); if (!Before) return Fail(Error);
    auto After = ReadValue(At.Property, Copy.Data, Error); if (!After) return Fail(Error);
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "ReflectionSet", "Set reflected editor property"));
    Object->Modify(); if (auto* Component = Cast<UActorComponent>(Object)) if (auto* Actor = Component->GetOwner()) Actor->Modify();
    Object->PreEditChange(At.Root); At.Property->CopySingleValue(At.Data, Copy.Data);
    FEditPropertyChain Chain; for (auto* P : At.Chain) Chain.AddTail(P);
    FPropertyChangedEvent Event(At.Property, EPropertyChangeType::ValueSet); Event.MemberProperty = At.Root;
    FPropertyChangedChainEvent ChainEvent(Chain, Event); Object->PostEditChangeChainProperty(ChainEvent); Object->MarkPackageDirty();
    if (Object->HasAnyFlags(RF_ClassDefaultObject)) {
        if (auto* BP = Cast<UBlueprint>(Object->GetClass()->ClassGeneratedBy)) BP->MarkPackageDirty();
    }
    auto Result = MakeShared<FJsonObject>(); Result->SetStringField(TEXT("object"), Object->GetPathName()); Result->SetStringField(TEXT("property"), S(Args, TEXT("property"))); Result->SetField(TEXT("before"), Before); Result->SetField(TEXT("value"), After); Result->SetBoolField(TEXT("saved"), false);
    return FCyUEResult::Ok(Result);
}
void Register()
{
    using namespace CyUEEditorToolSupport; const FString String = Str(), Common = TEXT("\"object\":") + String + TEXT(",\"classDefault\":{\"type\":\"boolean\"}");
    Add(Owner, TEXT("ue_reflection_search"), TEXT("Discover loaded reflected classes, structs and enums by name, module/package, kind and base class. Includes project/plugin types. Does not load every asset or module. Use ue_assets_search for unloaded type assets and describe their path to load one."),
        TEXT("\"filter\":") + String + TEXT(",\"module\":") + String + TEXT(",\"kind\":{\"type\":\"string\",\"enum\":[\"class\",\"struct\",\"enum\"]},\"base\":") + String + TEXT(",") + Paging(), TEXT(""), false, false, false, Search, TEXT("Read-only type discovery."));
    Add(Owner, TEXT("ue_reflection_describe"), TEXT("Describe a reflected class, struct, enum or exact UFunction path, including C++ tooltips/metadata, inheritance, property schemas and complete function parameters/defaults/outputs. Properties and functions are independently paged with the same offset/limit. Describing an asset may load it."),
        TEXT("\"path\":") + String + TEXT(",\"filter\":") + String + TEXT(",\"inherited\":{\"type\":\"boolean\"},") + Paging(), TEXT("\"path\""), false, false, false, Describe, TEXT("Inspection may load a requested object; no project edits."));
    Add(Owner, TEXT("ue_reflection_properties"), TEXT("Discover properties on any loaded/loadable object or reflected type, including inherited members, types, schemas, documentation, edit flags and structured values. classDefault=true resolves Blueprint/class defaults. editorOnly defaults true. values=false avoids exporting values. Unsupported values report a reason."),
        Common + TEXT(",\"type\":") + String + TEXT(",\"filter\":") + String + TEXT(",\"inherited\":{\"type\":\"boolean\"},\"editorOnly\":{\"type\":\"boolean\"},\"values\":{\"type\":\"boolean\"},") + Paging(), TEXT(""), false, false, false, Properties, TEXT("Inspection may load a requested object; no project edits."));
    Add(Owner, TEXT("ue_reflection_get"), TEXT("Read a typed reflected property on an object/asset or Blueprint/class default. Nested struct fields and array indexes use Settings.Items[0].Name. Arrays/sets use JSON arrays; maps use [{key,value}]; enums use names; 64-bit integers outside exact JSON range use decimal strings. Maximum depth 12, 4096 collection items. Does not traverse object references."),
        Common + TEXT(",\"property\":") + String, TEXT("\"object\",\"property\""), false, false, false, GetProperty, TEXT("Read only; may load the requested object."));
    Add(Owner, TEXT("ue_reflection_set"), TEXT("Transactionally set a reflected editable property on a project/plugin asset, asset-owned subobject, editor actor/component or Blueprint default. Supports partial structs, arrays, sets, maps, enums, text, soft/hard references and exact 64-bit integers. Validates a copy before editing. Nested paths do not cross UObject references. Refuses read-only/cooked/engine objects and instanced ownership. Does not save."),
        Common + TEXT(",\"property\":") + String + TEXT(",\"value\":{}"), TEXT("\"object\",\"property\",\"value\""), true, true, false, SetProperty, TEXT("Editor transaction and property change notifications; no save. Custom callback side effects follow their own Undo behavior."));
    Add(Owner, TEXT("ue_reflection_call"), TEXT("Invoke an exact reflected UFunction with typed named JSON arguments and return/out values, without Python. object is required for instance methods; static methods use their class default. Describe first for parameter schemas. Always requires explicit Unreal modification permission in every access profile. Refuses latent/delegate/RPC calls. Function-controlled effects, no guaranteed Undo, save, rollback or timeout."),
        Common + TEXT(",\"function\":") + String + TEXT(",\"arguments\":{\"type\":\"object\"}"), TEXT("\"function\""), true, false, true, Call, TEXT("Trusted reflected function with function-controlled effects. Requires explicit write permission; no automatic save/Undo/rollback."));
}
void Unregister()
{
    if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner);
}
}
