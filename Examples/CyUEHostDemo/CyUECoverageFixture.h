// Copyright (c) 2026 Cyberalien. Licensed under MIT. This fixture belongs only to the validation host.
#pragma once
#include "Engine/DataAsset.h"
#include "Engine/EngineTypes.h"
#include "CyUECoverageFixture.generated.h"

USTRUCT()
struct FCyUECoverageSettings
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FVector Position = FVector(1, 2, 3);
    UPROPERTY(EditAnywhere) TArray<int32> Numbers;
    UPROPERTY(EditAnywhere) TSet<FString> Labels;
    UPROPERTY(EditAnywhere) TMap<FString, FVector> Points;
    UPROPERTY(EditAnywhere) int64 Large = MAX_int64;
    UPROPERTY(EditAnywhere) TEnumAsByte<ECollisionEnabled::Type> Mode = ECollisionEnabled::QueryOnly;
};

UCLASS()
class UCyUECoverageFixture : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FCyUECoverageSettings Settings;
    UPROPERTY(EditAnywhere) TArray<FCyUECoverageSettings> Items;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<UObject> Soft;
    UPROPERTY(EditAnywhere) UObject* Reference = nullptr;
    UPROPERTY(VisibleAnywhere) int32 ReadOnly = 7;

    /** Return a measured value and a separate output, to verify reflected parameter schemas. */
    UFUNCTION(BlueprintCallable, Category="Validation")
    static float Measure(FVector Position, int32 Extra, int32& Count)
    {
        Count = Extra + 1; return Position.X + Extra;
    }
};
