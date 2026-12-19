#include "Relay.h"
#include "RelaySteam.h"
#include "AIController.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

#include "InputKeyEventArgs.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Kismet/KismetSystemLibrary.h"

using namespace Relay;

void ARelayPC::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController()) { MouseMode(); AttachMouse(); }
}

bool ARelayPC::Menu() const
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    return S && (bSetup || (HasAuthority() && S->Phase == Lobby));
}

bool ARelayPC::InputKey(const FInputKeyEventArgs& Args)
{
    if (Args.Key==EKeys::F2 || Args.Key==EKeys::F3)
    {
        if (Args.Event==IE_Pressed && Menu() && HasAuthority())
            if (auto* Steam=URelaySteam::Find(GetWorld())) Steam->Invite(Args.Key==EKeys::F3);
        return true;
    }
    // Do not forward the menu key to the development console.
    if (Args.Key == EKeys::F1 || Args.Key == EKeys::Escape)
    {
        if (Args.Event == IE_Pressed)
        {
            if (auto* Steam=URelaySteam::Find(GetWorld()); Steam && Steam->Picking) Steam->Picking=false;
            else MenuRequested = true;
        }
        return true;
    }
    // Slate caches the cursor at each button event. Sampling the down position
    // in PlayerTick instead can turn an entire fast drag into a click at its end.
    if (Args.Key==EKeys::LeftMouseButton && Args.Viewport && bShowMouseCursor && Menu())
    {
        const bool Down=Args.Event==IE_Pressed || Args.Event==IE_DoubleClick;
        if (Down || (Spinning && Args.Event==IE_Released))
        {
            FIntPoint Pos;
            Args.Viewport->GetMousePos(Pos,true);
            const auto Size=Args.Viewport->GetSizeXY();
            const float Scale=FMath::Min(Size.Y/800.f,Size.X/1170.f);
            if (Scale>0 && DragHero(Pos.X/Scale,Pos.Y/Scale,Size.X/Scale,Size.Y/Scale,Down,Down))
                return true;
            if (!Down) Spinning=false;
        }
    }
    if (Args.Event==IE_Pressed && (Args.Key==EKeys::A || Args.Key==EKeys::D))
        LastStrafe=Args.Key==EKeys::A ? -1 : 1;
    // Keep a short click even when both mouse edges arrive between two player ticks.
    // Return handled to the viewport. The menu still uses normal Slate mouse input.
    if (Args.Key==EKeys::LeftMouseButton && !bShowMouseCursor && !Menu())
    {
#if !UE_BUILD_SHIPPING
        // Exercise the real Windows path with the viewport event deliberately lost.
        static const bool DropClick=FParse::Param(FCommandLine::Get(),TEXT("RRMouseCheck")) &&
            FParse::Param(FCommandLine::Get(),TEXT("RRDropClick"));
        if (DropClick && GetNetMode()==NM_Standalone) return true;
#endif
        if (Args.Event==IE_Pressed || Args.Event==IE_DoubleClick) PrimaryPressed=PrimaryHeld=true;
        if (Args.Event==IE_Released) { PrimaryReleased=true; PrimaryHeld=false; }
        Super::InputKey(Args);
        return true;
    }
    return Super::InputKey(Args);
}

void ARelayPC::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    PrimaryPressed=PrimaryHeld=PrimaryReleased=false;
    NativePressed=NativeReleased=false;
    Spinning=false;
    LastStrafe=0;
    if (auto* P = Cast<ARunner>(GetPawn()))
    {
        P->ConsumeMovementInputVector();
        P->UnCrouch();
        P->JumpBufferedUntil=-1;
        P->Release();
        if (IsLocalController() && P->HasActorBegunPlay()) P->Trigger(false,true);
    }
}

void ARelayPC::MouseMode()
{
    FlushPressedKeys();
    bShowMouseCursor = Menu();
    if (bShowMouseCursor)
        SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    else SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
    Hover = -1;
    ConfirmExit = false;
}

void ARelayPC::Change(int Dir)
{
    if (!HasAuthority() && Row != 2 && Row < 7) return;
    switch (Row)
    {
        case 0:
            Rule = (Rule + 4 + Dir) % 4;
            Target = Survival(Rule) ? 3 : 15;
            Minutes = Survival(Rule) ? 2 : 5;
            break;
        case 1:
            Arena=(Arena+ArenaCount+Dir)%ArenaCount;
            Bots=FMath::Min(Bots,BotLimit(Arena));
            break;
        case 2: HeroYaw=0; Hero = (Hero + HeroCount + Dir) % HeroCount; break;
        case 3:
        {
            const int Options=BotLimit(Arena)+1;
            Bots=(Bots+Options+Dir)%Options;
            break;
        }
        case 4: Difficulty=(Difficulty+Levels+Dir)%Levels; break;
        case 5: Target = FMath::Clamp(Target + Dir, 1, 50); break;
        case 6: Minutes = FMath::Clamp(Minutes + Dir, 1, 15); break;
        case 7: Sens = FMath::Clamp(Sens + 0.1f*Dir, .2f, 4.f); break;
        case 8:
            ConsoleCommand(TEXT("TOGGLE_FULLSCREEN"));
            break;
    }
}

FBox2D Relay::HeroFrame(float W,float H,bool MapFocus)
{
    const float Free=W-942.f;
    const float Mid=MapFocus ? W-231 : 528+Free*.5f;
    const float Height=MapFocus ? 374.f : FMath::Min(708.f,Free*1.52f);
    const float Span=Height*2.f/3.f;
    const float Base=MapFocus ? H*.5f+16 : H*.5f-14+Height*.5f;
    return FBox2D({Mid-Span*.5f,Base-Height},{Mid+Span*.5f,Base});
}

bool ARelayPC::DragHero(float X,float Y,float W,float H,bool Pressed,bool Held)
{
    const FBox2D Area=HeroFrame(W,H,Row==1);
    if (Pressed && Area.IsInside({X,Y}))
    {
        Spinning=true;
        ConfirmExit=false;
    }
    const bool Drag=Spinning;
    if (Drag && !Pressed)
        HeroYaw=FRotator::NormalizeAxis(HeroYaw-(X-LastX)*240.f/Area.GetSize().X);
    if (!Held) Spinning=false;
    LastX=X;
    LastY=Y;
    return Drag;
}

