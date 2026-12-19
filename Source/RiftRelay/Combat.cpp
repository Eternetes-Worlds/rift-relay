#include "Relay.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

using namespace Relay;

bool ARunner::Foe(const ARunner* Other) const
{
    const auto* S = GetWorld()->GetGameState<ARelayState>();
    return S && Other && Other != this && Other != Original && Other->Original != this && Other->HP > 0 && (!Teams(S->Rule) || Side != Other->Side);
}

ARunner* ARunner::AimTarget(FVector& End) const
{
    const FVector Eye=GetActorLocation()+FVector(0,0,ViewOffset());
    End=Eye+GetControlRotation().Vector()*11000.;
    FHitResult Contact;
    const FCollisionQueryParams Sight(SCENE_QUERY_STAT(RelayReticle),false,this);
    if (!GetWorld()->LineTraceSingleByChannel(Contact,Eye,End,ECC_Visibility,Sight)) return nullptr;
    End=Contact.ImpactPoint;
    auto* Target=Cast<ARunner>(Contact.GetActor());
    return Target && Target->HP>0 ? Target : nullptr;
}

int Relay::EagleDamage(double Distance, bool Head)
{
    const double Range=FMath::Clamp((Distance-EagleNear)/(EagleFar-EagleNear),0.,1.);
    return FMath::FloorToInt((Head ? 100. : 27.)-Range*(Head ? 64. : 18.));
}

bool ARunner::HeadOnLine(FVector Start, FVector End, double Radius) const
{
    // Match the visible helmet, independently of the larger movement capsule.
    // Use the full path: the capsule surface can be in front of the head.
    const FVector Helmet=GetActorLocation()+FVector(0,0,HeadOffset());
    return FMath::PointDistToSegmentSquared(Helmet,Start,End)<=FMath::Square(26.+Radius);
}

void ARunner::Destroyed()
{
    if (HasAuthority()) EndDuel();
    Super::Destroyed();
}

void ARunner::EndDuel()
{
    auto* Other=DuelOpponent.Get();
    if (!Other) return;
    DuelOpponent=nullptr;
    ForceNetUpdate();
    if (IsValid(Other) && Other->DuelOpponent==this)
    {
        Other->DuelOpponent=nullptr;
        Other->ForceNetUpdate();
    }
}

void ARunner::TryDuel(float Clock)
{
    // Ability runs on the server. Use the same first blocking hit as the reticle.
    if (DuelOpponent) return;
    FVector End;
    auto* Other=AimTarget(End);
    if (Clock<UltEnd || !Foe(Other) || Other->Replica || Other->ProtectedUntil>Clock ||
        Other->DuelOpponent || Clock<Other->UltEnd)
    {
        if (!Bot) NotifyPilot(5,Clock<UltEnd ? 1 : !Foe(Other) ? 0 : 2);
        return;
    }
    DuelOpponent=Other;
    Other->DuelOpponent=this;
    SkillAt=Clock+DuelCooldown;
    ForceNetUpdate();
    Other->ForceNetUpdate();
}

void ARunner::Hit(int Power, ARunner* Source, bool Head, DamageKind Kind, FAttack Attack)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!HasAuthority() || !Source || Power<=0 || HP <= 0 || S->Phase != Live) return;
    if (Source != this && (Source==Original || Source->Original==this || (Teams(S->Rule) && Side==Source->Side) || ProtectedUntil > S->Now())) return;
    const float Clock=S->Now();
    // A volley has already been grouped by victim. Roll once before changing
    // armor, awarding charge, or advancing the attacker's streak.
    if (Kind==DamageKind::Shot && Source!=this)
    {
        if (Hero==RollHero && Clock<AuraUntil && AuraStops(AuraRandom.FRand()))
        {
            Effect(GetActorLocation(),GetActorLocation(),AuraBlock);
            return;
        }
        if (Source->RollMode(Clock)==Jackpot)
        {
            Source->JackpotHits=(Source->JackpotHits+1)%3;
            if (!Source->JackpotHits) Power*=2;
        }
    }
    // Apply just one defensive modifier before armor.
    const int Mode=AsherMode(S->Now());
    if (Mode==AsherGuard) Power=FMath::RoundToInt(Power*.70f);
    else if (Mode==AsherSurge) Power=FMath::RoundToInt(Power*1.30f);
    else if (DuelOpponent==Source && Source->DuelOpponent==this)
        Power=FMath::RoundToInt(Power*1.15f);
    int Absorbed = FMath::Min(Armor, Power * 2 / 3);
    int Taken = FMath::Min(Power, HP + Absorbed);
    Armor -= Absorbed;
    HP -= Taken - Absorbed;
    if (!HP && Source!=this && RollMode(Clock)==Insurance)
    {
        HP=50;
        EndUltimate();
        Effect(GetActorLocation(),GetActorLocation(),SavedByRoll);
        ForceNetUpdate();
    }
    if (Kind==DamageKind::BladeStrike)
        Source->Effect(GetActorLocation(),GetActorLocation(),BladeContact);
    SparkUntil=S->Now()+.21f;
    if (HP>0)
    {
        const auto Toward=(Source->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
        const auto Contact=GetActorLocation()+Toward*(Head?24:34)+FVector(0,0,Head?HeadOffset():29.+PoseOffset());
        Effect(Contact,Contact,Impact);
    }
    if (!Bot)
    {
        const double Angle=(Source->GetActorLocation()-GetActorLocation()).Rotation().Yaw;
        ReportHit(Taken,Source==this ? -2 : FMath::RoundToInt(FRotator::ClampAxis(Angle)),Source->Alias,Head);
    }
    if (Source != this)
    {
        if (!Source->UsingPower(Clock)) Source->Charge = FMath::Min(100, Source->Charge + (Taken+2)/3);
        auto* Credit=Source->Replica ? Source->Original.Get() : Source;
        if (IsValid(Credit) && !Credit->Bot) Credit->ReportHit(HP==0 ? -Taken : Taken,-1,Alias,Head);
    }
    if (!HP)
    {
        if (Attack.Tool==INDEX_NONE) Attack={Source->Kit,Source->UsingPower(Clock)};
        S->Frag(this,Source,Attack,Head);
    }
}

