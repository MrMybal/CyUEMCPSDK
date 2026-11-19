#include "CyUESpecializedTools.h"

#if CYUE_WITH_CASCADE
#include "Distributions/DistributionFloatConstant.h"
#include "Particles/Lifetime/ParticleModuleLifetime.h"
#include "Particles/ParticleEmitter.h"
#include "Particles/ParticleLODLevel.h"
#include "Particles/ParticleModuleRequired.h"
#include "Particles/ParticleSystem.h"
#include "ScopedTransaction.h"

namespace CyUESpecializedTools
{
namespace
{
FCyUEResult Inspect(const FCyUEContext&, const FObject& Args)
{
    auto* System = Cast<UParticleSystem>(Load(S(Args, TEXT("asset"))));
    if (!System)
        return Fail(TEXT("Expected a Cascade Particle System."));
    auto Reply = AssetInfo(System);
    const int32 Offset = Int(Args, TEXT("offset"));
    const int32 Limit = Int(Args, TEXT("limit"), 50);
    const int32 Selected = Int(Args, TEXT("emitter"), INDEX_NONE);
    FValues Rows;
    if (Selected == INDEX_NONE)
    {
        for (int32 Index = Offset; Index < System->Emitters.Num() && Rows.Num() < Limit; ++Index)
        {
            UParticleEmitter* Emitter = System->Emitters[Index];
            if (!Emitter)
                continue;
            auto Row = MakeShared<FJsonObject>();
            Row->SetNumberField(TEXT("emitter"), Index);
            Row->SetStringField(TEXT("name"), Emitter->GetEmitterName().ToString());
            Row->SetNumberField(TEXT("lods"), Emitter->LODLevels.Num());
            Push(Rows, Row);
        }
        AddPage(Reply, TEXT("emitters"), MoveTemp(Rows), System->Emitters.Num(), Offset);
    }
    else
    {
        UParticleEmitter* Emitter = System->Emitters.IsValidIndex(Selected) ? System->Emitters[Selected] : nullptr;
        auto* LOD = Emitter ? Emitter->GetLODLevel(Int(Args, TEXT("lod"))) : nullptr;
        if (!LOD)
            return Fail(TEXT("Choose an emitter and LOD from inspection."));
        Reply->SetBoolField(TEXT("enabled"), LOD->bEnabled);
        if (LOD->RequiredModule)
        {
            Reply->SetNumberField(TEXT("duration"), LOD->RequiredModule->EmitterDuration);
            Reply->SetNumberField(TEXT("loops"), LOD->RequiredModule->EmitterLoops);
        }
        for (int32 Index = Offset; Index < LOD->Modules.Num() && Rows.Num() < Limit; ++Index)
        {
            UParticleModule* Module = LOD->Modules[Index];
            if (!Module)
                continue;
            auto Row = MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("module"), Module->GetName());
            Row->SetStringField(TEXT("class"), Module->GetClass()->GetPathName());
            Row->SetBoolField(TEXT("enabled"), Module->bEnabled);
            if (auto* Lifetime = Cast<UParticleModuleLifetime>(Module))
                if (auto* Constant = Cast<UDistributionFloatConstant>(Lifetime->Lifetime.Distribution))
                    Row->SetNumberField(TEXT("seconds"), Constant->Constant);
            Push(Rows, Row);
        }
        AddPage(Reply, TEXT("modules"), MoveTemp(Rows), LOD->Modules.Num(), Offset);
    }
    return FCyUEResult::Ok(Reply);
}

bool SharedModule(UParticleSystem* System, UParticleLODLevel* Selected, UParticleModule* Module)
{
    for (UParticleEmitter* Emitter : System->Emitters)
        if (Emitter)
            for (UParticleLODLevel* LOD : Emitter->LODLevels)
                if (LOD && LOD != Selected && (LOD->RequiredModule == Module || LOD->Modules.Contains(Module)))
                    return true;
    return false;
}

FCyUEResult Edit(const FCyUEContext&, const FObject& Args)
{
    auto* System = Cast<UParticleSystem>(Load(S(Args, TEXT("asset"))));
    if (!System)
        return Fail(TEXT("Expected a Cascade Particle System."));
    const auto Problem = EditProblem(System, true);
    if (!Problem.IsEmpty())
        return Fail(Problem);
    const int32 EmitterIndex = Int(Args, TEXT("emitter"), INDEX_NONE);
    UParticleEmitter* Emitter = System->Emitters.IsValidIndex(EmitterIndex) ? System->Emitters[EmitterIndex] : nullptr;
    const int32 LODIndex = Int(Args, TEXT("lod"));
    auto* LOD = Emitter ? Emitter->GetLODLevel(LODIndex) : nullptr;
    if (!LOD)
        return Fail(TEXT("Choose an existing emitter and LOD."));
    const auto Action = S(Args, TEXT("action"));
    const bool Adds = Action == TEXT("add_lifetime");
    const bool Removes = Action == TEXT("remove_module");
    const bool Required = Action == TEXT("set_timing");
    const bool LODOnly = Action == TEXT("set_lod_enabled");
    UParticleModule* Module = nullptr;
    if (Required)
        Module = LOD->RequiredModule;
    else if (!Adds && !LODOnly)
        for (UParticleModule* Candidate : LOD->Modules)
            if (Candidate && Candidate->GetName() == S(Args, TEXT("module")))
                Module = Candidate;

    if (!Adds && !LODOnly && (!Module || SharedModule(System, LOD, Module)))
        return Fail(TEXT("Choose a module in this LOD that is not shared with another LOD."));
    if ((Adds || Removes) && Emitter->LODLevels.Num() != 1)
        return Fail(TEXT("Stack insertion and removal require a single-LOD emitter."));
    if (Removes && !Module->IsA<UParticleModuleLifetime>())
        return Fail(TEXT("Removal is limited to Lifetime modules."));
    if ((Adds || Action == TEXT("set_lifetime")) && !Args->HasField(TEXT("seconds")))
        return Fail(TEXT("Supply seconds for the Lifetime module."));
    if (Action == TEXT("set_lifetime") && !Module->IsA<UParticleModuleLifetime>())
        return Fail(TEXT("Choose a Lifetime module."));
    if ((LODOnly || Action == TEXT("set_module_enabled")) && !Args->HasField(TEXT("enabled")))
        return Fail(TEXT("Supply enabled."));
    if (Required && !Args->HasField(TEXT("duration")) && !Args->HasField(TEXT("loops")))
        return Fail(TEXT("Supply duration or loops."));

    FScopedTransaction Transaction(NSLOCTEXT("CyUEMCPBridge", "CascadeEdit", "Edit Cascade emitter stack"));
    Modify(System);
    Modify(Emitter);
    Modify(LOD);
    if (Module)
        Modify(Module);

    if (Required)
    {
        UParticleModuleRequired* Timing = LOD->RequiredModule;
        if (Args->HasField(TEXT("duration")))
        {
            Timing->EmitterDuration = Args->GetNumberField(TEXT("duration"));
            Timing->EmitterDurationLow = Timing->EmitterDuration;
            Timing->bEmitterDurationUseRange = false;
        }
        if (Args->HasField(TEXT("loops")))
            Timing->EmitterLoops = Int(Args, TEXT("loops"));
    }
    else if (LODOnly)
        LOD->bEnabled = B(Args, TEXT("enabled"));
    else if (Removes)
    {
        LOD->Modules.Remove(Module);
        Module = nullptr;
    }
    else if (Action == TEXT("set_module_enabled"))
        Module->bEnabled = B(Args, TEXT("enabled"));
    else
    {
        auto* Lifetime = Cast<UParticleModuleLifetime>(Module);
        if (Adds)
        {
            Lifetime = NewObject<UParticleModuleLifetime>(System, NAME_None, RF_Transactional);
            Lifetime->LODValidity = 1;
            LOD->Modules.Add(Lifetime);
            Module = Lifetime;
        }
        auto* Constant = NewObject<UDistributionFloatConstant>(Lifetime, NAME_None, RF_Transactional);
        Constant->Constant = Args->GetNumberField(TEXT("seconds"));
        Lifetime->Lifetime.Distribution = Constant;
    }

    System->UpdateAllModuleLists();
    System->PostEditChange();
    auto Reply = Edited(System);
    if (Module)
        Reply.Value->SetStringField(TEXT("module"), Module->GetName());
    return Reply;
}
}

