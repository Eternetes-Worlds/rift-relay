#include "Relay.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

using namespace Relay;

void ARunner::BuildModel()
{
    auto Joint = [&](USceneComponent* Parent, FVector At)
    {
        auto* J = NewObject<USceneComponent>(this);
        J->SetupAttachment(Parent);
        J->SetRelativeLocation(At);
        J->RegisterComponent();
        return J;
    };
    Model = Joint(GetRootComponent(),FVector::ZeroVector);
    Hand = Joint(Eyes,FVector(37,16,-14));
    Edge = Joint(Eyes,FVector(34,17,-16));
    const auto Shell = Ink(0xf3e7d4), Metal = Ink(0x1d2c49), Black = Ink(0x0d152c);
    const auto Gold = Ink(0xffac20), Light = Ink(0x58ffff)*3;
    const auto Zero = FRotator::ZeroRotator;
    auto Put = [&](USceneComponent* Parent,int Kind,FVector P,FVector Size,FLinearColor Color,FRotator R = FRotator::ZeroRotator,bool Glow=false)
    {
        auto* C = Shape(this,Parent,Kind,P,Size,Color,R,Glow);
        if (Parent == Hand || Parent == Edge) { C->SetOnlyOwnerSee(true); C->SetCastShadow(false); }
        else C->SetOwnerNoSee(true);
        return C;
    };
    // Pressure suit, boots, helmet and illuminated faceplate.
    Put(Model,1,{0,0,9},{44,56,85},Metal);
    Plates.Add(Put(Model,1,{2,0,27},{47,67,50},Gold));
    Put(Model,1,{0,0,61},{51,55,54},Shell);
    Put(Model,1,{11,0,62},{41,51,31},Black);
    Put(Model,1,{19,0,64},{27,45,9},Light,Zero,true);
    Plates.Add(Put(Model,0,{-21,0,27},{17,41,58},Gold,FRotator(8,0,0)));
    Put(Model,0,{-38,0,27},{7,36,31},Black,FRotator(8,0,0));
    Put(Model,0,{-42,0,27},{2,25,22},Metal,FRotator(8,0,0));
    Put(Model,0,{-44,0,27},{3,8,21},Light,FRotator(8,0,26),true);
    Put(Model,1,{-5,0,59},{48,57,27},Metal);
    Put(Model,0,{-28,0,60},{4,20,5},Light,Zero,true);
    for (int Sign : {-1,1})
    {
        Put(Model,0,{-21,Sign*29.,31},{7,11,21},Metal,FRotator(0,0,-Sign*14));
        Put(Model,0,{-25,Sign*29.,35},{4,8,3},Light,Zero,true);
        Put(Model,0,{-32,Sign*17.,5},{11,12,16},Black);
        Put(Model,0,{-38,Sign*17.,5},{4,9,4},Gold);
    }
    Put(Model,0,{42,10,23},{59,17,18},Black);
    Put(Model,0,{58,10,26},{34,18,14},Shell);
    Put(Model,0,{73,10,26},{7,12,10},Light,Zero,true);
    for (int Sign : {-1,1})
    {
        auto* Hip = Joint(Model,FVector(0,Sign*14,-12));
        Legs.Add(Hip);
        Put(Hip,1,{0,0,-18},{25,23,48},Black);
        Put(Hip,1,{-3,0,-50},{23,20,47},Shell,FRotator(-9,0,0));
        Put(Hip,0,{3,0,-69},{35,21,15},Metal);
        Plates.Add(Put(Model,1,{1,Sign*30.,31},{30,26,34},Gold));
        Put(Model,1,{18,Sign*25.,17},{43,21,22},Metal,FRotator(-22,Sign*-18,0));
        Put(Model,1,{32,Sign*15.,12},{22,18,18},Black);
        Crest.Add(Put(Model,0,{-23,Sign*30.,47},{11,10,57},Gold,FRotator(-22,0,-Sign*30)));
        Crest.Add(Put(Model,2,{0,Sign*29.,61},{29,29,6},Light,FRotator(0,0,90),true));
        Crest.Add(Put(Model,0,{-12,Sign*23.,74},{11,7,32},Light,FRotator(-35,0,0),true));
        Plates.Add(Put(Model,2,{0,Sign*26.,61},{22,22,10},Gold,FRotator(0,0,90)));
    }
    // Modular first-person emitter. Three silhouettes share the same chassis.
    Put(Hand,1,{-12,1,-6},{27,10,11},Metal,FRotator(13,10,0));
    Put(Hand,0,{0,0,-2},{28,9,10},Black);
    Put(Hand,0,{0,0,1},{24,10,6},Shell);
    Put(Hand,0,{-9,0,1},{7,11,7},Metal);
    Put(Hand,0,{-12.7,0,2},{.6,6,1},Light,Zero,true);
    Put(Hand,0,{-12.8,0,.4},{.6,6,.45},Gold,Zero,true);
    Put(Hand,0,{-1,0,4},{11,4,.9},Metal);
    for(int i = 0; i<5; ++i)
    {
        Put(Hand,0,{-5.+i*2,0,4.55},{1.,2.8,.33},Light,Zero,true);
        Put(Hand,0,{-4.+i*2,-6.1,-.9},{.88,.5,1.6},Metal,FRotator(25,0,0));
    }
    Put(Hand,2,{14,0,1.5},{8,8,15},Metal,FRotator(90,0,0));
    Put(Hand,2,{16,0,1.5},{8.5,8.5,2},Light,FRotator(90,0,0),true);
    for (int Sign : {-1,1})
    {
        Put(Hand,0,{1,Sign*5.,0},{17,2,6},Gold,FRotator(7,0,0));
        Put(Hand,0,{1,Sign*6.,1},{10,.5,1},Black);
        Put(Hand,0,{5,Sign*3.,4.5},{4,1.5,2},Metal);
        Vanes.Add(Put(Hand,0,{13,Sign*5.,1},{18,3,7},Gold));
    }
    Vanes.Add(Put(Hand,2,{12,0,1},{15,15,7},Metal,FRotator(90,0,0)));
    Vanes.Add(Put(Hand,2,{11,0,1},{15.5,15.5,3},Ink(0xff5022)*3,FRotator(90,0,0),true));
    Flash=Put(Hand,1,{25,0,1.5},{17,6,6},Light,Zero,true);
    Put(Edge,1,{-5,1,-7},{20,11,12},Metal);
    Put(Edge,2,{0,0,-1},{5,5,21},Black,FRotator(25,0,0));
    Put(Edge,0,{-3,0,6},{14,4,2},Gold,FRotator(25,0,0));
    Put(Edge,0,{-7,0,15},{6,1.8,20},Shell,FRotator(23,0,0));
    Put(Edge,0,{-8,0,16},{2,2,23},Light,FRotator(14,0,0),true);
    Put(Edge,3,{-11,0,26},{6,1.8,9},Shell,FRotator(23,0,0));
    Beacon = Shape(this,nullptr,2,{},FVector(84,84,8),Light,Zero,true);
    Beacon->SetVisibility(false);
}