void ARunner::Pickup()
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    const auto& Layout=Items(S->Arena);
    for (int i = 0; i < Layout.Num(); ++i)
    {
        const Spot& SpotInfo = Layout[i];
        if (!S->BackAt.IsValidIndex(i) || S->BackAt[i] > Clock) continue;
        FVector Gap = GetActorLocation() - SpotInfo.Floor;
        if (Gap.SizeSquared2D() > 115*115 || FMath::Abs(Gap.Z - 90) > 85) continue;
        switch (SpotInfo.Kind)
        {
            case Heart:
            case Aegis:
            {
                int32& Stat=SpotInfo.Kind==Heart ? HP : Armor;
                if (Stat>=SuperCap) continue;
                Stat=FMath::Min(SuperCap,Stat+100);
                break;
            }
            case Med:
                if (HP >= 100) continue;
                HP = FMath::Min(100, HP + 35);
                break;
            case Shield:
                if (Armor >= 100) continue;
                Armor = FMath::Min(100, Armor + 50);
                break;
            case Rapid:
            case Burst:
            case Nova:
            {
                const int Tool=SpotInfo.Kind==Rapid ? Pulse : SpotInfo.Kind==Burst ? Fan : Orb;
                if (Owns(Tool)) continue;
                Rounds[Tool]=Magazine[Tool].Size;
                break;
            }
            case Core:
                if (Charge>=100 || UsingPower(Clock)) continue;
                Charge=FMath::Min(100,Charge+25);
                break;
            case Pad:
                if (Clock < PadAt) continue;
                PadAt = Clock + .8f;
                if (!Bot) NotifyPilot(2,Pad);
                LaunchCharacter(FVector(0,0,1440),false,true);
                Effect(GetActorLocation(), GetActorLocation(), 4);
                continue;
        }
        S->BackAt[i] = Clock + SpotInfo.Delay;
        if (!Bot) NotifyPilot(2, SpotInfo.Kind);
#if !UE_BUILD_SHIPPING
        static const bool Benchmark=FParse::Param(FCommandLine::Get(),TEXT("RRBenchmark"));
        if (Benchmark && Bot) UE_LOG(LogTemp,Display,TEXT("RR LOOT bot=%d item=%d index=%d"),ID,int(SpotInfo.Kind),i);
#endif
        return;
    }
}

int Relay::PrismDamage(int Index, bool Head)
{
    const int Unit=Head ? 20 : 13;
    // Divide the old center hit exactly. The eight outer rays retain full damage.
    if (Index>=PrismCoreCount) return Unit;
    return Unit/PrismCoreCount + int(Index<Unit%PrismCoreCount);
}

// Sample in camera space so the pattern stays consistent even when aiming straight up.
Relay::FShotRays Relay::ShotRays(int Tool, FRandomStream& Random)
{
    FShotRays Rays;
    auto AddRay=[&](float Angle, float Width, float Height)
    {
        const double A=FMath::DegreesToRadians(double(Angle));
        Rays.Add(FVector(1.,FMath::Cos(A)*FMath::Tan(FMath::DegreesToRadians(Width)),
            FMath::Sin(A)*FMath::Tan(FMath::DegreesToRadians(Height))).GetSafeNormal());
    };
    if (Tool==Pulse)
    {
        // A narrow, center-weighted horizontal ellipse.
        const float R=Random.FRandRange(.06f,1.f);
        AddRay(Random.FRandRange(0.f,360.f),1.15f*R,.72f*R);
    }
    else
    {
        // Jitter a small rotating cluster, with no guaranteed on-axis ray.
        const float Phase=Random.FRandRange(0.f,45.f);
        const float Spin=Random.FRandRange(0.f,360.f);
        for (int i=0; i<PrismCoreCount; ++i)
        {
            const float Angle=Spin+i*(360.f/PrismCoreCount)+Random.FRandRange(-16.f,16.f);
            const float Radius=Random.FRandRange(.35f,.94f);
            AddRay(Angle,Radius,Radius);
        }
        for (int i=0; i<8; ++i)
        {
            const float Angle=Phase+i*45.f+Random.FRandRange(-10.f,10.f);
            const float Radius=Random.FRandRange(3.9f,5.2f);
            AddRay(Angle,Radius,Radius);
        }
    }
    return Rays;
}

