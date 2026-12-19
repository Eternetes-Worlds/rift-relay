#include "Relay.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"

using namespace Relay;

ARelayMode::ARelayMode()
{
    GameStateClass = ARelayState::StaticClass();
    PlayerControllerClass = ARelayPC::StaticClass();
    DefaultPawnClass = ARunner::StaticClass();
    HUDClass = ARelayHUD::StaticClass();
}

void ARelayMode::InitGameState()
{
    Super::InitGameState();
    for (auto P : Starts())
        GetWorld()->SpawnActor<APlayerStart>(P, (-P).GetSafeNormal2D().Rotation());
}

AActor* ARelayMode::ChoosePlayerStart_Implementation(AController* Player)
{
    int Index = NextID % Starts().Num();
    for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
        if (Index-- == 0) return *It;
    return Super::ChoosePlayerStart_Implementation(Player);
}

namespace
{
    const TCHAR* const BotNames[] = {
        TEXT("Sable"), TEXT("Mica"), TEXT("Vela"), TEXT("Coda"), TEXT("Pico"), TEXT("Zola"), TEXT("Tephra"), TEXT("Brisk"),
        TEXT("Oriel"), TEXT("Aster"), TEXT("Thorn"), TEXT("Sigil"), TEXT("Briar"), TEXT("Gale"), TEXT("Rune"), TEXT("Quill")
    };
    static_assert(UE_ARRAY_COUNT(BotNames)==FortPlayers);

    void RetireBot(ARunner* Bot)
    {
        Bot->EndDuel();
        auto* AI=Bot->GetController();
        Bot->ID=INDEX_NONE;
        Bot->Destroy();
        if (IsValid(AI)) AI->Destroy();
    }
}

int Relay::BotCount(int Arena, int Requested, int Humans)
{
    // A dedicated Fort can start without even a local host.
    const int Free=FMath::Max(0,FortPlayers-Humans);
    const int Limit=Arena==LostFort ? int(UE_ARRAY_COUNT(BotNames)) : BotLimit(Arena);
    return FMath::Clamp(Requested,0,FMath::Min(Free,Limit));
}

Relay::FSeat Relay::FindSeat(const TArray<ARunner*>& Pilots, bool Elimination)
{
    bool Used[FortPlayers]={};
    int Count[2]={}, Humans[2]={};
    ARunner* Bots[2]={};
    for (auto* P : Pilots)
    {
        if (P->Replica || P->ID<0) continue;
        const int Team=P->Side;
        ++Count[Team];
        if (P->SpawnSlot>=0 && P->SpawnSlot<FortPlayers) Used[P->SpawnSlot]=true;
        if (!P->Bot)
        {
            ++Humans[Team];
            continue;
        }
        // In elimination, hand over a live fighter where possible. In deathmatch,
        // prefer replacing someone already waiting to respawn.
        auto* Current=Bots[Team];
        if (!Current || (Elimination ? (P->HP>0 && Current->HP<=0) : (P->HP<=0 && Current->HP>0)))
            Bots[Team]=P;
    }
    // Balance team sizes first. On a tie, spread human players across teams.
    const int Side=Count[0]==Count[1] ? int(Humans[0]>Humans[1]) : int(Count[0]>Count[1]);
    for (int i=Side;i<FortPlayers;i+=2)
        if (!Used[i]) return {i,nullptr};
    auto* Bot=Bots[Side] ? Bots[Side] : Bots[1-Side];
    return Bot ? FSeat{Bot->SpawnSlot,Bot} : FSeat{};
}

APlayerController* ARelayMode::Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options,
    const FUniqueNetIdRepl& UniqueId, FString& Error)
{
    // PreLogin may have completed before another connection took the last seat.
    if (GetWorld()->GetNumPlayerControllers()>=FortPlayers)
    {
        Error=TEXT("Rift Relay match is full.");
        return nullptr;
    }
    return Super::Login(NewPlayer,InRemoteRole,Portal,Options,UniqueId,Error);
}

