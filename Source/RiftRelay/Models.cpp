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
    const auto Shell = Ink(0xf3e7d4), Metal = Ink(0x1d2c49), Black = Ink(0x0d152c);
    const auto Gold = Ink(0xffac20), Light = Ink(0x58ffff)*3;
    const auto Zero = FRotator::ZeroRotator;
    auto Put = [&](USceneComponent* Parent,int Kind,FVector P,FVector Size,FLinearColor Color,FRotator R = FRotator::ZeroRotator,bool Glow=false)
    {
        auto* C = Shape(this,Parent,Kind,P,Size,Color,R,Glow);
        if (Parent == Hand) { C->SetOnlyOwnerSee(true); C->SetCastShadow(false); }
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
    Put(Model,0,{-31,0,28},{5,24,17},Light,Zero,true);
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
    Beacon = Shape(this,nullptr,2,{},FVector(84,84,8),Light,Zero,true);
    Beacon->SetVisibility(false);
}

void ARunner::Animate(float Dt)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    bool Show = HP > 0 && S->Phase != Lobby;
    if (Show != Model->IsVisible()) Model->SetVisibility(Show,true);
    const auto* PC = Cast<ARelayPC>(GetController());
    bool Local = Show && IsPlayerControlled() && IsLocallyControlled() && S->Phase != Results && (!PC || !PC->Menu());
    bool KitChanged = LastKit != Kit;
    if (Local != Hand->IsVisible() || KitChanged)
    {
        Hand->SetVisibility(Local,true);
        for (int i=0; i<Vanes.Num(); ++i) Vanes[i]->SetVisibility(Local && Kit == (i<2 ? Fan : Orb));
        LastKit = Kit;
    }
    bool Anchored = AnchorUntil > S->Now();
    if (Beacon->IsVisible()!=Anchored) Beacon->SetVisibility(Anchored);
    if (Anchored) Beacon->SetWorldLocation(Anchor-FVector(0,0,82));
    bool Ult = UltEnd > S->Now();
    const int Paint = (Teams(S->Rule) ? Side : 1) + Hero*2 + (Ult ? 4 : 0);
    if (Show)
    {
        for (int i=0; i<Crest.Num(); ++i)
            if (Crest[i]->IsVisible() != (Hero == i%2)) Crest[i]->SetVisibility(Hero == i%2);
    }
    if (LastPaint != Paint)
    {
        const auto Color = Ult ? Ink(0xffda19)*2 : Relay::Side(Paint%2);
        for (auto C : Plates) Tint(C,Color,true);
        Plates[1]->SetRelativeScale3D(Hero == 0 ? FVector(.17,.41,.58) : FVector(.32,.54,.35));
        LastPaint = Paint;
    }
    float Run = FMath::Min(1.f,float(GetVelocity().Size2D()/1050.));
    Step += Dt*Run*17;
    float Swing = FMath::Sin(Step)*Run;
    for (int i=0;i<Legs.Num();++i) Legs[i]->SetRelativeRotation(FRotator((i?1:-1)*Swing*36,0,0));
    Kick = FMath::Max(0.f,Kick - Dt*7.5f);
    if (Local)
    {
        Hand->SetRelativeLocation(FVector(37-Kick*3,16+.55*Swing,-14+.65*FMath::Abs(Swing)));
        Hand->SetRelativeRotation(FRotator(2+Kick*4,-5,2*Swing));
    }
}