void ARelayPC::MenuInput()
{
    auto Press = [&](FKey K){ return WasInputKeyJustPressed(K); };
    int32 W=0, H=0;
    GetViewportSize(W,H);
    const float Scale = FMath::Min(H/800.f,W/1170.f);
    float MX, MY;
    Hover = -1;
    bool Click = Press(EKeys::LeftMouseButton), Back = Press(EKeys::RightMouseButton);
    if (auto* Steam=URelaySteam::Find(GetWorld()); Steam && Steam->Picking)
    {
        Spinning=ConfirmExit=false;
        if (Back) { Steam->Picking=false; return; }
        if (Press(EKeys::Up) || Press(EKeys::MouseScrollUp)) Steam->Pick(Steam->Selected-1);
        if (Press(EKeys::Down) || Press(EKeys::MouseScrollDown)) Steam->Pick(Steam->Selected+1);
        const int Page=URelaySteam::PageSize;
        if (Press(EKeys::Left)) Steam->Pick(Steam->Selected-Page);
        if (Press(EKeys::Right)) Steam->Pick(Steam->Selected+Page);
        if (Scale>0 && GetMousePosition(MX,MY))
        {
            const float X=MX/Scale-48, Y=(MY-H*.5f)/Scale+372;
            if (X>=0 && X<480)
            {
                if (Y>=234 && Y<234+Page*51)
                {
                    Hover=Steam->Selected/Page*Page+int((Y-234)/51);
                    if (Click && Steam->Friends.IsValidIndex(Hover)) Steam->Pick(Hover);
                }
                if (Click && Y>=548 && Y<597) Steam->Pick(Steam->Selected+(X<240 ? -Page : Page));
                if (Click && Y>=608 && Y<664) Steam->Send();
                if (Click && Y>=675 && Y<731) Steam->Picking=false;
            }
        }
        return;
    }
    if (Scale > 0 && GetMousePosition(MX,MY))
    {
        MouseX = MX/Scale - 48;
        MouseY = (MY-H*.5f)/Scale + 372;
        const bool Moved=MX/Scale!=LastX || MY/Scale!=LastY;
        if (DragHero(MX/Scale,MY/Scale,W/Scale,H/Scale,false,Spinning)) return;
        if (MouseX>=0 && MouseX<480)
        {
            if (MouseY>=180 && MouseY<180+MenuRows*RowHeight) Hover = int((MouseY-180)/RowHeight);
            if (MouseY>=566 && MouseY<622) Hover = StartButton;
            if (MouseY>=692 && MouseY<735 && HasAuthority() && URelaySteam::Find(GetWorld()))
                Hover=QuitButton+1;
            if (MouseY>=634 && MouseY<684) Hover = MouseX<240 ? ResumeButton : QuitButton;
        }
        if (Hover>=0 && Hover<MenuRows && (Click || Back || Moved || Press(EKeys::MouseScrollUp) || Press(EKeys::MouseScrollDown))) Row=Hover;
    }
    else Spinning=false;
    if (Click && Hover==QuitButton+1)
    {
        ConfirmExit=false;
        if (auto* Steam=URelaySteam::Find(GetWorld())) Steam->Invite();
        return;
    }
    if (Click && Hover==QuitButton)
    {
        if (ConfirmExit) UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);
        ConfirmExit=true;
        return;
    }
    if (Click || Back || Hover!=QuitButton) ConfirmExit=false;
    if (Press(EKeys::Up) || Press(EKeys::W)) Row = (Row + MenuRows-1) % MenuRows;
    if (Press(EKeys::Down) || Press(EKeys::S)) Row = (Row + 1) % MenuRows;
    if (Press(EKeys::Left) || Press(EKeys::A)) Change(-1);
    if (Press(EKeys::Right) || Press(EKeys::D)) Change(1);
    if (Hover>=0 && Hover<MenuRows)
    {
        if (Click || Back) Change(Back || MouseX<246 ? -1 : 1);
        if (Press(EKeys::MouseScrollUp)) Change(1);
        if (Press(EKeys::MouseScrollDown)) Change(-1);
    }
    const bool Start = (Press(EKeys::Enter) && !IsInputKeyDown(EKeys::LeftAlt) && !IsInputKeyDown(EKeys::RightAlt)) || (Click && Hover==StartButton);
    if (Start || (Click && Hover==ResumeButton && bSetup))
    {
        if (Start && HasAuthority())
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(Rule,Bots,Target,Minutes,Hero,Arena,Difficulty);
        else if (Start)
        {
            if (auto* P=Cast<ARunner>(GetPawn())) P->ChooseHero(Hero);
        }
        bSetup = false;
        MouseMode();
    }
}

void ARelayPC::PlayerTick(float Delta)
{
    Super::PlayerTick(Delta);
    if (!IsLocalController()) return;
    // A native click supplements a missing edge only. The same click normally
    // arrives via both routes and must not spend two rounds or start autofire.
    const bool RawTap=NativePressed && !PrimaryPressed && !PrimaryHeld;
    const bool Clicked=PrimaryPressed || RawTap;
    const bool Released=RawTap || (PrimaryReleased && !PrimaryHeld) || (NativeReleased && PrimaryHeld);
    if (Released) PrimaryHeld=false;
    if (NativePressed || PrimaryPressed)
        UE_LOG(LogTemp,Log,TEXT("RR primary t=%.3f viewport=%d native=%d recovered=%d pitch=%.2f"),
            GetWorld()->GetTimeSeconds(),int(PrimaryPressed),int(NativePressed),int(RawTap),GetControlRotation().GetNormalized().Pitch);
    PrimaryPressed=PrimaryReleased=NativePressed=NativeReleased=false;
    auto* S = GetWorld()->GetGameState<ARelayState>();
    auto* P = Cast<ARunner>(GetPawn());
    if (!S || !P) return;
    // Setup after the scoreboard is still in Results. F1 during live play stays silent.
    const bool Music=Menu() && (S->Phase==Lobby || S->Phase==Results);
    if (Music && !MenuTrack && GetWorld()->AllowAudioPlayback())
    {
        if (auto* Track=LoadObject<USoundWave>(nullptr,TEXT("/Game/Effects/Afterglow.Afterglow")))
        {
            MenuTrack=UGameplayStatics::CreateSound2D(this,Track,.32f);
            if (MenuTrack)
            {
                MenuTrack->FadeIn(.65f);
                UE_LOG(LogTemp,Display,TEXT("RR MUSIC start phase=%d loop=%d"),S->Phase,int(Track->bLooping));
            }
        }
    }
    else if (MenuTrack && !Music)
    {
        MenuTrack->Stop();
        MenuTrack=nullptr;
        UE_LOG(LogTemp,Display,TEXT("RR MUSIC stop phase=%d"),S->Phase);
    }
    const bool Scored=S->Phase==Live && (S->Arena==0 || S->Arena==LostFort || S->Arena==Caldera);
    if (ArenaTrack && (!Scored || MusicArena!=S->Arena))
    {
        ArenaTrack->Stop();
        ArenaTrack=nullptr;
        MusicArena=INDEX_NONE;
        UE_LOG(LogTemp,Display,TEXT("RR MUSIC arena stop phase=%d"),S->Phase);
    }
    if (Scored && !ArenaTrack && GetWorld()->AllowAudioPlayback())
    {
        const TCHAR* Path=S->Arena==Caldera ? TEXT("/Game/Effects/PressureVessel.PressureVessel") :
            S->Arena==LostFort ? TEXT("/Game/Effects/VesperKeep.VesperKeep") :
            TEXT("/Game/Effects/RedHorizon.RedHorizon");
        if (auto* Track=LoadObject<USoundWave>(nullptr,Path))
        {
            ArenaTrack=UGameplayStatics::CreateSound2D(this,Track,.17f);
            if (ArenaTrack)
            {
                MusicArena=S->Arena;
                ArenaTrack->FadeIn(1.f);
                UE_LOG(LogTemp,Display,TEXT("RR MUSIC arena=%d loop=%d"),MusicArena,int(Track->bLooping));
            }
        }
    }
    if (ArenaTrack && ArenaTrack->bIsPaused!=Menu()) ArenaTrack->SetPaused(Menu());
    auto Press = [&](FKey K){ return WasInputKeyJustPressed(K); };
    if (MenuRequested || (HasAuthority() && S->Phase==Results && !bSetup && Press(EKeys::Enter)))
    {
        MenuRequested = false;
        if (S->Phase==Lobby && HasAuthority()) { ConfirmExit=false; return; }
        bSetup = !bSetup;
        if (bSetup)
        {
            Hero=P->NextHero;
            HeroYaw=0;
            if (!HasAuthority()) { Difficulty=S->Difficulty; Rule=S->Rule; Arena=S->Arena; Target=S->Target; Minutes=S->Minutes; Row=2; }
        }
        MouseMode();
        return;
    }
    if (Menu()!=bShowMouseCursor) MouseMode();
    if (Menu()) { MenuInput(); return; }
    if (Press(EKeys::H)) ThirdPerson=!ThirdPerson;
    if (Press(EKeys::G)) P->ChooseHero((P->NextHero+1)%HeroCount);
    if (Press(EKeys::LeftBracket)) Sens = FMath::Max(.2f,Sens-.1f);
    if (Press(EKeys::RightBracket)) Sens = FMath::Min(4.f,Sens+.1f);
    const bool JumpDown=Press(EKeys::SpaceBar);
    if (P->HP<=0)
    {
        if ((JumpDown || Clicked) && S->Phase==Live && !Survival(S->Rule) && P->ReturnAt>0 && S->Now()>=P->ReturnAt)
            P->RequestReturn();
        return;
    }
    if (!P->Active()) return;
    // Read both edges independently after rotation, including press + release in one frame.
    if (JumpDown) P->Hop();
    if (Clicked) P->FireDown();
    if (Released) P->FireUp();
    if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl)) P->Crouch();
    else P->UnCrouch();
    // When the keys briefly overlap during a strafe, steer towards the newer
    // press. Releasing both always clears the input, including after focus loss.
    const float F = int(IsInputKeyDown(EKeys::W))-int(IsInputKeyDown(EKeys::S));
    const bool LeftHeld=IsInputKeyDown(EKeys::A), RightHeld=IsInputKeyDown(EKeys::D);
    const float R=LeftHeld && RightHeld ? LastStrafe : int(RightHeld)-int(LeftHeld);
    P->Forward(F);
    P->Right(R);
    if (P->Hopping && !IsInputKeyDown(EKeys::SpaceBar)) P->Release();
}