// Test the exposed part of the target's body, rather than a ray at eye height.
// At arm's length the light cut covers a wider arc than the heavy thrust.
// The arc narrows toward the tip. It never extends the original forward reach.
void ARunner::ResolveSwing(float Clock)
{
    if (!HasAuthority() || Kit!=Blade || Clock>SwingUntil) return;
    const FVector SwingOrigin=GetActorLocation()+FVector(0,0,ViewOffset()-32.);
    const FVector Aim=SwingView.Vector();
    const FVector Forward=FRotator(0,SwingView.Yaw,0).Vector();
    const double Reach=(SwingHeavy ? 135. : 190.)*(SwingBoost ? 1.15 : 1.);
    const double NearAngle=SwingHeavy ? 47. : 65.;
    const double Slope=Aim.Z/FMath::Max(.01,Aim.Size2D());
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayBlade),false,this);
    ARunner* VictimPawn=nullptr;
    double Best=-1.;
    for (auto* Other : GetWorld()->GetGameState<ARelayState>()->Roster(true))
    {
        if (!Foe(Other)) continue;
        const auto* Capsule=Other->GetCapsuleComponent();
        FVector Gap=Other->GetActorLocation()-SwingOrigin;
        const double Limit=Reach+29.+Capsule->GetScaledCapsuleRadius();
        const double Range=Gap.Size2D();
        if (Range>Limit || (Gap|Forward)<0.) continue;
        const double Half=Capsule->GetScaledCapsuleHalfHeight()-30.;
        Gap.Z=FMath::Clamp(Range*Slope,Gap.Z-Half,Gap.Z+Half);
        const double Distance=Gap.Size();
        if (Distance>Limit) continue;
        const double Alignment=Distance<1. ? 1. : (Gap|Aim)/Distance;
        const double Angle=FMath::Lerp(NearAngle,18.,FMath::SmoothStep(110.,Limit,Distance));
        const double Score=Alignment-.25*Distance/Limit;
        if (Alignment<FMath::Cos(FMath::DegreesToRadians(Angle)) || Score<=Best) continue;
        FHitResult Contact;
        if (GetWorld()->LineTraceSingleByChannel(Contact,SwingOrigin,SwingOrigin+Gap,ECC_Visibility,Query) &&
            Contact.GetActor()!=Other) continue;
        VictimPawn=Other;
        Best=Score;
    }
    if (!VictimPawn) return;
    SwingUntil=-1;
    const FVector TowardUs=(GetActorLocation()-VictimPawn->GetActorLocation()).GetSafeNormal2D();
    const bool Behind=(TowardUs | VictimPawn->GetActorForwardVector())<=-.5;
    const double Damage=(SwingHeavy ? 80. : 34.)*(Behind ? 2.5 : 1.)*(SwingBoost ? 1.25 : SwingDouble ? 2. : 1.);
    VictimPawn->Hit(FMath::RoundToInt(Damage),this,false,DamageKind::BladeStrike);
}

