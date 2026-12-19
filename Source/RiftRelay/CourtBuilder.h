#pragma once
#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;

// Shared instancing for the collision layout and the arena-specific scenery.
struct FRelayCourt
{
    AActor* Root;
    bool Temple;
    TMap<uint64,UInstancedStaticMeshComponent*> Batches;

    void Add(FVector P, FVector Size, uint32 RGB, bool Solid=false,
        FRotator R=FRotator::ZeroRotator, int Kind=0, bool Glow=false);
    void BuildTemple();
    void BuildFort();
    void BuildRift();
    void Statue();
};
