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
    SupportArm=Joint(Hand,{});
    Loader=Joint(Eyes,{});
    ReloadClip=Joint(Loader,{});
    const auto Shell = Ink(0xf3e7d4), Metal = Ink(0x1d2c49), Black = Ink(0x0d152c);
    const auto Gold = Ink(0xffac20), Light = Ink(0x58ffff)*3;
    const auto Zero = FRotator::ZeroRotator;
    auto Put = [&](USceneComponent* Parent,int Kind,FVector P,FVector Size,FLinearColor Color,FRotator R = FRotator::ZeroRotator,bool Glow=false)
    {
        auto* C = Shape(this,Parent,Kind,P,Size,Color,R,Glow);
        if (Parent == Hand || Parent == Edge || Parent == Sidearm
            || Parent==SupportArm || Parent==Loader || Parent==ReloadClip) { C->SetOnlyOwnerSee(true); C->SetCastShadow(false); }
        else C->SetOwnerNoSee(true);
        return C;
    };
    // The magazine and support glove share a pivot at the top of the magazine.
    Put(ReloadClip,0,{0,0,-6},{6,4.5,13},Metal);
    Put(ReloadClip,0,{0,0,-1},{6.4,4.9,1.8},Gold);
    Put(ReloadClip,0,{-3.1,0,-5},{.6,2,6},Light,Zero,true);
    Put(ReloadClip,0,{0,0,-13},{7.4,5.8,2},Black);
    Put(Loader,1,{-2,-3,-12},{12,10,12},Black);
    for (int i=0;i<3;++i)
        Put(Loader,1,{-4,0.,-8.-2.4*i},{3,8,2.7},Metal,FRotator(-5,12,0));
    Put(Loader,1,{-10,-8,-22},{30,11,12},Metal,FRotator(46,27,0));
    Put(Loader,2,{-5,-5,-16},{12,12,3},Gold,FRotator(-37,27,0));
    Loader->SetVisibility(false,true);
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
    WeaponModels.SetNum(SlotCount);
    auto* Pistol=Joint(Grip,{});
    WeaponModels[Eagle]=Pistol;
    Put(Pistol,0,{16,0,0},{11,10,23},Metal,FRotator(-13,0,0));
    Put(Pistol,0,{25,0,4},{36,11,8},Black);
    Put(Pistol,0,{26,0,9},{37,12,7},Ink(0x9caec2));
    Put(Pistol,0,{26,0,12},{36,9,2},Shell);
    Put(Pistol,0,{40,0,6},{11,13,4},Gold);
    Put(Pistol,0,{28,0,9},{12,13,1.5},Light,Zero,true);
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
    // Asher's split obsidian mantle and ember inlays echo the mirrored stances.
    AsherSuit=Joint(Model,{});
    // Roll's signature five-pip backpack and rotating halo.
    RollSuit=Joint(Model,{});
    const auto Jade=Ink(0x10ac88), Lime=Ink(0xafff47)*2.5;
    Put(RollSuit,0,{-39,0,26},{18,50,50},Metal,FRotator(0,0,45));
    Put(RollSuit,0,{-49,0,26},{4,44,44},Jade,FRotator(0,0,45));
    Put(RollSuit,1,{-52,0,26},{3,8,8},Lime,Zero,true);
    for (double Sign : {-1.,1.})
    {
        Put(RollSuit,1,{-52,Sign*17,26},{3,8,8},Lime,Zero,true);
        Put(RollSuit,1,{-52,0,26+Sign*17},{3,8,8},Lime,Zero,true);
        Put(RollSuit,0,{-1,Sign*32,47},{32,29,13},Jade,FRotator(0,0,-Sign*16));
        Put(RollSuit,0,{3,Sign*32,53},{21,18,4},Lime,FRotator(0,0,-Sign*16),true);
        Put(RollSuit,2,{0,Sign*28,64},{26,26,10},Jade,FRotator(0,0,90));
    }
    AuraRing=Joint(Model,{});
    for (int i=0;i<12;++i)
    {
        const FRotator Facing(0,i*30.,0);
        const auto Radial=Facing.Vector()*68.;
        Put(AuraRing,0,Radial,{2,25,2.4},Lime,Facing,true);
        if (!(i%2)) Put(AuraRing,0,Radial+FVector(0,0,10),{2,8,8},Light,FRotator(0,i*30.,45),true);
    }
    const auto Ember=Ink(0xff541b)*2.6f;
    Put(AsherSuit,0,{-28,0,65},{8,29,37},Black,FRotator(12,0,0));
    Put(AsherSuit,0,{-33,0,65},{3,13,13},Ember,FRotator(0,0,45),true);
    Put(AsherSuit,0,{0,0,88},{33,12,9},Metal);
    for (int Sign : {-1,1})
    {
        Put(AsherSuit,0,{-5,Sign*23.,75},{30,10,26},Black,FRotator(-16,0,Sign*17));
        Put(AsherSuit,0,{-10,Sign*28.,84},{17,7,32},Metal,FRotator(-23,0,Sign*20));
        Put(AsherSuit,0,{-10,Sign*32.,85},{6,4,27},Ember,FRotator(-23,0,Sign*20),true);
        Put(AsherSuit,0,{0,Sign*34.,42},{38,20,14},Black,FRotator(0,0,Sign*22));
        Put(AsherSuit,0,{0,Sign*44.,39},{30,4,5},Ember,FRotator(0,0,Sign*22),true);
        Put(AsherSuit,0,{-33,Sign*21.,22},{12,15,58},Metal,FRotator(-16,0,Sign*24));
        Put(AsherSuit,0,{-40,Sign*21.,22},{3,5,47},Ember,FRotator(-16,0,Sign*24),true);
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
    // Gloved hands stay with the camera. Weapon geometry is shared with the arena.
    Put(Hand,1,{-22,4,-11},{24,10,12},Metal,FRotator(23,-16,0));
    Put(Hand,1,{-12,0,-7},{12,10,10},Black);
    Put(SupportArm,1,{-7,-10,-13},{28,11,12},Metal,FRotator(18,24,0));
    Put(SupportArm,2,{2,-6,-10},{11,11,4},Gold,FRotator(68,23,0));
    Put(SupportArm,1,{8,-3,-8},{14,10,10},Black);
    for (int j=0;j<4;++j)
        Put(SupportArm,1,{4.8+j*2.4,-6,-5},{2.7,4,8},Metal,FRotator(-8,0,8));
    Flash=Put(Hand,1,{33,0,3},{16,7,7},Light,Zero,true);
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
        Flash->SetRelativeLocation(LastKit==Fan ? FVector(27,0,4) : LastKit==Orb ? FVector(29,0,2) : FVector(32,0,3));
    }
    // Build a kit only on first use. Move its one model between camera and suit.
    if (Show && LastKit!=Blade && LastKit!=Eagle)
    {
        auto& Gun=WeaponModels[LastKit];
        USceneComponent* Mount=Local ? Hand.Get() : Grip.Get();
        if (!Gun)
        {
            Gun=NewObject<USceneComponent>(this);
            Gun->RegisterComponent();
            BuildWeapon(Gun,LastKit);
        }
        if (Gun->GetAttachParent()!=Mount)
        {
            Gun->AttachToComponent(Mount,FAttachmentTransformRules::SnapToTargetIncludingScale);
            Gun->SetRelativeLocation(Local ? FVector::ZeroVector : FVector(27,0,5));
            Gun->SetRelativeScale3D(FVector(Local ? .32 : .50));
            for (USceneComponent* Child : Gun->GetAttachChildren())
            {
                auto* Part=CastChecked<UStaticMeshComponent>(Child);
                Part->SetOnlyOwnerSee(Local);
                Part->SetOwnerNoSee(!Local && !BodyShown);
            }
        }
    }
    for (int i=0;i<WeaponModels.Num();++i)
    {
        auto* Gun=WeaponModels[i].Get();
        const bool Visible=Show && i==LastKit;
        if (Gun && Visible!=Gun->IsVisible()) Gun->SetVisibility(Visible,true);
    }
    const bool Lit=Local && JustFired;
    if (Lit!=Flash->IsVisible()) Flash->SetVisibility(Lit);
    bool Anchored = AnchorUntil > S->Now();
    if (Beacon->IsVisible()!=Anchored) Beacon->SetVisibility(Anchored);
    if (Anchored) Beacon->SetWorldLocation(Anchor-FVector(0,0,82));
    bool Ult = UltEnd > S->Now();
    const float Stagger=FMath::Clamp((SparkUntil-S->Now())/.21f,0.f,1.f);
    const bool Struck=Stagger>.60f;
    const int Mode=AsherMode(S->Now());
    const int Fortune=RollMode(S->Now());
    const bool Blocked=BlockUntil>GetWorld()->TimeSeconds;
    const int Paint = (int(Blocked)<<11) + (Fortune<<9) + (Mode<<6) + (Teams(S->Rule) ? Side : 1) + Hero*2 + (Ult ? 16 : 0) + (Struck ? 32 : 0);
    if (Show)
    {
        if (RollSuit->IsVisible()!=(Hero==RollHero)) RollSuit->SetVisibility(Hero==RollHero,true);
        const bool Aura=Hero==RollHero && Alive && S->Now()<AuraUntil;
        if (AuraRing->IsVisible()!=Aura) AuraRing->SetVisibility(Aura,true);
        if (Aura)
        {
            const float T=S->Now();
            AuraRing->SetRelativeTransform(FTransform(FRotator(9,T*112,0),
                FVector(0,0,12+24*FMath::Sin(T*3)),FVector(Blocked?1.18:1.)));
        }
        if (AsherSuit->IsVisible()!=(Hero==Asher)) AsherSuit->SetVisibility(Hero==Asher,true);
        for (int i=0; i<Crest.Num(); ++i)
            if (Crest[i]->IsVisible() != (Hero == i%3)) Crest[i]->SetVisibility(Hero == i%3);
    }
    if (LastPaint != Paint)
    {
        const auto Color = Struck ? FLinearColor::White*6 : Replica ? Ink(0xb467ff)*3 :
            Blocked ? Ink(0xc5ff88)*5 : Fortune==Insurance ? Ink(0x3cffe2)*2 : Fortune==Jackpot ? Ink(0xff47ad)*2 :
            Mode==AsherGuard ? Ink(0x54ecff)*2 : Mode==AsherSurge ? Ink(0xff6116)*2 : Ult ? Ink(0xffda19)*2 : (Teams(S->Rule) || !IsPlayerControlled() || !IsLocallyControlled() ? Relay::Side(Paint%2) : Ink(0x169f9b));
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
    // Wind up, cut across the view, then roll the wrist back into guard.
    const float Elapsed=ShotKit==Blade ? float(GetWorld()->TimeSeconds-ShotAt) : 1.f;
    const float Age=HeavySwing ? 1.f : Elapsed*.36f/LightInterval;
    const float Pull=HeavySwing ? FMath::SmoothStep(0.f,.09f,Elapsed)*(1-FMath::SmoothStep(.09f,.18f,Elapsed)) : 0.f;
    const float Strike=HeavySwing ? FMath::SmoothStep(.08f,.2f,Elapsed)*(1-FMath::SmoothStep(.25f,.69f,Elapsed)) : 0.f;
    const float Wind=FMath::SmoothStep(0.f,.055f,Age)*(1-FMath::SmoothStep(.055f,.14f,Age));
    const float Cut=FMath::SmoothStep(.045f,.17f,Age)*(1-FMath::SmoothStep(.19f,.36f,Age));
    const float Reach=FMath::Sin(PI*FMath::Clamp((Age-.025f)/.22f,0.f,1.f));
    if (LastKit==Blade)
    {
        BladeGrip->SetRelativeRotation(FRotator(48-75*Dip+24*Wind-62*Cut+24*Pull-52*Strike,6+31*Wind-67*Cut-14*Strike,-38*Reach+64*Strike));
        BladeGrip->SetRelativeLocation(FVector(32+14*Reach-16*Pull+28*Strike,14-24*Cut-7*Strike,13+17*Wind-7*Cut+10*Strike));
    }
    // Animate from the authoritative end time so observers see the same phase.
    const float Phase=Alive && LastKit==Kit ? ReloadProgress(S->Now()) : 0.f;
    const float Tilt=FMath::SmoothStep(.04f,.28f,Phase)*(1-FMath::SmoothStep(.72f,.98f,Phase));
    const float Seat=FMath::SmoothStep(.50f,.60f,Phase)*(1-FMath::SmoothStep(.61f,.72f,Phase));
    const float Rack=FMath::SmoothStep(.72f,.78f,Phase)*(1-FMath::SmoothStep(.78f,.9f,Phase));
    if (Phase>LastReloadProgress && Phase<1.f)
    {
        const bool Mine=IsLocallyControlled() && IsPlayerControlled();
        if (LastReloadProgress<.16f && Phase>=.16f) Relay::Sound(GetWorld(),ReloadOpen,GetActorLocation(),Mine);
        if (LastReloadProgress<.60f && Phase>=.60f) Relay::Sound(GetWorld(),ReloadClose,GetActorLocation(),Mine);
    }
    LastReloadProgress=Phase;
    Grip->SetRelativeRotation(FRotator(-56*Dip-25*Fall+11*Kick+35*Tilt-8*Seat,8*Dip-27*Tilt,14*Dip+39*Tilt+9*Rack));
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
        const auto Wrist=FRotator(-8-13*Wind-42*Reach+34*Cut+35*Dip+16*Pull-69*Strike,
            -7+18*Wind-34*Cut+12*Pull-7*Strike,12+Bob*2+21*Wind-44*Reach-24*Cut+16*Dip-51*Strike);
        const FVector Palm(39-4*Wind+13*Reach-5*Dip-11*Pull+24*Strike,17+1.15*Bob+5*Wind-32*Cut+8*Dip+6*Pull-9*Strike,
            -18+.75*FMath::Abs(Bob)-1.9*Lift+9*Wind+10*Reach-3*Cut-46*Dip-3*Pull+9*Strike);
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
        // Move the supporting arm out of view before showing the magazine pose.
        const float ReachDown=FMath::SmoothStep(.04f,.23f,Phase)*(1-FMath::SmoothStep(.82f,.98f,Phase));
        SupportArm->SetRelativeLocation(FVector(-6,-18,-38)*ReachDown);
        const float Recoil=Kick*Kick*(ShotKit==0 ? .64f : 1.3f);
        Hand->SetRelativeLocation(FVector(38-Recoil*4-5*Dip,16+.55*Swing+5*Dip,(LastKit==Orb ? -20. : -17.)+.65*FMath::Abs(Swing)-31*Dip));
        Hand->SetRelativeRotation(FRotator(3+Recoil*8-39*Dip,-10+12*Dip,-4+2*Swing+24*Dip));
    }
    const bool Inserting=FirstPerson && Phase>.25f && Phase<.82f;
    if (Loader->IsVisible()!=Inserting) Loader->SetVisibility(Inserting,true);
    if ((PistolOut || Local) && Phase>0)
    {
        auto* Held=PistolOut ? Sidearm.Get() : Hand.Get();
        const float Cant=PistolOut ? 66.f : 34.f;
        const float Lateral=LastKit==Orb ? 3.f : -1.f;
        const FRotator Rotation=Held->GetRelativeRotation()+
            FRotator(10*Tilt+3*Seat-10*Rack,-8*Tilt,Cant*Tilt+6*Seat);
        const FVector Origin=Held->GetRelativeLocation()+FVector(5*Tilt-4*Rack,Lateral*Tilt,(PistolOut ? 6.f : 3.f)*Tilt+Seat);
        Held->SetRelativeLocationAndRotation(Origin,Rotation);
        if (Inserting)
        {
            // The new magazine stays in the weapon as the support hand withdraws.
            if (ReloadClip->IsVisible()!=(Phase<.61f)) ReloadClip->SetVisibility(Phase<.61f,true);
            const float Slide=FMath::SmoothStep(.25f,.60f,Phase);
            const float Drop=FMath::SmoothStep(.63f,.82f,Phase);
            const FVector Socket=PistolOut ? FVector(-4,0,-2) : FVector(4,0,1);
            // Lift from the bottom of the frame, then travel sideways into the tilted model.
            const float Raise=FMath::SmoothStep(.25f,.46f,Phase);
            const FVector Offset=FVector(-3,-27,-6)*(1-Slide)+FVector(0,0,-29)*(1-Raise)+FVector(-6,-21,-32)*Drop;
            Loader->SetRelativeLocationAndRotation(Origin+Rotation.RotateVector(Socket)+Offset,
                Rotation+FRotator(12*(1-Slide),0,-20*(1-Slide)));
        }
    }
}