void ARunner::Shoot(bool Heavy)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    const int Tool=Kit;
    if (!HasAuthority() || ReloadEnd>0 || !Owns(Tool)) return;
    CancelShot();
    if (Tool!=Blade)
    {
        if (!Rounds[Tool]) { StartReload(); return; }
        // One trigger action spends one round, even for a spread or Echo's double shot.
        if (--Rounds[Tool]==0) StartReload();
    }
    ProtectedUntil=0;
    const bool Double=Hero==1 && UltEnd>Clock;
    const FRotator View = Bot ? BotView : GetControlRotation();
    FVector From = GetActorLocation() + FVector(0,0,ViewOffset());
    FVector Start = From + View.RotateVector(FVector(46,15,-11));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRay), false, this);
    if (Tool==Eagle)
    {
        FireAt=Clock+(Bot ? S->BotSettings().EagleInterval : .17f);
        const float Cone=EagleSpread(Clock);
        FocusAt=Clock+FMath::Min(MaxBloom,Cone+BloomStep)/BloomRecovery;
        const FVector Axis=View.Vector();
        const FVector Direction=Cone>0 ? ShotRandom.VRandCone(Axis,FMath::DegreesToRadians(Cone)) : Axis;
        const FVector End=From+Direction*11000.;
        FHitResult Contact;
        const bool Blocked=GetWorld()->LineTraceSingleByChannel(Contact,From,End,ECC_Visibility,Query);
        Effect(Start,Blocked ? Contact.ImpactPoint : End,EagleTrace);
        if (Blocked && Contact.GetActor()==S->Geometry) SurfaceHit(Contact.ImpactPoint,Contact.ImpactNormal,false);
        if (auto* VictimPawn=Cast<ARunner>(Contact.GetActor()); Foe(VictimPawn))
        {
            const bool Head=VictimPawn->HeadOnLine(From,End);
            const int Damage=EagleDamage(FVector::Dist(GetActorLocation(),VictimPawn->GetActorLocation()),Head);
            VictimPawn->Hit(Damage*(Double?2:1),this,Head,DamageKind::Shot);
        }
        return;
    }
    FireAt = Clock + (Tool == Pulse ? .122f : Tool == Fan ? .67f : Tool==Blade ? (Heavy ? HeavyInterval : LightInterval) : .76f) * (Bot ? S->BotSettings().Cadence : 1.f);
    if (Tool==Blade)
    {
        SwingView=View;
        SwingHeavy=Heavy;
        SwingBoost=KiteBoost(Clock);
        SwingDouble=Double;
        // A fast strafe can carry the victim into the moving blade just after
        // the button press. A hit consumes this window immediately.
        SwingUntil=Clock+(Heavy ? .055f : .080f);
        ResolveSwing(Clock);
        const FVector End=From+View.Vector()*(Heavy ? 135. : 190.)*(SwingBoost ? 1.15 : 1.);
        Effect(Start,End,Heavy ? HeavySlash : Slash);
        return;
    }
    if (Tool == Orb)
    {
        if (!Bot) UE_LOG(LogTemp,Log,TEXT("RR Nova fired t=%.3f pitch=%.2f vz=%.1f ammo=%d"),Clock,View.GetNormalized().Pitch,GetVelocity().Z,Rounds[Orb]);
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for (int n = 0; n < (Double ? 2 : 1); ++n)
        {
            FRotator Aim = View + FRotator(0,n*5,0);
            auto* Ball = GetWorld()->SpawnActor<ARelayOrb>(From, Aim, Params);
            if (Ball)
            {
                Ball->UltimateShot=UsingPower(Clock);
                Ball->Flight=Aim.Vector()*3300;
                Ball->JumpShot=Aim.Vector().Z<-.70 && GetCharacterMovement()->IsFalling() && GetVelocity().Z>0;
            }
        }
        Effect(Start,Start,Launch);
        return;
    }
    const auto Rays=ShotRays(Tool,ShotRandom);
    const FQuat Rotation=View.Quaternion();
    struct FVolley { int Damage=0; bool Head=false; };
    TMap<ARunner*, FVolley, TInlineSetAllocator<8>> Impacts;
    for (int n=0; n<Rays.Num(); ++n)
    {
        FVector End=From+Rotation.RotateVector(Rays[n])*(Tool==Fan ? 1650.f : 11000.f);
        FHitResult Contact;
        if (GetWorld()->LineTraceSingleByChannel(Contact,From,End,ECC_Visibility,Query))
        {
            auto* P=Cast<ARunner>(Contact.GetActor());
            if (Foe(P))
            {
                auto& Volley=Impacts.FindOrAdd(P);
                const bool Head=P->HeadOnLine(From,End);
                Volley.Head|=Head;
                Volley.Damage+=(Tool==Fan ? PrismDamage(n,Head) : (Head?28:14))*(Double?2:1);
            }
            else if (Contact.GetActor()==S->Geometry)
                SurfaceHit(Contact.ImpactPoint,Contact.ImpactNormal,false);
            End=Contact.ImpactPoint;
        }
        if (n<PrismCoreCount || n%2==1) Effect(Start, End, n ? Pellet : Tool);
    }
    for (const auto& Pair : Impacts) Pair.Key->Hit(Pair.Value.Damage,this,Pair.Value.Head,DamageKind::Shot);
}

ARelayOrb::ARelayOrb()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Core")));
    SetReplicates(true);
    SetReplicateMovement(true);
    SetNetUpdateFrequency(50);
    InitialLifeSpan = 4;
}

void ARelayOrb::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        Visual=ArmoryPart(GetRootComponent(),TEXT("NovaBolt"));
        UpdateBolt();
    }
}

void ARelayOrb::UpdateBolt()
{
    // Only the shooter sees the short transition out of the first-person barrel.
    // The server sweeps the unmodified root from eye level, even when firing down.
    if (!Visual) return;
    const auto* Pilot=Cast<ARunner>(GetOwner());
    const auto* PC=Pilot ? Cast<ARelayPC>(Pilot->GetController()) : nullptr;
    FVector Offset=FVector::ZeroVector;
    double Size=1.;
    if (PC && PC->IsLocalController() && !PC->ThirdPerson)
    {
        const auto Eye=Pilot->GetActorLocation()+FVector(0,0,Pilot->ViewOffset());
        const auto Distance=FVector::Dist(GetActorLocation(),Eye);
        const double Align=FMath::SmoothStep(72.,285.,Distance);
        Offset=FVector(FMath::Max(0.,74.-Distance),13.,-18.)*(1.-Align);
        Size=.24+.76*FMath::SmoothStep(72.,330.,Distance);
    }
    Visual->SetRelativeTransform(FTransform(FRotator(0,0,GetGameTimeSinceCreation()*670),Offset,FVector(Size)));
}

