#include "Relay.h"
#include "ChampionBody.h"
#include "InputKeyEventArgs.h"
#include "Competitive.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/App.h"

using namespace Relay;

// Deterministic exercise of the running server rules. Never runs for a remote client.
void ARelayState::TestTick()
{
    if (GetNetMode() != NM_Standalone) { bTest = false; return; }
    const auto TurnView=[&](double Rate)
    {
        auto* Controller=GetWorld()->GetFirstPlayerController();
        Controller->SetControlRotation(Controller->GetControlRotation()+FRotator(0,Rate*GetWorld()->GetDeltaSeconds(),0));
    };
    if (Now() < TestTime)
    {
        if (TestStep==15 || TestStep==16) TurnView(TestStep==15 ? 44. : -44.);
        if (TestStep==68) TurnView(100.);
        if (TestStep>=72 && TestStep<=74) TurnView(TestStep==72 ? 350. : -350.);
        return;
    }
    auto* GM = GetWorld()->GetAuthGameMode<ARelayMode>();
    auto Players = Roster();
    bool Failed=false;
    auto Expect = [&Failed](bool Ok, const TCHAR* Case)
    {
        if (Ok) { UE_LOG(LogTemp, Display, TEXT("RR PASS %s"), Case); }
        else { Failed=true; UE_LOG(LogTemp, Error, TEXT("RR FAIL %s"), Case); FPlatformMisc::RequestExitWithStatus(false, 1); }
    };
    if (Players.Num() < 4) { Expect(false,TEXT("need 4 pilots")); return; }
    auto* A = Players[0];
    auto* B = Players[1];
    auto* C = Players[2];
    auto* D = Players[3];
    auto* PC=CastChecked<ARelayPC>(A->GetController());
    auto Key=[&](FKey Button,bool Down)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Button,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    const auto Mask=[](ARunner* Runner)
    {
        Runner->Animate(0);
        return Runner->Body->bRenderCustomDepth ? Runner->Body->CustomDepthStencilValue : 0;
    };
    if (TestStep==0 && FParse::Param(FCommandLine::Get(),TEXT("RRCombo")))
    {
        GM->BeginMatch(DM,3,50,5,0);
        SetPhase(Live,300);
        BackAt.Init(Now()+60,Items(Arena).Num());
        TestStep=86;
        TestTime=Now()+.35f;
        return;
    }
    switch (TestStep++)
    {
        case 0:
        {
            using namespace Relay::Competitive;
            TArray<Ticket> Queue;
            for (int i=0; i<6; ++i)
                Queue.Add(Ticket{ uint64(i+1), TDM, 1, 1, 48, 30, { 1200, 4 } });
            auto Match = FindMatch(Queue);
            Expect(Match.IsSet(),TEXT("3v3 queue"));
            if (Match.IsSet())
            {
                Expect(Match->Blue.Num() == 3 && Match->Red.Num() == 3,TEXT("3v3 split"));
                Expect(ApplyResult(*Match,Result::Blue) && Match->Blue[0].Skill.Points == 1216 &&
                    Match->Red[0].Skill.Points == 1184 && Match->Blue[0].Skill.Played == 5 &&
                    Match->Blue[0].Skill.Rank() == TEXT("Кварц 3"),TEXT("placement and rating"));
            }
            Queue[5].Mode = LTS;
            Expect(!FindMatch(Queue).IsSet(),TEXT("queues separated"));
            Queue[5].Mode = TDM;
            Queue[5].Account = 1;
            Expect(!FindMatch(Queue).IsSet(),TEXT("duplicate excluded"));
            Queue[5].Account = 6;
            Queue[5].PingMs = 110;
            Expect(!FindMatch(Queue).IsSet(),TEXT("ping filter"));
            Queue[5].PingMs = 30;
            Queue[5].Skill.Points = 1450;
            Expect(!FindMatch(Queue).IsSet(),TEXT("initial range"));
            for (auto& T : Queue) T.WaitSeconds = 90;
            Expect(FindMatch(Queue).IsSet(),TEXT("range expands"));
            Expect(A->GetController() && B->GetController(),TEXT("possession"));
            Expect(BackAt.Num() == Items(Arena).Num(),TEXT("pickups"));
            FRandomStream Sample(2026);
            bool PulseOK=true, PrismOK=true;
            FVector PreviousPulse{}, PreviousCenter{}, PreviousOuter{};
            for (int i=0; i<128; ++i)
            {
                const auto Single=ShotRays(Pulse,Sample);
                const auto Volley=ShotRays(Fan,Sample);
                if (Single.Num()!=1 || Volley.Num()!=PrismCount) { PulseOK=PrismOK=false; break; }
                const FVector V=Single[0];
                PulseOK &= V.IsNormalized() && V.X>0 && !V.Equals(PreviousPulse,1.e-7) &&
                    FMath::Square(V.Y/.02008)+FMath::Square(V.Z/.01257)<=1.;
                PrismOK &= !Volley[0].Equals(PreviousCenter,1.e-7) && !Volley[PrismCoreCount].Equals(PreviousOuter,1.e-7);
                for (int j=0; j<Volley.Num(); ++j)
                {
                    const double Angle=FMath::RadiansToDegrees(FMath::Acos(Volley[j].X));
                    PrismOK &= Volley[j].IsNormalized() && (j<PrismCoreCount ?
                        Angle>=.349 && Angle<=.941 : Angle>=3.899 && Angle<=5.201);
                }
                PreviousPulse=V;
                PreviousCenter=Volley[0];
                PreviousOuter=Volley[PrismCoreCount];
            }
            Expect(PulseOK,TEXT("Pulse varies within its narrow ellipse"));
            Expect(PrismOK,TEXT("Prism varies five inner and eight outer rays"));
            int BodyTotal=0, HeadTotal=0;
            for (int i=0; i<PrismCount; ++i)
            {
                BodyTotal+=PrismDamage(i,false);
                HeadTotal+=PrismDamage(i,true);
                if (i==PrismCoreCount-1)
                    Expect(BodyTotal==13 && HeadTotal==20,TEXT("Prism center retains 13/20"));
            }
            Expect(BodyTotal==117 && HeadTotal==180,TEXT("Prism full volley retains 117/180"));
            TestTime = Now() + 3.5f;
            break;
        }
        case 1:
        {
            Expect(A->HP==100 && A->Armor==50 && B->HP==100 && B->Armor==50,TEXT("pilots and bots spawn with 100 HP and 50 AP"));
            if (Arena==0)
            {
                for (int Sign : {-1,1})
                for (double Height : {94.,350.,580.})
                {
                    FHitResult Wall;
                    const FVector Start(Sign*4440.,0,Height), End(Sign*4820.,0,Height);
                    Expect(GetWorld()->SweepSingleByChannel(Wall,Start,End,FQuat::Identity,ECC_Pawn,
                        FCollisionShape::MakeCapsule(40,90),FCollisionQueryParams(SCENE_QUERY_STAT(TempleWall),false,A))
                        && FMath::Abs(Wall.Location.X)<=4661 && FMath::Abs(Wall.Location.X)>=4659,
                        TEXT("Temple relief cannot conceal grounded or airborne players"));
                }
            }
            Expect(Phase == Live && A->GetActorLocation().Z > 60 && A->GetActorLocation().Z < 115,TEXT("spawn and floor"));
            FHitResult Floor;
            Expect(GetWorld()->LineTraceSingleByChannel(Floor,FVector(1300,0,500),FVector(1300,0,-200),ECC_Visibility),TEXT("court collision"));
            const auto& Layout=Items(Arena);
            for (Item Kind : {Heart,Aegis})
            {
                int Count=0;
                for (int i=0; i<Layout.Num(); ++i)
                {
                    if (Layout[i].Kind!=Kind) continue;
                    ++Count;
                    const FVector Point=Layout[i].Floor;
                    int32& Stat=Kind==Heart ? A->HP : A->Armor;
                    Stat=100;
                    A->SetActorLocation(Point+FVector(0,0,94));
                    A->Pickup();
                    Expect(Stat==200 && BackAt[i]-Now()>55.f,TEXT("Temple super pickup and cooldown"));
                    Stat=37;
                    A->Pickup();
                    Expect(Stat==37,TEXT("Temple pickup stays absent"));
                    BackAt[i]=0;
                    A->Pickup();
                    Expect(Stat==137,TEXT("Temple pickup returns and adds 100"));
                    BackAt[i]=0;
                    Stat=200;
                    A->Pickup();
                    Expect(Stat==200 && BackAt[i]==0,TEXT("Temple full stat leaves bonus"));
                    for (int Sign : {-1,1})
                    {
                        const FVector Start=Point+FVector(0,Sign*2450.,94);
                        Expect(!GetWorld()->SweepTestByChannel(Start,Point+FVector(0,0,94),FQuat::Identity,
                            ECC_Visibility,FCollisionShape::MakeCapsule(35,88),FCollisionQueryParams(SCENE_QUERY_STAT(TempleLane),false,A)),TEXT("Temple outer lane"));
                    }
                }
                Expect(Count==1,TEXT("Temple unique bonus"));
            }
            A->Armor = 0;
            A->HP = 43;
            A->SetActorLocation(Items(Arena)[3].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->HP == 78 && BackAt[3] > Now(),TEXT("health and cooldown"));
            A->SetActorLocation(Items(Arena)[1].Floor+FVector(0,0,94));
            A->Pickup();
            A->Hit(30,B);
            Expect(A->Armor == 30 && A->HP == 68,TEXT("armor absorbs 2/3"));
            A->SetActorLocation(FVector(0,0,94));
            A->Pickup();
            Expect(A->Charge==25 && BackAt.Last()>Now(),TEXT("central charge"));
            Expect(A->Kit==Eagle,TEXT("default sidearm"));
            A->Fourth();
            Expect(A->Kit==Eagle && !A->Owns(Pulse),TEXT("slot 4 unavailable on spawn"));
            const int RapidIndex=Items(Arena).IndexOfByPredicate([](const Spot& Item){return Item.Kind==Rapid;});
            A->SetActorLocation(Items(Arena)[RapidIndex].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->Kit==Eagle && A->Rounds[Pulse]==30 && BackAt[RapidIndex]>Now() && A->PickupLabel().Contains(TEXT("[4]")),TEXT("Pulse pickup keeps Eagle and suggests 4"));
            A->Second();
            A->Fourth();
            Expect(A->Kit==Pulse && !A->PickupLabel().Contains(TEXT("[4]")),TEXT("slot 4 after pickup hides hint"));
            A->SetActorLocation(Items(Arena)[7].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->Kit==Pulse && A->Rounds[Fan]==6 && A->PickupLabel().Contains(TEXT("[3]")),TEXT("Prism pickup keeps Pulse and suggests 3"));
            A->First();
            A->SetActorLocation(Items(Arena)[0].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->Kit==Blade && A->Rounds[Orb]==4 && A->PickupLabel().Contains(TEXT("[5]")),TEXT("Nova pickup keeps knife and suggests 5"));
            A->Fifth();
            Expect(A->Kit==Orb,TEXT("manual Nova selection"));
            A->Pop(Items(Arena)[0].Floor+FVector(0,0,10));
            Expect(A->GetCharacterMovement()->PendingLaunchVelocity.Z < 380,TEXT("no free blast jump"));
            A->Charge = 100;
            A->Ability(true);
            Expect(A->Charge == 0 && A->UltEnd > Now(),TEXT("ultimate"));
            B->Hit(500,A);
            Expect(B->ReturnAt > Now() && A->Kills == 1,TEXT("DM frag and respawn timer"));
            TestTime = Now()+2.1f;
            break;
        }
        case 2:
            Expect(B->HP > 0,TEXT("DM return"));
            Target = 1;
            CheckResult();
            Expect(Phase == Results,TEXT("DM limit"));
            GM->BeginMatch(TDM,3,1,1,1);
            SetPhase(Live,60);
            break;
        case 3:
        {
            A->Ability(false);
            Expect(A->Hero == 1 && A->AnchorUntil > Now(),TEXT("Echo mark"));
            A->SkillAt = 0;
            const FVector Home = A->Anchor;
            A->SetActorLocation(Home + FVector(100,0,0));
            A->Ability(false);
            Expect(A->AnchorUntil == 0 && FVector::Dist(A->GetActorLocation(),Home)<5,TEXT("Echo return"));
            FVector Point;
            const FVector Old=C->GetActorLocation();
            C->SetActorLocation(A->GetActorLocation()+FVector(250,0,0));
            PC->SetControlRotation(FRotator::ZeroRotator);
            Expect(A->AimTarget(Point)==C && !A->Foe(C),TEXT("aim ally"));
            Expect(A->TeamOutline && Mask(A)==0 && Mask(B)==2 && Mask(C)==1,TEXT("TDM body stencils exclude first person"));
            PC->ThirdPerson=true;
            Expect(Mask(A)==1,TEXT("third person sees own team"));
            PC->ThirdPerson=false;
            C->SetActorLocation(Old);
            C->Hit(50,A);
            Expect(C->HP == 100,TEXT("friendly fire disabled"));
            B->Hit(500,A);
            CheckResult();
            Expect(Blue == 1 && Phase == Results,TEXT("TDM team limit"));
            PC->Row=1;
            for (int i=1; i<=ArenaCount; ++i)
            {
                PC->Change(1);
                Expect(PC->Arena==i%ArenaCount && Arena==0 && Built==0,TEXT("browse after results without replacing live court"));
            }
            GM->BeginMatch(LMS,3,2,1,0);
            SetPhase(Live,60);
            break;
        }
        case 4:
            Expect(!Mask(B) && !Mask(C),TEXT("LMS clears TDM stencils"));
            B->Hit(500,A); C->Hit(500,A); D->Hit(500,A);
            CheckResult();
            Expect(Phase == Break && A->Wins == 1 && !B->ReturnAt,TEXT("LMS elimination"));
            NewRound();
            Expect(Phase == Ready && Round == 2 && B->HP == 100 && A->Wins == 1,TEXT("LMS round reset"));
            GM->BeginMatch(LTS,3,1,1,0);
            SetPhase(Live,60);
            break;
        case 5:
            Expect(Mask(B)==2 && Mask(C)==1,TEXT("LTS team stencils"));
            B->Hit(500,A);
            Expect(!Mask(B),TEXT("eliminated body loses outline"));
            CheckResult();
            Expect(Phase == Live,TEXT("LTS teammate remains"));
            D->Hit(500,C);
            CheckResult();
            Expect(Phase == Results && Blue == 1,TEXT("LTS last team"));
            GM->BeginMatch(DM,3,15,1,2,1);
            SetPhase(Live,60);
            break;
        case 6:
        {
            A->Charge=100;
            A->Ability(true);
            auto All=Roster(true);
            auto* Copy=All[0];
            Expect(All.Num()==5 && Roster().Num()==4 && Copy->Replica && Copy->GetController() && !Copy->Foe(A),TEXT("Twin AI and scoreboard"));
            if (Copy->Replica)
            {
                D->Hit(500,Copy);
                Expect(A->Kills==1,TEXT("Twin credit"));
                Copy->Hit(500,B);
                Expect(B->Kills==0 && Roster(true).Num()==4,TEXT("double has no score"));
            }
            A->ClearPower();
            A->Charge=100;
            A->GetController()->SetControlRotation(FRotator(60,0,0));
            A->Alternative();
            Expect(A->Charge==100,TEXT("missed copy refund"));
            B->SetActorLocation(A->GetActorLocation()+FVector(155,0,0));
            FVector Point;
            PC->SetControlRotation(FRotator::ZeroRotator);
            Expect(A->AimTarget(Point)==B && A->Foe(B),TEXT("aim enemy"));
            Expect(!Mask(B) && !B->Alias.IsEmpty(),TEXT("DM has a target name without team outline"));
            Expect(HealthTint(67)==0x4aff79 && HealthTint(66)==0xffdc27 && HealthTint(25)==0xffdc27 &&
                HealthTint(24)==0xff3f36,TEXT("health tint boundaries"));
            PC->SetControlRotation(FRotator(0,180,0));
            Expect(!A->AimTarget(Point),TEXT("aim off target"));
            A->GetController()->SetControlRotation(FRotator(-23,0,0));
            A->Select(Blade);
            B->Hero=1; // Exercise both borrowed Echo powers regardless of bot draw.
            B->Charge=31;
            A->Alternative();
            Expect(A->Hero==B->Hero && A->Charge==100 && B->Charge==31 && !A->UltEnd &&
                FMath::IsNearlyEqual(A->CopyUntil-Now(),10.f,.01f),TEXT("Twin copies with a separate full charge for 10 s"));
            A->Ability(true);
            const float End=A->UltEnd;
            A->Alternative();
            Expect(End>Now() && End<A->CopyUntil && !A->Charge && A->UltEnd==End && A->Armor==50,
                TEXT("Twin Q spends the only borrowed charge"));
            A->UpdatePowers(End);
            Expect(A->Hero==B->Hero && !A->PowerMode && !A->UltEnd,TEXT("copied Q expires before form"));
            B->Hit(12,A);
            Expect(A->Charge==0,TEXT("Twin cannot recharge while copied"));
            A->UpdatePowers(A->CopyUntil);
            Expect(A->Hero==2 && !A->Charge && !A->CopyUntil && A->Kit==Blade,TEXT("Twin timeout restores loadout"));
            A->Charge=100;
            A->Alternative();
            A->Alternative();
            Expect(A->Hero==1 && A->Armor==100 && A->Charge==0 && !A->UltEnd,TEXT("Twin can choose Echo E instead"));
            A->ClearPower();
            A->Charge=100;
            A->Alternative();
            A->UpdatePowers(A->CopyUntil);
            Expect(A->Hero==2 && !A->Charge,TEXT("unused borrowed charge discarded"));
            B->Hero=RollHero;
            A->Charge=100;
            A->Alternative();
            A->Alternative();
            A->Hit(250,B);
            Expect(A->HP==50 && !A->PowerMode && A->Hero==RollHero && A->CopyUntil>Now(),
                TEXT("borrowed Insurance ends only its own effect"));
            A->ClearPower();
            B->Hero=1;
            A->HP=100;
            A->Armor=50;
            B->HP=100;
            B->Armor=0;
            A->MarkAt=-10;
            Expect(A->Hero==2 && A->Kit==Blade,TEXT("Twin restore"));
            B->SetActorRotation(FRotator(0,180,0));
            A->Shoot();
            Expect(B->HP==66 && A->Dealt==34 && !A->HeadMark,TEXT("Edge and hit feedback"));
            // Exercise both stances on real pilots before the next map reset.
            SetPhase(Ready,3);
            PC->Row=4;
            PC->Difficulty=NormalBots;
            PC->Change(1);
            Expect(PC->Difficulty==2,TEXT("expert bots selectable"));
            PC->Change(1);
            Expect(PC->Difficulty==0 && BotProfiles[0].Reaction>BotProfiles[1].Reaction &&
                BotProfiles[1].Reaction>BotProfiles[2].Reaction,TEXT("difficulty wraps to slower beginner bots"));
            PC->Change(1);
            PC->Row=2;
            const auto Frame=HeroFrame(1422,800,false);
            const auto Mid=Frame.GetCenter();
            Expect(!PC->DragHero(100,300,1422,800,true,true) && PC->DragHero(Mid.X,Mid.Y,1422,800,true,true),
                TEXT("drag only starts on preview"));
            PC->DragHero(Mid.X+Frame.GetSize().X*.5,Mid.Y,1422,800,false,true);
            Expect(FMath::IsNearlyEqual(PC->HeroYaw,-120.f,.01f),TEXT("drag turns model"));
            PC->DragHero(100,300,1422,800,false,false);
            Expect(!PC->Spinning && PC->Row==2,TEXT("release outside preview keeps menu selection"));
            PC->Hero=0;
            PC->Change(-1);
            Expect(PC->Hero==RollHero,TEXT("Roll in menu"));
            PC->Change(-1);
            A->ChooseHero(PC->Hero);
            Expect(A->Hero==Asher && A->NextHero==Asher,TEXT("Asher selected from menu"));
            PC->Change(1);
            Expect(PC->Hero==RollHero,TEXT("Roll follows Asher"));
            PC->Change(1);
            Expect(PC->Hero==0,TEXT("Roll menu wraps to Kite"));
            SetPhase(Live,60);
            A->HP=B->HP=100;
            A->Armor=B->Armor=0;
            A->SkillAt=0;
            PC->SetControlRotation(FRotator(60,0,0));
            A->Ability(false);
            Expect(!A->DuelOpponent && !A->SkillAt,TEXT("missed duel has no cooldown"));
            PC->SetControlRotation(FRotator::ZeroRotator);
            Rule=TDM;
            const int TeamB=B->Side;
            B->Side=A->Side;
            A->Ability(false);
            Expect(!A->DuelOpponent && !A->SkillAt,TEXT("no duel with teammate"));
            B->Side=TeamB;
            Rule=DM;
            B->ProtectedUntil=Now()+1;
            A->Ability(false);
            Expect(!A->DuelOpponent && !A->SkillAt,TEXT("spawn protection rejects duel"));
            B->ProtectedUntil=0;
            B->Hero=Asher;
            B->Charge=100;
            B->Alternative();
            A->Ability(false);
            Expect(!A->DuelOpponent && !A->SkillAt,TEXT("no duel with active ultimate"));
            B->ClearPower();
            A->Ability(false);
            Expect(A->DuelOpponent==B && B->DuelOpponent==A && A->SkillAt>Now()+7.9f,TEXT("Asher locks a mutual duel on aim"));
            B->Hit(20,A);
            A->Hit(20,B);
            Expect(A->HP==77 && B->HP==77,TEXT("duel increases both directions by 15 percent"));
            A->Charge=99;
            A->Alternative();
            Expect(A->DuelOpponent==B,TEXT("failed ultimate does not break duel"));
            A->Hit(20,C);
            B->Hit(20,C);
            A->Hit(20,A);
            Expect(A->HP==37 && B->HP==57,TEXT("outsiders and self damage ignore duel"));
            A->Charge=100;
            A->Ability(true);
            Expect(!A->DuelOpponent && !B->DuelOpponent,TEXT("Q cancels both sides of duel"));
            Expect(A->Pace(Now())==.55 && A->Charge==0 && A->UltEnd>Now()+5.9f,TEXT("Asher Q pace and duration"));
            A->SkillAt=0;
            A->Ability(false);
            Expect(!A->DuelOpponent && !A->SkillAt,TEXT("cannot duel during Guard"));
            A->HP=100;
            A->Hit(50,B);
            Expect(A->HP==65 && B->HP==57,TEXT("Guard absorbs 30 percent without returning damage"));
            A->Armor=40;
            A->Hit(20,B,true);
            Expect(A->HP==60 && A->Armor==31,TEXT("Guard and armor both reduce head damage"));
            A->Hit(30,A);
            Expect(A->HP==53 && A->Armor==17,TEXT("Guard reduces self damage before armor"));
            A->Armor=0;
            A->ClearPower();
            A->Ability(false);
            B->Charge=100;
            B->Ability(true);
            Expect(!A->DuelOpponent && !B->DuelOpponent,TEXT("opponent ultimate clears duel"));
            B->ClearPower();
            A->Ability(false);
            Expect(!A->DuelOpponent,TEXT("early cancel preserves Shift cooldown"));
            A->SkillAt=0;
            A->Ability(false);
            A->Charge=100;
            A->Alternative();
            Expect(!A->DuelOpponent && !B->DuelOpponent && A->Pace(Now())==1.45 &&
                A->Charge==0 && A->Pace(Now()+6.1f)==1.,TEXT("R ends duel and boosts pace for six seconds"));
            A->Hit(20,B);
            B->Hit(10,A);
            A->Hit(10,A);
            Expect(A->HP==14 && B->HP==47,TEXT("Surge amplifies incoming and self damage only"));
            A->ClearPower();
            A->SkillAt=0;
            A->Ability(false);
            Expect(B->DuelOpponent==A,TEXT("duel can restart after cooldown"));
            A->Hit(30,B);
            Expect(!A->HP && !A->DuelOpponent && !B->DuelOpponent,TEXT("death releases surviving duelist"));
            Respawn(A);
            A->ProtectedUntil=0;
            A->Charge=100;
            A->Ability(true);
            A->Hit(250,B);
            Expect(!A->HP && B->HP==47 && !A->Charge && !A->PowerMode,TEXT("lethal Guard hit grants no charge or reflection"));
            break;
        }
        case 7:
        case 8:
        case 9:
        case 10:
        {
            const int NextMap=(Arena+1)%ArenaCount;
            if (NextMap==LostFort)
            {
                for (int RuleId : {TDM,LTS})
                {
                    GM->BeginMatch(RuleId,FortPlayers-1,15,2,0,LostFort);
                    int BlueCount=0, RedCount=0;
                    bool Safe=true;
                    for (auto* Player : Roster())
                    {
                        const FVector P=Player->GetActorLocation();
                        ++(Player->Side ? RedCount : BlueCount);
                        Safe&=(P.X>0)==bool(Player->Side) && !GetWorld()->OverlapAnyTestByObjectType(
                            P,FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(35,88));
                    }
                    Expect(Safe && BlueCount==8 && RedCount==8,TEXT("Fort team starts 8v8"));
                }
                const auto& Layout=Items(Arena);
                TSet<int> Seen;
                TArray<int> Pending={0};
                while (Pending.Num())
                {
                    const int At=Pending.Pop(EAllowShrinking::No);
                    if (Seen.Contains(At)) continue;
                    Seen.Add(At);
                    Pending.Append(Links[At]);
                }
                int Hearts=0, Shields=0;
                bool Clear=true;
                for (int i=0;i<Layout.Num();++i)
                {
                    const auto& ItemSpot=Layout[i];
                    Hearts+=ItemSpot.Kind==Heart;
                    Shields+=ItemSpot.Kind==Aegis;
                    const bool Open=!GetWorld()->OverlapAnyTestByObjectType(ItemSpot.Floor+FVector(0,0,94),
                        FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(35,88));
                    if (!Seen.Contains(i) || !Open)
                        UE_LOG(LogTemp,Warning,TEXT("RR FORT unreachable %d %s open=%d"),i,*ItemSpot.Floor.ToString(),int(Open));
                    FHitResult Ground;
                    Clear&=Seen.Contains(i) && Open && GetWorld()->LineTraceSingleByObjectType(Ground,
                        ItemSpot.Floor+FVector(0,0,20),ItemSpot.Floor-FVector(0,0,15),
                        FCollisionObjectQueryParams(ECC_WorldStatic));
                }
                UE_LOG(LogTemp,Display,TEXT("RR FORT nodes=%d/%d items=%d"),Seen.Num(),Waypoints.Num(),Layout.Num());
                Expect(Clear && Hearts==1 && Shields==1 && Layout.Num()==BackAt.Num(),TEXT("Fort pickup routes on both floors"));
                for (const auto& Stair : FortStairs())
                {
                    const FVector Headroom(0,0,113);
                    Expect(!GetWorld()->SweepTestByObjectType(Stair.Bottom+Headroom,Stair.Top+Headroom,
                        FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(35,88)),
                        TEXT("Fort stairs have walking clearance"));
                }
                for (const auto& Point : Layout)
                {
                    if (!IsSuper(Point.Kind)) continue;
                    const FVector RelicCenter=Point.Floor+FVector(0,0,100);
                    const double Inward=Point.Floor.Y>0 ? -1. : 1.;
                    for (FVector Path : {FVector(1420,0,0),FVector(-1420,0,0),FVector(0,Inward*1170,0)})
                        Expect(!GetWorld()->SweepTestByObjectType(RelicCenter,RelicCenter+Path,FQuat::Identity,
                            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(42,92)),
                            TEXT("Fort relic chamber clear doorway"));
                    Expect(GetWorld()->LineTraceTestByObjectType(RelicCenter,RelicCenter+FVector(0,0,480),
                        FCollisionObjectQueryParams(ECC_WorldStatic)),TEXT("Fort relic chamber has ceiling"));
                }
                Expect(FortStairs().Num()==8 && Seen.Num()==Waypoints.Num(),TEXT("Fort connected navigation graph"));
                Expect(BotCount(LostFort,99,0)==16 && BotCount(LostFort,16,1)==15 &&
                    BotCount(LostFort,16,2)==14 && BotCount(LostFort,16,16)==0 &&
                    BotCount(0,16,1)==9,TEXT("bot caps include dedicated, listen and full servers"));

                // Use the real login, possession, logout and round reset paths.
                auto AddGuest=[&]() -> ARunner*
                {
                    APlayerController* Guest=UGameplayStatics::CreatePlayer(this,1,true);
                    auto* Pilot=Guest ? Cast<ARunner>(Guest->GetPawn()) : nullptr;
                    Expect(Pilot && !Pilot->Bot && Pilot!=A,TEXT("second human has a pawn"));
                    return Pilot;
                };
                auto Leave=[](ARunner* Guest)
                {
                    UGameplayStatics::RemovePlayer(CastChecked<APlayerController>(Guest->GetController()),true);
                };
                auto Balanced=[&]()
                {
                    int BluePilots=0, BotTotal=0;
                    TSet<int> Seats;
                    for (auto* Member : Roster())
                    {
                        if (Member->Side!=Member->SpawnSlot%2) return false;
                        BluePilots+=Member->Side==0;
                        BotTotal+=Member->Bot;
                        Seats.Add(Member->SpawnSlot);
                    }
                    return Seats.Num()==16 && BluePilots==8 && BotTotal==14 && Roster().Num()==16;
                };

                GM->BeginMatch(TDM,15,50,5,0,LostFort);
                SetPhase(Live,300);
                const auto OriginalSeat=FindSeat(Roster(),false);
                if (!OriginalSeat.Replace) { Expect(false,TEXT("full game has replaceable AI")); return; }
                OriginalSeat.Replace->DuelOpponent=A;
                A->DuelOpponent=OriginalSeat.Replace;
                OriginalSeat.Replace->Kills=5;
                Blue=6; Red=5;
                auto* Guest=AddGuest();
                if (!Guest) return;
                Expect(Balanced() && Guest->Side!=A->Side && Guest->SpawnSlot==OriginalSeat.Slot &&
                    !IsValid(OriginalSeat.Replace) && !A->DuelOpponent && !Guest->Kills &&
                    Guest->HP==SpawnHP && Blue==6 && Red==5,TEXT("TDM bot replaced without extra slot or score transfer"));
                Leave(Guest);

                GM->BeginMatch(LTS,15,3,2,0,LostFort);
                SetPhase(Live,120);
                CheckResult();
                auto* Survivor=FindSeat(Roster(),true).Replace;
                if (!Survivor) { Expect(false,TEXT("LTS has a live pilot")); return; }
                Survivor->HP=37; Survivor->Armor=13; Survivor->Rounds[Eagle]=2;
                Survivor->Kills=3; Survivor->Firing=true;
                const auto Previous=Survivor->GetActorLocation();
                Guest=AddGuest();
                if (!Guest) return;
                Expect(Balanced() && Guest==Survivor,TEXT("LTS transfers the living pawn and keeps both teams at eight"));
                Expect(Guest->HP==37 && Guest->Armor==13 && Guest->Rounds[Eagle]==2,
                    TEXT("LTS keeps the life and ammo of a replaced survivor"));
                Expect(!Guest->Kills && !Guest->Firing,TEXT("no inherited kills or automatic fire"));
                const auto Delta=Guest->GetActorLocation()-Previous;
                UE_LOG(LogTemp,Display,TEXT("RR seat position delta %s"),*Delta.ToString());
                // Character::Restart may settle a newly spawned capsule onto the floor.
                Expect(Delta.Size2D()<.1 && FMath::Abs(Delta.Z)<6.,TEXT("handoff stays at the same spot"));
                Leave(Guest);

                // Recreate the old collision: the disconnected guest leaves slot
                // 15 free, but the next connection now has combat ID 16.
                GM->BeginMatch(LTS,14,3,2,0,LostFort);
                SetPhase(Live,120);
                CheckResult();
                Guest=AddGuest();
                if (!Guest) return;
                Expect(Guest->SpawnSlot==15 && Guest->HP==0 && Balanced(),TEXT("free slot never removes a bot or grants a midround life"));
                Leave(Guest);
                Guest=AddGuest();
                if (!Guest) return;
                Expect(Guest->ID==16 && Guest->SpawnSlot==15 && !Guest->HP && Balanced(),TEXT("rejoin reuses start but not combat ID"));
                NewRound();
                TSet<FVector> Locations;
                for (auto* Member : Roster()) Locations.Add(Member->GetActorLocation());
                Expect(Locations.Num()==16 && Guest->HP==SpawnHP && Guest->GetActorLocation().X>0,
                    TEXT("reconnected LTS team has 16 distinct spawns"));
                Leave(Guest);
                GM->BeginMatch(LTS,15,3,2,0,LostFort);
                SetPhase(Live,120);
                CheckResult();
                for (auto* Member : Roster()) if (Member->Side==1) Member->HP=0;
                Guest=AddGuest();
                if (!Guest) return;
                Expect(Balanced() && Guest->HP==0,TEXT("replacing an eliminated bot never revives it"));
                Leave(Guest);
                if (Failed) return;
            }
            GM->BeginMatch(DM,3,15,1,0,NextMap==LostFort ? 0 : NextMap);
            Expect(Built==(NextMap==LostFort ? 0 : NextMap) && IsValid(Geometry),TEXT("arena rebuild"));
            Expect(Items(Arena).ContainsByPredicate([](const Spot& P){return IsSuper(P.Kind);})==(Arena==0 || Arena==Caldera)
                && BackAt.Num()==Items(Arena).Num() && (GetNetMode()==NM_DedicatedServer || Tokens.Num()==Items(Arena).Num()),
                TEXT("bonus layout follows arena changes"));
            if (Arena==Caldera)
            {
                TSet<int> Seen;
                TArray<int> Pending={0};
                while (!Pending.IsEmpty())
                {
                    const int At=Pending.Pop(EAllowShrinking::No);
                    if (Seen.Contains(At)) continue;
                    Seen.Add(At);
                    Pending.Append(Links[At]);
                }
                const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
                const auto Body=FCollisionShape::MakeCapsule(40,88);
                bool Clear=true;
                int Hearts=0, Shields=0;
                for (int I=0;I<Waypoints.Num();++I)
                {
                    const FVector Pt=Waypoints[I];
                    const bool Open=!GetWorld()->OverlapAnyTestByObjectType(Pt+FVector(0,0,96),FQuat::Identity,Walls,Body);
                    if (!Seen.Contains(I) || !Open)
                        UE_LOG(LogTemp,Warning,TEXT("RR RIFT node %d %s open=%d"),I,*Pt.ToString(),int(Open));
                    Clear&=Open;
                    if (Items(Arena).IsValidIndex(I))
                    {
                        const auto& Drop=Items(Arena)[I];
                        Hearts+=Drop.Kind==Heart && Drop.Delay==SuperDelay && Pt.Z==0;
                        Shields+=Drop.Kind==Aegis && Drop.Delay==SuperDelay && Pt.Z==1200;
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("RR RIFT routes=%d/%d items=%d"),Seen.Num(),Waypoints.Num(),Items(Arena).Num());
                Expect(Hearts==1 && Shields==1 && Clear && Seen.Num()==Waypoints.Num(),TEXT("Rift tiers and relics connected"));
                for (const auto& Run : RiftStairs())
                {
                    const FVector Offset(0,0,119);
                    Expect(!GetWorld()->SweepTestByObjectType(Run.Bottom+Offset,Run.Top+Offset,
                        FQuat::Identity,Walls,Body),TEXT("Rift stair headroom"));
                }
                for (auto P : Starts(Arena))
                {
                    const bool Safe=!GetWorld()->SweepTestByObjectType(P,P-P.GetSafeNormal2D()*950.,FQuat::Identity,Walls,Body) &&
                        GetWorld()->LineTraceTestByObjectType(P,P-FVector(0,0,120),Walls);
                    if (!Safe) UE_LOG(LogTemp,Warning,TEXT("RR RIFT blocked start %s"),*P.ToString());
                    Expect(Safe,TEXT("Rift safe spawn and exit"));
                }
                auto Blocked=[&](FVector P,FVector Direction)
                {
                    return GetWorld()->LineTraceTestByObjectType(P-Direction,P+Direction,Walls);
                };
                for (int I : {-1,1})
                {
                    // Crouching behind a baffle protects the player. A standing
                    // shot through the same spot clears its top.
                    auto CheckCover=[&](FVector P,FVector Direction)
                    {
                        Expect(Blocked(P+FVector(0,0,94),Direction) &&
                            !Blocked(P+FVector(0,0,155),Direction),TEXT("Crater partial cover"));
                    };
                    CheckCover({1190.*I,231.*I,0},{145,0,0});
                    for (int V : {-1,1})
                    {
                        CheckCover({3210.*I,1825.*V,0},{145,0,0});
                        CheckCover({2080.*I,3600.*V,0},{145,0,0});
                        CheckCover({4870.*I,1810.*V,0},{0,145,0});
                        for (double H : {600.,1200.})
                            Expect(Blocked({I*940.,V*2160.,H+150},{0,155,0}) &&
                                !Blocked({0,V*2160.,H+150},{0,155,0}),TEXT("Crater observation window"));
                    }
                }
                for (int I : {-1,1})
                {
                    const FVector Gap(0,I*1370.,0);
                    Expect(!GetWorld()->LineTraceTestByObjectType(Gap+FVector(0,0,90),Gap-FVector(0,0,510),Walls) &&
                        !ClearRoute({-2400,Gap.Y,0},{2400,Gap.Y,0}),TEXT("Rift open lava trench"));
                }
            }
            for (auto& Point : Items(Arena))
            {
                FHitResult Floor;
                Expect(GetWorld()->LineTraceSingleByChannel(Floor,Point.Floor+FVector(0,0,30),Point.Floor-FVector(0,0,20),ECC_WorldStatic),
                    TEXT("pickup floor"));
            }
            break;
        }
        case 11:
            SetPhase(Live,60);
            Key(EKeys::W,true);
            TestTime=Now()+.35f;
            break;
        case 12:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL run=%.1f"),A->GetVelocity().Size2D());
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,3.),TEXT("run speed"));
            Key(EKeys::One,true);
            TestTime=Now()+.25f;
            break;
        case 13:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL blade=%.1f"),A->GetVelocity().Size2D());
            Expect(A->Kit==Blade && FMath::IsNearlyEqual(A->GetVelocity().Size2D(),BladeSpeed,3.),TEXT("blade speed"));
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.18f;
            break;
        case 14:
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),BladeSpeed,4.) && A->GetCharacterMovement()->IsFalling(),TEXT("no straight jump boost"));
            Key(EKeys::D,true);
            TestTime=Now()+.40f;
            break;
        case 15:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL diagonal=%.1f"),A->GetVelocity().Size2D());
            Expect(A->GetVelocity().Size2D()>1380,TEXT("W+D and right turn"));
            Key(EKeys::W,false);
            Key(EKeys::D,false);
            Key(EKeys::A,true);
            TestTime=Now()+.65f;
            break;
        case 16:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL chain=%.1f z=%.1f"),A->GetVelocity().Size2D(),A->GetActorLocation().Z);
            Expect(A->GetVelocity().Size2D()>1530 && A->GetActorLocation().Z>155,TEXT("A and left turn carry through landing"));
            Key(EKeys::F1,true);
            TestTime=Now()+.1f;
            break;
        case 17:
            Expect(PC->Menu() && PC->bShowMouseCursor && !A->Hopping && !PC->IsInputKeyDown(EKeys::A),TEXT("menu flush and cursor"));
            Key(EKeys::F1,false);
            Key(EKeys::F1,true);
            TestTime=Now()+.1f;
            break;
        case 18:
            Key(EKeys::H,true);
            TestTime=Now()+.9f;
            break;
        case 19:
            Expect(PC->ThirdPerson && !PC->Menu() && !PC->bShowMouseCursor,TEXT("resume and camera"));
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL stopped=%.1f"),A->GetVelocity().Size2D());
            Expect(A->GetVelocity().Size2D()<1,TEXT("no held input after close"));
            PC->ThirdPerson=false;
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.1f;
            break;
        case 20:
        {
            Expect(A->Kit==Eagle && A->FocusAt==0 && A->Armor==50,TEXT("respawn sidearm ready"));
            A->Cycle();
            Expect(A->Kit==Blade && !A->Owns(Pulse),TEXT("respawn clears Pulse and scroll skips missing slots"));
            A->Reverse();
            Expect(A->Kit==Eagle,TEXT("reverse wraps to sidearm"));
            A->Rounds[Pulse]=Magazine[Pulse].Size;
            A->Cycle();
            Expect(A->Kit==Pulse,TEXT("scroll selects owned Pulse"));
            A->Rounds[Fan]=Magazine[Fan].Size;
            A->Rounds[Orb]=Magazine[Orb].Size;
            A->Third();
            Expect(A->Kit==Fan,TEXT("slot 3 Prism"));
            A->Fifth();
            Expect(A->Kit==Orb,TEXT("slot 5 Nova"));
            A->Second();
            Expect(A->Kit==Eagle,TEXT("slot 2 Eagle"));

            // Real traces down an unobstructed lane, including armor and feedback.
            auto FireAtTarget=[&](int Weapon, double Dist, double Height, int ArmorPoints=0)
            {
                A->Select(Weapon);
                B->SetActorLocation(A->GetActorLocation()+FVector(Dist,0,0));
                B->HP=100;
                B->Armor=ArmorPoints;
                A->MarkAt=-10;
                A->FocusAt=0;
                PC->SetControlRotation(FVector(Dist,0,Height-66).Rotation());
                A->Shoot();
            };
            FireAtTarget(Eagle,4200,61,100);
            Expect(B->HP==88 && B->Armor==76 && A->HeadMark,TEXT("distant Eagle head 36, armor absorbs 24"));
            Expect(A->EagleSpread(Now()+.18f)>4 && A->EagleSpread(Now()+.46f)==0,TEXT("spread and recovery"));
            const float FirstCone=A->EagleSpread(Now());
            PC->SetControlRotation(FRotator(60,0,0));
            A->FocusAt-=.17f;
            A->Shoot();
            Expect(A->EagleSpread(Now())>FirstCone && A->EagleSpread(Now()+.81f)==0,TEXT("rapid fire widens cone then resets"));
            FireAtTarget(Eagle,4200,0);
            Expect(B->HP==91 && !A->HeadMark,TEXT("distant Eagle body 9"));
            FireAtTarget(Eagle,600,0);
            Expect(B->HP==73 && !A->HeadMark,TEXT("close Eagle body 27"));
            FireAtTarget(Eagle,2000,61);
            Expect(B->HP==32 && A->HeadMark,TEXT("mid Eagle head 68"));
            FireAtTarget(Pulse,600,61);
            Expect(B->HP==72 && A->HeadMark,TEXT("Pulse head 28"));
            FireAtTarget(Pulse,600,0);
            Expect(B->HP==86 && !A->HeadMark,TEXT("Pulse body 14"));
            A->ShotRandom.Initialize(17); // Reproducible mixed hit for this damage check.
            FireAtTarget(Fan,1500,61);
            // At 15 m the lower ray also clips the body. Only the inner cluster gets the bonus.
            Expect(B->HP==67 && A->Dealt==33 && A->HeadMark,TEXT("Prism mixed volley 20 head + 13 body"));
            FireAtTarget(Fan,1500,0);
            Expect(B->HP==87 && !A->HeadMark,TEXT("Prism central body cluster 13"));
            B->SetActorRotation(FRotator(0,180,0));
            FireAtTarget(Blade,150,61,100);
            Expect(!A->HeadMark && A->Dealt==34,TEXT("Edge cannot deal head damage"));
            FireAtTarget(Eagle,600,61,50);
            Expect(B->HP==50 && B->Armor==0 && A->HeadMark && !A->Kills,TEXT("close Eagle head survivable on spawn"));
            FireAtTarget(Eagle,600,61,0);
            Expect(B->HP==0 && A->HeadMark && A->Kills==1,TEXT("close unarmored one shot"));
            A->Fifth();
            C->SetActorLocation(A->GetActorLocation()+FVector(800,0,0));
            C->Armor=100;
            PC->SetControlRotation(FRotator::ZeroRotator);
            A->Shoot();
            TestTime=Now()+.42f;
            break;
        }
        case 21:
            Expect(C->HP>0 && C->HP<100 && A->HeadMark && A->Dealt>120,TEXT("direct Nova head bonus"));
            C->HP=C->Armor=100;
            A->Pop(C->GetActorLocation()+FVector(-60,0,60));
            Expect(!A->HeadMark && A->Dealt<=122,TEXT("Nova splash cannot headshot"));
            A->Rounds[Orb]=1;
            PC->SetControlRotation(FRotator(80,0,0));
            A->Shoot();
            Expect(A->Rounds[Orb]==0 && A->Kit==Orb && A->Owns(Orb) && A->ReloadEnd>Now(),TEXT("empty Nova starts reload and stays equipped"));
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            Key(EKeys::W,true);
            TestTime=Now()+.34f;
            break;
        case 22:
            Key(EKeys::W,false);
            Key(EKeys::D,true);
            TestTime=Now()+.23f;
            break;
        case 23:
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,1.) && A->GetVelocity().Y>900,TEXT("ground lateral at base speed"));
            // Overlap the two keys, as happens during a quick change of side.
            Key(EKeys::A,true);
            TestTime=Now()+.31f;
            break;
        case 24:
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,1.) && A->GetVelocity().Y< -900,TEXT("ground A/D reversal at base speed"));
            Key(EKeys::A,false);
            Key(EKeys::D,false);
            Key(EKeys::W,true);
            TestTime=Now()+.23f;
            break;
        case 25:
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.1f;
            break;
        case 26:
            Key(EKeys::W,false);
            Key(EKeys::D,true);
            TestTime=Now()+.13f;
            break;
        case 27:
        case 28:
        case 29:
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        {
            const bool RightSide=TestStep%2==0;
            Key(RightSide?EKeys::D:EKeys::A,false);
            Key(RightSide?EKeys::A:EKeys::D,true);
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,1.),TEXT("A/D alone never adds speed"));
            TestTime=Now()+.13f;
            break;
        }
        case 35:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL alternating=%.1f z=%.1f"),A->GetVelocity().Size2D(),A->GetActorLocation().Z);
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,1.) && A->GetActorLocation().Z>160,TEXT("neutral carry through landing"));
            Key(EKeys::D,false);
            Key(EKeys::SpaceBar,false);
            for (int FPS : {30,60,120,165})
            {
                FVector Normal(RunSpeed,0,0),V=Normal,Wrong=Normal,Flick=Normal;
                FVector Running=Normal,StationaryView=Normal;
                FStrafe Rhythm, GroundRhythm;
                Rhythm.Advance(-1.,.10,false);
                Rhythm.Advance(0.,.10,false);
                Expect(Rhythm.Advance(1.,1./FPS,false)==0.,TEXT("fresh turn after coasting pays no switch penalty"));
                double Yaw=0, GroundYaw=0, Travel=0, Peak=0;
                for (int n=0; n<FPS*5; ++n)
                {
                    // Use equal left/right durations even at 30 FPS (7.5 frames per quarter).
                    const double Sign=(n/FMath::RoundToInt(FPS*.25))%2==0 ? 1. : -1.;
                    Yaw+=Sign*57./FPS;
                    const auto Wish=FRotator(0,Yaw+Sign*90,0).Vector();
                    GroundYaw+=Sign*100./FPS;
                    const auto Side=FRotator(0,GroundYaw+Sign*90,0).Vector();
                    const double Brake=Rhythm.Advance(Sign,1./FPS,false);
                    const double GroundBrake=GroundRhythm.Advance(Sign,1./FPS,true);
                    Running=MoveFlat(Running,Side,GroundYaw,Sign*100.,1./FPS,RunSpeed,true,GroundBrake);
                    StationaryView=MoveFlat(StationaryView,FVector::RightVector*Sign,0,0,1./FPS,RunSpeed,true,GroundBrake);
                    Normal=MoveFlat(Normal,FVector::RightVector*Sign,0,0,1./FPS,RunSpeed,false,Brake);
                    Wrong=MoveFlat(Wrong,Wish,Yaw,-Sign*57.,1./FPS,RunSpeed,false,Brake);
                    Flick=MoveFlat(Flick,Wish,Yaw,Sign*480.,1./FPS,RunSpeed,false,Brake);
                    V=MoveFlat(V,Wish,Yaw,Sign*57.,1./FPS,RunSpeed,false,Brake);
                    Peak=FMath::Max(Peak,V.Size2D());
                    if (n<FPS) Travel+=V.X/FPS;
                }
                UE_LOG(LogTemp,Display,TEXT("RR CONTROL fps=%d ground=%.1f keys=%.1f wrong=%.1f flick=%.1f"),
                    FPS,Running.Size2D(),Normal.Size2D(),Wrong.Size2D(),Flick.Size2D());
                Expect(Running.Size2D()>RunSpeed*1.25 && Running.Size2D()<=RunSpeed*1.321 &&
                    StationaryView.Size2D()<=RunSpeed+.01,TEXT("ground sweep without jumping, no keyboard boost"));
                for (int i=0;i<FPS/2;++i)
                    Running=MoveFlat(Running,FVector::ForwardVector,0,0,1./FPS,RunSpeed,true);
                Expect(FMath::IsNearlyEqual(Running.X,RunSpeed,.1),TEXT("ground settles to base pace"));
                const FVector Right=FVector::RightVector;
                Expect(MoveFlat(Right*RunSpeed,Right,0,-100,1./FPS,RunSpeed,true).Equals(Right*RunSpeed,.01) &&
                    MoveFlat(Right*RunSpeed,Right,0,480,1./FPS,RunSpeed,true).Equals(Right*RunSpeed,.01),
                    TEXT("ground rejects opposite yaw and flicks"));
                for (const FVector Axis : {FVector::ForwardVector,-FVector::ForwardVector,Right,-Right})
                {
                    FVector Back=Axis*BladeSpeed;
                    for (int i=0;i<FPS/2;++i)
                    {
                        Back=MoveFlat(Back,-Axis,0,0,1./FPS,BladeSpeed,false);
                        if (i==FPS/5) Expect((Back|Axis)>0 && (Back|Axis)<BladeSpeed*.55,TEXT("brake first"));
                    }
                    Expect((Back|Axis)<-400 && FVector::CrossProduct(Back,Axis).Size()<.01,
                        TEXT("reverse without lateral drift"));
                    Expect(MoveFlat(Back,FVector::ZeroVector,0,0,.2,BladeSpeed,false).Equals(Back),
                        TEXT("release keeps partial air correction"));
                }
                Expect(FMath::IsNearlyEqual(Peak,StrafeLimit,.1),TEXT("coordinated cap across frame rates"));
                Expect(V.Size2D()>.97*Peak,TEXT("slow sweeps retain speed through the switch"));
                Expect(FMath::IsNearlyEqual(Normal.Size2D(),RunSpeed,.1) && FMath::IsNearlyEqual(Wrong.Size2D(),RunSpeed,.1)
                    && FMath::IsNearlyEqual(Flick.Size2D(),RunSpeed,.1),TEXT("no bonus for fixed view, wrong turn or flick"));
                Expect(Travel>RunSpeed*1.12,TEXT("coordinated hop covers more forward distance"));
                for (double Sign : {-1.,1.})
                {
                    const FVector Diagonal=(FVector::ForwardVector+Sign*Right).GetSafeNormal2D();
                    FVector ForwardHop(RunSpeed,0,0),DiagonalHop=Diagonal*RunSpeed;
                    for (int i=0;i<FPS;++i)
                    {
                        ForwardHop=MoveFlat(ForwardHop,Diagonal,0,0,1./FPS,RunSpeed,false);
                        DiagonalHop=MoveFlat(DiagonalHop,Diagonal,0,0,1./FPS,RunSpeed,false);
                    }
                    Expect(ForwardHop.X>RunSpeed*.9 && ForwardHop.Y*Sign>RunSpeed*.3 &&
                        ForwardHop.Y*Sign<RunSpeed*.45 && ForwardHop.Equals(DiagonalHop,.1) &&
                        FMath::IsNearlyEqual(ForwardHop.Size2D(),RunSpeed,.1),TEXT("W plus side keeps forward speed without lateral drift"));
                    FVector Nudge(RunSpeed,0,0);
                    for (int i=0;i<FPS/10;++i)
                        Nudge=MoveFlat(Nudge,Sign*Right,0,0,1./FPS,RunSpeed,false);
                    Expect(Nudge.Y*Sign>RunSpeed*.325 && FMath::IsNearlyEqual(Nudge.Size(),RunSpeed,.1),
                        TEXT("100 ms lateral tap redirects without extra speed"));
                    for (bool Ground : {false,true})
                    {
                        FStrafe Switch;
                        Switch.Advance(-Sign,.15,Ground);
                        Switch.Advance(0,.02,Ground);
                        const double Entry=BladeSpeed*(Ground ? 1.14 : 1.28);
                        FVector Motion(Entry,0,0);
                        double Angle=Ground ? 0. : -35.*Sign;
                        // Sample at the same instants even if a frame crosses a boundary.
                        auto SweepFor=[&](double Duration)
                        {
                            while (Duration>SMALL_NUMBER)
                            {
                                const double Dt=FMath::Min(1./FPS,Duration);
                                Angle+=Sign*350.*Dt;
                                Motion=MoveFlat(Motion,FRotator(0,Angle+Sign*90,0).Vector(),Angle,Sign*350.,
                                    Dt,BladeSpeed,Ground,Switch.Advance(Sign,Dt,Ground));
                                Duration-=Dt;
                            }
                        };
                        SweepFor(Ground ? .077 : .055);
                        const double Low=Motion.Size2D();
                        SweepFor(Ground ? .076 : .134);
                        const double Loss=1.-Low/Entry, Recovery=Motion.Size2D()/Low-1.;
                        Expect(FMath::Abs(Loss-(Ground ? .095 : .05))<.012 &&
                            FMath::Abs(Recovery-(Ground ? .098 : .072))<.015 && Motion.Y*Sign>0,
                            TEXT("fast strafe changes direction, dips and recovers"));
                        if (Sign>0) UE_LOG(LogTemp,Display,TEXT("RR CONTROL fps=%d ground=%d loss=%.3f recovery=%.3f"),
                            FPS,int(Ground),Loss,Recovery);
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("RR CONTROL fps=%d strafe_dist=%.1f run_dist=%.1f"),FPS,Travel,RunSpeed);
            }
            TestTime=Now()+.22f;
            break;
        }
        case 36:
        {
            if (A->GetVelocity().Z> -650 && Now()<TestTime+.68f) { TestStep=36; break; }
            Expect(A->GetCharacterMovement()->IsFalling(),TEXT("tap before landing"));
            A->Hop();
            A->Release();
            TestTime=Now()+.25f;
            break;
        }
        case 37:
        {
            Expect(A->GetVelocity().Z>200 && !A->Hopping && A->JumpBufferedUntil<0,TEXT("buffer consumes one early tap"));
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.18f;
            break;
        }
        case 38:
        {
            A->Armor=0;
            A->Rounds[Orb]=3;
            A->Fifth();
            PC->SetControlRotation(FRotator(-89,0,0));
            Key(EKeys::LeftMouseButton,true);
            Key(EKeys::LeftMouseButton,false);
            TestTime=Now()+.17f;
            break;
        }
        case 39:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL ground_nova z=%.1f hp=%d ammo=%d"),A->GetActorLocation().Z,A->HP,A->Rounds[Orb]);
            Expect(A->Rounds[Orb]==2 && A->GetActorLocation().Z>93 && A->GetActorLocation().Z<140 && A->HP<=80,TEXT("standing Nova hops slightly"));
            Expect(Marks.Num()>0,TEXT("blast leaves a mark"));
            TestTime=Now()+.50f;
            break;
        }
        case 40:
            A->HP=100;
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.055f;
            break;
        case 41:
            Key(EKeys::SpaceBar,false);
            Key(EKeys::LeftMouseButton,true);
            Key(EKeys::LeftMouseButton,false);
            TestTime=Now()+.4f;
            break;
        case 42:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL jump_nova z=%.1f hp=%d ammo=%d"),A->GetActorLocation().Z,A->HP,A->Rounds[Orb]);
            Expect(A->Rounds[Orb]==1 && A->GetActorLocation().Z>415 && A->HP>80 && A->HP<100,TEXT("early rocket tap gives lift and reduced damage"));
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            A->SetActorLocation({1150,950,94});
            A->First();
            PC->SetControlRotation(FRotator::ZeroRotator);
            Key(EKeys::W,true);
            TestTime=Now()+.13f;
            break;
        }
        case 43:
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+1.12f;
            break;
        case 44:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL shelf %s"),*A->GetActorLocation().ToString());
            Expect(A->GetActorLocation().Z>525 && A->GetActorLocation().X>1935,TEXT("catch inner shelf and jump onto tower"));
            Key(EKeys::W,false);
            Key(EKeys::SpaceBar,false);
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            A->SetActorLocation({2160,2220,94});
            A->First();
            PC->SetControlRotation(FRotator(0,-90,0));
            TestTime=Now()+.1f;
            break;
        }
        case 45:
            Key(EKeys::W,true);
            TestTime=Now()+.14f;
            break;
        case 46:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL sill run %s %.1f"),*A->GetActorLocation().ToString(),A->GetVelocity().Size2D());
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.65f;
            break;
        case 47:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL sill %s"),*A->GetActorLocation().ToString());
            Expect(A->GetActorLocation().Z>348,TEXT("running takeoff across a low plinth reaches high lip"));
            Key(EKeys::W,false);
            Key(EKeys::SpaceBar,false);
            A->Rounds[Pulse]=1;
            A->Fourth();
            PC->SetControlRotation(FRotator(-89,0,0));
            A->Shoot();
            Expect(A->Kit==Pulse && A->Owns(Pulse) && A->ReloadEnd>Now() && !Marks.IsEmpty(),TEXT("Pulse final shot reloads and marks floor"));
            ClearMarks();
            Expect(Marks.IsEmpty(),TEXT("no stale marks"));
            TestTime=Now()+.1f;
            break;
        }
        case 48:
        case 51:
        {
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            for (auto* Bot : Roster())
                if (Bot->Bot) Bot->ThinkAt=Bot->MoveAt=1.e6f;
            PC->SetControlRotation(FRotator::ZeroRotator);
            Key(EKeys::W,true);
            TestTime=Now()+.32f;
            break;
        }
        case 49:
        case 52:
            Expect(FMath::IsNearlyEqual(A->GetVelocity().Size2D(),RunSpeed,1.),TEXT("same hop entry speed"));
            HopStartX=A->GetActorLocation().X;
            TurnIndex=-1;
            Key(EKeys::SpaceBar,true);
            TestTime=Now();
            break;
        case 50:
        case 53:
        {
            const bool Turning=TestStep==54;
            const double Elapsed=Now()-TestTime;
            if (Elapsed<1.3 && (Elapsed<.1 || A->GetCharacterMovement()->IsFalling()))
            {
                if (A->GetCharacterMovement()->IsFalling())
                {
                    if (TurnIndex<0) Key(EKeys::SpaceBar,false);
                    const int Step=FMath::FloorToInt(Elapsed*4.);
                    if (Turning)
                    {
                        if (Step!=TurnIndex)
                        {
                            Key(TurnIndex<0 ? EKeys::W : Step%2 ? EKeys::D : EKeys::A,false);
                            Key(Step%2 ? EKeys::A : EKeys::D,true);
                        }
                        PC->SetControlRotation(PC->GetControlRotation()+
                            FRotator(0,(Step%2 ? -57. : 57.)*GetWorld()->GetDeltaSeconds(),0));
                    }
                    TurnIndex=Step;
                }
                --TestStep;
                break;
            }
            Expect(TurnIndex>=0 && Elapsed<1.3,TEXT("hop landed in clear lane"));
            const double Distance=A->GetActorLocation().X-HopStartX;
            for (const auto& K : {EKeys::W,EKeys::A,EKeys::D,EKeys::SpaceBar}) Key(K,false);
            if (!Turning)
            {
                StraightDistance=Distance;
                TestTime=Now()+.1f;
                break;
            }
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL actual hop straight=%.1f turning=%.1f"),StraightDistance,Distance);
            Expect(StraightDistance>850 && Distance>StraightDistance*1.12,TEXT("longer coordinated jump in world"));
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            A->SetActorLocation({1480,0,94});
            PC->SetControlRotation(FRotator::ZeroRotator);
            TestTime=Now()+.15f;
            break;
        }
        case 54:
            Key(EKeys::D,true);
            TestTime=Now()+.26f;
            break;
        case 55:
            Expect(A->GetVelocity().Y>900,TEXT("jump starts moving right"));
            HopStartX=A->GetActorLocation().X;
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.09f;
            break;
        case 56:
            Key(EKeys::SpaceBar,false);
            Key(EKeys::D,false);
            Key(EKeys::A,true);
            TestTime=Now()+.47f;
            break;
        case 57:
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL reverse v=%s drift=%.2f"),*A->GetVelocity().ToString(),
                A->GetActorLocation().X-HopStartX);
            Expect(A->GetCharacterMovement()->IsFalling() && A->GetVelocity().Y< -400 &&
                FMath::Abs(A->GetActorLocation().X-HopStartX)<2,TEXT("D jump reverses with A in flight"));
            Key(EKeys::A,false);
            TestTime=Now()+.68f;
            break;
        case 58:
            Key(EKeys::LeftControl,true);
            Key(EKeys::W,true);
            TestTime=Now()+.29f;
            break;
        case 59:
        {
            const FVector At=A->GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL duck z=%.1f eye=%.1f speed=%.1f"),At.Z,
                A->Eyes->GetComponentLocation().Z,A->GetVelocity().Size2D());
            Expect(A->bIsCrouched && A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()==60 &&
                FMath::IsNearlyEqual(A->Eyes->GetComponentLocation().Z,At.Z+36.,.1) &&
                FMath::IsNearlyEqual(A->GetVelocity().Size2D(),460.,1.),TEXT("Ctrl lowers collision and camera and limits speed"));
            const FVector Head=At+FVector(0,0,31);
            Expect(A->HeadOnLine(Head-FVector(100,0,0),Head+FVector(100,0,0)) &&
                !A->HeadOnLine(Head-FVector(100,0,-60),Head+FVector(100,0,60)),TEXT("crouched helmet follows pose"));
            Key(EKeys::W,false);
            A->GetCharacterMovement()->StopMovementImmediately();
            A->SetActorLocation({1025,2020,62});
            Key(EKeys::LeftControl,false);
            TestTime=Now()+.17f;
            break;
        }
        case 60:
            Expect(A->bIsCrouched && A->GetActorLocation().Z<70,TEXT("ramp blocks standing"));
            A->SetActorLocation({1480,0,62});
            TestTime=Now()+.15f;
            break;
        case 61:
            Expect(!A->bIsCrouched && A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()==90 &&
                A->Eyes->GetComponentLocation().Z>155,TEXT("stands automatically in the clear"));
            Key(EKeys::RightControl,true);
            TestTime=Now()+.12f;
            break;
        case 62:
            Expect(A->bIsCrouched,TEXT("right Ctrl also crouches"));
            PC->FlushPressedKeys();
            TestTime=Now()+.15f;
            break;
        case 63:
        case 65:
        {
            Expect(!A->bIsCrouched,TEXT("release crouch on focus loss"));
            // Approach the inner shelf, then the tall block opposite at the
            // same angle and speed. Only the reachable rim grants extra lift.
            const bool Shelf=TestStep==64;
            const FVector Dir(Shelf ? .6 : -.6,.8,0);
            A->SetActorLocation({Shelf ? 1596. : 1173.,850,92});
            PC->SetControlRotation(Dir.Rotation());
            A->GetCharacterMovement()->Velocity=Dir*RunSpeed;
            Key(EKeys::W,true);
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.53f;
            break;
        }
        case 64:
        case 66:
        {
            const bool Shelf=TestStep==65;
            Key(EKeys::W,false);
            Key(EKeys::SpaceBar,false);
            const double Height=A->GetActorLocation().Z-92.;
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL glance shelf=%d height=%.1f %s"),int(Shelf),Height,*A->GetActorLocation().ToString());
            Expect(Shelf ? Height>202 && Height<220 : Height>173 && Height<190,TEXT("extra lift only at reachable edges"));
            if (Shelf)
            {
                TestTime=Now()+.75f;
                break;
            }
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            PC->SetControlRotation(FRotator::ZeroRotator);
            Key(EKeys::W,true);
            TestTime=Now()+.35f;
            break;
        }
        case 67:
            Key(EKeys::D,true);
            TestTime=Now()+.39f;
            break;
        case 68:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL ground turn=%.1f"),A->GetVelocity().Size2D());
            Expect(A->GetCharacterMovement()->IsMovingOnGround() && A->GetVelocity().Size2D()>RunSpeed*1.25,
                TEXT("W+D with smooth yaw accelerates on level ground"));
            Key(EKeys::D,false);
            Key(EKeys::W,false);
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            PC->SetControlRotation(FRotator::ZeroRotator);
            TestTime=Now()+.12f;
            break;
        }
        case 69:
            A->First();
            Key(EKeys::W,true);
            TestTime=Now()+.35f;
            break;
        case 70:
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+.09f;
            break;
        case 71:
            Key(EKeys::W,false);
            Key(EKeys::D,true);
            TurnView(350.);
            TestTime=Now()+.16f;
            break;
        case 72:
            StrafeEntry=A->GetVelocity().Size2D();
            Expect(A->GetCharacterMovement()->IsFalling() && StrafeEntry>BladeSpeed*1.04 &&
                A->GetVelocity().Y>BladeSpeed*.2,TEXT("fast right sweep builds speed in flight"));
            Key(EKeys::D,false);
            Key(EKeys::A,true);
            TurnView(-350.);
            TestTime=Now()+.055f;
            break;
        case 73:
            StrafeLow=A->GetVelocity().Size2D();
            TurnView(-350.);
            TestTime=Now()+.16f;
            break;
        case 74:
            StrafeExit=A->GetVelocity().Size2D();
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL fast switch entry=%.1f low=%.1f exit=%.1f vy=%.1f"),
                StrafeEntry,StrafeLow,StrafeExit,A->GetVelocity().Y);
            Expect(StrafeLow<StrafeEntry*.98 && StrafeLow>StrafeEntry*.92 && StrafeExit>StrafeLow*1.04 &&
                A->GetVelocity().Y<0,TEXT("coordinated switch loses then regains speed in flight"));
            Key(EKeys::A,false);
            TestTime=Now()+.70f;
            break;
        case 75:
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL next hop speed=%.1f vz=%.1f"),
                A->GetVelocity().Size2D(),A->GetVelocity().Z);
            Expect(A->GetVelocity().Z>100 && FMath::IsNearlyEqual(A->GetVelocity().Size2D(),StrafeExit,2.),
                TEXT("next hop carries exit speed without another turn"));
            Key(EKeys::SpaceBar,false);
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            A->SetActorLocation({-2700,0,94});
            PC->SetControlRotation(FRotator::ZeroRotator);
            Key(EKeys::W,true);
            TestTime=Now()+.35f;
            break;
        }
        case 76:
            HopStartX=A->GetActorLocation().X;
            Key(EKeys::SpaceBar,true);
            Key(EKeys::D,true);
            TestTime=Now()+.82f;
            break;
        case 77:
        {
            const FVector Travel=A->GetActorLocation()-FVector(HopStartX,0,0);
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL diagonal forward=%.1f side=%.1f yaw=%.1f"),
                Travel.X,Travel.Y,A->GetVelocity().Rotation().Yaw);
            Expect(A->GetCharacterMovement()->IsFalling() && Travel.X>650 && Travel.Y>200 && Travel.Y<340,
                TEXT("W+D stays predominantly forward late in a real jump"));
            Key(EKeys::W,false);
            Key(EKeys::D,false);
            Key(EKeys::SpaceBar,false);
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.15f;
            break;
        }
        case 78:
        {
            A->First();
            PC->SetControlRotation(FRotator::ZeroRotator);
            B->ProtectedUntil=0;
            auto Strike=[&](bool Heavy,double Distance,bool Rear)
            {
                B->SetActorLocation(A->GetActorLocation()+FVector(Distance,0,0));
                B->SetActorRotation(FRotator(0,Rear ? 0 : 180,0));
                B->HP=300;
                B->Armor=0;
                A->FireAt=0;
                A->MarkAt=-10;
                // InputKey queues the event until the next frame. Call the bound
                // handlers synchronously here. RRNetCheck also tests the bindings.
                if (Heavy) { A->HeavyDown(); A->HeavyUp(); }
                else { A->FireDown(); A->FireUp(); }
                return 300-B->HP;
            };
            Expect(Strike(false,150,false)==34 && !A->HeadMark && !A->HeavySwing &&
                FMath::IsNearlyEqual(A->FireAt,Now()+LightInterval,.001f),TEXT("light click at head height"));
            Expect(Strike(true,150,false)==80 && !A->HeadMark && A->HeavySwing &&
                FMath::IsNearlyEqual(A->FireAt,Now()+HeavyInterval,.001f),TEXT("heavy click and recovery"));
            A->FireDown();
            A->FireUp();
            Expect(B->HP==220 && !A->HeavyHeld,TEXT("shared cooldown across buttons"));
            Expect(Strike(false,150,true)==85 && Strike(true,150,true)==200,TEXT("rear arc bonus for both attacks"));
            Expect(Strike(true,235,false)==0 && Strike(false,235,false)==34,TEXT("light reaches beyond heavy"));
            Expect(Strike(false,274,false)==0,TEXT("normal reach limit"));
            A->Charge=100;
            A->Ability(true);
            Expect(Strike(false,274,false)==43 && Strike(true,213,false)==100 && Strike(true,150,true)==250,
                TEXT("Kite Q extends both attacks and stacks with rear bonus"));
            Expect(A->Pace(Now())==1.10 && A->Pace(Now()+6.1f)==1.,TEXT("Kite speed window"));
            A->Ability(false);
            Expect(A->SkillAt<Now()+.66f,TEXT("Kite retains rapid dash"));
            A->ClearPower();
            A->Second();
            A->FireAt=0;
            A->HeavyDown();
            Expect(!A->HeavyHeld && !A->FireAt,TEXT("right click ignored outside Edge"));
            A->HeavyUp();
            A->Hero=B->Hero=RollHero;
            A->SkillAt=B->SkillAt=0;
            A->Charge=100;
            A->Ability(true);
            B->Ability(false);
            Expect(B->AuraUntil>Now()+3.99f && B->SkillAt>Now()+9.99f,TEXT("Roll aura duration and recovery"));
            Expect(AuraStops(.29999f) && !AuraStops(.30f),TEXT("aura threshold"));
            B->HP=100;
            B->Armor=30;
            B->AuraRandom.Initialize(71);
            FRandomStream Predicted(71);
            int Blocks=0;
            for (int i=0;i<100;++i)
            {
                const bool Block=AuraStops(Predicted.FRand());
                const int Count=A->JackpotHits;
                B->Hit(12,A,false,DamageKind::Shot);
                if (Block) ++Blocks;
                if ((Block && (B->HP!=100 || B->Armor!=30 || Count!=A->JackpotHits)) ||
                    (!Block && (B->HP!=(Count==2 ? 92 : 96) || B->Armor!=(Count==2 ? 14 : 22))))
                    { Expect(false,TEXT("blocked shots change neither armor nor Jackpot")); break; }
                B->HP=100;
                B->Armor=30;
            }
            Expect(Blocks>0 && Blocks<100 && A->JackpotHits==(100-Blocks)%3,TEXT("aura and Jackpot across 100 seeded hits"));
            B->Armor=0;
            B->Hit(34,A);
            Expect(B->HP==66,TEXT("aura ignores melee"));
            B->AuraUntil=0;
            A->ClearPower();
            B->Charge=100;
            B->Alternative();
            B->Hit(100,A);
            Expect(B->HP==50 && !B->PowerMode && !B->Falls,TEXT("Insurance saves once"));
            B->Hit(100,A);
            Expect(!B->HP && B->Falls==1,TEXT("Insurance spent"));
            if (Failed) return;
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.15f;
            break;
        }
        case 79:
        {
            Expect(Feed.IsEmpty() && A->Rounds[Eagle]==7 && !A->Owns(Pulse),TEXT("fresh loadout and feed"));
            A->Reload();
            Expect(!A->ReloadEnd,TEXT("full magazine ignores reload"));
            PC->SetControlRotation(FRotator(80,0,0));
            A->Shoot();
            A->Reload();
            const auto End=A->ReloadEnd;
            A->Shoot();
            A->Reload();
            Expect(A->Rounds[Eagle]==6 && End==A->ReloadEnd && End>Now()+1.f,TEXT("manual reload blocks fire and restart"));
            A->First();
            A->Reload();
            Expect(!A->ReloadEnd && A->Rounds[Eagle]==6,TEXT("switch cancels reload and Edge cannot reload"));
            A->Second();
            for (int i=0;i<6;++i) A->Shoot();
            Expect(A->Rounds[Eagle]==0 && A->Owns(Eagle) && A->ReloadEnd>Now(),TEXT("Eagle auto reload on seventh shot"));
            TestTime=Now()+.5f;
            break;
        }
        case 80:
            A->FireDown();
            A->FireUp();
            Expect(A->Rounds[Eagle]==0 && A->ReloadProgress(Now())>.3f && A->ReloadProgress(Now())<.7f,
                TEXT("empty magazine cannot fire during animation"));
            TestTime=Now()+.8f;
            break;
        case 81:
        {
            Expect(A->Rounds[Eagle]==7 && !A->ReloadEnd,TEXT("empty Eagle refills without pickup"));
            A->Shoot();
            Key(EKeys::R,true);
            TestTime=Now()+.15f;
            break;
        }
        case 82:
            Key(EKeys::R,false);
            Expect(A->ReloadEnd>Now() && A->Rounds[Eagle]==6,TEXT("R starts tactical reload"));
            TestTime=Now()+1.2f;
            break;
        case 83:
        {
            Expect(!A->ReloadEnd && A->Rounds[Eagle]==7,TEXT("repeat reload has unlimited reserve"));
            A->Rounds[Fan]=1;
            A->Third();
            A->Shoot();
            Expect(A->Rounds[Fan]==0 && A->ReloadEnd>Now(),TEXT("Prism spends one per volley"));
            A->First();
            A->Third();
            Expect(A->Kit==Fan && A->Rounds[Fan]==0 && A->ReloadEnd>Now(),TEXT("switching back restarts empty reload"));
            A->Second();
            A->Charge=100;
            A->Ability(true);
            B->Hit(200,A,true,DamageKind::Shot);
            Expect(Feed.Num()==1 && Feed[0].KillerID==A->ID && Feed[0].VictimID==B->ID &&
                Feed[0].Head && Feed[0].Ultimate && Feed[0].Tool==Eagle,TEXT("head and ultimate tags coexist"));
            A->ClearPower();
            A->First();
            C->Hit(200,A);
            D->Hit(200,A,false,DamageKind::Shot,{Orb,true});
            Expect(Feed.Num()==3 && Feed[0].Tool==Orb && Feed[0].Ultimate && Feed[1].Tool==Blade &&
                !Feed[1].Head && !Feed[1].Ultimate && Feed[2].VictimID==B->ID,TEXT("three independent kill records newest first"));
            A->Third();
            A->Hit(200,A,false,DamageKind::Other,{Orb,false});
            Expect(Feed.Num()==3 && Feed[0].KillerID==INDEX_NONE && Feed[2].VictimID==C->ID &&
                !A->ReloadEnd,TEXT("self elimination evicts oldest and stops reload"));
            Respawn(A);
            Expect(A->Rounds[Eagle]==7 && !A->Owns(Fan),TEXT("respawn clears picked magazines"));
            if (Failed) return;
            GM->BeginMatch(DM,3,50,5,0,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.15f;
            break;
        }
        case 84:
        {
            A->Rounds[Orb]=1;
            A->Fifth();
            A->Charge=100;
            A->Ability(true);
            C->SetActorLocation(A->GetActorLocation()+FVector(800,0,0));
            C->ProtectedUntil=0;
            C->HP=20;
            PC->SetControlRotation(FRotator::ZeroRotator);
            A->Shoot();
            A->First();
            A->ClearPower();
            TestTime=Now()+.45f;
            break;
        }
        case 85:
        {
            Expect(Feed.Num()==1 && Feed[0].Tool==Orb && Feed[0].VictimID==C->ID &&
                Feed[0].Head && Feed[0].Ultimate && A->Kit==Blade && !A->ReloadEnd,
                TEXT("Nova remembers head, launcher and ultimate after switching and expiry"));
            // Exercise the actual AI, weapon timer and spawn state for each setting.
            float LastDelay=1.f, LastShot=2.f;
            for (int Level=0;Level<Levels;++Level)
            {
                GM->BeginMatch(DM,3,50,5,0,0,Level);
                SetPhase(Live,300);
                auto* CPU=Roster()[1];
                CPU->SetActorLocation(A->GetActorLocation()+FVector(550,0,0));
                CPU->Think(.016f);
                const float Delay=CPU->ReactAt-Now();
                Expect(Difficulty==Level && CPU->Tracked.Get()==A && !CPU->Firing && Delay>0 && Delay<LastDelay,
                    TEXT("bot acquires target and waits according to difficulty"));
                CPU->BotView=FRotator(55,0,0);
                CPU->Shoot();
                const float Shot=CPU->FireAt-Now();
                Expect(Shot>0 && Shot<LastShot && CPU->HP==SpawnHP && CPU->Armor==SpawnArmor,
                    TEXT("difficulty speeds up attacks without extra health"));
                LastShot=Shot;
                LastDelay=Delay;
            }
            if (Failed) return;
            // Check the actual actors and meshes after the final live reset.
            PC->ThirdPerson=false;
            for (const int Tool : Slots)
            {
                A->Rounds[Tool]=Magazine[Tool].Size;
                A->Equip(Tool);
                A->ShotKit=Tool;
                A->ShotAt=GetWorld()->GetTimeSeconds()-.024f;
                A->Animate(.016f);
                const auto& Gun=A->WeaponModels[Tool];
                Expect(Gun.Frame && Gun.Frame->GetStaticMesh() && Gun.Frame->GetAttachParent()==A->Hand &&
                    Gun.Frame->GetCollisionEnabled()==ECollisionEnabled::NoCollision,TEXT("Blender frame at camera"));
                int Visible=0;
                for (const auto& Entry : A->WeaponModels) Visible+=Entry.Frame && Entry.Frame->IsVisible();
                Expect(Visible==1 && A->Flash->IsVisible()==(Tool!=Blade),TEXT("one weapon and matching flash"));
                if (Tool==Blade) continue;
                if (!Gun.Magazine || !Gun.Action) { Expect(false,TEXT("missing armory parts")); return; }
                A->ShotAt-=.28f;
                A->Animate(.016f);
                Expect(Gun.Action->GetStaticMesh() && Gun.Magazine->GetStaticMesh() &&
                    (Tool==Eagle || Tool==Pulse || !Gun.Action->GetRelativeTransform().Equals(FTransform::Identity)),
                    TEXT("loaded chamber, pump or rotor"));
                A->ReloadEnd=Now()+Magazine[Tool].Seconds*.71f;
                A->Animate(.016f);
                Expect(Gun.Magazine->GetRelativeLocation().Size()>7,TEXT("magazine clears the well"));
                A->ReloadEnd=0;
                PC->ThirdPerson=true;
                A->Animate(.016f);
                Expect(Gun.Frame->GetAttachParent()==A->Grip && Gun.Magazine->GetRelativeLocation().IsNearlyZero(),
                    TEXT("third person restores magazine after interrupt"));
                PC->ThirdPerson=false;
            }
            if (Failed) return;
            GM->BeginMatch(DM,3,50,5,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TestTime=Now()+.15f;
            break;
        }
        // Dispatch both edges through the actual input stack in a single frame, in both orders.
        case 86: case 88: case 90: case 92: case 94: case 96: case 98:
        {
            const int Trial=(TestStep-87)/2;
            const int Tools[]={Orb,Eagle,Pulse,Fan,Blade,Eagle,Orb};
            const int Tool=Tools[Trial];
            if (Trial!=0) Respawn(A);
            A->Armor=0;
            A->Rounds[Tool]=Magazine[Tool].Size;
            A->Equip(Tool);
            A->ShotAt=-10;
            if (Trial==5) A->FireAt=Now()+.09f;
            PC->SetControlRotation(FRotator(Tool==Orb ? -89 : 30,0,0));
            if (Trial%2) Key(EKeys::LeftMouseButton,true);
            Key(EKeys::SpaceBar,true);
            if (!(Trial%2)) Key(EKeys::LeftMouseButton,true);
            Key(EKeys::LeftMouseButton,false);
            Key(EKeys::SpaceBar,false);
            TestTime=Now()+.36f;
            break;
        }
        case 87: case 89: case 91: case 93: case 95: case 97: case 99:
        {
            const int Tool=A->Kit;
            UE_LOG(LogTemp,Display,TEXT("RR COMBO tool=%d z=%.1f ammo=%d shot=%.2f"),Tool,A->GetActorLocation().Z,A->Rounds[Tool],A->ShotAt);
            Expect(A->ShotKit==Tool && A->ShotAt>0 && (Tool==Blade || A->Rounds[Tool]==Magazine[Tool].Size-1),
                TEXT("jump and quick click fire exactly once"));
            Expect(A->GetActorLocation().Z>(Tool==Orb ? 325 : 160),TEXT("jump and fire retain lift"));
            if (Failed || TestStep<100) break;
            GM->BeginMatch(TDM,5,50,5,0);
            SetPhase(Live,300);
            TestTime=Now()+.16f;
            break;
        }
        case 100:
        {
            TSet<int> Heroes;
            for (auto* CPU:Players) if (CPU->Bot) Heroes.Add(CPU->Hero);
            Expect(Heroes.Num()==HeroCount && Heroes.Contains(RollHero),TEXT("five bots cover all heroes"));
            Expect(BotProfiles[1].EagleError>BotProfiles[2].EagleError &&
                BotProfiles[0].EagleError>BotProfiles[1].EagleError,TEXT("bot pistol spread follows difficulty"));
            for (const auto Kind : {Rapid,Med,Shield})
            {
                BackAt.Init(Now()+30,Items(Arena).Num());
                int Index=Items(Arena).IndexOfByPredicate([&](const Spot& SpotInfo){return SpotInfo.Kind==Kind;});
                BackAt[Index]=0;
                B->HP=30;
                B->Armor=0;
                B->SetActorLocation(Items(Arena)[Index].Floor+FVector(180,0,92));
                B->PickRoute(this,nullptr);
                Expect(B->LootIndex==Index,TEXT("AI routes to available useful pickup"));
                B->SetActorLocation(Items(Arena)[Index].Floor+FVector(0,0,92));
                B->Pickup();
                Expect(BackAt[Index]>Now() && (Kind==Rapid ? B->Owns(Pulse) : Kind==Med ? B->HP==65 : B->Armor==50),
                    TEXT("AI collects weapon, health or armor"));
                B->PickRoute(this,nullptr);
                Expect(B->LootIndex==INDEX_NONE,TEXT("AI skips unavailable pickup"));
            }
            A->ProtectedUntil=0;
            A->Hit(300,B);
            A->RequestReturn();
            Expect(!A->HP && A->DiedAt>=0 && A->ReturnAt>Now(),TEXT("manual return respects two second cooldown"));
            TestTime=Now()+1.f;
            break;
        }
        case 101:
            Expect(!A->HP && A->Model->IsVisible() && A->Collapse>=1 && A->Model->GetRelativeScale3D().X>.99,
                TEXT("full sized fallen body rests after death"));
            TestTime=Now()+1.2f;
            break;
        case 102:
            Expect(!A->HP && A->ReturnAt<Now(),TEXT("no automatic human respawn"));
            Key(EKeys::LeftMouseButton,true);
            Key(EKeys::LeftMouseButton,false);
            TestTime=Now()+.16f;
            break;
        case 103:
            Expect(A->HP==100 && A->DiedAt<0 && A->Rounds[Eagle]==7 && !A->Collapse,TEXT("respawn click consumed and body restored"));
            A->ProtectedUntil=0;
            A->Hit(300,B);
            A->ReturnAt=Now()-.01f;
            Key(EKeys::SpaceBar,true);
            Key(EKeys::SpaceBar,false);
            TestTime=Now()+.16f;
            break;
        case 104:
        {
            Expect(A->HP==100 && !A->Hopping && !A->GetCharacterMovement()->IsFalling(),TEXT("space respawn without accidental jump"));
            for (int Mode : {LMS,LTS})
            {
                Rule=Mode;
                A->ProtectedUntil=0;
                A->Hit(300,B);
                A->RequestReturn();
                Expect(!A->HP && !A->ReturnAt,TEXT("survival blocks manual return"));
                Respawn(A);
            }
            if (Failed) return;
            GM->BeginMatch(DM,3,50,5,0);
            SetPhase(Live,300);
            BackAt.Init(Now()+60,Items(Arena).Num());
            TurnIndex=0;
            TestTime=Now()+.16f;
            break;
        }
        // A separate frame for takeoff, then a short click while space is still down.
        case 105:
        {
            Respawn(A);
            const int Tools[]={Orb,Fan,Orb,Fan,Eagle,Pulse,Blade,Orb,Fan,Orb,Orb,Orb,Fan,Pulse};
            const int Tool=Tools[TurnIndex];
            A->Rounds[Tool]=Magazine[Tool].Size;
            A->Equip(Tool);
            A->ShotAt=-10;
            PC->SetControlRotation(FRotator(-90,0,0));
            TestTime=Now()+.14f;
            break;
        }
        case 106:
            if (TurnIndex==7 || TurnIndex==8) A->FireAt=Now()+.26f;
            Key(EKeys::SpaceBar,true);
            TestTime=Now()+(TurnIndex<2 ? .001f : TurnIndex<4 ? .11f : .042f);
            break;
        case 107:
            if (A->GetVelocity().Z<=0 && Now()<TestTime+.12f) { TestStep=107; break; }
            Expect(A->GetVelocity().Z>0,TEXT("holding space lifts before click"));
            Expect(A->ShotAt<0,TEXT("space alone does not fire"));
            // Drop the viewport event, send both routes or lose the release edge.
            if (TurnIndex>=9)
            {
                PC->NativePressed=true;
                PC->NativeReleased=TurnIndex!=11;
            }
            if (TurnIndex<9 || TurnIndex==10 || TurnIndex==13)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,
                    TurnIndex==3 ? IE_DoubleClick : IE_Pressed,1.f));
                if (TurnIndex!=13) Key(EKeys::LeftMouseButton,false);
            }
            TestTime=Now()+.075f;
            break;
        case 108:
            Key(EKeys::SpaceBar,false);
            TestTime=Now()+.33f;
            break;
        case 109:
        {
            const int Tool=A->Kit;
            UE_LOG(LogTemp,Display,TEXT("RR STAGGER trial=%d tool=%d z=%.1f ammo=%d shot=%.2f"),TurnIndex,Tool,A->GetActorLocation().Z,A->Rounds[Tool],A->ShotAt);
            Expect(A->ShotKit==Tool && A->ShotAt>0 && (Tool==Blade || A->Rounds[Tool]==Magazine[Tool].Size-1),
                TEXT("space then short click fires exactly once"));
            Expect(!A->Firing && A->QueuedUntil<0 && (Tool!=Orb || A->GetVelocity().Z>450),
                TEXT("staggered click clears and Nova boosts"));
            if (Failed) return;
            if (++TurnIndex<14) { TestStep=105; break; }
            // No aiming at a single pixel. Keep walls, rear targets, teammates
            // and the second enemy in a crowded melee safe from the same cut.
            Respawn(A);
            A->SetActorLocation({-2230,0,94});
            A->Equip(Blade);
            PC->SetControlRotation(FRotator::ZeroRotator);
            B->ProtectedUntil=C->ProtectedUntil=0;
            B->Armor=C->Armor=0;
            B->SetActorRotation(FRotator(0,180,0));
            auto Cut=[&](FVector Offset, bool Heavy=false)
            {
                B->HP=300;
                B->SetActorLocation(A->GetActorLocation()+Offset);
                A->Shoot(Heavy);
                return 300-B->HP;
            };
            Expect(Cut({65,85,0})==34 && Cut({65,85,0},true)==0 && Cut({88,-76,0},true)==80,
                TEXT("wide close cut and narrower thrust to either side"));
            Expect(Cut({-90,10,0})==0 && Cut({115,180,0})==0,TEXT("no reverse or wide distant blade hit"));
            Expect(Cut({140,0,-36})==34,TEXT("blade reaches lowered target"));
            Rule=TDM;
            B->Side=A->Side;
            Expect(Cut({110,0,0})==0,TEXT("blade skips ally"));
            Rule=DM;
            auto* Wall=NewObject<UBoxComponent>(this);
            Wall->SetBoxExtent({4,95,120});
            Wall->SetWorldLocation(A->GetActorLocation()+FVector(65,0,0));
            Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Wall->SetCollisionResponseToAllChannels(ECR_Block);
            Wall->RegisterComponent();
            Expect(Cut({160,0,0})==0,TEXT("blade blocked by cover"));
            Wall->DestroyComponent();
            Expect(Cut({330,0,0})==0 && A->SwingUntil>Now(),TEXT("blade arc remains active briefly"));
            B->SetActorLocation(A->GetActorLocation()+FVector(115,0,0));
            C->SetActorLocation(A->GetActorLocation()+FVector(80,90,0));
            C->HP=300;
            A->ResolveSwing(Now()+.03f);
            A->ResolveSwing(Now()+.04f);
            Expect(B->HP==266 && C->HP==300 && A->SwingUntil<0,TEXT("single centered hit during moving cut"));
            C->SetActorLocation(A->GetActorLocation()+FVector(400,200,0));
            Cut({330,0,0});
            B->SetActorLocation(A->GetActorLocation()+FVector(100,0,0));
            A->ResolveSwing(Now()+.09f);
            Expect(B->HP==300,TEXT("no blade hit after swing ends"));
            A->Equip(Eagle);
            Expect(A->SwingUntil<0,TEXT("weapon switch cancels blade"));
            PC->NativePressed=PC->NativeReleased=true;
            PC->FlushPressedKeys();
            Expect(!PC->NativePressed && !PC->NativeReleased,TEXT("focus loss clears native mouse edges"));
            PC->ThirdPerson=true;
            FMinimalViewInfo Camera;
            A->CalcCamera(.016f,Camera);
            const auto Behind=Camera.Location-A->GetActorLocation();
            Expect(Behind.X<-280. && FMath::Abs(Behind.Y)<1 && Behind.Z>100 && FMath::Abs(Camera.Rotation.Yaw)<.01,
                TEXT("chase camera directly behind player"));
            if (Failed) return;
            UE_LOG(LogTemp, Display, TEXT("RR TEST COMPLETE"));
            bTest = false;
            FPlatformMisc::RequestExit(false);
            break;
        }
    }
}
