#include "CyUELevelTools.h"
#include "CyUEEditorToolSupport.h"
#include "Editor.h"
#include "EditorLevelUtils.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Selection.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FileHelpers.h"
#include "LevelUtils.h"
#include "Runtime/Launch/Resources/Version.h"
#include "ScopedTransaction.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectHash.h"

namespace CyUELevelTools {
namespace {
using namespace CyUEEditorToolSupport;
const FName Owner(TEXT("CyUEMCPBridge.LevelTools"));
UWorld* World() { return GEditor && !GEditor->PlayWorld && !GEditor->bIsSimulatingInEditor ? GEditor->GetEditorWorldContext().World() : nullptr; }
ULevel* Level(UWorld* W, const FString& Name) { if (Name.IsEmpty()) return W->GetCurrentLevel(); for (auto* L : W->GetLevels()) if (L && (L->GetPathName() == Name || L->GetOutermost()->GetName() == Name)) return L; return nullptr; }
AActor* Actor(UWorld* W, const FString& Name) { auto* A = FindObject<AActor>(nullptr, *Name); return IsValid(A) && A->GetWorld() == W && W->GetLevels().Contains(A->GetLevel()) ? A : nullptr; }
bool Editable(AActor* A) { return IsValid(A) && !A->IsTemplate() && A->IsEditable() && !FLevelUtils::IsLevelLocked(A->GetLevel()); }
TArray<FString> Unsaved(UWorld* W) {
    TSet<UPackage*> Packages; Packages.Add(W->GetOutermost());
    for (auto* L : W->GetLevels()) if (L) { Packages.Add(L->GetOutermost()); for (auto* External : L->GetOutermost()->GetExternalPackages()) if (External && External->IsDirty()) {
        // Deleted, never-saved transient actors leave package objects in the Undo buffer.
        // A dirty package on disk still represents a deletion that must be saved.
        bool Relevant = FPackageName::DoesPackageExist(External->GetName());
        if (!Relevant) {
            TArray<UObject*> Objects;
            GetObjectsWithPackage(External, Objects);
            for (auto* O : Objects) if (IsValid(O)) {
                auto* A = Cast<AActor>(O);
                if (!A) A = O->GetTypedOuter<AActor>();
                if (A ? IsValid(A) && A->GetWorld() == W : O->GetWorld() == W) { Relevant = true; break; }
            }
        }
        if (Relevant) Packages.Add(External);
    } }
    TArray<FString> Result; for (auto* P : Packages) if (P->IsDirty()) Result.Add(P->GetName()); Result.Sort(); return Result;
}
FObject Info(AActor* A) {
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("actor"), A->GetPathName()); O->SetStringField(TEXT("label"), A->GetActorLabel()); O->SetStringField(TEXT("class"), A->GetClass()->GetPathName()); O->SetStringField(TEXT("level"), A->GetLevel()->GetPathName());
    O->SetStringField(TEXT("folder"), A->GetFolderPath().ToString()); O->SetStringField(TEXT("parent"), A->GetAttachParentActor() ? A->GetAttachParentActor()->GetPathName() : FString());
    O->SetBoolField(TEXT("selected"), A->IsSelected()); O->SetBoolField(TEXT("editable"), Editable(A)); O->SetArrayField(TEXT("location"), Vec(A->GetActorLocation())); O->SetArrayField(TEXT("scale"), Vec(A->GetActorScale3D()));
    const auto R = A->GetActorRotation(); O->SetArrayField(TEXT("rotation"), Vec(FVector(R.Pitch, R.Yaw, R.Roll))); return O;
}
FCyUEResult InspectLevels(const FCyUEContext&, const FObject&) {
    auto* W = World(); if (!W) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("Stop PIE/simulation and use an editor world."));
    auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("world"), W->GetPathName()); O->SetStringField(TEXT("currentLevel"), W->GetCurrentLevel()->GetPathName()); O->SetStringField(TEXT("map"), W->GetOutermost()->GetName());
    FValues Levels; for (auto* L : W->GetLevels()) if (L) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("level"), L->GetPathName()); V->SetStringField(TEXT("package"), L->GetOutermost()->GetName()); V->SetBoolField(TEXT("dirty"), L->GetOutermost()->IsDirty()); V->SetBoolField(TEXT("visible"), L->bIsVisible); V->SetBoolField(TEXT("locked"), FLevelUtils::IsLevelLocked(L)); V->SetNumberField(TEXT("actorSlots"), L->Actors.Num()); Push(Levels, V); }
    FValues Streaming; for (auto* L : W->GetStreamingLevels()) if (L) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("package"), L->GetWorldAssetPackageName()); V->SetBoolField(TEXT("loaded"), L->GetLoadedLevel() != nullptr); Push(Streaming, V); }
    O->SetArrayField(TEXT("levels"), Levels); O->SetArrayField(TEXT("streaming"), Streaming);
    FValues Dirty; for (const auto& Name : Unsaved(W)) Dirty.Add(MakeShared<FJsonValueString>(Name)); O->SetArrayField(TEXT("unsavedPackages"), Dirty);
