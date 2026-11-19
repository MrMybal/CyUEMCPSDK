#pragma once

#include "CyUEEditorToolSupport.h"

namespace CyUESpecializedTools
{
void Register();
void Unregister();
void RegisterAnimation();
void RegisterSoundCue();
void RegisterCascade();
void RegisterPCG();
void RegisterMetaSound();
void RegisterControlRig();
void RegisterMotionDesign();

using namespace CyUEEditorToolSupport;

extern const FName Owner;
extern const TCHAR* AssetField;
extern const TCHAR* IndexField;
extern const TCHAR* Coordinates;
int32 Int(const FObject& Args, const TCHAR* Key, int32 Default = 0);
FString EditProblem(UObject* Asset, bool RequireClosed = false);
FObject AssetInfo(UObject* Asset);
FCyUEResult Edited(UObject* Asset);
void Modify(UObject* Object);
void RegisterRead(const TCHAR* Tool, const TCHAR* Description, const FString& Extra, FCyUEHandler Handler);
void RegisterEdit(const TCHAR* Tool, const TCHAR* Description, const FString& Fields, FCyUEHandler Handler,
    const TCHAR* ExtraRequired = TEXT(""), bool Undo = true, const TCHAR* Effects = TEXT("Editor transaction; marks asset dirty without saving."));
void AddPage(const FObject& Reply, const TCHAR* Field, FValues&& Rows, int32 Total, int32 Offset);
}