void ARelayMode::HandleStartingNewPlayer_Implementation(APlayerController* Player)
{
    auto* S=GetGameState<ARelayState>();
    if (!S || bStartPlayersAsSpectators || MustSpectate(Player) || !PlayerCanRestart(Player)) return;
    const auto Pilots=S->Roster();
    const bool InRound=Survival(S->Rule) && S->Phase==Live && S->bContested;
    const auto Seat=FindSeat(Pilots,InRound);
    if (Seat.Slot==INDEX_NONE) return;
    auto* Bot=Seat.Replace;
    const FString Replaced=Bot ? Bot->Alias : TEXT("-");
    const bool TakeOver=InRound && Bot && Bot->HP>0;
    if (TakeOver)
    {
        // Keep the existing life, position, equipment and cooldowns. No free
        // respawn, and the team doesn't lose a fighter because someone joined.
        auto* AI=Bot->GetController();
        Player->Possess(Bot);
        if (Player->GetPawn()!=Bot) return;
        if (IsValid(AI)) AI->Destroy();
        Bot->Bot=false;
        Bot->Tracked.Reset();
        Bot->Route.Reset();
        Bot->Firing=Bot->HeavyHeld=Bot->Hopping=false;
        Bot->CancelShot();
        Bot->StopJumping();
        Bot->ConsumeMovementInputVector();
        Bot->Kills=Bot->Falls=Bot->Wins=0;
    }
    else
    {
        Super::HandleStartingNewPlayer_Implementation(Player);
    }
    auto* P=Cast<ARunner>(Player->GetPawn());
    if (!P) return;
    if (Bot && !TakeOver)
    {
        for (auto* Other : S->Roster(true))
            if (Other->Replica && Other->Original==Bot) Other->RemoveCopy();
        RetireBot(Bot);
    }
    P->SpawnSlot=Seat.Slot;
    P->Side=Seat.Slot%2;
    P->ID=NextID++;
    P->Alias=FString::Printf(TEXT("Pilot %02d"),Seat.Slot+1);
    if (!TakeOver) S->Respawn(P);
    if (InRound && !TakeOver)
    {
        P->HP=0;
        P->GetCharacterMovement()->DisableMovement();
        P->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    P->ForceNetUpdate();
    const auto Joined=S->Roster();
    int BlueCount=0, BotTotal=0;
    for (const auto* Member : Joined)
    {
        BlueCount+=Member->Side==0;
        BotTotal+=Member->Bot;
    }
    UE_LOG(LogTemp,Display,TEXT("RR joined: %s (%d pilots) slot=%d side=%d replaced=%s takeover=%d hp=%d teams=%d/%d bots=%d"),
        *P->Alias,Joined.Num(),P->SpawnSlot,P->Side,*Replaced,int(TakeOver),P->HP,BlueCount,Joined.Num()-BlueCount,BotTotal);
}

void ARelayMode::Logout(AController* Exiting)
{
    if (auto* P = Cast<ARunner>(Exiting->GetPawn()))
    {
        P->EndDuel();
        P->ID=-1;
    }
    Super::Logout(Exiting);
}

void ARelayMode::StartPlay()
{
    Super::StartPlay();
    auto* S = GetGameState<ARelayState>();
    S->bTest = FParse::Param(FCommandLine::Get(), TEXT("RRTest"));
    S->bAuto = FParse::Param(FCommandLine::Get(), TEXT("RRPlay"));
#if !UE_BUILD_SHIPPING
    // Exercise the same late listen used by the Steam host using two local processes.
    if (S->bAuto && GetNetMode()==NM_Standalone && FParse::Param(FCommandLine::Get(),TEXT("RRNetCheck")) &&
        FParse::Param(FCommandLine::Get(),TEXT("RRTestListen")))
    {
        FURL URL=GetWorld()->URL;
        FParse::Value(FCommandLine::Get(),TEXT("port="),URL.Port);
        if (!GetWorld()->Listen(URL)) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
    }
#endif
    if (S->bTest || S->bAuto || IsRunningDedicatedServer())
    {
        int32 R = 0, N = 5, L = 0, T = 5, Map = 0, Level = NormalBots;
        FParse::Value(FCommandLine::Get(), TEXT("RRArena="), Map);
        FParse::Value(FCommandLine::Get(), TEXT("RRMode="), R);
        FParse::Value(FCommandLine::Get(), TEXT("RRBots="), N);
        FParse::Value(FCommandLine::Get(), TEXT("RRTarget="), L);
        FParse::Value(FCommandLine::Get(), TEXT("RRMinutes="), T);
        FParse::Value(FCommandLine::Get(), TEXT("RRDifficulty="), Level);
        BeginMatch(R, N, L > 0 ? L : Survival(R) ? 3 : 15, T, 0, Map, Level);
#if !UE_BUILD_SHIPPING
        // Optional starting weapon for solo practice. Subsequent matches use the usual loadout.
        if (S->bAuto && !N && GetNetMode()==NM_Standalone && FParse::Param(FCommandLine::Get(),TEXT("RRNova")))
            for (auto* Player : S->Roster())
            {
                Player->Rounds[Orb]=Magazine[Orb].Size;
                Player->Equip(Orb);
            }
#endif
    }
}

void ARelayMode::BeginMatch(int RuleId, int Bots, int Target, int Minutes, int Hero, int Map, int Difficulty)
{
    auto* S = GetGameState<ARelayState>();
    S->Difficulty=FMath::Clamp(Difficulty,0,Levels-1);
    S->Arena = FMath::Clamp(Map,0,ArenaCount-1);
    S->Rebuild();
    S->Rule = FMath::Clamp(RuleId, 0, 3);
    S->Minutes = FMath::Clamp(Minutes, 1, 15);
    S->Target = FMath::Clamp(Target, 1, 50);
    S->Blue = S->Red = S->Round = 0;
    TArray<ARunner*> Humans;
    for (auto* P : S->Roster())
    {
        if (P->Bot)
        {
            RetireBot(P);
        }
        else Humans.Add(P);
    }
    NextID = 0;
    for (auto* P : Humans)
    {
        P->SpawnSlot=P->ID=NextID++;
        P->Side=P->SpawnSlot%2;
        P->Alias=FString::Printf(TEXT("Pilot %02d"),P->SpawnSlot+1);
        P->Kills = P->Falls = P->Wins = P->Charge = 0;
        if (P->IsLocallyControlled()) P->NextHero = Hero;
    }
    // Shuffle one complete roster. Small games can roll any hero and five bots include all five.
    TArray<int,TInlineAllocator<HeroCount>> Picks;
    for (int i=0;i<HeroCount;++i) Picks.Add(i);
    for (int i=HeroCount-1;i>0;--i) Picks.Swap(i,FMath::RandRange(0,i));
    const int NumBots=BotCount(S->Arena,Bots,Humans.Num());
    const auto& SpawnPoints=Starts(S->Arena);
    for (int i = 0; i < NumBots; ++i)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* P = GetWorld()->SpawnActor<ARunner>(SpawnPoints[NextID % SpawnPoints.Num()], FRotator::ZeroRotator, Params);
        P->SpawnSlot=P->ID=NextID++;
        P->Bot = true;
        P->Alias = BotNames[i];
        P->NextHero = Picks[i%HeroCount];
        P->Side = P->ID % 2;
        P->SpawnDefaultController();
    }
    S->NewRound();
}

