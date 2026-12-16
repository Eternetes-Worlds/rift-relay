#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "ChampionBody.generated.h"

class ARunner;
class UMaterialInstanceDynamic;

// The imported meshes share joint names. All pose math is in pawn-local cm,
// independent of FBX bone roll and the orientation of the source scene.
UCLASS()
class UChampionBody final : public UPoseableMeshComponent
{
    GENERATED_BODY()
public:
    void Initialize();
    void Dress(int Index, const FLinearColor& Signal);
    void Pose(const ARunner& Pilot, float Run, float Phase, float Reload, float Kickback);

private:
    UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMesh>> Suits;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
    TArray<FTransform> Rest;
    TArray<int32> Slot;
    int ActiveSuit=INDEX_NONE;
};