void ARelayOrb::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!HasAuthority()) { UpdateBolt(); return; }
    auto* P = Cast<ARunner>(GetOwner());
    if (!IsValid(P)) { Destroy(); return; }
    const FVector A = GetActorLocation(), B = A + Flight*Dt;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayOrb), false, P);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit,A,B,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(10),Query))
    {
        auto* Direct=Cast<ARunner>(Hit.GetActor());
        // Test a short continuation past the capsule. Splash by itself is never critical.
        const bool Head=Direct && Direct->HeadOnLine(A,Hit.Location+Flight.GetSafeNormal()*80.,10.);
        if (Hit.GetActor()==GetWorld()->GetGameState<ARelayState>()->Geometry)
            P->SurfaceHit(Hit.ImpactPoint,Hit.ImpactNormal,true);
        // Input can arrive one simulation step before the jump is applied.
        const bool Rising=P->GetCharacterMovement()->IsFalling() && P->GetVelocity().Z>0;
        const bool Underfoot=Hit.ImpactNormal.Z>.60 && Flight.Z< -2300 && GetGameTimeSinceCreation()<.16;
        P->Pop(Hit.Location+Hit.Normal*4,Direct,Underfoot && (JumpShot || Rising),Head,UltimateShot);
        Destroy();
    }
    else { SetActorLocation(B); UpdateBolt(); }
}

void ARunner::Pop(FVector Center, ARunner* DirectHit, bool JumpShot, bool HeadHit, bool UltimateShot)
{
    const FAttack Attack{Orb,UltimateShot};
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (S->Phase != Live) return;
    Effect(Center,Center,Explosion);
    for (auto* P : S->Roster(true))
    {
        if (P->HP <= 0 || !(P == this || Foe(P))) continue;
        FVector Gap = P->GetActorLocation() - Center;
        const bool Self=P==this;
        const bool Lift=Self && JumpShot && Gap.Z>0 && Gap.Size2D()<205 && P->GetCharacterMovement()->IsFalling();
        const double Reach = Lift ? 475 : 395;
        if (Gap.Size() >= Reach) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayBlast),false,P);
        Query.AddIgnoredActor(this);
        if (GetWorld()->LineTraceTestByChannel(Center,P->GetActorLocation(),ECC_Visibility,Query)) continue;
        const double Force = 1. - Gap.Size()/Reach;
        if (Self)
        {
            // Preserve run momentum. The jump supplies upward speed and buys
            // distance from the blast. Standing shots barely lift the pilot.
            const double Up=Lift ? 1000.+FMath::Max(0.,GetVelocity().Z)*.83 :
                GetCharacterMovement()->IsMovingOnGround() ? 365.*Force : GetVelocity().Z+490.*Force;
            const FVector SideKick=Gap.GetSafeNormal2D()*FMath::Min(1.,Gap.Size2D()/110.)*Force*(Lift?720.:480.);
            LaunchCharacter(SideKick+FVector(0,0,Up),false,true);
            Hit(FMath::RoundToInt(Force*(Lift ? 24. : 28.)),this,false,DamageKind::Other,Attack);
            continue;
        }
        const bool Head=HeadHit && P==DirectHit;
        P->Hit(FMath::RoundToInt(Force * (Head ? 183. : 122.)),this,Head,
            P==DirectHit ? DamageKind::Shot : DamageKind::Other,Attack);
    }
}

void ARunner::Think(float Dt)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    auto Here = GetActorLocation();
    if (Clock >= ThinkAt)
    {
        const auto& Skill=S->BotSettings();
        ThinkAt = Clock + Skill.ThinkSeconds * FMath::FRandRange(.85f,1.15f);
        ARunner* Mark = nullptr;
        double Best = 5300;
        FCollisionQueryParams Vision(SCENE_QUERY_STAT(RelaySight),false,this);
        for (auto* P : S->Roster(true))
        {
            if (!Foe(P)) continue;
            const double D = FVector::Dist(Here,P->GetActorLocation());
            if (D >= Best) continue;
            FHitResult Trace;
            if (GetWorld()->LineTraceSingleByChannel(Trace,Here+FVector(0,0,ViewOffset()),P->GetActorLocation(),ECC_Visibility,Vision)
                && Trace.GetActor() != P) continue;
            Best = D;
            Mark = P;
        }
        // A target switch or losing line of sight starts a fresh reaction window.
        if (Tracked.Get()!=Mark)
        {
            Tracked=Mark;
            ReactAt=Clock+Skill.Reaction;
        }
        const bool ReadyToAim=Mark && Clock>=ReactAt;
        Firing = ReadyToAim && FMath::FRand()<Skill.TriggerChance;
        if (ReadyToAim)
        {
            const int Choice=Owns(Orb) && Best>410 && Best<1850 ? Orb :
                Owns(Fan) && Best<780 ? Fan : Owns(Pulse) && Best<1800 ? Pulse : Eagle;
            if (Choice!=Kit && !ReloadEnd) Equip(Choice);
            FVector Aim = Mark->GetActorLocation() - Here - FVector(0,0,ViewOffset());
            if (Kit==Eagle && FMath::FRand()<Skill.HeadChance) Aim.Z+=Mark->HeadOffset();
            if (Kit == Orb) Aim += Mark->GetVelocity() * (Best/3400.) - FVector(0,0,48);
            const float Spread = Skill.AimError * (Kit==Eagle ? Skill.EagleError : 1.f) * FMath::Min(6.f, float(2300/FMath::Max(1.,Best)) + 1.55f);
            FRotator View = Aim.Rotation() + FRotator(FMath::FRandRange(-Spread,Spread), FMath::FRandRange(-Spread,Spread),0);
            BotView = View;
            Controller->SetControlRotation(View);
            SetActorRotation(FRotator(0,View.Yaw,0));
            if (Charge>=100 && ((Hero==Asher && HP>65 && Best>950) || (Hero==RollHero && HP<55))) Alternative();
            else if (Charge >= 100) Ability(true);
            else if (Clock >= SkillAt && FMath::FRand() < Skill.SkillChance) Ability(false);
        }
        const bool Stuck=MoveAt>0 && GetVelocity().Size2D()<70 && Clock>MoveAt-.65f;
        const bool Taken=S->BackAt.IsValidIndex(LootIndex) && S->BackAt[LootIndex]>Clock;
        if (Clock>=MoveAt || Taken || Stuck || (Route.IsEmpty() && FVector::Dist2D(Goal,Here)<95))
        {
            PickRoute(S,Mark);
            MoveAt=Clock+FMath::FRandRange(.84f,1.14f);
        }
        if (!Mark) Controller->SetControlRotation((Goal-Here).GetSafeNormal2D().Rotation());
        if (Clock>JumpAt && GetCharacterMovement()->IsMovingOnGround() &&
            (Stuck || (Mark && S->Arena!=Caldera && FVector::Dist2D(Goal,Here)>850 && FMath::FRand()<.09f)))
        {
            Jump();
            JumpAt=Clock+1.05f;
        }
    }
    while (!Route.IsEmpty() && FVector::DistSquared2D(Goal,Here)<95*95)
        Goal=Route.Pop(EAllowShrinking::No);
    AddMovementInput((Goal-Here).GetSafeNormal2D(),1);
}