ARelayState::ARelayState()
{
    PrimaryActorTick.bCanEverTick = true;
    SetNetUpdateFrequency(20);
}

void ARelayState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARelayState, Arena);
    DOREPLIFETIME(ARelayState, Rule);
    DOREPLIFETIME(ARelayState, Difficulty);
    DOREPLIFETIME(ARelayState, Phase);
    DOREPLIFETIME(ARelayState, Round);
    DOREPLIFETIME(ARelayState, Target);
    DOREPLIFETIME(ARelayState, Minutes);
    DOREPLIFETIME(ARelayState, Blue);
    DOREPLIFETIME(ARelayState, Red);
    DOREPLIFETIME(ARelayState, Until);
    DOREPLIFETIME(ARelayState, Banner);
    DOREPLIFETIME(ARelayState, Feed);
    DOREPLIFETIME(ARelayState, BackAt);
}

TArray<ARunner*> ARelayState::Roster(bool Copies) const
{
    TArray<ARunner*> Pilots;
    for (TActorIterator<ARunner> It(GetWorld()); It; ++It)
        if (It->ID >= 0 || (Copies && It->Replica)) Pilots.Add(*It);
    Pilots.Sort([](const ARunner& A, const ARunner& B){return A.ID < B.ID;});
    return Pilots;
}

void ARelayState::SetPhase(int Value, float Duration)
{
    Phase = Value;
    Until = Now() + Duration;
    UE_LOG(LogTemp, Display, TEXT("RR phase=%d rule=%d round=%d pilots=%d score=%d-%d %s"), Phase, Rule, Round, Roster().Num(), Blue, Red, *Banner);
    ForceNetUpdate();
}

void ARelayState::NewRound()
{
    for (auto* P : Roster(true)) if (P->Replica) P->RemoveCopy();
    Round++;
    Banner.Empty();
    Feed.Empty();
    BackAt.Init(0, Items(Arena).Num());
    bContested = false;
    SetPhase(Ready, 3);
    for (TActorIterator<ARelayOrb> It(GetWorld()); It; ++It) It->Destroy();
    for (auto* P : Roster())
    {
        P->Charge = 0;
        Respawn(P);
    }
}

void ARelayState::Respawn(ARunner* P)
{
    const auto& SpawnPoints=Starts(Arena);
    const bool TeamStarts=(Arena==LostFort || Arena==Caldera) && Teams(Rule);
    FVector Start=SpawnPoints[FMath::Max(0,P->SpawnSlot)%SpawnPoints.Num()];
    if (Phase == Live)
    {
        double Best = -1;
        auto Players = Roster();
        for (auto Location : SpawnPoints)
        {
            if (TeamStarts && (Location.X>0)!=bool(P->Side)) continue;
            double Space = 1.e9;
            for (auto* Other : Players)
                if (Other != P && Other->HP > 0)
                    Space = FMath::Min(Space, FVector::DistSquared2D(Location, Other->GetActorLocation()));
            if (Space > Best) { Best = Space; Start = Location; }
        }
    }
    P->ClearPower();
    if (!P->Bot && P->HasActorBegunPlay()) P->ResetControls();
    P->HP = SpawnHP;
    P->Armor=SpawnArmor;
    P->Tracked.Reset();
    P->ReactAt=0;
    P->ResetRounds();
    P->CancelShot();
    P->DiedAt=-1;
    P->FallDistance=0;
    P->Route.Reset();
    P->LootIndex=INDEX_NONE;
    P->JumpBufferedUntil=-1;
    P->StopJumping();
    P->Kit = Eagle;
    P->FocusAt = 0;
    P->Hero = P->NextHero;
    P->Firing = P->HeavyHeld = P->Hopping = false;
    P->AuraUntil=0;
    P->EndDuel();
    P->ReturnAt = P->SkillAt = P->UltEnd = P->FireAt = P->AnchorUntil = 0;
    P->ThinkAt = P->MoveAt = P->SparkUntil = 0;
    P->ProtectedUntil = Phase == Live ? Now() + 1.25f : 0;
    auto* Movement = P->GetCharacterMovement();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_Walking);
    P->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    auto Facing = (-Start).GetSafeNormal2D().Rotation();
    P->TeleportTo(Start, Facing, false, true);
    P->UnCrouch();
    if (auto* C = P->GetController()) { C->SetControlRotation(Facing); C->ClientSetRotation(Facing, true); }
    P->ForceNetUpdate();
}