void ARelayPC::UpdateRotation(float DeltaTime)
{
    const auto* P=Cast<ARunner>(GetPawn());
    if (!Menu() && (!P || P->HP>0)) Super::UpdateRotation(DeltaTime);
}

double Relay::FStrafe::Advance(double Lateral, double Dt, bool Ground)
{
    if (Dt<=SMALL_NUMBER) return 0.;
    if (FMath::Abs(Lateral)>.45)
    {
        const int Next=Lateral>0 ? 1 : -1;
        if (Direction && Direction!=Next) BrakeLeft=Ground ? .077 : .055;
        Direction=Next;
        Idle=0.;
    }
    else
    {
        // Allow a short gap between lifting one key and pressing the other.
        Idle+=Dt;
        if (Idle>.070) Direction=0;
    }
    const double Braking=FMath::Min(BrakeLeft,Dt);
    BrakeLeft-=Braking;
    return Braking/Dt;
}

// Both peers infer a switch from movement input. Rewind the short history
// before replaying a client move without sending a client-supplied boost.
class FRelaySavedMove final : public FSavedMove_Character
{
    Relay::FStrafe Before;
public:
    void SetMoveFor(ACharacter* C, float Dt, const FVector& Input, FNetworkPredictionData_Client_Character& Data) override
    {
        FSavedMove_Character::SetMoveFor(C,Dt,Input,Data);
        Before=CastChecked<URelayMovement>(C->GetCharacterMovement())->Strafe;
    }
    void PrepMoveFor(ACharacter* C) override
    {
        FSavedMove_Character::PrepMoveFor(C);
        CastChecked<URelayMovement>(C->GetCharacterMovement())->Strafe=Before;
    }
};

class FRelayPrediction final : public FNetworkPredictionData_Client_Character
{
public:
    using FNetworkPredictionData_Client_Character::FNetworkPredictionData_Client_Character;
    FSavedMovePtr AllocateNewMove() override { return FSavedMovePtr(new FRelaySavedMove()); }
};

FNetworkPredictionData_Client* URelayMovement::GetPredictionData_Client() const
{
    if (!ClientPredictionData)
        const_cast<URelayMovement*>(this)->ClientPredictionData=new FRelayPrediction(*this);
    return ClientPredictionData;
}

void URelayMovement::UpdateCharacterStateBeforeMovement(float Dt)
{
    Super::UpdateCharacterStateBeforeMovement(Dt);
    LandedThisMove=false;
    const auto* Runner=Cast<ARunner>(CharacterOwner);
    const auto* State=GetWorld()->GetGameState<ARelayState>();
    const double NewScale=Runner && State ? Runner->Pace(State->Now()) : 1.;
    // Slow horizontal momentum once on entering Guard or leaving Surge.
    // Never amplify a launch when a slowdown wears off.
    if (NewScale<PaceScale)
    {
        Velocity.X*=NewScale/PaceScale;
        Velocity.Y*=NewScale/PaceScale;
    }
    PaceScale=NewScale;
    // Use the rotation at the previous movement update, not mouse pixels per render frame.
    // The autonomous client and server both receive the view rotation with the move.
    TurnRate = Dt > SMALL_NUMBER && CharacterOwner ?
        FMath::FindDeltaAngleDegrees(GetLastUpdateRotation().Yaw,CharacterOwner->GetActorRotation().Yaw)/Dt : 0.;
    const double Lateral=CharacterOwner ? (Acceleration.GetSafeNormal2D() | CharacterOwner->GetActorRightVector()) : 0.;
    BrakeFraction=Strafe.Advance(Lateral,Dt,IsMovingOnGround());
}

bool URelayMovement::CanDelaySendingMove(const FSavedMovePtr& NewMove)
{
    // Do not merge away a turn or a landing boundary during client prediction.
    return !IsFalling() && !LandedThisMove && !Strafe.Direction && FMath::Abs(TurnRate)<4. &&
        Super::CanDelaySendingMove(NewMove);
}

void URelayMovement::SetPostLandedPhysics(const FHitResult& Hit)
{
    Super::SetPostLandedPhysics(Hit);
    // PhysFalling may run PhysWalking for a fraction of this same move. Give the
    // next jump a chance to start before applying any ground friction.
    LandedThisMove=true;
}

// A low plinth or an uphill lip can add lift if crossed at running speed.
// Probe at takeoff so the saved move and its server replay use the same geometry.
bool URelayMovement::DoJump(bool bReplayingMoves, float DeltaTime)
{
    const bool Running=IsMovingOnGround() && Velocity.Size2D()>680 && (Velocity | Acceleration)>0;
    // DoJump clears CurrentFloor. At the leading edge of a step the capsule
    // can already be supported while a ray through its centre still sees the floor below.
    const bool Supported=Running && CurrentFloor.IsWalkableFloor();
    const double SupportZ=CurrentFloor.HitResult.ImpactPoint.Z;
    if (!Super::DoJump(bReplayingMoves,DeltaTime)) return false;
    if (!Running) return true;
    const FVector Feet=UpdatedComponent->GetComponentLocation()-
        FVector::UpVector*CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    // Probe the last 85 ms of approach. Some jump paths pass a zero delta
    // and client and server may replay different numbers of frames.
    const FVector Across=Velocity.GetSafeNormal2D()*FMath::Clamp(Velocity.Size2D()*.085,65.,110.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayTakeoff),false,CharacterOwner);
    FHitResult Front, Back;
    const auto Sample=[&](FHitResult& Out,FVector At)
    {
        return GetWorld()->LineTraceSingleByChannel(Out,At+FVector(0,0,40),At-FVector(0,0,45),
            ECC_WorldStatic,Query) && IsWalkable(Out);
    };
    if (Sample(Front,Feet) && Sample(Back,Feet-Across))
    {
        const double Top=Supported ? FMath::Max(SupportZ,Front.ImpactPoint.Z) : Front.ImpactPoint.Z;
        const double Rise=Top-Back.ImpactPoint.Z;
        if (Rise>=10 && Rise<=38)
            Velocity.Z+=FMath::Clamp(Rise*2.7,42.,61.);
    }
    return true;
}

