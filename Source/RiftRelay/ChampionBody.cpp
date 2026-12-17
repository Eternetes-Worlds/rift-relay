#include "ChampionBody.h"
#include "Relay.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    enum Joint { Pelvis, Spine, Head, LThigh, LCalf, LFoot, LArm, LFore, LHand,
                 RThigh, RCalf, RFoot, RArm, RFore, RHand, Count };
    const FName Names[] = {
        TEXT("pelvis"), TEXT("spine"), TEXT("head"),
        TEXT("thigh_L"), TEXT("calf_L"), TEXT("foot_L"), TEXT("arm_L"), TEXT("fore_L"), TEXT("hand_L"),
        TEXT("thigh_R"), TEXT("calf_R"), TEXT("foot_R"), TEXT("arm_R"), TEXT("fore_R"), TEXT("hand_R")
    };
    static_assert(UE_ARRAY_COUNT(Names)==Count);
}

void UChampionBody::Initialize()
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetReceivesDecals(false);
    SetOwnerNoSee(true);
    SetBoundsScale(1.35f);
    // Keep references through respawns and Twin's live changes of appearance.
    for (const TCHAR* Name : Relay::ChampionAssets)
    {
        const FString Path=FString::Printf(TEXT("/Game/Effects/Champions/SK_%s.SK_%s"),Name,Name);
        Suits.Add(LoadObject<USkeletalMesh>(nullptr,*Path));
        ensureMsgf(Suits.Last(),TEXT("Missing hero mesh %s"),*Path);
    }
}

void UChampionBody::Dress(int Index, const FLinearColor& Signal)
{
    if (!Suits.IsValidIndex(Index) || !Suits[Index]) return;
    if (Index!=ActiveSuit)
    {
        auto* Mesh=Suits[Index].Get();
        SetSkinnedAssetAndUpdate(Mesh);
        const FReferenceSkeleton& Ref=Mesh->GetRefSkeleton();
        TArray<FTransform> Bind=Ref.GetRefBonePose();
        for (int j=1; j<Bind.Num(); ++j) Bind[j]*=Bind[Ref.GetParentIndex(j)];
        Slot.Reset();
        Rest.Reset();
        for (FName Name : Names)
        {
            const int j=Ref.FindBoneIndex(Name);
            if (!ensureMsgf(j!=INDEX_NONE,TEXT("Missing hero joint %s"),*Name.ToString())) return;
            Slot.Add(j);
            Rest.Add(Bind[j]);
        }
        const FVector Across=Rest[RThigh].GetLocation()-Rest[LThigh].GetLocation();
        const FTransform ToPawn(FRotationMatrix::MakeFromYZ(Across,FVector::UpVector).ToQuat().Inverse(),FVector(0,0,-90));
        SetRelativeTransform(ToPawn);
        for (auto& T : Rest) T*=ToPawn;
        BoneSpaceTransforms=Ref.GetRefBonePose();
        if (!Paint) Paint=CreateDynamicMaterialInstance(0);
        else SetMaterial(0,Paint);
        ActiveSuit=Index;
        UE_LOG(LogTemp,Verbose,TEXT("RR suit %s bones=%d hip=%s knee=%s"),*Mesh->GetName(),Ref.GetNum(),
            *Rest[RThigh].GetLocation().ToString(),*Rest[RCalf].GetLocation().ToString());
    }
    if (Paint) Paint->SetVectorParameterValue(TEXT("Signal"),Signal);
}