void ARunner::RequestReturn_Implementation()
{
    auto* S=GetWorld()->GetGameState<ARelayState>();
    if (!S || S->Phase!=Live || Survival(S->Rule) || Bot || HP>0 || ReturnAt<=0 || S->Now()<ReturnAt) return;
    S->Respawn(this);
}

void ARelayState::Frag(ARunner* Lost, ARunner* By, FAttack Attack, bool Head)
{
    if (Lost->Replica) { Lost->Effect(Lost->GetActorLocation(),Lost->GetActorLocation(),Elimination); Lost->RemoveCopy(); return; }
    if (By && By->Replica) By=By->Original;
    Lost->ClearPower();
    Lost->ReloadEnd=0;
    Lost->Falls++;
    Lost->CancelShot();
    Lost->Hopping=false;
    Lost->StopJumping();
    Lost->DiedAt=Now();
    const FVector Origin=Lost->GetActorLocation();
    FHitResult Floor;
    const bool Ground=GetWorld()->LineTraceSingleByObjectType(Floor,Origin,Origin-FVector(0,0,3500),
        FCollisionObjectQueryParams(ECC_WorldStatic));
    Lost->FallDistance=Ground ? float(Origin.Z-Floor.ImpactPoint.Z) : 900.f;
    Lost->ForceNetUpdate();
    Lost->Firing = Lost->HeavyHeld = false;
    Lost->AuraUntil=0;
    Lost->ReturnAt = Survival(Rule) ? 0 : Now() + 2;
    Lost->EndDuel();
    Lost->UltEnd = Lost->AnchorUntil = 0;
    Lost->GetCharacterMovement()->DisableMovement();
    Lost->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Lost->Effect(Lost->GetActorLocation(), Lost->GetActorLocation(), Elimination);
    FRelayFrag Entry;
    Entry.Victim=Lost->Alias;
    Entry.VictimID=Lost->ID;
    Entry.VictimSide=Lost->Side;
    Entry.Tool=Attack.Tool;
    Entry.Head=Head;
    Entry.Ultimate=Attack.Ultimate;
    Entry.At=Now();
    if (By && By != Lost)
    {
        By->Kills++;
        if (Rule == TDM) (By->Side == 0 ? Blue : Red)++;
        Entry.Killer=By->Alias;
        Entry.KillerID=By->ID;
        Entry.KillerSide=By->Side;
    }
    if (Feed.Num()==3) Feed.Pop(EAllowShrinking::No);
    Feed.Insert(Entry,0);
    ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("RR frag: %s > %s tool=%d head=%d ult=%d"),
        *Entry.Killer,*Entry.Victim,Entry.Tool,int(Head),int(Entry.Ultimate));
}

void ARelayState::Finish(ARunner* Winner, int Side, bool Draw)
{
    const bool Team = Teams(Rule);
    bool End = !Survival(Rule);
    if (Draw || (!Team && !Winner))
    {
        Banner = TEXT("НИЧЬЯ");
    }
    else
    {
        Banner = Team ? (Side == 0 ? TEXT("БИРЮЗОВЫЕ") : TEXT("КОРАЛЛОВЫЕ")) : Winner->Alias;
        if (!End)
        {
            int32& Points = Team ? (Side == 0 ? Blue : Red) : Winner->Wins;
            End = ++Points >= Target;
        }
        Banner += End ? TEXT("   /   ПОБЕДА") : TEXT("   /   РАУНД ВЫИГРАН");
    }
    SetPhase(End ? Results : Break, 4.f);
}

void ARelayState::CheckResult()
{
    auto Players = Roster();
    bool Team = Teams(Rule), Last = Survival(Rule), Timeout = Now() >= Until;
    int Count[2] = {}, Alive[2] = {}, Sum[2] = {};
    int Best = -1, TopCount = 0;
    ARunner* Top = nullptr;
    for (auto* P : Players)
    {
        int Group = P->Side;
        Count[Group]++;
        if (P->HP > 0) { Alive[Group]++; Sum[Group] += P->HP + P->Armor; }
        const int Value = Last ? (P->HP > 0 ? P->HP + P->Armor : 0) : P->Kills;
        if (Value > Best) { Best = Value; TopCount = 1; Top = P; }
        else if (Value == Best) TopCount++;
    }
    bContested |= Team ? Count[0] && Count[1] : Players.Num() > 1;
    if (Last)
    {
        if (!bContested) { Until = Now() + Minutes * 60; return; }
        if (Team)
        {
            if (Alive[0] && Alive[1] && !Timeout) return;
            int Winner = Alive[0] == Alive[1] ? Sum[1] > Sum[0] : Alive[1] > Alive[0];
            Finish(nullptr, Winner, Alive[0] == Alive[1] && Sum[0] == Sum[1]);
        }
        else if (Alive[0] + Alive[1] <= 1 || Timeout)
            Finish(Top, 0, TopCount != 1 || Best <= 0);
    }
    else if (Team)
    {
        if (FMath::Max(Blue, Red) >= Target || Timeout) Finish(nullptr, Red > Blue, Blue == Red);
    }
    else if (Best >= Target || Timeout) Finish(Top, 0, TopCount != 1);
}

