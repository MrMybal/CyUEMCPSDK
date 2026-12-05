// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#pragma once
#include "CoreMinimal.h"
class UNiagaraScriptSourceBase;
namespace CyUENiagaraExtensions {
void Register();
void Unregister();
// Concrete sources are final/MinimalAPI on newer engines: preserve virtual dispatch through the base.
void NotifySourceChanged(UNiagaraScriptSourceBase* Source, const FString& Reason);
}
