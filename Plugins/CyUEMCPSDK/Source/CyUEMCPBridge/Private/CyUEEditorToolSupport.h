#pragma once
#include "CyUERegistry.h"
#include "Misc/PackageName.h"

namespace CyUEEditorToolSupport {
using FObject = TSharedRef<FJsonObject>;
using FValues = TArray<TSharedPtr<FJsonValue>>;
inline FString S(const FObject& P, const TCHAR* Key) { FString V; P->TryGetStringField(Key, V); return V; }
inline bool B(const FObject& P, const TCHAR* Key, bool Default = false) { bool V = Default; P->TryGetBoolField(Key, V); return V; }
inline void Push(FValues& A, const FObject& O) { A.Add(MakeShared<FJsonValueObject>(O)); }
inline FCyUEResult Fail(const FString& Message) { return FCyUEResult::Error(TEXT("InvalidParameters"), Message); }
inline FString Id(const FGuid& Guid) { return Guid.ToString(EGuidFormats::DigitsWithHyphens); }
inline bool Path(const FString& Value) { return Value.Len() <= 1024 && FPackageName::IsValidObjectPath(Value); }
inline UObject* Load(const FString& Value) { if (!Path(Value)) return nullptr; auto* O = FindObject<UObject>(nullptr, *Value); return O ? O : LoadObject<UObject>(nullptr, *Value); }
inline FString Validate(const FObject& Rule, const TSharedPtr<FJsonValue>& Value, const FString& At = TEXT("arguments"), int32 Depth = 0) {
    if (Depth > 12 || !Value) return At + TEXT(": invalid JSON depth/value");
    FString Kind; Rule->TryGetStringField(TEXT("type"), Kind);
    if (Kind.IsEmpty()) return FString();
    const auto Type = Value->Type;
    if ((Kind == TEXT("object") && Type != EJson::Object) || (Kind == TEXT("array") && Type != EJson::Array) || (Kind == TEXT("string") && Type != EJson::String) || (Kind == TEXT("boolean") && Type != EJson::Boolean) || ((Kind == TEXT("integer") || Kind == TEXT("number")) && Type != EJson::Number)) return At + TEXT(": wrong JSON type");
    double Bound;
    if (Type == EJson::Number) {
        const double N = Value->AsNumber();
        if (!FMath::IsFinite(N) || (Kind == TEXT("integer") && (N < MIN_int32 || N > MAX_int32 || N != static_cast<int32>(N))) || (Rule->TryGetNumberField(TEXT("minimum"), Bound) && N < Bound) || (Rule->TryGetNumberField(TEXT("maximum"), Bound) && N > Bound)) return At + TEXT(": number outside allowed range");
    }
    if (Type == EJson::String && ((Rule->TryGetNumberField(TEXT("maxLength"), Bound) && Value->AsString().Len() > Bound) || (Rule->TryGetNumberField(TEXT("minLength"), Bound) && Value->AsString().Len() < Bound))) return At + TEXT(": invalid string length");
    const FValues* Enum = nullptr;
    if (Rule->TryGetArrayField(TEXT("enum"), Enum)) { bool Found = false; for (const auto& E : *Enum) if (E->Type == Type && E->AsString() == Value->AsString()) Found = true; if (!Found) return At + TEXT(": unsupported value"); }
    if (Type == EJson::Object) {
        const auto O = Value->AsObject(); const TSharedPtr<FJsonObject>* Properties = nullptr;
        if (Rule->TryGetObjectField(TEXT("properties"), Properties)) for (const auto& Entry : O->Values) {
            const FString Key(*Entry.Key); const TSharedPtr<FJsonObject>* Child = nullptr;
            if (!(*Properties)->TryGetObjectField(Key, Child)) return At + TEXT(": unknown field ") + Key;
            const FString Error = Validate((*Child).ToSharedRef(), Entry.Value, At + TEXT(".") + Key, Depth + 1); if (!Error.IsEmpty()) return Error;
        }
        const FValues* Required = nullptr; if (Rule->TryGetArrayField(TEXT("required"), Required)) for (const auto& Key : *Required) if (!O->HasField(Key->AsString())) return At + TEXT(": missing ") + Key->AsString();
    }
    if (Type == EJson::Array) {
        const auto& A = Value->AsArray();
        if ((Rule->TryGetNumberField(TEXT("minItems"), Bound) && A.Num() < Bound) || (Rule->TryGetNumberField(TEXT("maxItems"), Bound) && A.Num() > Bound)) return At + TEXT(": invalid array size");
        const TSharedPtr<FJsonObject>* Item = nullptr; if (Rule->TryGetObjectField(TEXT("items"), Item)) for (const auto& V : A) { const auto Error = Validate((*Item).ToSharedRef(), V, At, Depth + 1); if (!Error.IsEmpty()) return Error; }
    }
    return FString();
}
inline void Add(FName Owner, const TCHAR* Name, const TCHAR* Description, const FString& Properties, const TCHAR* Required, bool Mutates, bool Undo, bool Saves, FCyUEHandler Handler, const TCHAR* Effects = TEXT("Editor transaction; no automatic save.")) {
    auto D = MakeShared<FJsonObject>(); D->SetStringField(TEXT("id"), Name); D->SetStringField(TEXT("description"), Description);
    auto Schema = CyUEJson::Parse(TEXT("{\"type\":\"object\",\"properties\":{") + Properties + TEXT("},\"required\":[") + Required + TEXT("],\"additionalProperties\":false}"));
    check(Schema); D->SetObjectField(TEXT("inputSchema"), Schema); D->SetObjectField(TEXT("outputSchema"), CyUEJson::Parse(TEXT("{\"type\":\"object\"}")));
    auto E = MakeShared<FJsonObject>(); E->SetBoolField(TEXT("modifiesProject"), Mutates); E->SetBoolField(TEXT("undoSupported"), Undo); E->SetBoolField(TEXT("savesToDisk"), Saves); E->SetStringField(TEXT("saveBehavior"), Effects); D->SetObjectField(TEXT("x-cy-unreal"), E);
    FString Error; if (!FCyUEMCPCoreModule::Get().Registry.Register(Owner, D, Mutates, [Schema, Handler](const FCyUEContext& C, const FObject& P) { const FString E = Validate(Schema.ToSharedRef(), MakeShared<FJsonValueObject>(P)); return E.IsEmpty() ? Handler(C, P) : Fail(E); }, Error)) UE_LOG(LogTemp, Error, TEXT("CyUE editor tools: %s"), *Error);
}
inline FString Str() { return TEXT("{\"type\":\"string\",\"maxLength\":1024}"); }
inline FString Vector() { return TEXT("{\"type\":\"array\",\"minItems\":3,\"maxItems\":3,\"items\":{\"type\":\"number\",\"minimum\":-1000000000,\"maximum\":1000000000}}"); }
inline FString Paging() { return TEXT("\"offset\":{\"type\":\"integer\",\"minimum\":0},\"limit\":{\"type\":\"integer\",\"minimum\":1,\"maximum\":200}"); }
inline FVector Vec(const FObject& P, const TCHAR* Key, const FVector& Default = FVector::ZeroVector) { const FValues* A = nullptr; return P->TryGetArrayField(Key, A) && A->Num() == 3 ? FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) : Default; }
inline FValues Vec(const FVector& V) { return {MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z)}; }
}