namespace
{
    constexpr double EdgeLift=72.; // Keep the glancing jump near 2.07 m with the stronger gravity.
}

void URelayMovement::PhysFalling(float Dt, int32 Iterations)
{
    // Apply after UE has replaced velocity with the slide along the wall.
    // The flag is local to this physics step, including during network replay.
    TouchedLip=false;
    Super::PhysFalling(Dt,Iterations);
    if (TouchedLip && IsFalling() && Velocity.Z>0.) Velocity.Z+=EdgeLift;
}

void URelayMovement::HandleImpact(const FHitResult& Hit,float TimeSlice,const FVector& MoveDelta)
{
    Super::HandleImpact(Hit,TimeSlice,MoveDelta);
    if (!HasValidData() || !IsFalling() || Hit.bStartPenetrating ||
        !Hit.GetComponent() || Hit.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic ||
        Velocity.Z< -240 || Hit.ImpactNormal.Z<-.05) return;
    const auto* Capsule=CharacterOwner->GetCapsuleComponent();
    const double Half=Capsule->GetScaledCapsuleHalfHeight();
    const double Radius=Capsule->GetScaledCapsuleRadius();
    const FVector At=UpdatedComponent->GetComponentLocation();
    const FVector Foot=At-FVector(0,0,Half);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRim),false,CharacterOwner);
    FHitResult Rim;
    if (Velocity.Z>300)
    {
        // Glance along a reachable edge just after takeoff. Require both the
        // lower floor and a walkable top, excluding tall walls and head-on hits.
        const FVector Normal=Hit.ImpactNormal.GetSafeNormal2D();
        const double Into=-(Normal | Velocity.GetSafeNormal2D());
        if (TouchedLip || Velocity.Z<.72*JumpZVelocity || Into<.18 || Into>.84 ||
            Velocity.Size2D()<680 || FMath::Abs(Hit.ImpactNormal.Z)>.15) return;
        FHitResult Ground;
        if (!GetWorld()->LineTraceSingleByChannel(Ground,Foot+FVector(0,0,8),Foot-FVector(0,0,105),
            ECC_WorldStatic,Query) || !IsWalkable(Ground)) return;
        const double Height=Foot.Z-Ground.ImpactPoint.Z;
        const double TwiceG=-2.*GetGravityZ();
        // Reject an already boosted trajectory (including an uphill takeoff).
        if (TwiceG<=0. || Height+(FMath::Square(Velocity.Z)-FMath::Square(double(JumpZVelocity)))/TwiceG>7.) return;
        const FVector Edge(Hit.ImpactPoint.X,Hit.ImpactPoint.Y,Ground.ImpactPoint.Z);
        const FVector Inside=Edge-Normal*6.;
        const double Reach=FMath::Square(double(JumpZVelocity)+EdgeLift)/TwiceG+15.;
        TouchedLip=GetWorld()->LineTraceSingleByChannel(Rim,Inside+FVector(0,0,Reach),
            Inside+FVector(0,0,Height+3),ECC_WorldStatic,Query) && IsWalkable(Rim);
        return;
    }
    // A shallow rim near the apex can actually support the feet.
    const FVector Dir=Acceleration.GetSafeNormal2D();
    if (Dir.IsNearlyZero() || (Dir | Hit.Normal)>-.22) return;
    const FVector Probe=Foot+Dir*(Radius+5);
    if (!GetWorld()->LineTraceSingleByChannel(Rim,Probe+FVector(0,0,53),Probe,ECC_WorldStatic,Query) ||
        !IsWalkable(Rim)) return;
    const double Rise=Rim.ImpactPoint.Z-Foot.Z;
    if (Rise<2 || Rise>51) return;
    FScopedMovementUpdate Step(UpdatedComponent,EScopedUpdate::DeferredUpdates);
    FHitResult Block;
    const FQuat Facing=UpdatedComponent->GetComponentQuat();
    SafeMoveUpdatedComponent(FVector(0,0,Rise+3),Facing,true,Block);
    if (!Block.bBlockingHit)
    {
        SafeMoveUpdatedComponent(Dir*(Radius+5),Facing,true,Block);
        FFindFloorResult Top;
        FindFloor(UpdatedComponent->GetComponentLocation(),Top,false);
        if (Top.IsWalkableFloor() && Top.FloorDist<5 && Top.HitResult.ImpactPoint.Z>=Rim.ImpactPoint.Z-2)
        {
            ProcessLanded(Top.HitResult,0.f,0);
            return;
        }
    }
    Step.RevertMove();
}

// Changes of direction trade a little excess speed for steering, then
// rebuild it while the player turns with the strafe. Rates are degrees/s.
FVector Relay::MoveFlat(FVector Flat, FVector Wish, double ViewYaw, double TurnRate, double Dt, double Run,
    bool Ground, double BrakeFraction)
{
    const double Speed=Flat.Size2D();
    if (Wish.IsNearlyZero())
        return Ground ? Flat.GetSafeNormal2D()*FMath::Max(0.,Speed-14600.*Dt) : Flat;

    const FVector Forward=FRotator(0,ViewYaw,0).Vector();
    const double Side=Forward.X*Wish.Y-Forward.Y*Wish.X;
    const double Along=Wish|Forward;
    const bool Lateral=FMath::Abs(Side)>.45;
    const double Rate=Lateral && Along>-.35 ? TurnRate*FMath::Sign(Side) : 0.;
    // Sustained, coordinated sweeps around 350 degrees/s are common in play.
    // Fade out isolated snaps above this range, not normal fast turns.
    const double Sweep=FMath::Clamp((Rate-4.)/96.,0.,1.)*(1.-FMath::SmoothStep(420.,480.,Rate));
    const double Heading=Flat.Rotation().Yaw;
    const double Lead=FMath::FindDeltaAngleDegrees(Heading,ViewYaw)*FMath::Sign(Side);
    const double Drive=FMath::Sqrt(Sweep)*(1.-FMath::SmoothStep(36.,68.,Lead));
    // W plus a side key is a forward jump with a correction. Give forward
    // priority in air without changing the speed, yaw gain or pure A/D steering.
    if (!Ground && Lateral && Along>.45)
        Wish=(Forward*Along+FVector(-Forward.Y,Forward.X,0)*Side*.42).GetSafeNormal2D();
    const double Projection=Flat|Wish;
    const double Brake=Dt*BrakeFraction;
    const double Transfer=FMath::Lerp(.25,1.,FMath::SmoothStep(50.,300.,Rate));
    // At full effort lose about 5% over 55 ms in air or 9.5% over 77 ms
    // on the ground. Only the excess above running pace can be spent here.
    const double Carry=FMath::Max(Run,Speed*FMath::Exp(-(Ground ? 1.30 : .93)*Brake*Transfer));
    const auto SteerTowards=[&](double DegreesPerSecond,double NewSpeed)
    {
        const double Delta=FMath::FindDeltaAngleDegrees(Heading,Wish.Rotation().Yaw);
        const double Arc=DegreesPerSecond*(Dt-.3*Brake*Sweep);
        return Flat.RotateAngleAxis(FMath::Clamp(Delta,-Arc,Arc),FVector::UpVector)*(NewSpeed/Speed);
    };
    if (Ground)
    {
        const double Limit=Run*(1.+.32*Drive);
        const double Target=Carry>Limit ? FMath::Max(Limit,Carry-Run*Dt*1.35) :
            FMath::Min(Limit,Carry+Run*1.35*Drive*(Dt-Brake));
        if (Speed<Run-1. || Projection<-.7*Speed)
            return Flat+(Wish*Target-Flat).GetClampedToMaxSize(Run*8.*Dt);
        const double Turn=FMath::Clamp(.88*Rate,150.,360.);
        return SteerTowards(FMath::Lerp(460.,Turn,FMath::Min(1.,Sweep*4.)),Target);
    }

    // True reversals brake through zero. A short lateral correction instead
    // redirects momentum immediately, even when the player holds the view still.
    const double Push=(Lateral ? 4050. : 3680.)*Dt;
    if (Speed<Run*.65 || Projection<-.84*Speed)
        return Flat+(Wish*Run-Flat).GetClampedToMaxSize(Push);
    const double Cruise=Speed<Run ? FMath::Min(Run,Speed+Push) : Carry;
    const double Thrust=Run*FMath::Lerp(1.16,.64,FMath::SmoothStep(1.,1.28,Speed/Run));
    const double Gain=FMath::Min(Thrust*Drive*(Dt-Brake),FMath::Max(0.,StrafeLimit-Cruise));
    // Above base pace, keep lateral acceleration close to 40.5 m/s^2.
    const double FastTurn=FMath::Clamp(FMath::RadiansToDegrees(4050./Speed),136.,172.);
    const double Turn=FMath::Lerp(136.,FastTurn,FMath::SmoothStep(60.,300.,Rate));
    const double Steer=FMath::Lerp(Lateral ? 202. : 158.,Turn,FMath::Min(1.,Sweep*4.));
    return SteerTowards(Steer,Cruise+Gain);
}