namespace
{
    constexpr int Rate=32000;
    constexpr int PickupCue=BladeContact+1;
    constexpr int VoiceCue=PickupCue+Aegis+1;
    TArray<int16> Bank[PickupCue+Aegis+1];
    // Distinct two/three-note motifs, generated once and heard by the collector only.
    void MakePickupSound(int Kind)
    {
        constexpr float Notes[][3]={
            {523,784,1046}, {370,554,740}, {220,440,0},
            {147,294,587}, {330,660,0}, {659,988,1318}, {294,587,880},
            {392,659,1175}, {294,740,1109}
        };
        auto& Audio=Bank[PickupCue+Kind];
        const bool Gear=Kind==Burst || Kind==Nova || Kind==Rapid;
        const bool LongChime=Kind==Core || IsSuper(Item(Kind));
        Audio.SetNumUninitialized(FMath::RoundToInt(Rate*(LongChime ? .60f:.36f)));
        FRandomStream Noise(812+Kind);
        for (int i=0; i<Audio.Num(); ++i)
        {
            float Value=0;
            for (int j=0; j<3; ++j)
            {
                const float T=float(i)/Rate-j*(LongChime ? .095f:Gear?.049f:.061f);
                if (T<=0 || !Notes[Kind][j]) continue;
                const float Angle=2*PI*T*Notes[Kind][j];
                float Note=.45f*FMath::Sin(Angle)+.16f*FMath::Sin(2.01f*Angle);
                if (Gear || Kind==Shield)
                    Note+=(Noise.FRand()-.5f)*FMath::Exp(-T*83)+.21f*FMath::Sin(3.83f*Angle);
                Value+=Note*FMath::Min(1.f,T*550)*FMath::Exp(-T*(Gear?27:LongChime ? 11:17));
            }
            Audio[i]=int16(30600*FMath::Clamp(Value,-1.f,1.f)*FMath::Min(1.f,(Audio.Num()-i)/480.f));
        }
    }
}

void ARelayState::LoadBattleClips()
{
    const struct { int Cue; const TCHAR* Name; } Sounds[]={
        {Tracer,TEXT("PulseShot")}, {Spread,TEXT("PrismShot")}, {Launch,TEXT("NovaShot")},
        {Explosion,TEXT("NovaBoom")}, {EagleTrace,TEXT("EagleShot")},
        {ReloadOpen,TEXT("Release")}, {ReloadClose,TEXT("Latch")}, {BladeContact,TEXT("BladeContact")},
        {VoiceCue,TEXT("GroanOh")}, {VoiceCue+1,TEXT("GroanAh")}, {VoiceCue+2,TEXT("GroanUh")}
    };
    for (const auto& Entry : Sounds)
    {
        const FString Path=FString::Printf(TEXT("/Game/Effects/%s.%s"),Entry.Name,Entry.Name);
        if (auto* Clip=LoadObject<USoundWave>(nullptr,*Path)) BattleClips.Add(Entry.Cue,Clip);
    }
    UE_LOG(LogTemp,Display,TEXT("RR AUDIO combat clips=%d"),BattleClips.Num());
}