void ARelayState::Tick(float Dt)
{
    Super::Tick(Dt);
    UpdateVisuals(Dt);
    if (Phase!=Live && !Marks.IsEmpty()) ClearMarks();
    const float Clock = Now();
    FVector Camera=FVector::ZeroVector;
    FRotator Look;
    if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->GetPlayerViewPoint(Camera,Look);
    for (int i = 0; i < Tokens.Num(); ++i)
    {
        auto* Token = Tokens[i].Get();
        if (!Token) continue;
        const bool Show = BackAt.IsValidIndex(i) && Clock >= BackAt[i];
        if (Show != Token->IsVisible()) Token->SetVisibility(Show, true);
        if (!Show) continue;
        const auto& SpotInfo=Items(Built)[i];
        if (SpotInfo.Kind==Core)
        {
            Token->SetWorldLocationAndRotation(SpotInfo.Floor+FVector(0,0,83+9*FMath::Sin(3*Clock+i)),FRotator(0,85*Clock,0));
            continue;
        }
        // Local presentation only. Never turn a pickup edge-on to the player's camera.
        const bool Weapon=SpotInfo.Kind==Rapid || SpotInfo.Kind==Burst || SpotInfo.Kind==Nova;
        const double Wave=FMath::Sin(Clock*1.8+i);
        const double Yaw=(SpotInfo.Floor-Camera).Rotation().Yaw+90.+(Weapon ? 25. : 0.)+6.*Wave;
        Token->SetWorldLocationAndRotation(SpotInfo.Floor+FVector(0,0,(IsSuper(SpotInfo.Kind) ? 127. : 99.)+7*Wave),
            FRotator(Weapon ? 6.+2.*Wave : 0.,Yaw,0));
    }
#if !UE_BUILD_SHIPPING
    // Interactive regression: hold jump and look straight down. Keep the actual
    // mouse and viewport path intact, including focus and capture.
    static const bool MouseCheck=FParse::Param(FCommandLine::Get(),TEXT("RRMouseCheck"));
    if (MouseCheck && bAuto && GetNetMode()==NM_Standalone && Phase==Live)
    {
        auto* PC=Cast<ARelayPC>(GetWorld()->GetFirstPlayerController());
        auto* P=PC ? Cast<ARunner>(PC->GetPawn()) : nullptr;
        if (P && !TestStep)
        {
            P->Rounds[Orb]=Magazine[Orb].Size;
            P->Equip(Orb);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1.f));
            UE_LOG(LogTemp,Display,TEXT("RR MOUSE CHECK ready native=%d"),int(PC->Mouse.IsValid()));
            TestStep++;
        }
        if (PC) PC->SetControlRotation(FRotator(-89.99,0,0));
        const bool Passed=P && P->GetVelocity().Z>1050 && P->Rounds[Orb]<Magazine[Orb].Size;
        if (Passed || GetWorld()->TimeSeconds>75)
        {
            UE_LOG(LogTemp,Display,TEXT("RR MOUSE CHECK passed=%d vz=%.1f"),int(Passed),P ? P->GetVelocity().Z : 0.);
            bAuto=false;
            FPlatformMisc::RequestExitWithStatus(false,Passed ? 0 : 1);
        }
    }
    static const bool Benchmark=FParse::Param(FCommandLine::Get(),TEXT("RRBenchmark"));
    if (Benchmark && GetNetMode()==NM_Standalone && bAuto)
    {
        static TArray<float> FrameTimes;
        static TMap<int,double> Meters;
        for (auto* Bot: Roster())
            if (Bot->Bot && Bot->HP>0) Meters.FindOrAdd(Bot->ID)+=Bot->GetVelocity().Size2D()*Dt*.01;
        if (GetWorld()->TimeSeconds>4) FrameTimes.Add(Dt*1000.f);
        if (GetWorld()->TimeSeconds>24 && !FrameTimes.IsEmpty())
        {
            for (auto Pair:Meters)
                UE_LOG(LogTemp,Display,TEXT("RR TRAVEL bot=%d meters=%.1f"),Pair.Key,Pair.Value);
            FrameTimes.Sort();
            const int N=FrameTimes.Num();
            UE_LOG(LogTemp,Display,TEXT("RR BENCH frames=%d median=%.2f p95=%.2f p99=%.2f max=%.2f ms audio=%d"),N,
                FrameTimes[N/2],FrameTimes[N*95/100],FrameTimes[N*99/100],FrameTimes.Last(),int(GetWorld()->AllowAudioPlayback()));
            bAuto=false;
            FPlatformMisc::RequestExit(false);
        }
    }
    static const bool NetCheck = FParse::Param(FCommandLine::Get(),TEXT("RRNetCheck"));
    if (NetCheck)
    {
        const double Elapsed = GetWorld()->GetTimeSeconds();
        if (HasAuthority())
        {
            for (auto* Other : Roster())
            {
                if (Other->Bot || Other->IsLocallyControlled()) continue;
                if (!TestStep)
                {
                    // Start both pilots at their round spawns, not a random late-join route.
                    TestStep=1;
                    NewRound();
                    break;
                }
                // After the movement sample, put each player on a separate Pulse pickup.
                if (TestStep==1 && Phase==Live && Clock>Until-Minutes*60+2.55f)
                {
                    if (auto* Host=Cast<ARunner>(GetWorld()->GetFirstPlayerController()->GetPawn()))
                    {
                        if (Arena==0 || Arena==Caldera)
                        {
                            Other->HP=100;
                            Other->Armor=SpawnArmor;
                            for (const Spot& Point : Items(Arena))
                            {
                                if (!IsSuper(Point.Kind)) continue;
                                Other->SetActorLocation(Point.Floor+FVector(0,0,94));
                                Other->Pickup();
                            }
                            ForceNetUpdate();
                            Other->ForceNetUpdate();
                        }
                        for (auto* Pilot : {Host,Other})
                        {
                            const int Index=Items(Arena).IndexOfByPredicate([&](const Spot& Item)
                                { return Item.Kind==Rapid && (Item.Floor.X<0)==(Pilot==Host); });
                            if (Index==INDEX_NONE) continue;
                            Pilot->GetCharacterMovement()->StopMovementImmediately();
                            Pilot->SetActorLocation(Items(Arena)[Index].Floor+FVector(0,0,94));
                            Pilot->Pickup();
                        }
                        UE_LOG(LogTemp,Display,TEXT("RR NETWORK HOST pickup=%d kept=%d hint=%d"),
                            Host->Rounds[Pulse],int(Host->Kit==Eagle),int(Host->PickupLabel().Contains(TEXT("[4]"))));
                    }
                    TestStep++;
                }
                if (TestStep==2 && Other->bIsCrouched)
                {
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK HOST crouched=1 view=%.0f"),Other->ViewOffset());
                    TestStep++;
                }
                if (TestStep==3 && !Other->bIsCrouched)
                {
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK HOST stood=1"));
                    TestStep++;
                }
                // Exercise E -> Q -> R through real client RPCs and replicated state.
                if (TestStep==4 && Other->NextHero==Asher)
                {
                    Respawn(Other);
                    Other->ProtectedUntil=0;
                    Other->TeleportTo({-2100,0,94},FRotator::ZeroRotator,false,true);
                    auto* Host=CastChecked<ARunner>(GetWorld()->GetFirstPlayerController()->GetPawn());
                    Host->TeleportTo({-1650,0,94},FRotator::ZeroRotator,false,true);
                    Host->HP=100;
                    Host->Armor=Other->Armor=0;
                    Host->ProtectedUntil=0;
                    Other->Charge=100;
                    TestStep++;
                }
                if (TestStep==5 && Other->DuelOpponent)
                {
                    auto* Host=Other->DuelOpponent.Get();
                    Host->Hit(20,Other);
                    Other->Hit(20,Host);
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK ASHER duel hostHP=%d clientHP=%d"),Host->HP,Other->HP);
                    TestStep++;
                }
                if (TestStep==6 && Other->AsherMode(Clock)==AsherGuard)
                {
                    auto* Host=CastChecked<ARunner>(GetWorld()->GetFirstPlayerController()->GetPawn());
                    Other->Hit(50,Host);
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK ASHER guard hostHP=%d clientHP=%d"),Host->HP,Other->HP);
                    TestStep++;
                }
                if (TestStep==7 && Clock>=Other->UltEnd)
                {
                    Other->ClearPower();
                    Other->Charge=100;
                    Other->ForceNetUpdate();
                    TestStep++;
                }
                if (TestStep==8 && Other->NextHero==RollHero)
                {
                    Respawn(Other);
                    Other->TeleportTo({-2100,0,94},FRotator::ZeroRotator,false,true);
                    Other->Charge=100;
                    auto* Host=CastChecked<ARunner>(GetWorld()->GetFirstPlayerController()->GetPawn());
                    Host->TeleportTo({-1950,0,94},FRotator(0,180,0),false,true);
                    Host->GetController()->SetControlRotation(FRotator(0,180,0));
                    Host->HP=100;
                    TestStep++;
                }
                if (TestStep==9 && Other->NextHero==2)
                {
                    Respawn(Other);
                    auto* Host=CastChecked<ARunner>(GetWorld()->GetFirstPlayerController()->GetPawn());
                    Host->NextHero=Asher;
                    Respawn(Host);
                    Host->TeleportTo({-1650,0,94},FRotator(0,180,0),false,true);
                    Other->TeleportTo({-2100,0,94},FRotator::ZeroRotator,false,true);
                    Other->GetController()->SetControlRotation(FRotator::ZeroRotator);
                    Host->ProtectedUntil=Other->ProtectedUntil=0;
                    Host->Charge=22;
                    Other->Charge=100;
                    TestStep++;
                }
                if (TestStep==10 && Other->NextHero==0 && !Other->CopyUntil)
                {
                    Other->Hit(400,Other);
                    TestStep++;
                }
                if (TestStep==11 && Other->HP>0)
                {
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK manual return hp=%d ammo=%d"),Other->HP,Other->Rounds[Eagle]);
                    Other->TeleportTo({-2230,0,96},FRotator::ZeroRotator,false,true);
                    Other->Rounds[Orb]=3;
                    Other->Equip(Orb);
                    Other->ForceNetUpdate();
                    TestStep++;
                }
                if (TestStep==12 && Other->GetVelocity().Z>1050)
                {
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK rocket jump vz=%.0f ammo=%d"),Other->GetVelocity().Z,Other->Rounds[Orb]);
                    TestStep++;
                }
                if (!Other->GetCharacterMovement()->IsFalling()) continue;
                if (Elapsed>TestTime)
                {
                    TestTime=Elapsed+.20f;
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK HOST airborne=%.1f x=%.0f y=%.0f"),
                        Other->GetVelocity().Size2D(),Other->GetActorLocation().X,Other->GetActorLocation().Y);
                }
            }
            if (Elapsed>59) FPlatformMisc::RequestExit(false);
        }
        if (!HasAuthority())
        {
            auto* PC = GetWorld()->GetFirstPlayerController();
            auto* P = PC ? Cast<ARunner>(PC->GetPawn()) : nullptr;
            if (P && Phase == Live && !TestStep && Elapsed > 1)
            {
                TestTime=Elapsed;
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,IE_Pressed,1.f));
                TestStep++;
            }
            const double Playing=Elapsed-TestTime;
            if (P && TestStep==1 && Playing>.8)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK EAGLE selected=%d fired=%d recovered=%d"),
                    int(P->Kit==Eagle),int(P->FocusAt>0),int(P->EagleSpread(Now())==0));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Released,0.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1.f));
                TestStep++;
            }
            // Alternate coordinated turns in the clear central lane.
            if (P && TestStep>=2 && TestStep<=9 && Playing>.91+(TestStep-2)*.14)
            {
                const bool RightSide=TestStep%2==0;
                const FKey OldKey=TestStep==2 ? EKeys::W : RightSide ? EKeys::A : EKeys::D;
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(OldKey,IE_Released,0.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(RightSide?EKeys::D:EKeys::A,IE_Pressed,1.f));
                if (TestStep==2 || TestStep==6)
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK STRAFE step=%d speed=%.1f"),TestStep,P->GetVelocity().Size2D());
                TestStep++;
            }
            if (P && TestStep>=3 && TestStep<=10 && Playing<=2.05)
            {
                const double Turn=TestStep%2 ? 350. : -350.;
                PC->SetControlRotation(PC->GetControlRotation()+FRotator(0,Turn*Dt,0));
            }
            if (P && TestStep==10 && Playing>2.05)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK MOVE speed=%.1f server_dash=%d head=%d dealt=%d"),
                    P->GetVelocity().Size2D(),int(P->SkillAt>0),int(P->HeadMark),P->Dealt);
                for (auto Key : {EKeys::A,EKeys::D,EKeys::W,EKeys::SpaceBar})
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==11 && Playing>3.25)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK CLIENT pickup=%d kept=%d hint=%d"),
                    P->Rounds[Pulse],int(P->Kit==Eagle),int(P->PickupLabel().Contains(TEXT("[4]"))));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Four,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Four,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==12 && Playing>3.7)
            {
                if (Arena==0 || Arena==Caldera)
                {
                    int Waiting=0;
                    for (int i=0; i<Items(Arena).Num(); ++i)
                        if (IsSuper(Items(Arena)[i].Kind) && BackAt.IsValidIndex(i) && BackAt[i]>Clock+50) ++Waiting;
                    UE_LOG(LogTemp,Display,TEXT("RR NETWORK %s hp=%d armor=%d cooldowns=%d"),Arena==Caldera ? TEXT("RIFT") : TEXT("TEMPLE"),P->HP,P->Armor,Waiting);
                    if (P->HP!=200 || P->Armor!=150 || Waiting!=2)
                    {
                        UE_LOG(LogTemp,Error,TEXT("RR FAIL network super pickups"));
                        FPlatformMisc::RequestExitWithStatus(false,1);
                        return;
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK CLIENT crouched=%d"),int(P->bIsCrouched));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==13 && Playing>4.25)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK CLIENT switched=%d"),int(P->Kit==Pulse));
                P->ChooseHero(Asher);
                TestStep++;
            }
            if (P && TestStep==14 && P->Hero==Asher && P->Charge==100)
            {
                PC->SetControlRotation(FRotator::ZeroRotator);
                FVector End;
                if (P->Foe(P->AimTarget(End)))
                {
                    TestTime=Elapsed+.15;
                    TestStep++;
                }
            }
            if (P && TestStep==15 && Elapsed>=TestTime)
            {
                P->Ability(false);
                TestStep++;
            }
            if (P && TestStep==16 && P->DuelOpponent && P->HP==77 && P->DuelOpponent->HP==77)
            {
                P->Ability(true);
                TestStep++;
            }
            if (P && TestStep==17 && P->HP==42 && !P->DuelOpponent && P->AsherMode(Clock)==AsherGuard)
                TestStep++;
            if (P && TestStep==18 && P->Charge==100 && !P->PowerMode)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==19 && P->AsherMode(Clock)==AsherSurge && P->Pace(Clock)==1.45)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK ASHER hp=%d pace=%.2f"),P->HP,P->Pace(Clock));
                P->ChooseHero(RollHero);
                TestStep++;
            }
            if (P && TestStep==20 && P->Hero==RollHero && P->Charge==100)
            {
                PC->SetControlRotation(FRotator::ZeroRotator);
                P->First();
                P->Ability(false);
                P->Ability(true);
                TestTime=Elapsed+.25;
                TestStep++;
            }
            if (P && TestStep==21 && Elapsed>TestTime && P->Kit==Blade && P->AuraUntil>Clock && P->RollMode(Clock)==Jackpot)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==22 && P->Dealt==34 && !P->HeadMark)
            {
                TestTime=Elapsed+.42;
                TestStep++;
            }
            if (P && TestStep==23 && Elapsed>TestTime)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==24 && P->HeavySwing && P->Dealt==66 && !P->HeadMark && P->Kills>0 &&
                Feed.Num() && Feed[0].Tool==Blade && Feed[0].Ultimate && Feed[0].KillerID==P->ID)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK ROLL heavy=1 dealt=66 feed=Edge ultimate=1"));
                P->Second();
                TestTime=Elapsed+.9;
                TestStep++;
            }
            if (P && TestStep==25 && Elapsed>TestTime && P->Kit==Eagle)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==26 && P->Rounds[Eagle]==6)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::R,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::R,IE_Released,0.f));
                TestStep++;
            }
            if (P && TestStep==27 && P->ReloadEnd>Clock && P->Rounds[Eagle]==6) TestStep++;
            if (P && TestStep==28 && !P->ReloadEnd && P->Rounds[Eagle]==7)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK RELOAD step=28 eagle=7"));
                P->ChooseHero(2);
                TestStep++;
            }
            if (P && TestStep==29 && P->Hero==2 && P->Charge==100 && P->Armor==SpawnArmor)
            {
                PC->SetControlRotation(FRotator(-8,0,0));
                TestTime=Elapsed+.25;
                TestStep++;
            }
            if (P && TestStep==30 && Elapsed>TestTime)
            {
                P->Alternative();
                TestStep++;
            }
            if (P && TestStep==31 && P->Hero==Asher && P->CopyUntil>Clock+8 && P->Charge==100 && !P->PowerMode)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK COPY charge=%d duration=%.2f difficulty=%d"),P->Charge,P->CopyUntil-Clock,Difficulty);
                P->Ability(true);
                TestStep++;
            }
            if (P && TestStep==32 && !P->Charge && P->AsherMode(Clock)==AsherGuard) TestStep++;
            if (P && TestStep==33 && P->CopyUntil>Clock && !P->PowerMode && P->Hero==Asher) TestStep++;
            if (P && TestStep==34 && P->Hero==2 && !P->CopyUntil && !P->Charge)
            {
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK COPY step=34 restored=1"));
                P->ChooseHero(0);
                TestStep++;
            }
            auto Tap=[PC](FKey Key)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
            };
            if (P && TestStep==35 && P->HP<=0 && P->DiedAt>=0 && P->ReturnAt>Clock)
            {
                Tap(EKeys::SpaceBar);
                TestStep++;
            }
            if (P && TestStep==36 && P->HP<=0 && Clock>P->ReturnAt+.23f)
            {
                Tap(EKeys::LeftMouseButton);
                TestStep++;
            }
            if (P && TestStep==37 && P->HP>0 && P->Kit==Orb && P->Rounds[Orb]==3)
            {
                PC->SetControlRotation(FRotator(-89,0,0));
                TestTime=Elapsed+.32;
                TestStep++;
            }
            if (P && TestStep==38 && Elapsed>TestTime)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1.f));
                TestTime=Elapsed+.052;
                TestStep++;
            }
            if (P && TestStep==39 && Elapsed>TestTime)
            {
                Tap(EKeys::LeftMouseButton);
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Released,0.f));
                TestStep++;
            }
            const bool Passed=P && TestStep==40 && P->Rounds[Orb]==2 && P->GetActorLocation().Z>410;
            if (Passed || Elapsed>48)
            {
                if (!Passed) UE_LOG(LogTemp,Error,TEXT("RR FAIL network step=%d"),TestStep);
                if (P) UE_LOG(LogTemp,Display,TEXT("RR NETWORK return and combo step=%d passed=%d"),TestStep,int(Passed));
                UE_LOG(LogTemp,Display,TEXT("RR NETWORK CLIENT phase=%d rule=%d arena=%d pilots=%d items=%d pawn=%s"),Phase,Rule,Built,Roster().Num(),BackAt.Num(),P ? *P->Alias : TEXT("missing"));
                FPlatformMisc::RequestExitWithStatus(false,Passed ? 0 : 1);
            }
        }
    }
#endif
    if (!HasAuthority()) return;
    if (Phase == Ready && Clock >= Until) SetPhase(Live, Minutes * 60);
    if (Phase == Break && Clock >= Until) NewRound();
    if (Phase == Live)
    {
        if (!Survival(Rule))
            for (auto* P : Roster()) if (P->Bot && P->HP<=0 && Clock>=P->ReturnAt) Respawn(P);
        CheckResult();
    }
    if (bTest) TestTick();
}
