#include "Relay.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

using namespace Relay;

namespace
{
    enum Layer { Cyan, Gold, WhiteHot, Ember, Cloud, Violet, Flame, LayerCount };
    constexpr uint32 Colors[LayerCount]={0x47eeff,0xffbc28,0xfff1ab,0xff4716,0x47405a,0x9f87ff,0xffaa18};
    constexpr float Energy[LayerCount]={2.6f,2.1f,4.f,2.f,1.f,2.1f,3.8f};
}

void ARunner::SurfaceHit_Implementation(FVector_NetQuantize10 Point,FVector_NetQuantizeNormal Normal,bool Blast)
{
    if (GetNetMode()==NM_DedicatedServer) return;
    if (auto* S=GetWorld()->GetGameState<ARelayState>()) S->AddMark(Point,Normal,Blast);
}

void ARelayState::ClearMarks()
{
    for (auto Mark : Marks)
        if (Mark.IsValid()) Mark->DestroyComponent();
    Marks.Reset();
}

void ARelayState::AddMark(FVector Point,FVector Normal,bool Blast)
{
    if (!ImpactMaterial || Normal.IsNearlyZero()) return;
    // Decals use the impact plane (not the tracer or the blast radius).
    // Only the cosmetic event is multicast. Nothing is replicated per frame.
    Marks.RemoveAll([](const auto& Entry){return !Entry.IsValid();});
    if (Marks.Num()>=96)
    {
        Marks[0]->DestroyComponent();
        Marks.RemoveAt(0,1,EAllowShrinking::No);
    }
    auto* Stamp=NewObject<UDecalComponent>(this);
    const double Radius=Blast ? 92. : 9.;
    Stamp->DecalSize=FVector(Blast ? 24. : 16.,Radius,Radius);
    Stamp->SetDecalMaterial(ImpactMaterial);
    Stamp->SetFadeScreenSize(.001f);
    FRotator Rotation=(-Normal).Rotation();
    Rotation.Roll=FMath::Fmod(Point.X*13+Point.Y*7+Point.Z*19,360.);
    Stamp->SetWorldLocationAndRotation(Point+Normal*5,Rotation);
    Stamp->RegisterComponent();
    Stamp->SetFadeOut(Blast ? 10.f : 5.f,Blast ? 3.f : 1.5f,false);
    Marks.Add(Stamp);
}

void ARelayState::AddVisual(FVector From, FVector To, int Kind)
{
    if (GetNetMode()==NM_DedicatedServer) return;
    if (Visuals.Num()>=96) Visuals.RemoveAt(0,1,EAllowShrinking::No);
    Visuals.Add({From,To,Kind,0});
}

