#include "Relay.h"
#include "Engine/World.h"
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
    const FVector Eye=GetActorLocation()+FVector(0,0,66);
    End=Eye+GetControlRotation().Vector()*11000.;
    FHitResult Contact;
    const FCollisionQueryParams Sight(SCENE_QUERY_STAT(RelayReticle),false,this);
    if (!GetWorld()->LineTraceSingleByChannel(Contact,Eye,End,ECC_Visibility,Sight)) return nullptr;
    End=Contact.ImpactPoint;
    auto* Target=Cast<ARunner>(Contact.GetActor());
    return Target && Target->HP>0 ? Target : nullptr;
}

void ARunner::Hit(int Power, ARunner* Source)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!HasAuthority() || !Source || Power<=0 || HP <= 0 || S->Phase != Live) return;
    if (Source != this && (Source==Original || Source->Original==this || (Teams(S->Rule) && Side==Source->Side) || ProtectedUntil > S->Now())) return;
    int Absorbed = FMath::Min(Armor, Power * 2 / 3);
    int Taken = FMath::Min(Power, HP + Absorbed);
    Armor -= Absorbed;
    HP -= Taken - Absorbed;
    SparkUntil=S->Now()+.21f;
    if (HP>0)
    {
        const auto Toward=(Source->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
        const auto Contact=GetActorLocation()+Toward*34+FVector(0,0,29);
        Effect(Contact,Contact,Impact);
    }
    if (!Bot)
    {
        const double Angle=(Source->GetActorLocation()-GetActorLocation()).Rotation().Yaw;
        ReportHit(Taken,Source==this ? -2 : FMath::RoundToInt(FRotator::ClampAxis(Angle)),Source->Alias);
    }
    if (Source != this)
    {
        if (!Source->Replica && S->Now() >= Source->UltEnd) Source->Charge = FMath::Min(100, Source->Charge + (Taken+2)/3);
        auto* Credit=Source->Replica ? Source->Original.Get() : Source;
        if (IsValid(Credit) && !Credit->Bot) Credit->ReportHit(HP==0 ? -Taken : Taken,-1,Alias);
    }
    if (!HP) S->Frag(this, Source);
}

void ARunner::Pickup()
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    for (int i = 0; i < Items().Num(); ++i)
    {
        const Spot& SpotInfo = Items()[i];
        if (!S->BackAt.IsValidIndex(i) || S->BackAt[i] > Clock) continue;
        FVector Gap = GetActorLocation() - SpotInfo.Floor;
        if (Gap.SizeSquared2D() > 115*115 || FMath::Abs(Gap.Z - 90) > 85) continue;
        switch (SpotInfo.Kind)
        {
            case Med:
                if (HP >= 100) continue;
                HP = FMath::Min(100, HP + 35);
                break;
            case Shield:
                if (Armor >= 100) continue;
                Armor = FMath::Min(100, Armor + 50);
                break;
            case Burst:
                if (Shards >= 24) continue;
                Shards = FMath::Min(24, Shards + 12);
                if (Kit == Pulse) Kit = Fan;
                break;
            case Nova:
                if (Orbs >= 16) continue;
                Orbs = FMath::Min(16, Orbs + 8);
                Kit = Orb;
                break;
            case Core:
                if (Charge>=100 || Clock<UltEnd) continue;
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
        return;
    }
}