void Relay::WarmAudio()
{
    if (!Bank[0].IsEmpty()) return;
    const float Seconds[]={.21f,.42f,.34f,.65f,.24f,.32f,.52f,.21f,.105f,.23f,.22f,.31f,.39f,.20f,.38f,.16f,.21f};
    const float Tones[]={126,89,72,48,342,112,294,660,1320,125,188,880,94,1580,107,355,238};
    static_assert(UE_ARRAY_COUNT(Seconds)==ReloadClose+1 && UE_ARRAY_COUNT(Tones)==ReloadClose+1);
    for (int Kind=Med; Kind<=Aegis; ++Kind) MakePickupSound(Kind);
    for (int K=0; K<=ReloadClose; ++K)
    {
        auto& Audio=Bank[K];
        Audio.SetNumUninitialized(FMath::RoundToInt(Seconds[K]*Rate));
        FRandomStream Noise(481+K);
        float Phase=0, Low=0, Mid=0;
        for (int i=0; i<Audio.Num(); ++i)
        {
            const float X=float(i)/Audio.Num(), T=float(i)/Rate;
            const float White=2*Noise.FRand()-1;
            Low+=.07f*(White-Low);
            Mid+=.45f*(White-Mid);
            const float Tail=FMath::Square(1-X);
            const float Snap=FMath::Exp(-T*155);
            const bool Bell=K==6 || K==7 || K==8 || K==11 || K==CriticalCue;
            Phase+=2*PI/Rate*Tones[K]*(Bell ? (K==8 ? 1.f : X<.43f ? 1.f : 1.5f) :
                .75f+1.9f*FMath::Exp(-35*T)+4*Snap);
            float V;
            if (Bell)
                V=.48f*FMath::Sin(Phase)+.24f*FMath::Sin(Phase*1.505f)+.17f*FMath::Sin(Phase*2.35f)+.32f*White*Snap;
            else if (K==EagleTrace)
                V=.78f*FMath::Sin(Phase)*FMath::Exp(-5*X)+.68f*White*Snap+1.15f*(Mid-Low)*FMath::Exp(-T*29)+1.4f*Low+.19f*FMath::Sin(Phase*3.17f)*FMath::Exp(-T*16);
            else if (K==ReloadOpen || K==ReloadClose)
            {
                const float Snap2=FMath::Exp(-FMath::Abs(T-(K==ReloadOpen ? .034f : .065f))*100.f);
                V=(Snap+.84f*Snap2)*(.72f*White+.42f*FMath::Sin(Phase))+
                    .27f*FMath::Sin(Phase*2.7f)*FMath::Exp(-T*25.f)+Low*Tail;
            }
            else if (K==HeavySlash)
                V=FMath::Sin(PI*X)*(1.6f*Low+1.1f*(Mid-Low))+.32f*FMath::Sin(Phase)*Tail;
            else if (K==Slash)
                V=FMath::Sin(PI*X)*(Mid-Low)*1.8f+.12f*FMath::Sin(Phase);
            else
            {
                const float Body=.63f*FMath::Sin(Phase)+.28f*FMath::Sin(Phase*2.07f);
                const float Crack=.75f*White*Snap+(Mid-Low)*(K==1 ? .86f : .45f)*FMath::Exp(-T*19);
                V=Body*FMath::Exp(-5*X)+Crack+Low*(K==3 ? 2.8f : K==9 ? 2.f : 1.f);
                if (K==0 || K==2) V+=.19f*FMath::Sin(5.03f*Phase)*FMath::Exp(-10*T);
                if (K==9) V+=.21f*FMath::Sin(Phase*.52f);
            }
            Audio[i]=int16(30600*FMath::Clamp(V*Tail*FMath::Min(1.f,T*1500),-1.f,1.f));
        }
    }
}

void Relay::Sound(UWorld* World, int Cue, FVector Pos, bool Local)
{
    if (!World || !World->AllowAudioPlayback() || World->GetNetMode()==NM_DedicatedServer) return;
    float Volume=Cue>=VoiceCue ? .77f : Cue>=PickupCue ? .93f : .68f;
    if (!Local)
    {
        auto* Camera=UGameplayStatics::GetPlayerCameraManager(World,0);
        if (!Camera) return;
        const double Distance=FVector::Dist(Camera->GetCameraLocation(),Pos);
        if (Distance>3400) return;
        Volume*=float(310./(480.+Distance));
    }
    if (const auto* State=World->GetGameState<ARelayState>())
    {
        if (const auto* Clip=State->BattleClips.Find(Cue))
        {
            static FRandomStream Variation(98432);
            const float Pitch=Variation.FRandRange(.955f,1.046f);
            const float Gain=Cue==ReloadOpen || Cue==ReloadClose ? .69f : 1.f;
            UGameplayStatics::PlaySound2D(World,Clip->Get(),Volume*Gain,Pitch);
            return;
        }
    }
    if (Cue>=VoiceCue || Cue==BladeContact) return;
    WarmAudio();
    const auto& Samples=Bank[FMath::Clamp(Cue,0,PickupCue+Aegis)];
    auto* Wave=NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate);
    Wave->NumChannels=1;
    Wave->Duration=float(Samples.Num())/Rate;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*2);
    if (auto* Player=UGameplayStatics::SpawnSound2D(World,Wave,Volume))
        Player->StopDelayed(Wave->Duration+.03f);
}

