#include "Relay.h"
#include "ChampionBody.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

using namespace Relay;

namespace
{
    // All curves use seconds since the shot or normalized server reload time.
    double Ease(double A,double B,double T) { return FMath::SmoothStep(A,B,T); }
    double Gesture(double T,double In,double Peak,double Hold,double Out)
    {
        return Ease(In,Peak,T)*(1.-Ease(Hold,Out,T));
    }

    struct FHandling
    {
        double Recovery, Rise, Back, Roll, Draw;
        FVector Rest;
        FRotator Facing;
    };
    const FHandling Handling[]={
        {.119,3.8,2.4,1.3,1.,{43,16.3,-17},{3,-11,-4}},     // Pulse
        {.39,10.5,6.1,-4,1.08,{44,17.4,-17.5},{3,-11,-5}},     // Prism
        {.48,8.5,7.2,6,1.15,{45,20,-21.5},{4,-11,-6}},      // Nova
        {.34,0,0,0,.91,{39,17,-16},{-8,-7,12}},          // Edge
        {.21,16,4.7,4,.93,{38,12,-12},{1,-7,2}}          // Eagle
    };
    static_assert(UE_ARRAY_COUNT(Handling)==SlotCount);

    void SetAudience(FRelayWeapon& Gun,bool Local,bool BodyShown)
    {
        for (auto* Part : {Gun.Frame.Get(),Gun.Action.Get(),Gun.Magazine.Get()})
            if (Part)
            {
                Part->SetFirstPersonPrimitiveType(Local ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
                Part->SetOnlyOwnerSee(Local);
                Part->SetOwnerNoSee(!Local && !BodyShown);
                Part->SetCastShadow(!Local);
            }
    }
}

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
    Hand=Joint(Eyes,{});
    SupportArm=Joint(Hand,{});
    const auto Light=Ink(0x58ffff)*3;
    const auto Zero=FRotator::ZeroRotator;
    Body=NewObject<UChampionBody>(this);
    Body->SetupAttachment(Model);
    Body->Initialize();
    Body->RegisterComponent();
    TeamOutline=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/M_TeamOutline.M_TeamOutline"));
    ensureMsgf(TeamOutline,TEXT("Missing team outline material"));
    Grip=Joint(Model,FVector(18,10,20));
    WeaponModels.SetNum(SlotCount);
    BladeGrip=Joint(Model,FVector(32,14,13));
    const auto Lime=Ink(0xafff47)*2.5;
    AuraRing=Joint(Model,{});
    for (int i=0;i<12;++i)
    {
        const FRotator Facing(0,i*30.,0);
        const auto Radial=Facing.Vector()*68.;
        Shape(this,AuraRing,0,Radial,{2,25,2.4},Lime,Facing,true);
        if (!(i%2)) Shape(this,AuraRing,0,Radial+FVector(0,0,10),{2,8,8},Light,FRotator(0,i*30.,45),true);
    }
    Flash=ArmoryPart(Hand,TEXT("Flash"));
    Flash->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
    Flash->SetOnlyOwnerSee(true);
    Flash->SetVisibility(false);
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
        if (auto* MeshPart=Cast<UMeshComponent>(C)) MeshPart->SetOwnerNoSee(!Visible);
}