void URelayMovement::CalcVelocity(float Dt, float Friction, bool bFluid, float Braking)
{
    if (!HasValidData() || bFluid || HasAnimRootMotion() || (!IsFalling() && !IsMovingOnGround()))
    {
        Super::CalcVelocity(Dt, Friction, bFluid, Braking);
        return;
    }
    if (LandedThisMove && IsMovingOnGround()) return;
    const auto* Pilot=Cast<ARunner>(CharacterOwner);
    const bool Duck=IsCrouching() && IsMovingOnGround();
    const double Run=Duck ? MaxWalkSpeedCrouched : BaseSpeed(Pilot ? Pilot->Kit : Eagle);
    // Run the same steering model in normal-speed units, including crouch and air control.
    FVector Flat(Velocity.X/PaceScale,Velocity.Y/PaceScale,0);
    if (Duck) Flat=Flat.GetClampedToMaxSize(Run);
    Flat=MoveFlat(Flat,Acceleration.GetSafeNormal2D(),CharacterOwner->GetActorRotation().Yaw,
        Duck ? 0. : TurnRate,Dt,Run,IsMovingOnGround(),BrakeFraction);
    Velocity.X=Flat.X*PaceScale;
    Velocity.Y=Flat.Y*PaceScale;
}

ARunner::ARunner(const FObjectInitializer& Init) :
    Super(Init.SetDefaultSubobjectClass<URelayMovement>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick = true;
    SetReplicates(true);
    SetNetUpdateFrequency(60);
    bAlwaysRelevant = true;
    bUseControllerRotationYaw = true;
    ResetRounds();
    GetCapsuleComponent()->InitCapsuleSize(40, 90);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::Disabled;
    auto* M = GetCharacterMovement();
    M->GetNavAgentPropertiesRef().bCanCrouch=true;
    M->SetCrouchedHalfHeight(60.f);
    M->MaxWalkSpeedCrouched=460.f;
    M->GravityScale = 1.60f;
    M->JumpZVelocity = 750; // Slightly shorter airtime, still clears the inner shelf.
    M->MaxWalkSpeed = 2180;
    M->MaxAcceleration = 13300;
    M->AirControl = 1.f;
    M->FallingLateralFriction = 0;
    M->BrakingDecelerationFalling = 0;
    M->MaxStepHeight = 46;
    M->bOrientRotationToMovement = false;
    Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eyes->SetupAttachment(GetRootComponent());
    Eyes->SetRelativeLocation(FVector(0,0,ViewOffset()));
    Eyes->bUsePawnControlRotation = true;
    Eyes->FieldOfView = 103;
}

void ARunner::OnStartCrouch(float Adjust, float Scaled)
{
    Super::OnStartCrouch(Adjust,Scaled);
    Eyes->SetRelativeLocation(FVector(0,0,ViewOffset()));
}

void ARunner::OnEndCrouch(float Adjust, float Scaled)
{
    Super::OnEndCrouch(Adjust,Scaled);
    Eyes->SetRelativeLocation(FVector(0,0,ViewOffset()));
}

void ARunner::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        ShotRandom.GenerateNewSeed();
        AuraRandom.GenerateNewSeed();
    }
    if (GetNetMode() != NM_DedicatedServer) BuildModel();
}

void ARunner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARunner, ID);
    DOREPLIFETIME(ARunner, Original);
    DOREPLIFETIME(ARunner, Replica);
    DOREPLIFETIME(ARunner, SparkUntil);
    DOREPLIFETIME(ARunner, PowerMode);
    DOREPLIFETIME(ARunner, Alias);
    DOREPLIFETIME(ARunner, Side);
    DOREPLIFETIME(ARunner, Hero);
    DOREPLIFETIME(ARunner, NextHero);
    DOREPLIFETIME(ARunner, HP);
    DOREPLIFETIME(ARunner, Armor);
    DOREPLIFETIME(ARunner, Kills);
    DOREPLIFETIME(ARunner, Falls);
    DOREPLIFETIME(ARunner, Wins);
    DOREPLIFETIME(ARunner, Kit);
    DOREPLIFETIME_CONDITION(ARunner, FocusAt, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARunner, Rounds, COND_OwnerOnly);
    DOREPLIFETIME(ARunner, ReloadEnd);
    DOREPLIFETIME(ARunner, Charge);
    DOREPLIFETIME(ARunner, SkillAt);
    DOREPLIFETIME(ARunner, UltEnd);
    DOREPLIFETIME(ARunner, CopyUntil);
    DOREPLIFETIME(ARunner, AuraUntil);
    DOREPLIFETIME_CONDITION(ARunner, JackpotHits, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARunner, DuelOpponent, COND_OwnerOnly);
    DOREPLIFETIME(ARunner, ReturnAt);
    DOREPLIFETIME(ARunner, DiedAt);
    DOREPLIFETIME(ARunner, FallDistance);
    DOREPLIFETIME(ARunner, ProtectedUntil);
    DOREPLIFETIME(ARunner, Anchor);
    DOREPLIFETIME(ARunner, AnchorUntil);
    DOREPLIFETIME(ARunner, Bot);
}

double ARunner::FloorDrop(float Age) const
{
    // Match the fall of the visible body without moving the disabled pawn.
    return FMath::Min(FMath::Max(0.,FallDistance-90.-PoseOffset()),784.*Age*Age);
}