void ARunner::Shoot()
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    ProtectedUntil = 0;
    const bool Double = Hero == 1 && UltEnd > Clock;
    const int Tool = Kit;
    const FRotator View = Bot ? BotView : GetControlRotation();
    FVector From = GetActorLocation() + FVector(0,0,66);
    FVector Start = From + View.RotateVector(FVector(46,15,-11));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRay), false, this);
    FireAt = Clock + (Tool == Pulse ? .122f : Tool == Fan ? .67f : Tool==Blade ? .37f : .76f) * (Bot ? 2.05f : 1.f);
    if (Tool==Blade)
    {
        const FVector End=From+View.Vector()*190;
        FHitResult Contact;
        if (GetWorld()->SweepSingleByChannel(Contact,From,End,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(29),Query))
            if (auto* P=Cast<ARunner>(Contact.GetActor())) P->Hit(Double ? 130 : 65,this);
        Effect(Start,End,Slash);
        return;
    }
    if (Tool == Orb)
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for (int n = 0; n < (Double ? 2 : 1); ++n)
        {
            FRotator Aim = View + FRotator(0,n*5,0);
            auto* Ball = GetWorld()->SpawnActor<ARelayOrb>(From, Aim, Params);
            if (Ball) Ball->Flight = Aim.Vector()*3300;
        }
        Effect(Start,Start,Launch);
        if (--Orbs <= 0) { Orbs = 0; Kit = Pulse; }
        return;
    }
    const int Count = Tool == Fan ? 9 : 1;
    TMap<ARunner*, int, TInlineSetAllocator<8>> Impacts;
    for (int n = 0; n < Count; ++n)
    {
        FRotator Aim = View;
        if (n > 0)
        {
            const float Theta = PI*.25f*n;
            Aim += FRotator(4.5f*FMath::Cos(Theta),4.5f*FMath::Sin(Theta),0);
        }
        FVector End = From + Aim.Vector() * (Tool == Fan ? 1650.f : 11000.f);
        FHitResult Contact;
        if (GetWorld()->LineTraceSingleByChannel(Contact,From,End,ECC_Visibility,Query))
        {
            End = Contact.ImpactPoint;
            auto* P = Cast<ARunner>(Contact.GetActor());
            if (Foe(P)) Impacts.FindOrAdd(P)+=(Tool==Fan ? 13 : 18)*(Double ? 2 : 1);
        }
        if (n == 0 || n % 2 == 1) Effect(Start, End, n ? Pellet : Tool);
    }
    for (const auto& Pair : Impacts) Pair.Key->Hit(Pair.Value,this);
    if (Tool == Fan && --Shards <= 0) { Shards = 0; Kit = Pulse; }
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
        Shape(this, GetRootComponent(), 1, FVector::ZeroVector, FVector(31), Ink(0xff6929)*5.f, FRotator::ZeroRotator, true);
}

void ARelayOrb::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!HasAuthority()) return;
    auto* P = Cast<ARunner>(GetOwner());
    if (!IsValid(P)) { Destroy(); return; }
    const FVector A = GetActorLocation(), B = A + Flight*Dt;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayOrb), false, P);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit,A,B,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(10),Query))
    {
        P->Pop(Hit.Location + Hit.Normal * 4);
        Destroy();
    }
    else SetActorLocation(B);
}

void ARunner::Pop(FVector Center)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (S->Phase != Live) return;
    Effect(Center,Center,Explosion);
    for (auto* P : S->Roster(true))
    {
        if (P->HP <= 0 || !(P == this || Foe(P))) continue;
        FVector Gap = P->GetActorLocation() - Center;
        const double Reach = 395;
        if (Gap.Size() >= Reach) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayBlast),false,P);
        Query.AddIgnoredActor(this);
        if (GetWorld()->LineTraceTestByChannel(Center,P->GetActorLocation(),ECC_Visibility,Query)) continue;
        const double Force = 1. - Gap.Size()/Reach;
        if (P == this)
        {
            FVector KickDir = (Gap.GetSafeNormal()+FVector(0,0,.4)).GetSafeNormal();
            LaunchCharacter(KickDir*Force*1760, false, false);
        }
        P->Hit(FMath::RoundToInt(Force * (P == this ? 23. : 122.)), this);
    }
}