void RegisterCascade()
{
    const FString Target = TEXT("\"emitter\":") + FString(IndexField) + TEXT(",\"lod\":") + IndexField;
    RegisterRead(TEXT("ue_cascade_inspect"), TEXT("Inspect Cascade emitters or the timing and module stack of one emitter LOD."),
        Target + TEXT(",") + Paging(), Inspect);
    RegisterEdit(TEXT("ue_cascade_edit"), TEXT("Edit Cascade timing, LOD or module enable state, and add, adjust or remove a Lifetime module."),
        Target + TEXT(",\"action\":{\"type\":\"string\",\"enum\":[\"set_timing\",\"set_lod_enabled\",\"set_module_enabled\",\"add_lifetime\",\"set_lifetime\",\"remove_module\"]},")
        + TEXT("\"duration\":{\"type\":\"number\",\"minimum\":0.001,\"maximum\":3600},\"seconds\":{\"type\":\"number\",\"minimum\":0.001,\"maximum\":3600},")
        + TEXT("\"enabled\":{\"type\":\"boolean\"},\"loops\":") + IndexField + TEXT(",\"module\":") + Str(),
        Edit, TEXT(",\"emitter\",\"action\""));
}
}
#else
void CyUESpecializedTools::RegisterCascade() {}
#endif
