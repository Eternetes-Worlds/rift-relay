#include "Relay.h"
#include "InputKeyEventArgs.h"
#include "Competitive.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/App.h"

using namespace Relay;

// Deterministic exercise of the running server rules. Never runs for a remote client.
void ARelayState::TestTick()
{
    if (GetNetMode() != NM_Standalone) { bTest = false; return; }
    if (Now() < TestTime)
    {
        if (TestStep==15 || TestStep==16)
        {
            auto* Controller=GetWorld()->GetFirstPlayerController();
            const double Turn=TestStep==15 ? 44. : -44.;
            Controller->SetControlRotation(Controller->GetControlRotation()+FRotator(0,Turn*GetWorld()->GetDeltaSeconds(),0));
        }
        return;
    }
    auto* GM = GetWorld()->GetAuthGameMode<ARelayMode>();
    auto Players = Roster();
    auto Expect = [](bool Ok, const TCHAR* Case)
    {
        if (Ok) { UE_LOG(LogTemp, Display, TEXT("RR PASS %s"), Case); }
        else { UE_LOG(LogTemp, Error, TEXT("RR FAIL %s"), Case); FPlatformMisc::RequestExitWithStatus(false, 1); }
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
            Expect(BackAt.Num() == Items().Num(),TEXT("pickups"));
            TestTime = Now() + 3.5f;
            break;
        }
        case 1:
        {
            Expect(Phase == Live && A->GetActorLocation().Z > 60 && A->GetActorLocation().Z < 115,TEXT("spawn and floor"));
            FHitResult Floor;
            Expect(GetWorld()->LineTraceSingleByChannel(Floor,FVector(1300,0,500),FVector(1300,0,-200),ECC_Visibility),TEXT("court collision"));
            A->Armor = 0;
            A->HP = 43;
            A->SetActorLocation(Items()[3].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->HP == 78 && BackAt[3] > Now(),TEXT("health and cooldown"));
            A->SetActorLocation(Items()[1].Floor+FVector(0,0,94));
            A->Pickup();
            A->Hit(30,B);
            Expect(A->Armor == 30 && A->HP == 68,TEXT("armor absorbs 2/3"));
            A->SetActorLocation(FVector(0,0,94));
            A->Pickup();
            Expect(A->Charge==25 && BackAt.Last()>Now(),TEXT("central charge"));
            A->SetActorLocation(Items()[7].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->Kit==Fan && A->Shards==12 && A->Message==TEXT("PRISM"),TEXT("Prism pickup feedback"));
            A->SetActorLocation(Items()[0].Floor+FVector(0,0,94));
            A->Pickup();
            Expect(A->Kit == Orb && A->Orbs == 8,TEXT("shared Nova"));
            A->Pop(Items()[0].Floor+FVector(0,0,10));
            Expect(A->GetCharacterMovement()->PendingLaunchVelocity.Z > 900,TEXT("blast jump"));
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
            C->SetActorLocation(Old);
            C->Hit(50,A);
            Expect(C->HP == 100,TEXT("friendly fire disabled"));
            B->Hit(500,A);
            CheckResult();
            Expect(Blue == 1 && Phase == Results,TEXT("TDM team limit"));
            PC->Row=1;
            for (int i=1; i<=5; ++i)
            {
                PC->Change(1);
                Expect(PC->Arena==i%5 && Arena==0 && Built==0,TEXT("browse after results without replacing live court"));
            }
            GM->BeginMatch(LMS,3,2,1,0);
            SetPhase(Live,60);
            break;
        }
        case 4:
            B->Hit(500,A); C->Hit(500,A); D->Hit(500,A);
            CheckResult();
            Expect(Phase == Break && A->Wins == 1 && !B->ReturnAt,TEXT("LMS elimination"));
            NewRound();
            Expect(Phase == Ready && Round == 2 && B->HP == 100 && A->Wins == 1,TEXT("LMS round reset"));
            GM->BeginMatch(LTS,3,1,1,0);
            SetPhase(Live,60);
            break;
        case 5:
            B->Hit(500,A);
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
            Expect(HealthTint(67)==0x4aff79 && HealthTint(66)==0xffdc27 && HealthTint(25)==0xffdc27 &&
                HealthTint(24)==0xff3f36,TEXT("health tint boundaries"));
            PC->SetControlRotation(FRotator(0,180,0));
            Expect(!A->AimTarget(Point),TEXT("aim off target"));
            A->GetController()->SetControlRotation(FRotator(-23,0,0));
            A->Select(Blade);
            A->Alternative();
            Expect(A->Hero==B->Hero && A->Charge==0 && A->UltEnd>Now(),TEXT("Twin borrow"));
            A->ClearPower();
            Expect(A->Hero==2 && A->Kit==Blade,TEXT("Twin restore"));
            A->Shoot();
            Expect(B->HP==35 && A->Dealt==65,TEXT("Edge and hit feedback"));
            break;
        }
        case 7:
        case 8:
        case 9:
        case 10:
        {
            int NextMap=(Arena+1)%5;
            GM->BeginMatch(DM,3,15,1,0,NextMap);
            Expect(Built==NextMap && IsValid(Geometry),TEXT("arena rebuild"));
            for (auto& Point : Items())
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
            Key(EKeys::Four,true);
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
            UE_LOG(LogTemp, Display, TEXT("RR TEST COMPLETE"));
            bTest = false;
            FPlatformMisc::RequestExit(false);
            break;
    }
}