void UChampionBody::Pose(const ARunner* Pilot, float Run, float Phase, float Reload, float Kickback)
{
    if (Rest.Num()!=Count || !GetSkinnedAsset()) return;
    FTransform P[Count];
    const auto At=[&](int j){return Rest[j].GetLocation();};
    auto Move=[&](int j,FVector Location,FQuat Rotation)
    {
        P[j]=FTransform(Rotation*Rest[j].GetRotation(),Location,Rest[j].GetScale3D());
    };
    // Two-link solve. The pole steers the knee or elbow, even when the hand
    // passes the midline. Clamp distance so a long reach never scales the mesh.
    auto Reach=[&](int j,FVector From,FVector To,FVector Pole,FQuat Rotation)
    {
        const FVector Upper=At(j+1)-At(j), Lower=At(j+2)-At(j+1);
        const double A=Upper.Size(), B=Lower.Size();
        const FVector Axis=(To-From).GetSafeNormal();
        const double D=FMath::Clamp((To-From).Size(),FMath::Abs(A-B)+.1,A+B-.02);
        const double Along=(D*D+A*A-B*B)/(2*D);
        const FVector Bend=FVector::VectorPlaneProject(Pole,Axis).GetSafeNormal();
        const FVector Mid=From+Axis*Along+Bend*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along));
        To=From+Axis*D;
        Move(j,From,FQuat::FindBetweenNormals(Upper.GetSafeNormal(),(Mid-From).GetSafeNormal()));
        Move(j+1,Mid,FQuat::FindBetweenNormals(Lower.GetSafeNormal(),(To-Mid).GetSafeNormal()));
        Move(j+2,To,Rotation);
    };

    const bool Air=Pilot && Pilot->GetCharacterMovement()->IsFalling();
    const float Clock=GetWorld()->GetTimeSeconds();
    const float Lift=Air ? FMath::Clamp(float(Pilot->GetVelocity().Z/790.),-1.f,1.f) : 0;
    const float Sway=FMath::Sin(Phase)*Run;
    const float Breathing=(Pilot?.55f:2.f)*FMath::Sin(Clock*2.7f+(Pilot?Pilot->ID:ActiveSuit));
    const double Look=Pilot ? 0. : FMath::Sin(Clock*1.35+ActiveSuit);
    const bool Low=Pilot && Pilot->bIsCrouched;
    const bool Blade=Pilot && Pilot->LastKit==Relay::Blade;
    const bool Pistol=Pilot && Pilot->LastKit==Relay::Eagle;
    const auto Travel=Pilot ? Pilot->GetActorQuat().UnrotateVector(Pilot->GetVelocity()).GetSafeNormal2D() : FVector::ZeroVector;
    const FVector Shift(Low ? -9. : 0.,Sway*1.6+Look*1.65,Low ? -1. : -1.5-2.6*Sway*Sway);
    const auto Turn=FRotator(-Run*6.-(Low?10.:0.)+Breathing,-7.+Sway*5.+Look*4.,-Sway*3.).Quaternion();
    const float Aim=Pilot ? FMath::Clamp(float(FRotator::NormalizeAxis(Pilot->GetBaseAimRotation().Pitch)),-55.f,55.f) : Breathing-5.f;
    Move(Pelvis,At(Pelvis)+Shift,FRotator(0,-Sway*6,0).Quaternion());
    const FVector SpineAt=At(Spine)+Shift;
    Move(Spine,SpineAt,Turn);
    Move(Head,SpineAt+Turn.RotateVector(At(Head)-At(Spine)),
         FRotator(Aim*.65+Kickback*3,Look*10,-Sway*2-Look*3).Quaternion());
    for (int Side=0;Side<2;++Side)
    {
        const int Thigh=Side?RThigh:LThigh, Arm=Side?RArm:LArm;
        const double Sign=Side?1.:-1.;
        const float Wave=Sign*Sway;
        const double Sweep=Low?9.:29.;
        const double Rise=Air ? 16.+8*Sign*Lift : FMath::Max(0.,-Sign*FMath::Cos(Phase))*Run*(Low?8.:21.);
        auto Foot=At(Thigh+2)+Travel*(Sweep*Wave)+FVector(Low?Sign*7:0.,Sign*(Low?6.:1.),Rise+(Low?60.:0.));
        if (!Pilot) Foot+=FVector(Sign*(ActiveSuit==3 ? -9. : 7.),Sign*(ActiveSuit==1 ? 2. : 6.),0);
        Reach(Thigh,At(Thigh)+Shift,Foot,FVector(1,Sign*(Low?.56:.13),0),
              FRotator(Air?-16.:FMath::Min(0.,-Rise*.72),Sign*7,0).Quaternion());

        const auto Shoulder=SpineAt+Turn.RotateVector(At(Arm)-At(Spine));
        if (!Pilot)
        {
            // Different guards, all in pawn space. Transfer a little weight
            // between the feet while the wrist and helmet move independently.
            const FVector Left[]={{14,-34,-10},{29,-34,22},{25,-28,-1},{10,-31,-12},{26,-28,21}};
            const FVector Right[]={{34,23,29},{14,34,-8},{27,22,17},{31,9,16},{25,26,4}};
            static_assert(UE_ARRAY_COUNT(Left)==Relay::HeroCount && UE_ARRAY_COUNT(Right)==Relay::HeroCount);
            const auto Wrist=(Side?Right:Left)[ActiveSuit]+FVector(1.7*Look,Sign*Look,Breathing+Sign*Look*1.6);
            Reach(Arm,Shoulder,Wrist,FVector(-.62,Sign*.95,-1),
                FRotator(Wrist.Z>12 ? 116. : 28.,-Sign*21.,-12.*Sign).Quaternion());
            continue;
        }
        const auto Mount=(Blade ? Pilot->BladeGrip : Pilot->Grip)->GetRelativeTransform();
        FVector HandAt=Mount.TransformPosition(Blade ? FVector(-1,0,3) : FVector(12,1,0));
        if (!Side)
        {
            HandAt=Pistol || Blade ? FVector(3-19*Wave,-31,Low?-6.:-12.) :
                Mount.TransformPosition(FVector(30,-11,-1));
            HandAt=FMath::Lerp(HandAt,FVector(34,1,18),double(Reload));
        }
        Reach(Arm,Shoulder,HandAt,FVector(-.5,Sign*.95,-1),
              FRotator(Side || (!Pistol && !Blade) ? 76. : 14.,-Sign*18.,0).Quaternion());
    }
    ApplyPose(P);
}