void ARunner::Think(float Dt)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    const float Clock = S->Now();
    auto Here = GetActorLocation();
    if (Clock >= ThinkAt)
    {
        ThinkAt = Clock + FMath::FRandRange(.12f,.22f);
        ARunner* Mark = nullptr;
        double Best = 5300;
        FCollisionQueryParams Vision(SCENE_QUERY_STAT(RelaySight),false,this);
        for (auto* P : S->Roster(true))
        {
            if (!Foe(P)) continue;
            const double D = FVector::Dist(Here,P->GetActorLocation());
            if (D >= Best) continue;
            FHitResult Trace;
            if (GetWorld()->LineTraceSingleByChannel(Trace,Here+FVector(0,0,66),P->GetActorLocation(),ECC_Visibility,Vision)
                && Trace.GetActor() != P) continue;
            Best = D;
            Mark = P;
        }
        Firing = Mark && FMath::FRand() > .15f;
        if (Mark)
        {
            Kit = Orbs > 0 && Best > 410 && Best < 1850 ? Orb : Shards > 0 && Best < 780 ? Fan : Pulse;
            FVector Aim = Mark->GetActorLocation() - Here - FVector(0,0,66);
            if (Kit == Orb) Aim += Mark->GetVelocity() * (Best/3400.) - FVector(0,0,48);
            const float Spread = FMath::Min(6.f, float(2300/FMath::Max(1.,Best)) + 1.55f);
            FRotator View = Aim.Rotation() + FRotator(FMath::FRandRange(-Spread,Spread), FMath::FRandRange(-Spread,Spread),0);
            BotView = View;
            Controller->SetControlRotation(View);
            SetActorRotation(FRotator(0,View.Yaw,0));
            if (Charge >= 100) Ability(true);
            else if (Clock >= SkillAt && FMath::FRand() < .045f) Ability(false);
        }
        if (Clock >= MoveAt || FVector::Dist2D(Goal, Here) < 120 || GetVelocity().Size2D() < 65)
        {
            MoveAt = Clock + FMath::FRandRange(1.1f, 2.85f);
            const int Index = FMath::RandRange(0, Items().Num()-1);
            Goal = Items()[Index].Floor;
            if (Mark && FMath::FRand() < .55f)
                Goal = Mark->GetActorLocation() + FVector(FMath::FRandRange(-830.,830.),FMath::FRandRange(-830.,830.),0);
            Goal.X = FMath::Clamp(Goal.X,-2950.,2950.);
            Goal.Y = FMath::Clamp(Goal.Y,-2250.,2250.);
        }
        if (!Mark) Controller->SetControlRotation((Goal-Here).GetSafeNormal2D().Rotation());
        if (Clock > JumpAt && GetCharacterMovement()->IsMovingOnGround() && (GetVelocity().Size2D() < 230 || FMath::FRand() < .12f))
        {
            Jump();
            JumpAt = Clock + .9f;
        }
    }
    // On Rift, follow a cross lane before taking the perpendicular one.
    FVector Waypoint=Goal;
    if (S->Arena==3 && GetCharacterMovement()->IsMovingOnGround())
    {
        const double AX=FMath::Abs(Here.X), AY=FMath::Abs(Here.Y);
        if (AX>=1420 && AY>140 && FMath::Abs(Goal.X)<1420)
            Waypoint=FVector(Here.X,0,Here.Z);
        else if (AY>=1400 && AX>150 && FMath::Abs(Goal.Y)<1400)
            Waypoint=FVector(0,Here.Y,Here.Z);
        else if (AX>130 && AY<=240) Waypoint.Y=0;
        else if (AY>120 && AX<=260) Waypoint.X=0;
    }
    AddMovementInput((Waypoint-Here).GetSafeNormal2D(),1);
}

namespace
{
    constexpr int Rate=32000;
    constexpr int PickupCue=12;
    TArray<int16> Bank[PickupCue+Core+1];
    // Distinct two/three-note motifs, generated once and heard by the collector only.
    void MakePickupSound(int Kind)
    {
        constexpr float Notes[][3]={
            {523,784,1046}, {370,554,740}, {220,440,0},
            {147,294,587}, {330,660,0}, {659,988,1318}
        };
        auto& Audio=Bank[PickupCue+Kind];
        const bool Gear=Kind==Burst || Kind==Nova;
        Audio.SetNumUninitialized(FMath::RoundToInt(Rate*(Kind==Core?.60f:.36f)));
        FRandomStream Noise(812+Kind);
        for (int i=0; i<Audio.Num(); ++i)
        {
            float Value=0;
            for (int j=0; j<3; ++j)
            {
                const float T=float(i)/Rate-j*(Kind==Core?.095f:Gear?.049f:.061f);
                if (T<=0 || !Notes[Kind][j]) continue;
                const float Angle=2*PI*T*Notes[Kind][j];
                float Note=.45f*FMath::Sin(Angle)+.16f*FMath::Sin(2.01f*Angle);
                if (Gear || Kind==Shield)
                    Note+=(Noise.FRand()-.5f)*FMath::Exp(-T*83)+.21f*FMath::Sin(3.83f*Angle);
                Value+=Note*FMath::Min(1.f,T*550)*FMath::Exp(-T*(Gear?27:Kind==Core?11:17));
            }
            Audio[i]=int16(30600*FMath::Clamp(Value,-1.f,1.f)*FMath::Min(1.f,(Audio.Num()-i)/480.f));
        }
    }
}