void ARunner::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
    Super::CalcCamera(Dt, Out);
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    const auto* PC = Cast<ARelayPC>(GetController());
    if (S->Phase == Lobby)
    {
        const FVector Views[] = {{-3230,-2050,1740},{-2240,-1880,1530},{-2780,1170,1260},
            {-3520,-1920,1820},{-1730,-1910,1530},{-5550,-3460,2540}};
        static_assert(UE_ARRAY_COUNT(Views)==ArenaCount);
        Out.Location=Views[S->Arena];
        Out.Rotation=((S->Arena ? FVector(100,-810,75) : FVector(1200,-1830,1420))-Out.Location).Rotation();
        if (S->Arena==LostFort) Out.Rotation=(FVector(2100,-294,930)-Out.Location).Rotation();
        if (S->Arena==Caldera) Out.Rotation=(FVector(770,380,609)-Out.Location).Rotation();
        Out.FOV=82;
    }
    else if (HP<=0 && (!PC || !PC->Menu()) && DiedAt>=0)
    {
        SetPerspective(true);
        const float Age=DeathAge(S->Now());
        const double Fall=FMath::SmoothStep(0.,.78,double(Age));
        const auto Facing=GetActorRotation();
        const FVector Center=GetActorLocation()+Facing.RotateVector(FVector(-36*Fall,0,
            11-55*Fall+PoseOffset()-FMath::Min(550.,FloorDrop(Age))));
        const FVector Offset=Facing.RotateVector(FVector(-182-62*Fall,179,93+95*Fall));
        // Prefer the shoulder view. In a corner try the opposite shoulder and then overhead.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayDeathView),false,this);
        double Best=-1.;
        for (auto Direction : {Offset, FVector(-Offset.X,-Offset.Y,Offset.Z), FVector(0,0,290)})
        {
            FHitResult Contact;
            const bool Blocked=GetWorld()->SweepSingleByObjectType(Contact,Center,Center+Direction,FQuat::Identity,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(12),Query);
            const double Space=Blocked ? Contact.Distance : Direction.Size();
            if (Space>Best)
            {
                Out.Location=Blocked ? Contact.Location : Center+Direction;
                Best=Space;
            }
            if (Best>210) break;
        }
        Out.Rotation=(Center-Out.Location).Rotation();
        Out.FOV=78;
    }
    else if ((PC && PC->Menu()) || S->Phase == Results || HP <= 0)
    {
        const double T = GetWorld()->GetTimeSeconds() * .047;
        const double Arc = HP <= 0 && S->Phase == Live ? T : .4 + .12*FMath::Sin(T);
        Out.Location = FVector(-2980*FMath::Cos(Arc), -2630*FMath::Sin(Arc), HP <= 0 ? 1640 : 1050);
        Out.Rotation = (FVector(80, HP <= 0 ? 0 : -575, 620) - Out.Location).Rotation();
        Out.FOV = 83;
    }
    else
    {
        if (Teams(S->Rule) && TeamOutline)
            Out.PostProcessSettings.AddBlendable(TeamOutline.Get(),1.f);
        if (PC && PC->ThirdPerson)
        {
            FHitResult HitResult;
            const auto Begin = Out.Location;
            // Centered chase camera. Orbit above the player for downward aim,
            // without swinging past vertical when the crosshair points at the floor.
            const double Pitch=FRotator::NormalizeAxis(Out.Rotation.Pitch);
            const FRotator Orbit(FMath::Max(Pitch,-64.),Out.Rotation.Yaw,0);
            const auto End = Begin + Orbit.RotateVector(FVector(-620,0,126));
            FCollisionQueryParams Params(SCENE_QUERY_STAT(RelayView),false,this);
            Out.Location = GetWorld()->SweepSingleByChannel(HitResult,Begin,End,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(14),Params) ? HitResult.Location : End;
            const double Arm=FVector::Distance(Out.Location,Begin);
            // Keep the crosshair at the projected firing ray (see Overlay).
            // When the camera is overhead, keep the same yaw as the player.
            Out.Rotation=Orbit;
            Out.Rotation.Pitch-=FMath::RadiansToDegrees(FMath::Atan2(Arm*.199,3600.+Arm*.98));
#if !UE_BUILD_SHIPPING
            // The final pickup review frame puts the carried and floating models side by side.
            static const bool Review=FParse::Param(FCommandLine::Get(),TEXT("RRPickupPreview"));
            if (Review && S->bAuto && GetNetMode()==NM_Standalone)
            {
                const FVector Center=GetActorLocation()+GetActorForwardVector()*145.+FVector(0,0,6);
                Out.Location=Center+GetActorRightVector()*316.+FVector(0,0,43);
                Out.Rotation=(Center-Out.Location).Rotation();
                Out.FOV=86;
            }
#endif
            SetPerspective(FVector::DistSquared(Begin,Out.Location)>95*95);
        }
        else SetPerspective(false);
        Out.FOV += FMath::Max(0.f, float(GetVelocity().Size2D()) - float(RunSpeed))*.004f;
        if (PC && !PC->ThirdPerson)
        {
            // Compress only the viewmodel depth so the barrel stays inside the capsule.
            Out.bUseFirstPersonParameters=true;
            Out.FirstPersonFOV=Out.FOV;
            Out.FirstPersonScale=.36f;
            Out.PerspectiveNearClipPlane=2.f;
        }
    }
}

void ARunner::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Turn", this, &ARunner::Turn);
    Input->BindAxis("Look", this, &ARunner::Look);
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARunner::HeavyDown);
    Input->BindKey(EKeys::RightMouseButton, IE_Released, this, &ARunner::HeavyUp);
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARunner::First);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARunner::Second);
    Input->BindKey(EKeys::Three, IE_Pressed, this, &ARunner::Third);
    Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ARunner::Cycle);
    Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ARunner::Reverse);
    Input->BindKey(EKeys::LeftShift, IE_Pressed, this, &ARunner::Skill);
    Input->BindKey(EKeys::RightShift, IE_Pressed, this, &ARunner::Skill);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ARunner::ReloadKey);
    Input->BindKey(EKeys::Four, IE_Pressed, this, &ARunner::Fourth);
    Input->BindKey(EKeys::Five, IE_Pressed, this, &ARunner::Fifth);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ARunner::OtherPower);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &ARunner::Ultimate);
}

bool ARunner::Active() const
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    auto* PC = Cast<ARelayPC>(GetController());
    return HP > 0 && S && S->Phase == Live && (!PC || !PC->Menu());
}

void ARunner::Forward(float V) { if (Active()) AddMovementInput(GetActorForwardVector(), V); }
void ARunner::Right(float V) { if (Active()) AddMovementInput(GetActorRightVector(), V); }
void ARunner::Turn(float V) { if (auto* C = Cast<ARelayPC>(GetController())) AddControllerYawInput(V * C->Sens); }
void ARunner::Look(float V) { if (auto* C = Cast<ARelayPC>(GetController())) AddControllerPitchInput(V * C->Sens); }
void ARunner::Hop()
{
    Hopping=Active();
    if (Hopping)
    {
        JumpBufferedUntil=GetWorld()->GetTimeSeconds()+.12f;
        UE_LOG(LogTemp,Log,TEXT("RR jump input t=%.3f kit=%d"),GetWorld()->GetTimeSeconds(),Kit);
    }
}
void ARunner::Release() { Hopping = false; StopJumping(); }
void ARunner::FireDown()
{
    if (!Active()) return;
    // JumpBufferedUntil is consumed before a click on the next frame. On a client
    // the reliable fire request may still reach the server before the jump move.
    const bool Jumping=!bIsCrouched && (JumpBufferedUntil>=GetWorld()->GetTimeSeconds() ||
        bPressedJump || (GetCharacterMovement()->IsFalling() && GetVelocity().Z>0));
    if (Jumping || Hopping)
        UE_LOG(LogTemp,Log,TEXT("RR jump click t=%.3f kit=%d rising=%d"),GetWorld()->GetTimeSeconds(),Kit,int(Jumping));
    Trigger(true,false,false,Jumping);
}
void ARunner::FireUp() { Trigger(false,false); }
void ARunner::HeavyDown() { if (Active() && Kit==Blade) Trigger(true,false,true); }
void ARunner::HeavyUp() { Trigger(false,false,true); }
void ARunner::First() { if (Active()) Select(Slots[0]); }
void ARunner::Second() { if (Active()) Select(Slots[1]); }
void ARunner::Third() { if (Active()) Select(Slots[2]); }
void ARunner::Fourth() { if (Active()) Select(Slots[3]); }
void ARunner::Fifth() { if (Active()) Select(Slots[4]); }
void ARunner::ResetRounds()
{
    ReloadEnd=0;
    Rounds.Init(INDEX_NONE,SlotCount);
    Rounds[Eagle]=Magazine[Eagle].Size;
    Rounds[Blade]=0;
}

