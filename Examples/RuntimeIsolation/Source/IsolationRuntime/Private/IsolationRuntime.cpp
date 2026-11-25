// Copyright (c) 2026 Cyberalien. Licensed under MIT.
#include "IsolationRuntime.h"
#include "Modules/ModuleManager.h"

int32 IsolationProductValue(int32 Input) { return Input + 42; }
IMPLEMENT_MODULE(FDefaultModuleImpl, IsolationRuntime)