#if ENGINE_MAJOR_VERSION >= 5
    O->SetBoolField(TEXT("partitioned"), W->IsPartitionedWorld());
#else
    O->SetBoolField(TEXT("partitioned"), false);
#endif
    return FCyUEResult::Ok(O);
}
FCyUEResult List(const FCyUEContext&, const FObject& P) {
    auto* W = World(); if (!W) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("An editor world is required; PIE is refused."));
    const FString LevelName = S(P, TEXT("level")), Filter = S(P, TEXT("filter")), Class = S(P, TEXT("class")); ULevel* L = LevelName.IsEmpty() ? nullptr : Level(W, LevelName);
    if (!LevelName.IsEmpty() && !L) return FCyUEResult::Error(TEXT("LevelNotFound"), TEXT("Choose a loaded level from ue_levels_inspect."));
    const int32 Offset = P->HasField(TEXT("offset")) ? P->GetIntegerField(TEXT("offset")) : 0, Limit = P->HasField(TEXT("limit")) ? P->GetIntegerField(TEXT("limit")) : 100;
    TArray<AActor*> Found; for (TActorIterator<AActor> It(W); It; ++It) if (IsValid(*It) && (!L || It->GetLevel() == L) && (!B(P, TEXT("selectedOnly")) || It->IsSelected()) && (Filter.IsEmpty() || It->GetActorLabel().Contains(Filter) || It->GetName().Contains(Filter)) && (Class.IsEmpty() || It->GetClass()->GetPathName() == Class)) Found.Add(*It);
    Found.Sort([](const AActor& A, const AActor& B) { return A.GetPathName() < B.GetPathName(); }); FValues Items;
    for (int32 I = Offset; I < Found.Num() && I - Offset < Limit; ++I) Push(Items, Info(Found[I])); auto O = MakeShared<FJsonObject>(); O->SetArrayField(TEXT("actors"), Items); O->SetNumberField(TEXT("total"), Found.Num()); O->SetNumberField(TEXT("offset"), Offset); return FCyUEResult::Ok(O);
}
FCyUEResult InspectActor(const FCyUEContext&, const FObject& P) {
    auto* W = World(); auto* A = W ? Actor(W, S(P, TEXT("actor"))) : nullptr; if (!A) return FCyUEResult::Error(TEXT("ActorNotFound"), TEXT("Choose a loaded actor in this editor world."));
    auto O = Info(A); FValues Components, Tags; for (auto Tag : A->Tags) Tags.Add(MakeShared<FJsonValueString>(Tag.ToString())); O->SetArrayField(TEXT("tags"), Tags);
    TArray<UActorComponent*> All; A->GetComponents(All); for (int32 I = 0; I < All.Num() && I < 200; ++I) if (auto* C = All[I]) { auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("component"), C->GetPathName()); V->SetStringField(TEXT("class"), C->GetClass()->GetPathName()); if (auto* Scene = Cast<USceneComponent>(C)) { V->SetArrayField(TEXT("location"), Vec(Scene->GetRelativeLocation())); V->SetArrayField(TEXT("scale"), Vec(Scene->GetRelativeScale3D())); } Push(Components, V); }
    O->SetArrayField(TEXT("components"), Components); O->SetNumberField(TEXT("componentTotal"), All.Num()); return FCyUEResult::Ok(O);
}
FCyUEResult Spawn(const FCyUEContext&, const FObject& P) {
    auto* W = World(); if (!W) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("Stop PIE/simulation before spawning."));
    auto* L = Level(W, S(P, TEXT("level"))); if (!L || FLevelUtils::IsLevelLocked(L)) return FCyUEResult::Error(TEXT("LevelUnavailable"), TEXT("Target level must be loaded and unlocked."));
    const FString ClassPath = S(P, TEXT("class")), AssetPath = S(P, TEXT("asset")); if (ClassPath.IsEmpty() == AssetPath.IsEmpty()) return Fail(TEXT("Supply exactly one of class or asset (Blueprint or StaticMesh)."));
    UClass* Class = nullptr; UStaticMesh* Mesh = nullptr;
    if (!ClassPath.IsEmpty()) Class = Cast<UClass>(Load(ClassPath));
    else if (auto* Source = Load(AssetPath)) { if (auto* BP = Cast<UBlueprint>(Source)) Class = BP->GeneratedClass; else { Mesh = Cast<UStaticMesh>(Source); if (Mesh) Class = AStaticMeshActor::StaticClass(); } }
    if (!Class || !Class->IsChildOf(AActor::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_NotPlaceable | CLASS_Deprecated | CLASS_NewerVersionExists)) return Fail(TEXT("Choose a concrete placeable Actor class, Blueprint asset or StaticMesh asset."));
    const auto R = Vec(P, TEXT("rotation")); const FTransform Transform(FRotator(R.X, R.Y, R.Z), Vec(P, TEXT("location")), Vec(P, TEXT("scale"), FVector::OneVector));
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "SpawnActor", "Spawn actor via MCP")); L->Modify(); auto* A = GEditor->AddActor(L, Class, Transform, true, RF_Transactional);
    if (!A) { Transaction.Cancel(); return FCyUEResult::Error(TEXT("SpawnFailed"), TEXT("Unreal could not place the actor.")); }
    A->Modify(); if (Mesh) { auto* C = CastChecked<AStaticMeshActor>(A)->GetStaticMeshComponent(); C->Modify(); C->SetStaticMesh(Mesh); }
    if (P->HasField(TEXT("label"))) A->SetActorLabel(S(P, TEXT("label")), true); A->PostEditMove(true); A->MarkPackageDirty(); auto O = Info(A); O->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(O);
}
FCyUEResult EditActor(const FCyUEContext&, const FObject& P) {
    auto* W = World(); auto* A = W ? Actor(W, S(P, TEXT("actor"))) : nullptr;
    if (!Editable(A)) return FCyUEResult::Error(TEXT("ActorUnavailable"), TEXT("Actor must belong to this editor world and an unlocked level. PIE/templates are refused."));
    const FString Action = S(P, TEXT("action")); AActor* Parent = nullptr;
    if (Action == TEXT("transform") && !P->HasField(TEXT("location")) && !P->HasField(TEXT("rotation")) && !P->HasField(TEXT("scale"))) return Fail(TEXT("Supply at least one transform component."));
    if (Action == TEXT("folder") && !P->HasField(TEXT("folder"))) return Fail(TEXT("folder is required; an empty string explicitly clears it."));
    if (Action == TEXT("transform") && !A->GetRootComponent()) return Fail(TEXT("This actor has no transformable root component."));
    if (Action == TEXT("label") && (!P->HasField(TEXT("label")) || S(P, TEXT("label")).IsEmpty())) return Fail(TEXT("label must be nonempty."));
    if (Action == TEXT("attach")) { Parent = Actor(W, S(P, TEXT("parent"))); if (!Editable(Parent) || Parent == A || Parent->IsAttachedTo(A) || !A->GetRootComponent() || !Parent->GetRootComponent()) return Fail(TEXT("A distinct editable parent with a root is required; attachment cycles are refused.")); if (!Parent->GetRootComponent()->CanAttachAsChild(A->GetRootComponent(), NAME_None)) return FCyUEResult::Error(TEXT("AttachmentRefused"), TEXT("The parent's scene component refuses this child.")); }
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "EditActor", "Edit actor via MCP")); A->Modify(); A->GetLevel()->Modify(); if (auto* Root = A->GetRootComponent()) Root->Modify();
    if (Action == TEXT("transform")) { const auto Old = A->GetActorRotation(); const auto R = Vec(P, TEXT("rotation"), FVector(Old.Pitch, Old.Yaw, Old.Roll)); A->SetActorTransform(FTransform(FRotator(R.X, R.Y, R.Z), Vec(P, TEXT("location"), A->GetActorLocation()), Vec(P, TEXT("scale"), A->GetActorScale3D())), false, nullptr, ETeleportType::TeleportPhysics); A->PostEditMove(true); }
    else if (Action == TEXT("label")) A->SetActorLabel(S(P, TEXT("label")), true);
    else if (Action == TEXT("folder")) A->SetFolderPath(*S(P, TEXT("folder")));
    else if (Action == TEXT("attach")) { Parent->Modify(); Parent->GetRootComponent()->Modify(); A->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform); if (A->GetAttachParentActor() != Parent) return FCyUEResult::Error(TEXT("AttachmentFailed"), TEXT("Unreal refused attachment; use Undo to restore recorded editor state.")); }
    else if (Action == TEXT("detach")) A->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    else if (Action == TEXT("duplicate")) {
        TArray<TWeakObjectPtr<AActor>> Selection; for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It) if (auto* Selected = Cast<AActor>(*It)) Selection.Add(Selected);
        GEditor->SelectNone(false, true); GEditor->SelectActor(A, true, false); GEditor->edactDuplicateSelected(A->GetLevel(), false);
        AActor* Copy = nullptr; for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It) if (auto* Candidate = Cast<AActor>(*It)) if (Candidate != A && Candidate->GetWorld() == W) Copy = Candidate;
        GEditor->SelectNone(false, true); for (auto Weak : Selection) if (auto* Selected = Weak.Get()) GEditor->SelectActor(Selected, true, false); GEditor->NoteSelectionChange();
        if (!Copy) return FCyUEResult::Error(TEXT("DuplicateFailed"), TEXT("Unreal's editor duplication did not return a new actor."));
        Copy->SetActorLocation(A->GetActorLocation() + Vec(P, TEXT("offset")), false, nullptr, ETeleportType::TeleportPhysics);
        if (P->HasField(TEXT("label"))) Copy->SetActorLabel(S(P, TEXT("label"))); A = Copy; A->PostEditMove(true);
    } else if (Action == TEXT("delete")) { const FString Path = A->GetPathName(); if (!W->EditorDestroyActor(A, true)) return FCyUEResult::Error(TEXT("DeleteFailed"), TEXT("Unreal refused actor deletion.")); auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("deleted"), Path); O->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(O); }
    else { Transaction.Cancel(); return Fail(TEXT("Unsupported actor action.")); }
    A->MarkPackageDirty(); GEditor->RedrawLevelEditingViewports(); auto O = Info(A); O->SetBoolField(TEXT("saved"), false); return FCyUEResult::Ok(O);
}
FCyUEResult PropertyEdit(const FCyUEContext&, const FObject& P) {
    auto* W = World(); UObject* O = W ? FindObject<UObject>(nullptr, *S(P, TEXT("object"))) : nullptr; auto* A = Cast<AActor>(O); if (auto* C = Cast<UActorComponent>(O)) A = C->GetOwner();
    if (!Editable(A) || A->GetWorld() != W || !W->GetLevels().Contains(A->GetLevel())) return FCyUEResult::Error(TEXT("ObjectUnavailable"), TEXT("Target must be an editable actor/component of this editor world."));
    FProperty* Property = FindFProperty<FProperty>(O->GetClass(), *S(P, TEXT("property")));
    if (!Property || Property->ArrayDim != 1 || !Property->HasAnyPropertyFlags(CPF_Edit) || Property->HasAnyPropertyFlags(CPF_EditConst | CPF_DisableEditOnInstance)) return Fail(TEXT("Choose a writable top-level scalar or asset-reference editor property."));
    const auto V = P->TryGetField(TEXT("value")); auto* Number = CastField<FNumericProperty>(Property); auto* Boolean = CastField<FBoolProperty>(Property); auto* Text = CastField<FStrProperty>(Property); auto* Name = CastField<FNameProperty>(Property); auto* Reference = CastField<FObjectPropertyBase>(Property); UObject* Asset = nullptr;
    if (Number && !Number->IsEnum()) { if (V->Type != EJson::Number || !FMath::IsFinite(V->AsNumber()) || (Number->IsInteger() && (V->AsNumber() < MIN_int32 || V->AsNumber() > MAX_int32 || V->AsNumber() != static_cast<int32>(V->AsNumber()))) || (!Number->IsInteger() && FMath::Abs(V->AsNumber()) > 1.e30)) return Fail(TEXT("Invalid scalar number; integer inputs are limited to signed 32-bit values.")); }
    else if (Boolean) { if (V->Type != EJson::Boolean) return Fail(TEXT("Expected boolean.")); }
    else if (Text || Name) { if (V->Type != EJson::String || V->AsString().Len() > 4096) return Fail(TEXT("Expected string <=4096 characters.")); }
    else if (Reference && !Property->HasAnyPropertyFlags(CPF_InstancedReference)) { if (V->Type != EJson::Null) { if (V->Type == EJson::String) Asset = Load(V->AsString()); if (!Asset || !Asset->IsAsset() || !Asset->IsA(Reference->PropertyClass)) return Fail(TEXT("Expected null or an asset object path of the property's declared class.")); } }
    else return Fail(TEXT("This property needs a typed editor tool; containers, enums, structs and instanced objects are refused."));
    if (Number && Number->IsInteger()) {
        const double N = V->AsNumber();
        const bool Unsigned = CastField<FByteProperty>(Property) || CastField<FUInt16Property>(Property) || CastField<FUInt32Property>(Property) || CastField<FUInt64Property>(Property);
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
        const int32 Bits = Property->GetElementSize() * 8;
#else
        const int32 Bits = Property->ElementSize * 8;
#endif
        const double Min = Unsigned ? 0. : Bits == 8 ? -128. : Bits == 16 ? -32768. : double(MIN_int32);
        const double Max = Bits == 8 ? (Unsigned ? 255. : 127.) : Bits == 16 ? (Unsigned ? 65535. : 32767.) : double(MAX_int32);
        if (N < Min || N > Max) return Fail(TEXT("Value cannot be represented by this integer property."));
    }
    FScopedTransaction Transaction(NSLOCTEXT("CyUE", "SetProperty", "Set editor property via MCP")); A->Modify(); O->Modify(); O->PreEditChange(Property); void* Data = Property->ContainerPtrToValuePtr<void>(O);
    if (Number && !Number->IsEnum()) { if (Number->IsInteger()) Number->SetIntPropertyValue(Data, static_cast<int64>(V->AsNumber())); else Number->SetFloatingPointPropertyValue(Data, V->AsNumber()); }
    else if (Boolean) Boolean->SetPropertyValue(Data, V->AsBool()); else if (Text) Text->SetPropertyValue(Data, V->AsString()); else if (Name) Name->SetPropertyValue(Data, *V->AsString()); else Reference->SetObjectPropertyValue(Data, Asset);
    FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet); O->PostEditChangeProperty(Event); O->MarkPackageDirty(); GEditor->RedrawLevelEditingViewports(); auto Result = MakeShared<FJsonObject>(); Result->SetBoolField(TEXT("saved"), false); Result->SetStringField(TEXT("property"), Property->GetName()); return FCyUEResult::Ok(Result);
}
FCyUEResult Properties(const FCyUEContext&, const FObject& P) {
    auto* W = World(); UObject* Object = W ? FindObject<UObject>(nullptr, *S(P, TEXT("object"))) : nullptr; auto* A = Cast<AActor>(Object); if (auto* C = Cast<UActorComponent>(Object)) A = C->GetOwner();
    if (!IsValid(Object) || !IsValid(A) || A->GetWorld() != W || !W->GetLevels().Contains(A->GetLevel())) return FCyUEResult::Error(TEXT("ObjectUnavailable"), TEXT("Choose a loaded editor actor/component object path."));
    const int32 Offset = P->HasField(TEXT("offset")) ? P->GetIntegerField(TEXT("offset")) : 0, Limit = P->HasField(TEXT("limit")) ? P->GetIntegerField(TEXT("limit")) : 100; FValues Values; int32 Total = 0; const FString Filter = S(P, TEXT("filter"));
    for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It) { auto* F = *It; if (!F->HasAnyPropertyFlags(CPF_Edit) || (!Filter.IsEmpty() && !F->GetName().Contains(Filter))) continue; const int32 Index = Total++; if (Index < Offset || Index - Offset >= Limit) continue;
        auto Item = MakeShared<FJsonObject>(); Item->SetStringField(TEXT("property"), F->GetName()); Item->SetStringField(TEXT("type"), F->GetCPPType());
        const bool Scalar = F->ArrayDim == 1 && (CastField<FNumericProperty>(F) || CastField<FBoolProperty>(F) || CastField<FStrProperty>(F) || CastField<FNameProperty>(F));
        const bool Reference = F->ArrayDim == 1 && CastField<FObjectPropertyBase>(F) && !F->HasAnyPropertyFlags(CPF_InstancedReference);
        auto* Numeric = CastField<FNumericProperty>(F); Item->SetBoolField(TEXT("editableByTool"), Editable(A) && (Scalar || Reference) && (!Numeric || !Numeric->IsEnum()) && !F->HasAnyPropertyFlags(CPF_EditConst | CPF_DisableEditOnInstance));
        if (Scalar || Reference) { FString Value; F->ExportText_InContainer(0, Value, Object, Object, Object, PPF_None); Item->SetStringField(TEXT("valueText"), Value.Left(2048)); Item->SetBoolField(TEXT("truncated"), Value.Len() > 2048); } else Item->SetBoolField(TEXT("valueOmitted"), true); Push(Values, Item);
    }
    auto Result = MakeShared<FJsonObject>(); Result->SetArrayField(TEXT("properties"), Values); Result->SetNumberField(TEXT("total"), Total); return FCyUEResult::Ok(Result);
}
FCyUEResult Open(const FCyUEContext&, const FObject& P) {
    if (!World()) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("Stop PIE/simulation first."));
    const auto Dirty = Unsaved(World());
    if (Dirty.Num()) return FCyUEResult::Error(TEXT("UnsavedLevels"), TEXT("Save the current world's dirty maps/external actor packages before replacing it: ") + FString::Join(Dirty, TEXT(", ")).Left(4096));
    TGuardValue<bool> Unattended(GIsRunningUnattendedScript, true); UWorld* Next = nullptr;
    if (S(P, TEXT("action")) == TEXT("new")) Next = UEditorLoadingAndSavingUtils::NewBlankMap(false);
    else { const FString Path = S(P, TEXT("path")); if (!FPackageName::IsValidLongPackageName(Path) || !FPackageName::DoesPackageExist(Path)) return Fail(TEXT("path must be an existing map package, e.g. /Game/Maps/Main.")); auto* Asset = LoadObject<UWorld>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path))); if (!Asset) return Fail(TEXT("The package is not a map.")); Next = UEditorLoadingAndSavingUtils::LoadMap(Path); }
    if (!Next) return FCyUEResult::Error(TEXT("MapOpenFailed"), TEXT("Unreal could not create/load the requested editor world.")); return InspectLevels({}, MakeShared<FJsonObject>());
}
FCyUEResult LevelEdit(const FCyUEContext&, const FObject& P) {
    auto* W = World(); if (!W) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("Stop PIE/simulation first.")); const FString Action = S(P, TEXT("action"));
    if (Action == TEXT("add_sublevel")) {
#if ENGINE_MAJOR_VERSION >= 5
        if (W->IsPartitionedWorld()) return Fail(TEXT("World Partition requires Data Layer/partition tools, not traditional sublevels."));
#endif
        const FString Path = S(P, TEXT("level")); if (!FPackageName::IsValidLongPackageName(Path) || Path == W->GetOutermost()->GetName() || !FPackageName::DoesPackageExist(Path)) return Fail(TEXT("level must identify a distinct existing map package."));
        for (auto* Streaming : W->GetStreamingLevels()) if (Streaming && Streaming->GetWorldAssetPackageName() == Path) return Fail(TEXT("Sublevel is already present."));
        if (!LoadObject<UWorld>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)))) return Fail(TEXT("Target is not a map."));
        if (!UEditorLevelUtils::AddLevelToWorld(W, *Path, ULevelStreamingDynamic::StaticClass())) return FCyUEResult::Error(TEXT("LevelAddFailed"), TEXT("Unreal refused to add the sublevel."));
    } else { auto* L = Level(W, S(P, TEXT("level"))); if (!L) return FCyUEResult::Error(TEXT("LevelNotFound"), TEXT("Level must be loaded in this editor world.")); if (Action == TEXT("set_current")) { if (FLevelUtils::IsLevelLocked(L) || (W->GetCurrentLevel() != L && !W->SetCurrentLevel(L))) return Fail(TEXT("The target level is unavailable or locked.")); } else { if (!P->HasField(TEXT("visible"))) return Fail(TEXT("visible is required.")); UEditorLevelUtils::SetLevelVisibility(L, B(P, TEXT("visible")), false); } }
    return InspectLevels({}, MakeShared<FJsonObject>());
}
FCyUEResult Save(const FCyUEContext&, const FObject& P) {
    auto* W = World(); if (!W) return FCyUEResult::Error(TEXT("EditorWorldUnavailable"), TEXT("Stop PIE/simulation first.")); const FString Path = S(P, TEXT("path"));
    if (!Path.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Path)) return Fail(TEXT("Choose a /Game/ map package path."));
    if (Path != W->GetOutermost()->GetName() && FPackageName::DoesPackageExist(Path)) return Fail(TEXT("Refusing to overwrite a different existing map; use a new path or the current map's own path."));
    TGuardValue<bool> Unattended(GIsRunningUnattendedScript, true); if (!UEditorLoadingAndSavingUtils::SaveMap(W, Path)) return FCyUEResult::Error(TEXT("MapSaveFailed"), TEXT("Unreal could not save this map; check the editor log, path and file permissions.")); auto O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("map"), W->GetOutermost()->GetName()); O->SetBoolField(TEXT("saved"), true); return FCyUEResult::Ok(O);
}
}
void Register() {
    using namespace CyUEEditorToolSupport; const FString String = Str(), V = Vector(), Actor = TEXT("\"actor\":") + String;
    Add(Owner, TEXT("ue_levels_inspect"), TEXT("Inspect the actual editor world, current/loaded/streaming levels, locks and dirty flags. Refuses PIE. Unloaded World Partition actors are not enumerated."), TEXT(""), TEXT(""), false, false, false, InspectLevels);
    Add(Owner, TEXT("ue_actors_list"), TEXT("List loaded editor actors with exact class/path, level, parent, folder and world transforms. Optional level/class exact path, label/name filter and selection filter. Paged, no PIE actors."), TEXT("\"level\":") + String + TEXT(",\"filter\":") + String + TEXT(",\"class\":") + String + TEXT(",\"selectedOnly\":{\"type\":\"boolean\"},") + Paging(), TEXT(""), false, false, false, List);
    Add(Owner, TEXT("ue_actor_inspect"), TEXT("Inspect one loaded editor actor, transform, tags, attachment and up to 200 component paths/classes/relative locations/scales."), Actor, TEXT("\"actor\""), false, false, false, InspectActor);
    Add(Owner, TEXT("ue_object_properties"), TEXT("Inspect paged editor property names/types/text values on a loaded actor or component. editableByTool reports support by ue_object_property_edit. Bulk/container/struct values are omitted; scalar text is capped at 2048 characters."), TEXT("\"object\":") + String + TEXT(",\"filter\":") + String + TEXT(",") + Paging(), TEXT("\"object\""), false, false, false, Properties);
    Add(Owner, TEXT("ue_actor_spawn"), TEXT("Place a concrete actor class or Blueprint/StaticMesh asset in an unlocked loaded level. Supply exactly one of class or asset; optional level, label, location[x,y,z], rotation[pitch,yaw,roll], scale[x,y,z]. Transactional, no save. Blueprint construction scripts execute normally."), TEXT("\"class\":") + String + TEXT(",\"asset\":") + String + TEXT(",\"level\":") + String + TEXT(",\"label\":") + String + TEXT(",\"location\":") + V + TEXT(",\"rotation\":") + V + TEXT(",\"scale\":") + V, TEXT(""), true, true, false, Spawn);
    Add(Owner, TEXT("ue_actor_edit"), TEXT("Edit one loaded unlocked actor: transform, label, folder, attach(parent actor path), detach, duplicate(optional offset/label), delete. Transform vectors: location[x,y,z], rotation[pitch,yaw,roll], scale[x,y,z]. Attach/detach preserve world transform. Duplicate uses Unreal editor duplication for this single actor, restoring the previous selection. Transactions, no save."), Actor + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"transform\",\"label\",\"folder\",\"attach\",\"detach\",\"duplicate\",\"delete\"]},\"parent\":") + String + TEXT(",\"label\":") + String + TEXT(",\"folder\":") + String + TEXT(",\"location\":") + V + TEXT(",\"rotation\":") + V + TEXT(",\"scale\":") + V + TEXT(",\"offset\":") + V, TEXT("\"actor\",\"action\""), true, true, false, EditActor);
    Add(Owner, TEXT("ue_object_property_edit"), TEXT("Set one top-level editable scalar/asset-reference property on an actor or component in this editor world. No containers, enums, structs or instanced objects. value is a JSON bool/number/string or null/asset path for object references. Records a transaction and calls native Pre/PostEditChange; custom plugin/construction side effects follow their own Undo behavior. No save."), TEXT("\"object\":") + String + TEXT(",\"property\":") + String + TEXT(",\"value\":{}"), TEXT("\"object\",\"property\",\"value\""), true, true, false, PropertyEdit);
    Add(Owner, TEXT("ue_level_open"), TEXT("Create a new blank editor map (action=new) or load an existing map package (action=load,path). Refuses all dirty maps/external actor packages before replacing the world. Resets editor context/Undo history through Unreal; not undoable, no automatic save."), TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"new\",\"load\"]},\"path\":") + String, TEXT("\"action\""), true, false, false, Open, TEXT("Replaces editor world, only after unsaved level packages have been saved. No save or Undo."));
    Add(Owner, TEXT("ue_level_edit"), TEXT("Change current loaded level, set loaded level visibility (visible boolean), or add a traditional sublevel using an existing map package path (add_sublevel). World Partition sublevel insertion is refused. These editor/world-context operations have no guaranteed Undo and never auto-save."), TEXT("\"action\":{\"type\":\"string\",\"enum\":[\"set_current\",\"set_visibility\",\"add_sublevel\"]},\"level\":") + String + TEXT(",\"visible\":{\"type\":\"boolean\"}"), TEXT("\"action\",\"level\""), true, false, false, LevelEdit);
    Add(Owner, TEXT("ue_level_save"), TEXT("Explicitly save the current editor map to a /Game/ package path, including the engine's related external-actor save handling. Refuses overwriting another existing map. Writes persistent project files; not undoable and never deleted by task cleanup."), TEXT("\"path\":") + String, TEXT("\"path\""), true, false, true, Save, TEXT("Explicit persistent map save. No Undo; task cleanup never removes saved project assets."));
}
void Unregister() { if (FModuleManager::Get().IsModuleLoaded(TEXT("CyUEMCPCore"))) FCyUEMCPCoreModule::Get().Registry.UnregisterOwner(Owner); }
}