void ARunner::Animate(float Dt)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    const bool Alive=HP>0 && S->Phase!=Lobby;
    if (Alive!=WasAlive)
    {
        Lowering=Stride=AirBlend=Landing=0;
        WasAirborne=false;
        if (Alive) LastKit=-1;
        WasAlive=Alive;
    }
    const float DeathTime=DeathAge(S->Now());
    Collapse=Alive ? 0.f : FMath::Clamp(DeathTime/.84f,0.f,1.f);
    const bool Show=Alive || (ShowingDeath(S->Now()) && S->Phase!=Lobby);
    if (Show!=Model->IsVisible()) Model->SetVisibility(Show,true);

    // Keep the previous silhouette until the hand drops below the camera.
    // Reversing a selection part way through a swap reverses the motion.
    const auto* PC=Cast<ARelayPC>(GetController());
    const bool FirstPerson=Alive && IsPlayerControlled() && IsLocallyControlled() && S->Phase!=Results &&
        (!PC || (!PC->Menu() && !PC->ThirdPerson));
    // Only the living body writes the team mask. Hands, weapons and status effects stay unmarked.
    const bool Outline=Alive && Teams(S->Rule) && S->Phase!=Results && !FirstPerson;
    Body->SetCustomDepthStencilValue(Outline ? Side+1 : 0);
    Body->SetRenderCustomDepth(Outline);
    const double AgeOfShot=GetWorld()->GetTimeSeconds()-ShotAt;
    if (LastKit<0 || (Alive && AgeOfShot<.048 && Kit==ShotKit))
    {
        Lowering=0;
        LastKit=Kit;
    }
    else if (Alive && LastKit!=Kit)
    {
        Lowering=FMath::Min(1.f,Lowering+Dt/float(.10*Handling[LastKit].Draw));
        if (Lowering>=1) LastKit=Kit;
    }
    else Lowering=FMath::Max(0.f,Lowering-Dt/float(.16*Handling[LastKit].Draw));
    const auto& Profile=Handling[LastKit];
    const bool Drawing=LastKit==Kit;
    const float Dip=FMath::SmoothStep(0.f,1.f,Lowering);
    const bool BladeOut=FirstPerson && LastKit==Blade;
    const bool PistolOut=FirstPerson && LastKit==Eagle;
    const bool Local=FirstPerson && !BladeOut && !PistolOut;
    auto& Gun=WeaponModels[LastKit];
    if (Show)
    {
        USceneComponent* Mount=FirstPerson ? Hand.Get() : LastKit==Blade ? BladeGrip.Get() : Grip.Get();
        if (!Gun.Frame || Gun.Frame->GetAttachParent()!=Mount)
        {
            if (!Gun.Frame) Gun=BuildWeapon(Mount,LastKit);
            else Gun.Frame->AttachToComponent(Mount,FAttachmentTransformRules::SnapToTargetIncludingScale);
            FTransform Fit=FTransform::Identity;
            if (FirstPerson && LastKit==Blade) Fit.SetRotation(FRotator(90,0,90).Quaternion());
            if (!FirstPerson) Fit.SetScale3D(FVector(LastKit==Blade ? 1.36 : LastKit==Eagle ? 1.31 : 1.18));
            Gun.Frame->SetRelativeTransform(Fit);
            SetAudience(Gun,FirstPerson,BodyShown);
        }
    }
    for (int i=0;i<WeaponModels.Num();++i)
    {
        auto* Weapon=WeaponModels[i].Frame.Get();
        const bool Visible=Show && i==LastKit && Collapse<.24f;
        if (Weapon && Visible!=Weapon->IsVisible()) Weapon->SetVisibility(Visible,true);
    }
    const double Shot=LastKit==ShotKit ? AgeOfShot : 10.;
    const double BurstLife=LastKit==Pulse ? .041 : .064;
    const bool Lit=Alive && LastKit!=Blade && Shot>=0 && Shot<(FirstPerson ? BurstLife : BurstLife+.023);
    if (Lit!=Flash->IsVisible()) Flash->SetVisibility(Lit);
    if (Lit)
    {
        const double Size=(1.-Ease(.008,BurstLife,Shot))*(LastKit==Orb ? 1.65 : LastKit==Fan ? 1.45 : LastKit==Pulse ? .72 : 1.);
        if (Flash->GetAttachParent()!=Gun.Frame || Flash->bOnlyOwnerSee!=FirstPerson || Flash->bOwnerNoSee)
        {
            Flash->AttachToComponent(Gun.Frame,FAttachmentTransformRules::SnapToTargetIncludingScale);
            Flash->SetOnlyOwnerSee(FirstPerson);
            Flash->SetOwnerNoSee(false);
            Flash->SetFirstPersonPrimitiveType(FirstPerson ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
        }
        const auto Tip=Muzzle(LastKit);
        Flash->SetRelativeTransform(FTransform(FRotator(0,0,FMath::Sin(ShotAt*28)*72),
            Tip,FVector(1,.79,.79)*Size));
    }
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
        const bool Aura=Hero==RollHero && Alive && S->Now()<AuraUntil;
        if (AuraRing->IsVisible()!=Aura) AuraRing->SetVisibility(Aura,true);
        if (Aura)
        {
            const float T=S->Now();
            AuraRing->SetRelativeTransform(FTransform(FRotator(9,T*112,0),
                FVector(0,0,12+24*FMath::Sin(T*3)),FVector(Blocked?1.18:1.)));
        }
    }
    if (LastPaint != Paint)
    {
        const auto Color = Struck ? FLinearColor::White*6 : Replica ? Ink(0xb467ff)*3 :
            Blocked ? Ink(0xc5ff88)*5 : Fortune==Insurance ? Ink(0x3cffe2)*2 : Fortune==Jackpot ? Ink(0xff47ad)*2 :
            Mode==AsherGuard ? Ink(0x54ecff)*2 : Mode==AsherSurge ? Ink(0xff6116)*2 : Ult ? Ink(0xffda19)*2 : (Teams(S->Rule) || !IsPlayerControlled() || !IsLocallyControlled() ? Relay::Side(Paint%2) : Ink(0x169f9b));
        Body->Dress(Hero,Color);
        LastPaint = Paint;
    }
    if (!Show)
    {
        if (Gloves && Gloves->IsVisible()) Gloves->SetVisibility(false);
        return;
    }
    const float Flinch=Alive ? FMath::Sin(PI*FMath::Sqrt(1-Stagger))*Stagger : 0;
    // The disabled pawn stays at the hit point. Only its suit falls to the floor.
    const float Fall=FMath::SmoothStep(.11f,.88f,Collapse);
    const float Lean=(ID%2 ? 1 : -1);
    const float Buckle=FMath::Sin(PI*Fall);
    const float Impact=FMath::Sin(PI*FMath::SmoothStep(.82f,1.f,Collapse));
    const double RestZ=-70.-PoseOffset();
    const bool Grounded=GetCharacterMovement()->IsMovingOnGround();
    if (WasAirborne && Grounded) Landing=1.f;
    WasAirborne=Alive && GetCharacterMovement()->IsFalling();
    Landing=FMath::Max(0.f,Landing-Dt*4.8f);
    AirBlend=FMath::FInterpConstantTo(AirBlend,WasAirborne ? 1.f : 0.f,Dt,7.f);
    CrouchBlend=FMath::FInterpConstantTo(CrouchBlend,Alive && bIsCrouched ? 1.f : 0.f,Dt,8.f);
    // Compensate for the capsule's instantaneous height change while the legs fold.
    const double HipZ=-PoseOffset()-60.*CrouchBlend;
    const double Drop=Alive ? 0. : FloorDrop(DeathTime);
    // As the body tips, keep the heels above the floor until the back takes the weight.
    const double Sink=1.-FMath::Cos(.5*PI*Fall);
    Model->SetRelativeTransform(FTransform(
        FRotator(14*Flinch+88*Fall-7*Buckle-4*Impact,Lean*Fall*17,Lean*(10*Flinch+15*Buckle+6*Fall)),
        FVector(-8*Flinch-52*Fall,Lean*17*Fall,FMath::Lerp(HipZ,RestZ,Sink)-5*Flinch+4*Buckle+4*Impact-Drop)));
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
    const double Tilt=Gesture(Phase,.015,.234,.724,.992);
    const double Seat=Gesture(Phase,.51,.605,.617,.705);
    const double Rack=Gesture(Phase,.682,.762,.791,.92);
    if (Phase>LastReloadProgress && Phase<1.f)
    {
        const bool Mine=IsLocallyControlled() && IsPlayerControlled();
        if (LastReloadProgress<.16f && Phase>=.16f) Relay::Sound(GetWorld(),ReloadOpen,GetActorLocation(),Mine);
        if (LastReloadProgress<.60f && Phase>=.60f) Relay::Sound(GetWorld(),ReloadClose,GetActorLocation(),Mine);
    }
    LastReloadProgress=Phase;
    const double Time=FMath::Max(0.,Shot)/Profile.Recovery;
    const double Punch=Gesture(Time,-.07,.13,.16,.79);
    const double Liftback=Punch-.128*Gesture(Time,.57,.79,.8,1.);
    const double Shove=Gesture(Time,-.13,.084,.144,.62);
    const double Pump=LastKit==Fan ? FMath::Max(Gesture(Shot,.158,.292,.35,.517)*(1.-Tilt),Rack) : 0.;
    const double Slide=FMath::Max(Gesture(Shot,-.01,.026,.041,LastKit==Eagle?.125:.099),Rack);
    if (LastKit==Orb && Gun.Action)
        Gun.Action->SetRelativeRotation(FRotator(0,0,120*Ease(0,.54,Shot)+180*Ease(.61,.96,Phase)));
    else if (Gun.Action)
        Gun.Action->SetRelativeLocation(FVector(LastKit==Fan ? -5.8*Pump : -(LastKit==Eagle?3.5:3.1)*Slide,0,0));
    // The outgoing magazine clears its well first. Exchange it below the frame,
    // then slide a full one onto the same axis before the palm lets go.
    const double Extract=Gesture(Phase,.16,.308,.426,.606);
    const double Away=Gesture(Phase,.271,.351,.38,.476);
    const double Take=Gesture(Phase,.025,.157,.63,.94);
    const bool Cell=LastKit==Orb;
    const FVector Axis=Cell ? FVector(0,-22,-1) : LastKit==Eagle ? FVector(-4,0,-13.7) :
        LastKit==Fan ? FVector(0,0,-12.1) : FVector(2,0,-15.1);
    // Travel down in camera space after clearing the well, including on the canted pistol.
    const FVector Stow=FirstPerson ? (LastKit==Eagle ? FVector(-3,19,-27) : Cell ? FVector(2,-13,-31) :
        FVector(-3,11,-29)) : FVector(-10,-5,-9);
    const FVector Offset=Axis*Extract+Stow*Away;
    if (Gun.Magazine) Gun.Magazine->SetRelativeLocation(Offset);
    const float Run=FMath::Min(1.f,float(GetVelocity().Size2D()/RunSpeed));
    Stride=FMath::FInterpConstantTo(Stride,Alive ? Run : 0.f,Dt,8.f);
    Step+=Dt*Stride*(18.5f-3*CrouchBlend)*(1-.82f*AirBlend);
    const double Swing=FMath::Sin(Step)*Stride;
    if (Gloves && !FirstPerson && Gloves->IsVisible()) Gloves->SetVisibility(false);
    if (!FirstPerson)
    {
        const double Aim=FMath::Clamp(FRotator::NormalizeAxis(GetBaseAimRotation().Pitch),-65.,65.);
        const double Move=Swing*(1.-AirBlend);
        const double Bounce=2.2*Move*Move+6*FMath::Sin(PI*Landing);
        const bool Pistol=LastKit==Eagle;
        const double Draw=(Drawing ? -1. : 1.)*FMath::Sin(PI*Dip);
        if (LastKit==Blade)
        {
            BladeGrip->AddLocalRotation(FRotator(Aim*.63-12*Move,7*Move,0));
            BladeGrip->AddRelativeLocation(FVector(7*Move,7*Dip,-Bounce-22*Dip+Aim*.27));
        }
        else
        {
            // Pivot about the shoulder, then move the same rigid frame the wrists use.
            const double Pitch=Aim*(1.-Tilt)*(1.-Dip);
            const FVector Pivot(4, Pistol ? 9. : 14., (Cell ? 42. : 39.)-Bounce);
            const FVector Carry=FRotator(Pitch,0,0).RotateVector(FVector((Pistol ? 40. : 32.)-Profile.Back*Shove,0,0));
            const FRotator Rotation(Pitch+Profile.Rise*Liftback-58*Dip+26*Tilt-8*Seat-5*AirBlend,
                2*Move+20*Draw-21*Tilt+5*Rack,Profile.Roll*Punch+16*Draw+(Cell ? -28 : 38)*Tilt-13*Rack);
            Grip->SetRelativeLocationAndRotation(Pivot+Carry+FVector(-9*Dip-8*Tilt-2*Pump,
                1.6*Move+12*Dip+10*Tilt,-21*Dip+8*Tilt+3*Liftback),Rotation);
            const FVector Fore=Pistol ? FVector(-5.4,-5,-6) : Cell ? FVector(11,-6,-6.8) :
                LastKit==Fan ? FVector(12-5.8*Pump,-3,-5.7) : FVector(12,-3,-4.8);
            const FVector Mag=Pistol ? FVector(-6,-3,-13) : Cell ? FVector(2,-13,-2) :
                LastKit==Fan ? FVector(1,-5,-12) : FVector(4,-3.6,-12);
            const double Cock=(Pistol || LastKit==Pulse) ? Gesture(Phase,.637,.733,.806,.935) : 0;
            SupportPoint=FMath::Lerp(FMath::Lerp(Fore,Mag,Take)+Offset,FVector(-5-3*Slide,-5,3),Cock);
        }
        Body->Pose(this,Stride,Step,Tilt,Kick);
    }
    Kick=FMath::Max(0.f,Kick-Dt*7.5f);
    const double Arc=FMath::Sin(PI*Dip);
    const double Bob=GetCharacterMovement()->IsMovingOnGround() ? Swing : 0.;
    const double Lift=FMath::Clamp(GetVelocity().Z/740.,-1.,1.);
    if (BladeOut)
    {
        const auto Wrist=FRotator(-8-13*Wind-42*Reach+34*Cut+35*Dip+16*Pull-69*Strike,
            -7+18*Wind-34*Cut+12*Pull-7*Strike-13*Arc,12+Bob*2+21*Wind-44*Reach-24*Cut+16*Dip-51*Strike-17*Arc);
        const FVector Palm(39-4*Wind+13*Reach-5*Dip-11*Pull+17*Strike,17+1.15*Bob+5*Wind-32*Cut+8*Dip+6*Pull-6*Strike,
            -16+.75*FMath::Abs(Bob)-1.9*Lift+9*Wind+10*Reach-3*Cut-49*Dip-3*Pull+5*Strike);
        Hand->SetRelativeTransform(FTransform(Wrist,Palm));
    }
    if (PistolOut || Local)
    {
        const double Drift=FMath::Sin(GetWorld()->TimeSeconds*2.7)*(1-Run);
        const double Twist=(Drawing ? -1. : 1.)*Arc;
        const double Cant=PistolOut ? 66. : Cell ? -22. : LastKit==Fan ? 42. : 49.;
        const double Cock=Gesture(Phase,.637,.733,.806,.935);
        const double Unroll=(PistolOut || LastKit==Pulse) ? Cock : 0.;
        const FRotator Rotation=Profile.Facing+FRotator(
            Profile.Rise*Liftback-43*Dip+5*Arc+6*Tilt+4*Seat-7*Rack+2*Pump,
            -1.8*Punch+14*Twist-(PistolOut?16.:11.)*Tilt+3*Rack,
            Profile.Roll*Punch+2*Bob+26*Twist+Cant*Tilt*(1.-.91*Unroll)+6*Seat-6*Rack);
        const FVector Origin=Profile.Rest+FVector(
            -Profile.Back*Shove-6*Dip+4*Tilt+8*Unroll-2*Rack-1.6*Pump,
            .67*Bob+4*Dip+5*Twist+(Cell?5.:.5)*Tilt+(PistolOut?4.:1.)*Unroll,
            .16*Drift+.61*FMath::Abs(Bob)-1.19*Lift+1.73*Liftback-36*Dip+(PistolOut?8.:6.)*Tilt+Seat-(PistolOut?12.5:3.)*Unroll);
        Hand->SetRelativeLocationAndRotation(Origin,Rotation);

        const FVector Support=PistolOut ? FVector(-12,-19,-39) : Cell ? FVector(15,-7,-7) :
            LastKit==Fan ? FVector(14-5.8*Pump,-3,-5) : FVector(13,-3.1,-2.61);
        const FVector Palm=PistolOut ? FVector(-7,-3.1,-13.7) : Cell ? FVector(1.78,-12,-2) :
            LastKit==Fan ? FVector(1,-5.3,-11.25) : FVector(4,-3.42,-12.1);
        const auto Rest=FMath::Lerp(Support,Palm,Take)+Offset;
        const double Release=Gesture(Phase,.622,.69,.79,.93);
        const FVector Latch=PistolOut ? FVector(-5.4-3.5*Slide,-5.1,3.8) : FVector(-3-3.1*Slide,-7.3,2.4);
        const auto Target=(PistolOut || LastKit==Pulse) ? FMath::Lerp(Rest,Latch,Cock) : Rest;
        SupportArm->SetRelativeLocationAndRotation(Target+FVector(0,-5,-1)*Release*(1.-Cock),
            FRotator(-24*Unroll,14*Take+47*Unroll,-29*Take-23*Unroll));
    }
    const bool Inserting=Phase>0 && Phase<1;
    if (FirstPerson)
    {
        if (!Gloves)
        {
            Gloves=NewObject<UChampionBody>(this);
            Gloves->SetupAttachment(Eyes);
            Gloves->Initialize();
            Gloves->SetOwnerNoSee(false);
            Gloves->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
            Gloves->SetOnlyOwnerSee(true);
            Gloves->SetCastShadow(false);
            Gloves->RegisterComponent();
        }
        const uint32 Hues[]={0x04b8cd,0xad75fa,0x02d6d7,0xc74227,0x87ed36};
        static_assert(UE_ARRAY_COUNT(Hues)==HeroCount);
        Gloves->Dress(Hero,Teams(S->Rule) ? Relay::Side(Side) : Ink(Hues[Hero]));
        if (!Gloves->IsVisible()) Gloves->SetVisibility(true);
        Gloves->PoseGloves(*this,Inserting);
    }
}
