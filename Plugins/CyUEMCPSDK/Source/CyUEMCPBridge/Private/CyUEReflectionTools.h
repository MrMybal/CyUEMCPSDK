// Copyright (c) 2026 Cyberalien. Licensed under MIT. See LICENCES/CyUEMCPSDK-MIT.txt.
#pragma once
#include "CyUERegistry.h"

class UFunction;
class FProperty;

namespace CyUEReflectionTools
{
void Register();
void Unregister();
TSharedRef<FJsonObject> DescribeFunction(UFunction* Function);
TSharedRef<FJsonObject> DescribeProperty(FProperty* Property, int32 Depth = 0);
// Data points at an initialized single property value, not its containing UObject.
TSharedPtr<FJsonValue> ReadValue(FProperty* Property, const void* Data, FString& Error, int32 Depth = 0);
bool WriteValue(FProperty* Property, void* Data, const TSharedPtr<FJsonValue>& Value, FString& Error, int32 Depth = 0);
// Copies and validates before opening an editor transaction. Does not follow UObject references.
FCyUEResult GetProperty(const FCyUEContext& Context, const TSharedRef<FJsonObject>& Arguments);
FCyUEResult SetProperty(const FCyUEContext& Context, const TSharedRef<FJsonObject>& Arguments);
}
