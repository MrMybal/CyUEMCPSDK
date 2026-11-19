#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CyUEEditorTools.generated.h"

/** Native editor extensions, automatically reflected into Unreal's embedded Python. */
UCLASS()
class CYUEMCPBRIDGE_API UCyUEEditorTools : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** JSON descriptors of this integration's registered operations. */
    UFUNCTION(BlueprintCallable, Category="Cy MCP|Editor")
    static FString ListTools();
    /** Invoke a registered operation with the current editor permissions; result/error JSON. */
    UFUNCTION(BlueprintCallable, Category="Cy MCP|Editor")
    static FString CallTool(const FString& Name, const FString& ArgumentsJson);
    /** Active script's owned SDK workspace, or empty outside a bridge call. */
    UFUNCTION(BlueprintCallable, Category="Cy MCP|Editor")
    static FString GetTaskWorkspace();
    /** Resolve a relative output inside the active task; empty for invalid paths/no task. */
    UFUNCTION(BlueprintCallable, Category="Cy MCP|Editor")
    static FString ResolveTaskPath(const FString& RelativePath);
};