void ARunner::SetPerspective(bool Visible)
{
    if (!Model || BodyShown==Visible) return;
    BodyShown=Visible;
    TArray<USceneComponent*> Parts;
    Model->GetChildrenComponents(true,Parts);
    for (auto* C : Parts)
        if (auto* MeshPart=Cast<UStaticMeshComponent>(C)) MeshPart->SetOwnerNoSee(!Visible);
}

void ARunner::Animate(float Dt)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    bool Show = HP > 0 && S->Phase != Lobby;
    if (Show != Model->IsVisible()) Model->SetVisibility(Show,true);
    const auto* PC = Cast<ARelayPC>(GetController());
    bool Local = Show && IsPlayerControlled() && IsLocallyControlled() && S->Phase != Results && (!PC || !PC->Menu());
    Local=Local && (!PC || !PC->ThirdPerson);
    const bool BladeOut=Local && Kit==Blade;
    if (BladeOut!=Edge->IsVisible()) Edge->SetVisibility(BladeOut,true);
    Local=Local && !BladeOut;
    bool KitChanged = LastKit != Kit;
    if (Local != Hand->IsVisible() || KitChanged)
    {
        Hand->SetVisibility(Local,true);
        for (int i=0; i<Vanes.Num(); ++i) Vanes[i]->SetVisibility(Local && Kit == (i<2 ? Fan : Orb));
        LastKit = Kit;
    }
    const bool Lit=Local && GetWorld()->TimeSeconds-ShotAt<.048;
    if (Lit!=Flash->IsVisible()) Flash->SetVisibility(Lit);
    bool Anchored = AnchorUntil > S->Now();
    if (Beacon->IsVisible()!=Anchored) Beacon->SetVisibility(Anchored);
    if (Anchored) Beacon->SetWorldLocation(Anchor-FVector(0,0,82));
    bool Ult = UltEnd > S->Now();
    const bool Struck=SparkUntil>S->Now();
    const int Paint = (Teams(S->Rule) ? Side : 1) + Hero*2 + (Ult ? 8 : 0) + (Struck ? 16 : 0);
    if (Show)
    {
        for (int i=0; i<Crest.Num(); ++i)
            if (Crest[i]->IsVisible() != (Hero == i%3)) Crest[i]->SetVisibility(Hero == i%3);
    }
    if (LastPaint != Paint)
    {
        const auto Color = Struck ? FLinearColor::White*6 : Replica ? Ink(0xb467ff)*3 : Ult ? Ink(0xffda19)*2 : (Teams(S->Rule) || !IsPlayerControlled() || !IsLocallyControlled() ? Relay::Side(Paint%2) : Ink(0x169f9b));
        for (auto C : Plates) Tint(C,Color,true);
        Plates[1]->SetRelativeScale3D(Hero == 0 ? FVector(.17,.41,.58) : FVector(.32,.54,.35));
        LastPaint = Paint;
    }
    float Run = FMath::Min(1.f,float(GetVelocity().Size2D()/1050.));
    Step += Dt*Run*17;
    float Swing = FMath::Sin(Step)*Run;
    for (int i=0;i<Legs.Num();++i) Legs[i]->SetRelativeRotation(FRotator((i?1:-1)*Swing*36,0,0));
    Kick = FMath::Max(0.f,Kick - Dt*7.5f);
    if (BladeOut)
        Edge->SetRelativeTransform(FTransform(FRotator(-22+Kick*46,6-Kick*35,12+Swing*4),
            FVector(39+Kick*9,19-22*Kick+.8*Swing,-19+.9*FMath::Abs(Swing))));
    if (Local)
    {
        const float Recoil=Kick*Kick*(ShotKit==0 ? .64f : 1.3f);
        Hand->SetRelativeLocation(FVector(37-Recoil*6,16+.55*Swing,-14+.65*FMath::Abs(Swing)));
        Hand->SetRelativeRotation(FRotator(2+Recoil*10,-5,2*Swing));
    }
}