void UChampionBody::PoseGloves(const ARunner& Pilot,bool Loading)
{
    if (Rest.Num()!=Count) return;
    FTransform P[Count];
    // Rigid bone groups from the same Blender suit. Park unused groups behind
    // the eye. Both hands follow the existing weapon and magazine animation.
    for (int j=0;j<Count;++j)
        P[j]=FTransform(Rest[j].GetRotation(),FVector(-140,0,-120),FVector(.01));
    const bool Blade=Pilot.LastKit==Relay::Blade, Pistol=Pilot.LastKit==Relay::Eagle;
    const auto Held=(Blade ? Pilot.Edge : Pistol ? Pilot.Sidearm : Pilot.Hand)->GetRelativeTransform();
    for (int Fore : {LFore,RFore})
    {
        const bool Right=Fore==RFore;
        if (!Right && !Loading && (Blade || Pistol)) continue;
        const int Palm=Fore+1;
        const auto Mount=Right ? Held : Loading ? Pilot.Loader->GetRelativeTransform() :
            Pilot.SupportArm->GetRelativeTransform()*Held;
        const FVector Center=Right ? Blade ? FVector(-1,0,-1) : Pistol ? FVector(-4,1,-6) : FVector(-10,1,-7) :
            Loading ? FVector(-2,-3,-11) : FVector(8,-4,-7);
        const auto Grip=Right ? FRotator(87,-5,0) : Loading ? FRotator(40,47,26) : FRotator(80,30,40);
        const FQuat Rotation=Mount.GetRotation()*Grip.Quaternion();
        const float Size=ActiveSuit==Relay::RollHero ? .70f : .79f;
        const auto Wrist=Mount.TransformPosition(Center)-Rotation.RotateVector(FVector(1,0,-6)*Size);
        P[Palm]=FTransform(Rotation*Rest[Palm].GetRotation(),Wrist,FVector(Size));
        const auto Toward=(Right ? (Blade ? FVector(22,35,-43) : FVector(9,28,-29)) : FVector(11,-22,-32))-Wrist;
        const auto Bind=Rest[Fore].GetLocation()-Rest[Palm].GetLocation();
        const auto Axis=Toward.GetSafeNormal();
        const auto RestFrame=FRotationMatrix::MakeFromXZ(Bind,FVector::ForwardVector);
        const auto Frame=FRotationMatrix::MakeFromXZ(Axis,FVector::UpVector);
        const auto Turn=Frame.ToQuat()*RestFrame.ToQuat().Inverse();
        const auto Elbow=Wrist+Axis*Bind.Size()*Size;
        P[Fore]=FTransform(Turn*Rest[Fore].GetRotation(),Elbow,FVector(Size));
        // During a thrust the elbow comes into frame. Keep the sleeve attached
        // there, with the shoulder low and outside the camera frustum.
        const int Upper=Fore-1;
        const auto UpperBind=Rest[Upper].GetLocation()-Rest[Fore].GetLocation();
        const auto ToShoulder=FVector(-.55,Right?.43:-.43,-.78).GetSafeNormal();
        const auto Lift=FQuat::FindBetweenNormals(UpperBind.GetSafeNormal(),ToShoulder);
        P[Upper]=FTransform(Lift*Rest[Upper].GetRotation(),Elbow+ToShoulder*UpperBind.Size()*Size,FVector(Size));
    }
    ApplyPose(P);
}

void UChampionBody::ApplyPose(const FTransform* P)
{
    const auto& Ref=GetSkinnedAsset()->GetRefSkeleton();
    for (int j=0;j<Count;++j)
    {
        const int Parent=j==Pelvis ? INDEX_NONE : (j==Spine || j==LThigh || j==RThigh) ? Pelvis :
            (j==Head || j==LArm || j==RArm) ? Spine : j-1;
        const FTransform Base=Parent==INDEX_NONE ? Ref.GetRefBonePose()[0]*GetRelativeTransform() : P[Parent];
        BoneSpaceTransforms[Slot[j]]=P[j].GetRelativeTransform(Base);
    }
    MarkRefreshTransformDirty();
}