void ARunner::ReportHit_Implementation(int32 Amount,int32 Direction,const FString& Name,bool Head)
{
    const float Clock=GetWorld()->GetTimeSeconds();
    if (Direction==-1)
    {
        const bool Combine=Clock-MarkAt<.15f && Victim==Name;
        Dealt=(Combine ? Dealt : 0)+FMath::Abs(Amount);
        HeadMark=Head || (Combine && HeadMark);
        FragsAt=-10;
        Victim=Name;
        if (Amount<0) FragsAt=Clock;
        MarkAt=Clock;
        Relay::Sound(GetWorld(),Amount<0 ? 11 : Head ? CriticalCue : 8,GetActorLocation(),true);
    }
    else
    {
        Received=(Clock-HurtAt<.24f ? Received : 0)+Amount;
        Bearing=Direction;
        SelfHit=Direction==-2;
        HurtAt=Clock;
        Relay::Sound(GetWorld(),9,GetActorLocation(),true);
    }
}

void ARunner::Effect_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, int32 FX)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    if (FX==AuraBlock || FX==SavedByRoll)
    {
        const float Time=GetWorld()->GetTimeSeconds();
        if (FX==AuraBlock) BlockUntil=Time+.40f;
        else SaveUntil=Time+1.f;
        Relay::Sound(GetWorld(),FX==AuraBlock ? 11 : Power,From,IsLocallyControlled() && IsPlayerControlled());
        return;
    }
    const bool Mine=IsPlayerControlled() && IsLocallyControlled();
    if (FX==BladeContact)
    {
        Relay::Sound(GetWorld(),FX,From,Mine);
        return;
    }
    // Real eliminations get a voice. Echo's decoys retain their dissolve sound.
    if (FX==Elimination && !Replica)
        Relay::Sound(GetWorld(),VoiceCue+(FMath::Max(ID,0)+Falls)%3,From,Mine);
    const bool BladeFX=FX==Slash || FX==HeavySlash;
    const bool Shooting=FX<=Launch || BladeFX || FX==EagleTrace;
    const bool Local=Shooting && Mine;
    if (Shooting)
    {
        Kick=1;
        ShotAt=GetWorld()->GetTimeSeconds();
        HeavySwing=FX==HeavySlash;
        ShotKit=BladeFX ? Blade : FX==EagleTrace ? Eagle : FX;
    }
    if (FX!=Pellet && FX!=Impact) Relay::Sound(GetWorld(),FX,From,Local);
    if (BladeFX || FX==Launch || (FX==Impact && IsLocallyControlled() && IsPlayerControlled() && !BodyShown)) return;
    // Cosmetic tracers originate at the bore, while hit tests still start at the eyes.
    FVector TraceStart=From;
    if ((Shooting || FX==Pellet) && WeaponModels.IsValidIndex(LastKit) && LastKit!=Blade)
        if (auto* Frame=WeaponModels[LastKit].Frame.Get())
            if (LastKit==ShotKit && Frame->IsVisible())
                TraceStart=Frame->GetComponentTransform().TransformPosition(Muzzle(LastKit));
    if (auto* S=GetWorld()->GetGameState<ARelayState>()) S->AddVisual(TraceStart,To,FX);
}

FString ARunner::PickupLabel() const
{
    if (HintKit!=INDEX_NONE && HintKit!=Kit)
    {
        for (int i=0; i<SlotCount; ++i)
            if (Slots[i]==HintKit)
                return FString::Printf(TEXT("%s   •   Нажми [%d], чтобы выбрать"),KitName(HintKit),i+1);
    }
    return Message;
}

void ARunner::NotifyPilot_Implementation(int32 Kind, int32 Value)
{
    const auto Clock = GetWorld()->GetTimeSeconds();
    HintKit=INDEX_NONE;
    if (Kind==5)
    {
        Message=Value==1 ? TEXT("ДУЭЛЬ НЕДОСТУПНА ПРИ УЛЬТЕ") :
            Value==2 ? TEXT("ЦЕЛЬ НЕДОСТУПНА ДЛЯ ДУЭЛИ") : TEXT("НАВЕДИТЕСЬ НА ВРАГА");
        MessageUntil=Clock+1.2;
        return;
    }
    if (Kind==4)
    {
        Message=TEXT("НАВЕДИТЕСЬ НА ДРУГОГО ГЕРОЯ");
        MessageUntil=Clock+1.4;
    }
    if (Kind == 2 || Kind == 3)
    {
        const TCHAR* Names[] = {TEXT("ЗДОРОВЬЕ"),TEXT("БРОНЯ"),TEXT("PRISM"),TEXT("NOVA"),TEXT("ТРАМПЛИН"),TEXT("ЯДРО   +25%"),TEXT("PULSE"),
            TEXT("ЗДОРОВЬЕ   +100"),TEXT("БРОНЯ   +100")};
        Relay::Sound(GetWorld(),Kind==2 ? PickupCue+Value : 7,GetActorLocation(),true);
        if (Kind==2 && Value==Pad) return;
        Message = Kind == 2 ? FString(Names[FMath::Clamp(Value,0,int(Aegis))]) : FString(TEXT("ВЫБРАН  /  ")) + Relay::Hero(Value);
        if (Kind==2)
            HintKit=Value==Rapid ? Pulse : Value==Burst ? Fan : Value==Nova ? Orb : INDEX_NONE;
        MessageUntil = Clock + (HintKit==INDEX_NONE ? 1.2f : 2.4f);
    }
}