bool ARunner::Owns(int Choice) const
{
    return Rounds.IsValidIndex(Choice) && Rounds[Choice]>=0;
}

void ARunner::ReloadKey()
{
    if (Active()) Reload();
}

void ARunner::Reload_Implementation()
{
    if (Active()) StartReload();
}

void ARunner::StartReload()
{
    if (!HasAuthority() || HP<=0 || ReloadEnd>0 || Kit==Blade || !Owns(Kit) ||
        Rounds[Kit]>=Magazine[Kit].Size) return;
    CancelShot();
    ReloadEnd=GetWorld()->GetGameState<ARelayState>()->Now()+Magazine[Kit].Seconds;
    ForceNetUpdate();
}

float ARunner::ReloadProgress(float Clock) const
{
    if (ReloadEnd<=0 || Kit==Blade) return 0.f;
    return FMath::Clamp(1.f-(ReloadEnd-Clock)/Magazine[Kit].Seconds,0.f,1.f);
}

// Switching or borrowing equipment cancels the animation without filling the old magazine.
void ARunner::Equip(int Choice)
{
    Kit=Choice;
    ReloadEnd=0;
    CancelShot();
    HeavyHeld=false;
    if (Choice!=Blade && Rounds[Choice]==0) StartReload();
}
void ARunner::ScrollKit(int Direction)
{
    if (!Active()) return;
    int Index=0;
    while (Index<SlotCount && Slots[Index]!=Kit) ++Index;
    for (int StepIndex=1; StepIndex<SlotCount; ++StepIndex)
    {
        const int Next=Slots[(Index+StepIndex*Direction+SlotCount)%SlotCount];
        if (Owns(Next)) { Select(Next); return; }
    }
}
void ARunner::Cycle() { ScrollKit(1); }
void ARunner::Reverse() { ScrollKit(-1); }
void ARunner::OtherPower() { if (Active()) Alternative(); }
void ARunner::ResetControls_Implementation()
{
    MessageUntil=-1;
    HurtAt=-10;
    BlockUntil=SaveUntil=0;
    Received=0;
    HintKit=INDEX_NONE;
    JumpBufferedUntil=-1;
    Release();
    if (auto* C = Cast<ARelayPC>(Controller)) C->FlushPressedKeys();
}
void ARunner::Skill() { if (Active()) Ability(false); }
void ARunner::Ultimate() { if (Active()) Ability(true); }
void ARunner::Trigger_Implementation(bool Down, bool Cancel, bool Heavy, bool WithJump)
{
    if (Cancel)
    {
        HeavyHeld=Firing=false;
        CancelShot();
        return;
    }
    if (Heavy) HeavyHeld=Down && Kit==Blade && Active();
    else Firing=Down && Active();
    if (!Down || (Heavy ? !HeavyHeld : !Firing)) return;
    const float Clock=GetWorld()->GetGameState<ARelayState>()->Now();
    // Buffer a single tap across the tail of recovery. Releasing stops automatic fire
    // but does not erase the tap. Equipping, death, menu and focus loss cancel it.
    const float ReadyAt=FMath::Max(FireAt,ReloadEnd);
    if (Kit==Eagle) Firing=false;
    // Slow weapons can still be cycling when the next jump starts. Keep at most
    // one tap during ascent. The server still enforces the full reload and cadence.
    const bool Rising=GetCharacterMovement()->IsFalling() && GetVelocity().Z>0;
    const float Window=(WithJump || Rising) && (Kit==Orb || Kit==Fan) ? .32f : .15f;
    if (ReadyAt>Clock+Window)
    {
        UE_LOG(LogTemp,Log,TEXT("RR shot blocked kit=%d wait=%.3f reload=%d jump=%d"),Kit,ReadyAt-Clock,int(ReloadEnd>0),int(WithJump));
        return;
    }
    if (Kit==Orb || ReadyAt>Clock || ReloadEnd>0)
    {
        QueuedUntil=FMath::Max(Clock,ReadyAt)+.15f;
        QueuedHeavy=Heavy;
        WaitForLiftUntil=Kit==Orb && WithJump && !Rising ? Clock+.12f : -1;
        return;
    }
    Shoot(Heavy);
}

void ARunner::Select_Implementation(int32 Choice)
{
    if (!Active()) return;
    if (Owns(Choice) && Kit!=Choice) Equip(Choice);
}

void ARunner::ChooseHero_Implementation(int32 Choice)
{
    if (Choice < 0 || Choice >= HeroCount) return;
    NextHero = Choice;
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (S && (S->Phase == Lobby || S->Phase == Ready)) Hero = Choice;
    NotifyPilot(3, Choice);
}

// Borrowing the loadout and spending its one charge have independent clocks.
void ARunner::EndUltimate()
{
    UltEnd=0;
    PowerMode=0;
    JackpotHits=0;
}

void ARunner::UpdatePowers(float Clock)
{
    if (CopyUntil>0 && Clock>=CopyUntil) ClearPower();
    else if (PowerMode && Clock>=UltEnd) EndUltimate();
}

void ARunner::ClearPower()
{
    EndUltimate();
    if (CopyUntil<=0) return;
    EndDuel();
    Hero=2;
    CopyUntil=0;
    Charge=0;
    AuraUntil=SkillAt=AnchorUntil=0;
    Rounds=MoveTemp(SavedRounds);
    Equip(SavedKit);
    ForceNetUpdate();
}

void ARunner::RemoveCopy()
{
    if (!Replica) return;
    auto* AI=GetController();
    Destroy();
    if (IsValid(AI)) AI->Destroy();
}