// Cosmetic simulation only. Reuse mesh slots across all pilots and effects.
// A burst never creates actors, world collision or per-particle network traffic.
void ARelayState::UpdateVisuals(float Dt)
{
    if (Visuals.IsEmpty()) return;
    if (FXMeshes.IsEmpty())
    {
        FXTransforms.SetNum(LayerCount);
        for (int i=0; i<LayerCount; ++i)
        {
            auto* Mesh=NewObject<UInstancedStaticMeshComponent>(this);
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCastShadow(false);
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,i==Cloud || i==Ember || i==Flame ?
                TEXT("/Engine/BasicShapes/Sphere.Sphere") : TEXT("/Engine/BasicShapes/Cube.Cube")));
            Tint(Mesh,Ink(Colors[i])*Energy[i],i!=Cloud);
            Mesh->RegisterComponent();
            FXMeshes.Add(Mesh);
        }
    }
    for (auto& Batch : FXTransforms) Batch.Reset();
    auto Stamp=[&](Layer Index, FVector Center, FVector Size, FRotator Rotation=FRotator::ZeroRotator)
    {
        if (Size.GetMin()>.03) FXTransforms[Index].Emplace(Rotation,Center,Size*.01);
    };
    for (int Index=Visuals.Num()-1; Index>=0; --Index)
    {
        auto& V=Visuals[Index];
        const float T=V.Age;
        V.Age+=Dt;
        const int Kind=V.Kind;
        const bool Line=Kind==Tracer || Kind==Spread || Kind==Pellet || Kind==EagleTrace;
        const bool Blast=Kind==Explosion, Out=Kind==Elimination, Hit=Kind==Impact;
        const float Life=Line?.065f : Blast?.68f : Out?.60f : Hit?.19f : .32f;
        if (T>=Life)
        {
            Visuals.RemoveAtSwap(Index,1,EAllowShrinking::No);
            continue;
        }
        const float U=T/Life, Fade=1-U;
        const FVector P=V.Origin;
        if (Line)
        {
            const FVector Travel=V.End-P;
            const double Width=(Kind==EagleTrace ? 2.3 : Kind==Tracer ? 1.65 : 1.3)*Fade;
            Stamp(Kind==Tracer ? Cyan : Kind==EagleTrace ? WhiteHot : Gold,P+Travel*(.5+.45*U),
                {Travel.Size()*(1-.9*U),Width,Width},Travel.Rotation());
            Stamp(WhiteHot,V.End,FVector(6*Fade),FRotator(45,0,45));
            continue;
        }
        if (Blast)
        {
            // A brief hot core, expanding lobes, then cooler smoke rising behind them.
            const double Flash=FMath::Max(0.,1.-U*3.);
            Stamp(Flame,P,FVector(118*Flash));
            for (int j=0; j<12 && Flash>0; ++j)
            {
                const FRotator R(-20+(j*53)%101,j*137,0);
                const double Reach=Flash*(j%3==0?250.:165.);
                Stamp(WhiteHot,P+R.Vector()*(Reach*.52),{Reach,Flash*14,Flash*14},R);
            }
            for (int j=0; j<9; ++j)
            {
                const auto D=FRotator(15+(j%3)*21,j*137,0).Vector();
                const double Puff=FMath::Sin(PI*FMath::Min(1.,U*2.15));
                Stamp(Ember,P+D*(32+153*U),FVector(Puff*(90+j%3*18)));
                // Let the hot front curl beyond the darker rim before breaking into smoke.
                Stamp(Flame,P+D*(59+161*U)+FVector(0,0,-20),FVector(Puff*(62+j%3*16)));
                const FRotator FlameAngle(60+j*3,137*j,0);
                Stamp(Flame,P+D*(56+232*U),FVector(Puff*27,Puff*30,Puff*68),FlameAngle);
                if (U>.19)
                {
                    const double Smoke=FMath::Sin(PI*(U-.19)/.81);
                    Stamp(Cloud,P+D*(62+75*U)+FVector(0,0,U*95),FVector(Smoke*(37+j%4*10)));
                }
            }
        }
        if (!Hit && U<.65f)
        {
            const double Progress=U/.65;
            const double Radius=(Blast?370.:Out?135.:96.)*(1-FMath::Square(1-Progress)) + 12;
            const double W=(Blast?9.:5.)*(1-Progress);
            for (int j=0; j<32; ++j)
            {
                const FRotator R(0,j*11.25,0);
                Stamp(Blast?Gold:Out?Violet:Cyan,P+R.Vector()*Radius+FVector(0,0,Blast?10.:Progress*70),
                    {W,Radius*.189,W*.72},R);
            }
        }
        const int Count=Blast ? 27 : Out ? 22 : Hit ? 9 : 12;
        for (int j=0; j<Count; ++j)
        {
            const auto D=FRotator(-32+(j*47)%118,j*137,0).Vector();
            const auto Start=D*(Hit?6.:24.);
            const auto LaunchVelocity=D*((Blast?1150.:Out?524.:Hit?382.:296.)*(.62+.095*(j%5)));
            const double Gravity=Blast?1150.:Out?780.:340.;
            const FVector Position=P+Start+LaunchVelocity*T-FVector(0,0,Gravity*T*T);
            const auto Angle=(LaunchVelocity-FVector(0,0,2*Gravity*T)).Rotation();
            const double W=Fade*(Blast?6.:Out?11.:Hit?4.:5.);
            if (Out)
                Stamp(j%2?Cyan:Violet,Position,FVector(W,W,1.8*W),FRotator(700*T,j*31+380*T,j*75));
            else
                Stamp(j%3==0 ? WhiteHot : (Blast || Hit) ? Gold : Cyan,Position,{W*(Blast?11.:6.),W,W},Angle);
        }
    }
    for (int i=0; i<FXMeshes.Num(); ++i)
    {
        auto* Mesh=FXMeshes[i].Get();
        auto& Batch=FXTransforms[i];
        if (Batch.IsEmpty())
        {
            if (Mesh->IsVisible()) Mesh->SetVisibility(false);
            continue;
        }
        if (!Mesh->IsVisible()) Mesh->SetVisibility(true);
        const int Instances=Mesh->GetInstanceCount();
        const FTransform Hidden(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
        if (Instances<Batch.Num())
        {
            TArray<FTransform> Extra;
            Extra.Init(Hidden,Batch.Num()-Instances);
            Mesh->AddInstances(Extra,false,false,false);
        }
        while (Batch.Num()<Instances) Batch.Add(Hidden);
        Mesh->BatchUpdateInstancesTransforms(0,Batch,false,true,true);
    }
}
