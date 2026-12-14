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
    Sidearm=Joint(Eyes,FVector(35,12,-13));
    Edge = Joint(Eyes,FVector(34,17,-16));
    const auto Shell = Ink(0xf3e7d4), Metal = Ink(0x1d2c49), Black = Ink(0x0d152c);
    const auto Gold = Ink(0xffac20), Light = Ink(0x58ffff)*3;
    const auto Zero = FRotator::ZeroRotator;
    auto Put = [&](USceneComponent* Parent,int Kind,FVector P,FVector Size,FLinearColor Color,FRotator R = FRotator::ZeroRotator,bool Glow=false)
    {
        auto* C = Shape(this,Parent,Kind,P,Size,Color,R,Glow);
        if (Parent == Hand || Parent == Edge || Parent == Sidearm) { C->SetOnlyOwnerSee(true); C->SetCastShadow(false); }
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
    Grip=Joint(Model,FVector(18,10,20));
    Put(Grip,0,{24,0,3},{59,17,18},Black);
    Put(Grip,0,{40,0,6},{34,18,14},Shell);
    Put(Grip,0,{55,0,6},{7,12,10},Light,Zero,true);
    BladeGrip=Joint(Model,FVector(32,14,13));
    Put(BladeGrip,0,{5,0,3},{18,6,6},Black);
    Put(BladeGrip,0,{14,0,3},{4,7,18},Gold);
    Put(BladeGrip,0,{31,0,3},{32,3,8},Shell);
    Put(BladeGrip,0,{32,0,7},{35,4,2},Light,Zero,true);
    Put(BladeGrip,3,{50,0,3},{9,3,11},Shell,FRotator(-90,0,0));
    for (int Sign : {-1,1})
    {
        auto* Hip = Joint(Model,FVector(0,Sign*14,-12));
        Legs.Add(Hip);
        Put(Hip,1,{0,0,-18},{25,23,48},Black);
        auto* Knee=Joint(Hip,FVector(0,0,-34));
        Knees.Add(Knee);
        Put(Knee,1,{-3,0,-16},{23,20,47},Shell,FRotator(-9,0,0));
        auto* Boot=Joint(Knee,FVector(0,0,-35));
        Boots.Add(Boot);
        Put(Boot,0,{3,0,0},{35,21,15},Metal);
        Plates.Add(Put(Model,1,{1,Sign*30.,31},{30,26,34},Gold));
        Put(Model,1,{18,Sign*25.,17},{43,21,22},Metal,FRotator(-22,Sign*-18,0));
        Put(Model,1,{32,Sign*15.,12},{22,18,18},Black);
        Crest.Add(Put(Model,0,{-23,Sign*30.,47},{11,10,57},Gold,FRotator(-22,0,-Sign*30)));
        Crest.Add(Put(Model,2,{0,Sign*29.,61},{29,29,6},Light,FRotator(0,0,90),true));
        Crest.Add(Put(Model,0,{-12,Sign*23.,74},{11,7,32},Light,FRotator(-35,0,0),true));
        Plates.Add(Put(Model,2,{0,Sign*26.,61},{22,22,10},Gold,FRotator(0,0,90)));
    }
    // The starter has its own short, one-handed silhouette and a luminous split crest.
    const auto Alloy=Ink(0x9caec2), Trim=Ink(0xff912e);
    Put(Sidearm,1,{-16,4,-12},{34,10,12},Metal,FRotator(32,-12,0));
    Put(Sidearm,2,{-9,2,-8},{11,11,4},Trim,FRotator(53,-12,0));
    Put(Sidearm,1,{-5,1,-6},{13,10,12},Black,FRotator(32,0,0));
    Put(Sidearm,0,{-4,0,-6},{7,5,14},Metal,FRotator(-13,0,0));
    Put(Sidearm,0,{3,0,-1},{24,5.2,4.2},Black);
    Put(Sidearm,0,{4,0,2.1},{26,5.8,4.6},Alloy);
    Put(Sidearm,0,{4,0,4.45},{25,3.8,.65},Shell);
    Put(Sidearm,0,{-7,0,2.7},{5,6.1,4.5},Metal);
    Put(Sidearm,0,{-9.65,0,2.6},{.45,3.7,2.4},Black);
    Put(Sidearm,0,{-9.94,0,2.6},{.25,2.2,.65},Light,Zero,true);
    Put(Sidearm,0,{13,0,.4},{8,6,2},Trim);
    Put(Sidearm,0,{16,0,2},{2.5,6.1,5},Metal);
    Put(Sidearm,0,{14,0,5.05},{1.4,.8,1.1},Trim);
    for (int Sign : {-1,1})
    {
        Put(Sidearm,0,{-7,Sign*1.9,5.2},{2.8,1,1.4},Black);
        Put(Sidearm,0,{-8.45,Sign*1.9,5.2},{.3,.55,.5},Light,Zero,true);
        Put(Sidearm,0,{4,Sign*2.95,2.2},{13,.3,1.6},Metal);
        Put(Sidearm,0,{6,Sign*3.14,2.2},{7,.2,.44},Light,Zero,true);
        for (int j=0;j<3;++j) Put(Sidearm,0,{-4.+1.45*j,Sign*3.,2.3},{.62,.42,3.75},Trim,FRotator(-21,0,0));
    }
    SideFlash=Put(Sidearm,1,{22,0,2},{14,8,8},Ink(0xffae41)*5,Zero,true);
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
    // Wrist, glove, fingers and a faceted blade share a pivot at the palm.
    Forearm=Put(Edge,1,{},{32,11,11},Metal);
    Cuff=Put(Edge,2,{},{11,11,3.8},Gold);
    Put(Edge,1,{-2,1,-1},{13,11,14},Black,FRotator(15,-7,0));
    Put(Edge,2,{0,0,-1},{4.6,4.6,18},Metal);
    for (int i=0;i<4;++i)
        Put(Edge,1,{2,-2.,3.-i*2.35},{6,5.5,2.7},Metal,FRotator(-9,-12,0));
    Put(Edge,1,{-.7,-3,2.5},{8,4,4},Metal,FRotator(22,-12,-12));
    Put(Edge,0,{0,0,6},{7,8,1.6},Gold);
    Put(Edge,0,{0,0,16.5},{2.4,4.4,19.5},Metal);
    Put(Edge,0,{0,-2.1,16.5},{2.55,.75,19.4},Shell);
    Put(Edge,0,{-1.24,.75,16},{.22,.55,15},Light,Zero,true);
    Put(Edge,3,{0,.2,29.3},{2.5,4.8,7.5},Shell,FRotator(0,0,5));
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
    const bool Alive=HP>0 && S->Phase!=Lobby;
    if (Alive!=WasAlive)
    {
        Collapse=0;
        Lowering=0;
        LastKit=-1;
        WasAlive=Alive;
    }
    if (!Alive) Collapse=FMath::Min(1.f,Collapse+Dt/.58f);
    const bool Show=Alive || (Collapse<1 && S->Phase!=Lobby);
    if (Show!=Model->IsVisible()) Model->SetVisibility(Show,true);

    // Keep the previous silhouette until the hand drops below the camera.
    // Reversing a selection part way through a swap reverses the motion.
    const auto* PC=Cast<ARelayPC>(GetController());
    const bool FirstPerson=Alive && IsPlayerControlled() && IsLocallyControlled() && S->Phase!=Results &&
        (!PC || (!PC->Menu() && !PC->ThirdPerson));
    const bool JustFired=GetWorld()->TimeSeconds-ShotAt<.048;
    const int Previous=LastKit;
    if (LastKit<0 || (JustFired && Kit==ShotKit))
    {
        Lowering=0;
        LastKit=Kit;
    }
    else if (LastKit!=Kit)
    {
        Lowering=FMath::Min(1.f,Lowering+Dt/.095f);
        if (Lowering>=1) LastKit=Kit;
    }
    else Lowering=FMath::Max(0.f,Lowering-Dt/.14f);
    const float Dip=FMath::SmoothStep(0.f,1.f,Lowering);
    const bool BladeOut=FirstPerson && LastKit==Blade;
    if (BladeOut!=Edge->IsVisible()) Edge->SetVisibility(BladeOut,true);
    const bool PistolOut=FirstPerson && LastKit==Eagle;
    if (PistolOut!=Sidearm->IsVisible()) Sidearm->SetVisibility(PistolOut,true);
    const bool Flare=PistolOut && JustFired && ShotKit==Eagle;
    if (Flare!=SideFlash->IsVisible()) SideFlash->SetVisibility(Flare);
    const bool Local=FirstPerson && !BladeOut && !PistolOut;
    if (Local!=Hand->IsVisible() || Previous!=LastKit)
    {
        Hand->SetVisibility(Local,true);
        for (int i=0; i<Vanes.Num(); ++i) Vanes[i]->SetVisibility(Local && LastKit==(i<2 ? Fan : Orb));
    }
    const bool Lit=Local && JustFired;
    if (Lit!=Flash->IsVisible()) Flash->SetVisibility(Lit);
    bool Anchored = AnchorUntil > S->Now();
    if (Beacon->IsVisible()!=Anchored) Beacon->SetVisibility(Anchored);
    if (Anchored) Beacon->SetWorldLocation(Anchor-FVector(0,0,82));
    bool Ult = UltEnd > S->Now();
    const float Stagger=FMath::Clamp((SparkUntil-S->Now())/.21f,0.f,1.f);
    const bool Struck=Stagger>.60f;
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
    if (!Show) return;
    const float Flinch=Alive ? FMath::Sin(PI*FMath::Sqrt(1-Stagger))*Stagger : 0;
    const float Fall=FMath::SmoothStep(0.f,.80f,Collapse);
    const float Scale=1-.99f*FMath::SmoothStep(.60f,1.f,Collapse);
    const float Lean=(ID%2 ? 1 : -1);
    // Keep the collision capsule authoritative. Flinch, tumble and shrink only the visible suit.
    Model->SetRelativeTransform(FTransform(
        FRotator(14*Flinch+88*Fall,Lean*Fall*21,Lean*(10*Flinch+22*Fall)),
        FVector(-8*Flinch-52*Fall,Lean*18*Fall,PoseOffset()-5*Flinch-(86.+2.*PoseOffset())*Fall*Fall+24*Fall*Scale),FVector(Scale)));
    if (BladeGrip->IsVisible()!=(LastKit==Blade)) BladeGrip->SetVisibility(LastKit==Blade,true);
    if (Grip->IsVisible()!=(LastKit!=Blade)) Grip->SetVisibility(LastKit!=Blade,true);
    // Wind up, cut across the view, then roll the wrist back into guard.
    const float Age=ShotKit==Blade ? float(GetWorld()->TimeSeconds-ShotAt) : 1.f;
    const float Wind=FMath::SmoothStep(0.f,.055f,Age)*(1-FMath::SmoothStep(.055f,.14f,Age));
    const float Cut=FMath::SmoothStep(.045f,.17f,Age)*(1-FMath::SmoothStep(.19f,.36f,Age));
    const float Reach=FMath::Sin(PI*FMath::Clamp((Age-.025f)/.22f,0.f,1.f));
    if (LastKit==Blade)
    {
        BladeGrip->SetRelativeRotation(FRotator(48-75*Dip+24*Wind-62*Cut,6+31*Wind-67*Cut,-38*Reach));
        BladeGrip->SetRelativeLocation(FVector(32+14*Reach,14-24*Cut,13+17*Wind-7*Cut));
    }
    Grip->SetRelativeRotation(FRotator(-56*Dip-25*Fall+11*Kick,8*Dip,14*Dip));
    Grip->SetRelativeScale3D(
        LastKit==Eagle ? FVector(.68,.57,.72) : LastKit==Orb ? FVector(1.05,1.48,1.48) : LastKit==Fan ? FVector(.91,1.6,1) : FVector::OneVector);
    float Run = FMath::Min(1.f,float(GetVelocity().Size2D()/RunSpeed));
    Step += Dt*Run*17;
    float Swing = FMath::Sin(Step)*Run;
    for (int i=0;i<Legs.Num();++i)
    {
        const double Stride=(i?1:-1)*(Swing*36+Fall*17);
        const double Hip=bIsCrouched ? 80.+Stride*.35 : Stride;
        Legs[i]->SetRelativeRotation(FRotator(Hip,0,0));
        Knees[i]->SetRelativeRotation(FRotator(bIsCrouched ? -160. : 0.,0,0));
        Boots[i]->SetRelativeRotation(FRotator(bIsCrouched ? 160.-Hip : 0.,0,0));
    }
    Kick = FMath::Max(0.f,Kick - Dt*7.5f);
    if (PistolOut)
    {
        const double Lift=ShotKit==Eagle ? Kick*Kick : 0.;
        Sidearm->SetRelativeTransform(FTransform(FRotator(2+15*Lift-48*Dip,-4+12*Dip,3+Swing*2+19*Dip),
            FVector(34-4.8*Lift-7*Dip,12+.52*Swing+6*Dip,-13+1.6*Lift+.54*FMath::Abs(Swing)-26*Dip)));
    }
    if (BladeOut)
    {
        const double Bob=GetCharacterMovement()->IsMovingOnGround() ? Swing : 0.;
        const double Lift=FMath::Clamp(GetVelocity().Z/740.,-1.,1.);
        const auto Wrist=FRotator(-8-13*Wind-42*Reach+34*Cut+35*Dip,
            -7+18*Wind-34*Cut,12+Bob*2+21*Wind-44*Reach-24*Cut+16*Dip);
        const FVector Palm(39-4*Wind+13*Reach-5*Dip,17+1.15*Bob+5*Wind-32*Cut+8*Dip,
            -18+.75*FMath::Abs(Bob)-1.9*Lift+9*Wind+10*Reach-3*Cut-46*Dip);
        Edge->SetRelativeTransform(FTransform(Wrist,Palm));
        // The elbow stays low on the right while the wrist rolls through the cut.
        const FVector Elbow=Wrist.UnrotateVector(FVector(15,26,-32-44*Dip)-Palm);
        const FVector Glove(-2,1,-1);
        const FVector Arm=Elbow-Glove;
        Forearm->SetRelativeTransform(FTransform(Arm.Rotation(),Glove+.49*Arm,
            FVector((Arm.Size()+4.)/100.,.115,.115)));
        FRotator Band=Arm.Rotation();
        Band.Pitch-=90.;
        Cuff->SetRelativeLocationAndRotation(Glove+Arm.GetSafeNormal()*8.5,Band);
    }
    if (Local)
    {
        const float Recoil=Kick*Kick*(ShotKit==0 ? .64f : 1.3f);
        Hand->SetRelativeLocation(FVector(37-Recoil*6-7*Dip,16+.55*Swing+5*Dip,-14+.65*FMath::Abs(Swing)-29*Dip));
        Hand->SetRelativeRotation(FRotator(2+Recoil*10-39*Dip,-5+12*Dip,2*Swing+24*Dip));
    }
}