void ARunner::Alternative_Implementation()
{
    auto* S=GetWorld()->GetGameState<ARelayState>();
    UpdatePowers(S->Now());
    if (!Active() || Replica || Charge<100 || PowerMode) return;
    const float Clock=S->Now();
    const auto Here=GetActorLocation();
    // Instant ultimates (including Kite's wave) must cancel before dealing damage.
    if (Hero!=2) EndDuel();
    if (Hero==RollHero)
    {
        PowerMode=Insurance;
        UltEnd=Clock+7.f;
        ForceNetUpdate();
    }
    else if (Hero==Asher)
    {
        PowerMode=AsherSurge;
        UltEnd=Clock+AsherDuration;
        ForceNetUpdate();
    }
    else if (Hero==2)
    {
        const auto Eye=Here+FVector(0,0,ViewOffset());
        const auto Aim=GetControlRotation().Vector();
        double Best=.983;
        ARunner* Mark=nullptr;
        for (auto* P : S->Roster())
        {
            if (!Foe(P) || P->Hero==2) continue;
            const auto Gap=P->GetActorLocation()-Eye;
            const double Dot=Gap.GetSafeNormal()|Aim;
            if (Dot<=Best) continue;
            FCollisionQueryParams Sight(SCENE_QUERY_STAT(RelayCopy),false,this);
            Sight.AddIgnoredActor(P);
            if (GetWorld()->LineTraceTestByChannel(Eye,P->GetActorLocation(),ECC_Visibility,Sight)) continue;
            Mark=P;
            Best=Dot;
        }
        if (!Mark) { NotifyPilot(4,0); return; }
        EndDuel();
        SavedKit=Kit;
        SavedRounds=Rounds;
        Hero=Mark->Hero;
        Rounds=Mark->Rounds;
        Equip(Mark->Kit);
        SkillAt=AnchorUntil=0;
        CopyUntil=Clock+CopySeconds;
        Charge=100;
        ForceNetUpdate();
        Effect(Here,Here,Power);
        return;
    }
    else if (Hero==0)
    {
        // Lift nearby enemies and clear the landing area.
        for (auto* P : S->Roster(true))
        {
            if (!Foe(P) || P->ProtectedUntil>Clock) continue;
            auto Gap=P->GetActorLocation()-Here;
            if (Gap.Size()>1000) continue;
            FCollisionQueryParams Sight(SCENE_QUERY_STAT(RelayGust),false,this);
            Sight.AddIgnoredActor(P);
            if (GetWorld()->LineTraceTestByChannel(Here,P->GetActorLocation(),ECC_Visibility,Sight)) continue;
            P->LaunchCharacter(Gap.GetSafeNormal2D()*1750+FVector(0,0,920),true,true);
            P->Hit(45,this,false,DamageKind::Other,{WaveKill,true});
        }
        LaunchCharacter(FVector(0,0,1320),false,true);
    }
    else
    {
        if (AnchorUntil>Clock) TeleportTo(Anchor,GetActorRotation());
        AnchorUntil=SkillAt=0;
        Armor=FMath::Max(Armor,100);
    }
    if (CopyUntil>0 && UltEnd>CopyUntil) UltEnd=CopyUntil;
    Charge=0;
    ForceNetUpdate();
    Effect(GetActorLocation(),GetActorLocation(),6);
}

void ARunner::Ability_Implementation(bool Ult)
{
    if (!Active() || Replica) return;
    const float Clock = GetWorld()->GetGameState<ARelayState>()->Now();
    UpdatePowers(Clock);
    if (Ult)
    {
        if (Charge < 100 || Clock < UltEnd) return;
        if (Hero==2)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
            auto* P=GetWorld()->SpawnActor<ARunner>(GetActorLocation(),GetActorRotation(),Params);
            if (!P) return;
            P->Original=this;
            P->Replica=P->Bot=true;
            P->Side=Side;
            P->Hero=P->NextHero=Hero;
            P->Alias=Alias+TEXT(" / II");
            P->Rounds=Rounds;
            P->Equip(Kit);
            P->UltEnd=Clock+16;
            P->SpawnDefaultController();
            if (!P->GetController()) { P->RemoveCopy(); return; }
            P->LaunchCharacter(GetActorRightVector()*950+FVector(0,0,420),true,true);
        }
        EndDuel();
        Charge=0;
        JackpotHits=0;
        PowerMode=Hero==Asher ? AsherGuard : Hero==RollHero ? Jackpot : 1;
        UltEnd=Clock+(Hero==Asher ? AsherDuration : Hero==2 ? 16 : Hero==1 ? 5 : 6);
        if (CopyUntil>0 && UltEnd>CopyUntil) UltEnd=CopyUntil;
        if (Hero!=Asher && Hero!=RollHero) SkillAt=0;
        ForceNetUpdate();
        Effect(GetActorLocation(),GetActorLocation(),6);
        return;
    }
    if (Clock < SkillAt) return;
    if (Hero==RollHero)
    {
        AuraUntil=Clock+AuraSeconds;
        SkillAt=Clock+AuraCooldown;
        ForceNetUpdate();
    }
    else if (Hero==Asher)
    {
        TryDuel(Clock);
    }
    else if (Hero==2)
    {
        // Twin can trade places with a living double, otherwise sidestep.
        ARunner* Copy=nullptr;
        for (auto* P : GetWorld()->GetGameState<ARelayState>()->Roster(true))
            if (P->Original==this) Copy=P;
        if (Copy)
        {
            const auto Old=GetActorLocation();
            if (!TeleportTo(Copy->GetActorLocation(),GetActorRotation())) return;
            Copy->TeleportTo(Old,Copy->GetActorRotation());
        }
        else
        {
            const int Sign=(GetLastMovementInputVector()|GetActorRightVector())<0 ? -1 : 1;
            LaunchCharacter(GetActorRightVector()*Sign*1650+FVector(0,0,220),true,true);
        }
        SkillAt=Clock+4;
    }
    else if (Hero == 0)
    {
        auto D = GetLastMovementInputVector().GetSafeNormal2D();
        if (D.IsNearlyZero()) D = GetActorForwardVector();
        LaunchCharacter(D*1800 + FVector(0,0,310), true, true);
        SkillAt = Clock + (UltEnd > Clock ? .65f : 4.f);
    }
    else if (AnchorUntil > Clock)
    {
        if (!TeleportTo(Anchor, GetActorRotation())) return;
        AnchorUntil = 0;
        SkillAt = Clock + 6.f;
    }
    else
    {
        Anchor = GetActorLocation();
        AnchorUntil = Clock + 5;
        SkillAt = Clock + .3f;
    }
    Effect(GetActorLocation(), GetActorLocation(), 4);
}

void ARunner::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    if (Model) Animate(Dt);
    if (!HasAuthority())
    {
        const auto Wanted = HP > 0 ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision;
        if (GetCapsuleComponent()->GetCollisionEnabled() != Wanted) GetCapsuleComponent()->SetCollisionEnabled(Wanted);
    }
    if (HasAuthority())
    {
        if (Replica && (!IsValid(Original) || !Original->HP || S->Now() >= UltEnd || S->Phase!=Live))
        {
            RemoveCopy();
            return;
        }
        UpdatePowers(S->Now());
        if (ReloadEnd>0 && S->Now()>=ReloadEnd)
        {
            if (HP>0 && Owns(Kit)) Rounds[Kit]=Magazine[Kit].Size;
            ReloadEnd=0;
            ForceNetUpdate();
        }
    }
    if (!Active()) return;
    if (Kit==HintKit) HintKit=INDEX_NONE;
    if (IsLocallyControlled() && !bIsCrouched && (Hopping || JumpBufferedUntil>=GetWorld()->GetTimeSeconds()) &&
        GetCharacterMovement()->IsMovingOnGround())
    {
        JumpBufferedUntil=-1;
        Jump();
    }
    if (!HasAuthority()) return;
    if (AnchorUntil > 0 && S->Now() >= AnchorUntil) { AnchorUntil = 0; SkillAt = S->Now() + 3; }
    if (Bot && S->bTest) return;
    if (Bot) Think(Dt);
    if (!Replica) Pickup();
    const float Clock=S->Now();
    if (SwingUntil>=Clock) ResolveSwing(Clock);
    const bool Tap=QueuedUntil>=Clock;
    const bool Waiting=Tap && Clock<WaitForLiftUntil && GetVelocity().Z<=0;
    const bool Held=(HeavyHeld && Kit==Blade) || (Firing && (Bot || Kit!=Eagle));
    if (!Waiting && !ReloadEnd && (Tap || Held) && Clock>=FireAt)
        Shoot(Tap ? QueuedHeavy : HeavyHeld);
    if (GetActorLocation().Z < -400) { HP = 0; S->Frag(this,this,{FallKill,false}); }
}
