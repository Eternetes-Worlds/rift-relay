#include "Relay.h"
#include "Engine/World.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "DrawDebugHelpers.h"

using namespace Relay;

bool ARunner::Foe(const ARunner* Other) const
{
    const auto* S = GetWorld()->GetGameState<ARelayState>();
    return S && Other && Other != this && Other->HP > 0 && (!Teams(S->Rule) || Side != Other->Side);
}

void ARunner::Hit(int Power, ARunner* Source)
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!HasAuthority() || !Source || HP <= 0 || S->Phase != Live) return;
    if (Source != this && (!Foe(Source) || ProtectedUntil > S->Now())) return;
    int Absorbed = FMath::Min(Armor, Power * 2 / 3);
    int Taken = FMath::Min(Power, HP + Absorbed);
    Armor -= Absorbed;
    HP -= Taken - Absorbed;
    if (!Bot) NotifyPilot(1, Taken);
    if (Source != this)
    {
        if (S->Now() >= Source->UltEnd) Source->Charge = FMath::Min(100, Source->Charge + (Taken+2)/3);
        if (!Source->Bot) Source->NotifyPilot(0, Taken);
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
            case Pad:
                if (Clock < PadAt) continue;
                PadAt = Clock + .8f;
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
    FireAt = Clock + (Tool == Pulse ? .145f : Tool == Fan ? .72f : .81f) * (Bot ? 1.65f : 1.f);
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
        Effect(Start,Start,2);
        if (--Orbs <= 0) { Orbs = 0; Kit = Pulse; }
        return;
    }
    const int Count = Tool == Fan ? 9 : 1;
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
            if (Foe(P)) P->Hit((Tool == Fan ? 11 : 16) * (Double ? 2 : 1), this);
        }
        if (n == 0 || n % 2 == 1) Effect(Start, End, n ? 7 : Tool);
    }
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
    Effect(Center,Center,3);
    for (auto* P : S->Roster())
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
        for (auto* P : S->Roster())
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
            const float Spread = FMath::Min(6.f, float(2300/Best) + 1.2f);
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
    AddMovementInput((Goal-Here).GetSafeNormal2D(),1);
}

void Relay::Sound(UWorld* World, int Cue, FVector Pos, bool Local)
{
    if (!World || !World->AllowAudioPlayback() || World->GetNetMode() == NM_DedicatedServer) return;
    constexpr int Rate = 24000;
    const float Tones[] = {630,295,250,124,460,148,355,815,1000,212};
    const int K = FMath::Clamp(Cue,0,9);
    const float Duration = K == 3 || K == 6 ? .36f : K == 0 || K == 8 ? .085f : .19f;
    TArray<int16> Samples;
    Samples.SetNumUninitialized(FMath::RoundToInt(Rate*Duration));
    FRandomStream Noise(200 + K);
    float Phase = 0;
    for (int i=0; i<Samples.Num(); ++i)
    {
        float T = float(i) / Samples.Num();
        const float Freq = Tones[K]*(K >= 6 && K != 9 ? .8f+T : 1.55f-1.36f*FMath::Sqrt(T));
        Phase += 2.f*PI*Freq/Rate;
        float Sample = .7f*FMath::Sin(Phase) + .25f*FMath::Sin(Phase*2.01f);
        if (K == 3 || K == 1 || K == 5) Sample += .45f*(Noise.FRand()*2-1);
        Samples[i] = int16(Sample*12300*(1-T)*(1-T)*FMath::Min(1.f,T*90));
    }
    auto* Wave = NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate);
    Wave->NumChannels = 1;
    Wave->Duration = Duration;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*2);
    float Volume = .55f;
    if (!Local)
    {
        auto* Camera = UGameplayStatics::GetPlayerCameraManager(World,0);
        if (Camera) Volume *= FMath::Clamp(float(400./FMath::Max(400., FVector::Dist(Camera->GetCameraLocation(),Pos))),.03f,1.f);
    }
    if (auto* Player = UGameplayStatics::SpawnSound2D(World,Wave,Volume))
        Player->StopDelayed(Duration+.02f);
}

void ARunner::Effect_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, int32 FX)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    if (FX <= 2 && IsLocallyControlled()) Kick = 1;
    if (FX != 7) Relay::Sound(GetWorld(), FX, From, FX <= 2 && IsLocallyControlled());
    if (FX == 0 || FX == 1 || FX == 7)
    {
        const FColor Color = FX == 0 ? FColor(65,236,255) : FColor(255,215,91);
        DrawDebugLine(GetWorld(),From,To,Color,false,.055f,0,1.35f);
        DrawDebugPoint(GetWorld(),To,7,Color,false,.09f);
    }
    else if (FX >= 3)
    {
        int Radius = FX == 3 ? 230 : 84;
        FColor Color = FX == 3 ? FColor(255,127,45) : FColor(45,235,255);
        for (int i = 0; i < 13; ++i)
        {
            auto D = FMath::VRand();
            DrawDebugLine(GetWorld(),From+D*Radius*.22,From+D*Radius,Color,false,.13f,0,3.8f);
        }
    }
}

void ARunner::NotifyPilot_Implementation(int32 Kind, int32 Value)
{
    const auto Clock = GetWorld()->GetTimeSeconds();
    if (Kind == 0) { MarkAt = Clock; Relay::Sound(GetWorld(),8,GetActorLocation(),true); }
    if (Kind == 1) { HurtAt = Clock; Relay::Sound(GetWorld(),9,GetActorLocation(),true); }
    if (Kind == 2 || Kind == 3)
    {
        const TCHAR* Names[] = {TEXT("ЗДОРОВЬЕ"),TEXT("БРОНЯ"),TEXT("PRISM"),TEXT("NOVA")};
        Message = Kind == 2 ? FString(Names[FMath::Clamp(Value,0,3)]) : FString(TEXT("ВЫБРАН  /  ")) + Relay::Hero(Value);
        MessageUntil = Clock + 1.2;
        Relay::Sound(GetWorld(),7,GetActorLocation(),true);
    }
}