void Relay::WarmAudio()
{
    if (!Bank[0].IsEmpty()) return;
    const float Seconds[]={.21f,.42f,.34f,.65f,.24f,.32f,.52f,.21f,.105f,.23f,.22f,.31f};
    const float Tones[]={126,89,72,48,342,112,294,660,1320,125,188,880};
    for (int Kind=Med; Kind<=Core; ++Kind) MakePickupSound(Kind);
    for (int K=0; K<PickupCue; ++K)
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
            const bool Bell=K==6 || K==7 || K==8 || K==11;
            Phase+=2*PI/Rate*Tones[K]*(Bell ? (K==8 ? 1.f : X<.43f ? 1.f : 1.5f) :
                .75f+1.9f*FMath::Exp(-35*T)+4*Snap);
            float V;
            if (Bell)
                V=.48f*FMath::Sin(Phase)+.24f*FMath::Sin(Phase*1.505f)+.17f*FMath::Sin(Phase*2.35f)+.32f*White*Snap;
            else if (K==10)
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
    float Volume=Cue>=PickupCue ? .93f : .68f;
    if (!Local)
    {
        auto* Camera=UGameplayStatics::GetPlayerCameraManager(World,0);
        if (!Camera) return;
        const double Distance=FVector::Dist(Camera->GetCameraLocation(),Pos);
        if (Distance>3400) return;
        Volume*=float(310./(480.+Distance));
    }
    WarmAudio();
    const auto& Samples=Bank[FMath::Clamp(Cue,0,PickupCue+Core)];
    auto* Wave=NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate);
    Wave->NumChannels=1;
    Wave->Duration=float(Samples.Num())/Rate;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*2);
    if (auto* Player=UGameplayStatics::SpawnSound2D(World,Wave,Volume))
        Player->StopDelayed(Wave->Duration+.03f);
}

void ARunner::ReportHit_Implementation(int32 Amount,int32 Direction,const FString& Name)
{
    const float Clock=GetWorld()->GetTimeSeconds();
    if (Direction==-1)
    {
        Dealt=(Clock-MarkAt<.23f && Victim==Name ? Dealt : 0)+FMath::Abs(Amount);
        Victim=Name;
        if (Amount<0) FragsAt=Clock;
        MarkAt=Clock;
        Relay::Sound(GetWorld(),Amount<0 ? 11 : 8,GetActorLocation(),true);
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
    const bool Shooting=FX<=Launch || FX==Slash;
    const bool Local=Shooting && IsPlayerControlled() && IsLocallyControlled();
    if (Shooting)
    {
        Kick=1;
        ShotAt=GetWorld()->GetTimeSeconds();
        ShotKit=FX;
    }
    if (FX!=Pellet && FX!=Impact) Relay::Sound(GetWorld(),FX,From,Local);
    if (FX==Slash || FX==Launch || (FX==Impact && IsLocallyControlled() && IsPlayerControlled() && !BodyShown)) return;
    if (auto* S=GetWorld()->GetGameState<ARelayState>()) S->AddVisual(From,To,FX);
}

void ARunner::NotifyPilot_Implementation(int32 Kind, int32 Value)
{
    const auto Clock = GetWorld()->GetTimeSeconds();
    if (Kind==4)
    {
        Message=TEXT("НАВЕДИТЕСЬ НА ДРУГОГО ГЕРОЯ");
        MessageUntil=Clock+1.4;
    }
    if (Kind == 2 || Kind == 3)
    {
        const TCHAR* Names[] = {TEXT("ЗДОРОВЬЕ"),TEXT("БРОНЯ"),TEXT("PRISM"),TEXT("NOVA"),TEXT("ТРАМПЛИН"),TEXT("ЯДРО   +25%")};
        Relay::Sound(GetWorld(),Kind==2 ? PickupCue+Value : 7,GetActorLocation(),true);
        if (Kind==2 && Value==Pad) return;
        Message = Kind == 2 ? FString(Names[FMath::Clamp(Value,0,5)]) : FString(TEXT("ВЫБРАН  /  ")) + Relay::Hero(Value);
        MessageUntil = Clock + 1.2;
    }
}
