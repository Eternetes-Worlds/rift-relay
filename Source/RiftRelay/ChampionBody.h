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
    // A null pilot poses the display rig instead of a live weapon stance.
    void Pose(const ARunner* Pilot, float Run=0, float Phase=0, float Reload=0, float Kickback=0);
    void PoseGloves(const ARunner& Pilot,bool Loading);

private:
    void ApplyPose(const FTransform* P);
    UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMesh>> Suits;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
    TArray<FTransform> Rest;
    TArray<int32> Slot;
    int ActiveSuit=INDEX_NONE;
};
