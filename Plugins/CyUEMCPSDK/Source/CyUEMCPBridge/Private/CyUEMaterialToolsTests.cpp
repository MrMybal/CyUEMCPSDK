#include "CyUEBridge.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && CYUE_WITH_MATERIAL_EDITOR
#include "Editor.h"
#include "Engine/Texture.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyMaterialToolsTest, "CyUEMCP.Material.NativeTools",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyMaterialToolsTest::RunTest(const FString&)
{
    if (!FCyUEBridgeModule::Get().Start())
        return false;

    UPackage* Package = CreatePackage(*(TEXT("/Temp/CyMaterialTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    Package->SetFlags(RF_Transient);
    TStrongObjectPtr<UMaterial> Material(NewObject<UMaterial>(Package, TEXT("Base"), RF_Transient | RF_Transactional));
    TStrongObjectPtr<UMaterialInstanceConstant> Parent(NewObject<UMaterialInstanceConstant>(Package, TEXT("Parent"), RF_Transient));
    TStrongObjectPtr<UMaterialInstanceConstant> Instance(NewObject<UMaterialInstanceConstant>(Package, TEXT("Child"), RF_Transient | RF_Transactional));
    struct FFixture
    {
        UPackage* Package;
        ~FFixture() { Package->SetDirtyFlag(false); }
    } Fixture{Package};

    auto& Registry = FCyUEMCPCoreModule::Get().Registry;
    const auto Call = [&](const TCHAR* Tool, const TCHAR* Field, UObject* Asset, const TCHAR* Json, bool Writes = true)
    {
        auto Args = CyUEJson::Parse(Json).ToSharedRef();
        Args->SetStringField(Field, Asset->GetPathName());
        return Registry.Execute(Tool, {}, Args, Writes);
    };
    const auto Edit = [&](const TSharedRef<FJsonObject>& Args)
    {
        Args->SetStringField(TEXT("material"), Material->GetPathName());
        auto Result = Registry.Execute(TEXT("ue_material_edit"), {}, Args, true);
        if (!Result.Value)
            AddError(Result.Code + TEXT(": ") + Result.Message);
        return Result;
    };
    const auto InspectGraph = [&]
    {
        return Call(TEXT("ue_material_inspect"), TEXT("material"), Material.Get(), TEXT("{}"), false);
    };

    const TCHAR* AddScalar = TEXT("{\"action\":\"add_node\",\"kind\":\"scalar_parameter\",\"parameter\":\"RoughnessTest\",\"value\":0.25}");
    const auto Denied = Call(TEXT("ue_material_edit"), TEXT("material"), Material.Get(), AddScalar, false);
    TestEqual(TEXT("Write gate rejects adding a material expression"), Denied.Code, FString(TEXT("AccessDenied")));
    const auto Scalar = Edit(CyUEJson::Parse(AddScalar).ToSharedRef());
    const auto Multiply = Edit(CyUEJson::Parse(TEXT("{\"action\":\"add_node\",\"kind\":\"multiply\",\"x\":300}")).ToSharedRef());
    const auto Vector = Edit(CyUEJson::Parse(TEXT("{\"action\":\"add_node\",\"kind\":\"vector_parameter\",\"parameter\":\"TintTest\",\"color\":[0.1,0.2,0.3,1]}")).ToSharedRef());
    if (!Scalar.Value || !Multiply.Value || !Vector.Value)
        return false;

    const auto NodeId = [](const FCyUEResult& Reply)
    {
        return Reply.Value->GetObjectField(TEXT("node"))->GetStringField(TEXT("node"));
    };
    const FString ScalarId = NodeId(Scalar);
    const FString MultiplyId = NodeId(Multiply);
    auto Wire = CyUEJson::Parse(TEXT("{\"action\":\"connect\",\"input\":0,\"sourceOutput\":0}")).ToSharedRef();
    Wire->SetStringField(TEXT("node"), MultiplyId);
    Wire->SetStringField(TEXT("sourceNode"), ScalarId);
    if (!Edit(Wire).Value)
        return false;

    Wire->SetStringField(TEXT("sourceNode"), MultiplyId);
    const auto Cycle = Registry.Execute(TEXT("ue_material_edit"), {}, Wire, true);
    TestEqual(TEXT("Cycle rejected before writing"), Cycle.Code, FString(TEXT("InvalidParameters")));
    auto RootWire = CyUEJson::Parse(TEXT("{\"action\":\"connect\",\"property\":\"roughness\",\"sourceOutput\":0}")).ToSharedRef();
    RootWire->SetStringField(TEXT("sourceNode"), MultiplyId);
    if (!Edit(RootWire).Value)
        return false;
    auto* Roughness = Material->GetExpressionInputForProperty(MP_Roughness);
    TestTrue(TEXT("Native material root is wired"), Roughness && Roughness->Expression && Roughness->Expression->GetName() == MultiplyId);

    auto Set = CyUEJson::Parse(TEXT("{\"action\":\"set_value\",\"value\":0.5}")).ToSharedRef();
    Set->SetStringField(TEXT("node"), ScalarId);
    if (!Edit(Set).Value)
        return false;

    auto Remove = CyUEJson::Parse(TEXT("{\"action\":\"remove_node\"}")).ToSharedRef();
    Remove->SetStringField(TEXT("node"), MultiplyId);
    if (!Edit(Remove).Value)
        return false;
    const auto AfterRemove = InspectGraph();
    TestTrue(TEXT("Removing a node clears its root wire"), AfterRemove.Value
        && AfterRemove.Value->GetIntegerField(TEXT("total")) == 2 && !Roughness->Expression);
    GEditor->UndoTransaction();
    const auto AfterUndo = InspectGraph();
    TestTrue(TEXT("Undo restores the removed expression and its root wire"), AfterUndo.Value
        && AfterUndo.Value->GetIntegerField(TEXT("total")) == 3
        && Roughness->Expression && Roughness->Expression->GetName() == MultiplyId);

    auto* White = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    auto* Default = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
    if (!TestNotNull(TEXT("Stock default texture"), Default) || !TestNotNull(TEXT("Stock white texture"), White))
        return false;
    auto* TextureNode = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(
        Material.Get(), UMaterialExpressionTextureSampleParameter2D::StaticClass()));
    TextureNode->ParameterName = TEXT("TextureTest");
    TextureNode->Texture = Default;
    Material->BuildEditorParameterList();
    Material->PostEditChange();
    Parent->SetParentEditorOnly(Material.Get());
    Parent->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessTest")), 0.625f);
    Instance->SetParentEditorOnly(Parent.Get());

    const auto InspectParameter = [&](const TCHAR* Filter)
    {
        auto Args = MakeShared<FJsonObject>();
        Args->SetStringField(TEXT("instance"), Instance->GetPathName());
        Args->SetStringField(TEXT("filter"), Filter);
        return Registry.Execute(TEXT("ue_material_instance_inspect"), {}, Args, false);
    };
    const auto FirstParameter = [&](const FCyUEResult& Reply) -> TSharedPtr<FJsonObject>
    {
        if (!Reply.Value || Reply.Value->GetArrayField(TEXT("parameters")).Num() != 1)
            return nullptr;
        return Reply.Value->GetArrayField(TEXT("parameters"))[0]->AsObject();
    };
    auto Row = FirstParameter(InspectParameter(TEXT("RoughnessTest")));
    TestTrue(TEXT("Inherited parent override is not a local override"), Row && !Row->GetBoolField(TEXT("overridden"))
        && Row->GetNumberField(TEXT("value")) == 0.625);

    const auto InstanceEdit = [&](const TCHAR* Json)
    {
        auto Result = Call(TEXT("ue_material_instance_edit"), TEXT("instance"), Instance.Get(), Json);
        if (!Result.Value)
            AddError(Result.Code + TEXT(": ") + Result.Message);
        return Result;
    };
    const auto Override = InstanceEdit(TEXT("{\"action\":\"set\",\"type\":\"scalar\",\"parameter\":\"RoughnessTest\",\"value\":0.875}"));
    if (!Override.Value)
        return false;
    TestEqual(TEXT("Instance override has the requested value"), Override.Value->GetObjectField(TEXT("override"))->GetNumberField(TEXT("value")), 0.875);
    const auto VectorOverride = InstanceEdit(TEXT("{\"action\":\"set\",\"type\":\"vector\",\"parameter\":\"TintTest\",\"color\":[0.25,0.5,0.75,1]}"));
    if (!VectorOverride.Value)
        return false;
    const FString TextureArgs = FString::Printf(TEXT("{\"action\":\"set\",\"type\":\"texture\",\"parameter\":\"TextureTest\",\"texture\":\"%s\"}"), *White->GetPathName());
    const auto TextureOverride = InstanceEdit(*TextureArgs);
    if (!TextureOverride.Value)
        return false;
    TestEqual(TEXT("Texture override references the requested asset"),
        TextureOverride.Value->GetObjectField(TEXT("override"))->GetStringField(TEXT("texture")), White->GetPathName());

    const auto Reset = InstanceEdit(TEXT("{\"action\":\"reset\",\"type\":\"scalar\",\"parameter\":\"RoughnessTest\"}"));
    if (!Reset.Value)
        return false;
    Row = Reset.Value->GetObjectField(TEXT("override"));
    TestTrue(TEXT("Reset returns the inherited value"), !Row->GetBoolField(TEXT("overridden")) && Row->GetNumberField(TEXT("value")) == 0.625);
    const auto Other = FirstParameter(InspectParameter(TEXT("TintTest")));
    TestTrue(TEXT("Reset preserves other overrides"), Other && Other->GetBoolField(TEXT("overridden")));
    GEditor->UndoTransaction();
    Row = FirstParameter(InspectParameter(TEXT("RoughnessTest")));
    TestTrue(TEXT("Undo restores the local override"), Row && Row->GetBoolField(TEXT("overridden")) && Row->GetNumberField(TEXT("value")) == 0.875);

    const auto Compilation = Call(TEXT("ue_material_recompile"), TEXT("material"), Material.Get(), TEXT("{}"));
    TestTrue(TEXT("Native recompile requested without saving"), Compilation.Value
        && Compilation.Value->GetBoolField(TEXT("compileRequested")) && !Compilation.Value->GetBoolField(TEXT("saved")));
    return !HasAnyErrors();
}
#endif
