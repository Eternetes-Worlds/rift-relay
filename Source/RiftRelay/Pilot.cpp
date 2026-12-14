#include "Relay.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Camera/CameraComponent.h"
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
    if (IsLocalController()) MouseMode();
}

bool ARelayPC::Menu() const
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    return S && (bSetup || (HasAuthority() && S->Phase == Lobby));
}

bool ARelayPC::InputKey(const FInputKeyEventArgs& Args)
{
    // Do not forward the menu key to the development console.
    if (Args.Key == EKeys::F1 || Args.Key == EKeys::Escape)
    {
        if (Args.Event == IE_Pressed) MenuRequested = true;
        return true;
    }
    if (Args.Event==IE_Pressed && (Args.Key==EKeys::A || Args.Key==EKeys::D))
        LastStrafe=Args.Key==EKeys::A ? -1 : 1;
    return Super::InputKey(Args);
}

void ARelayPC::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    LastStrafe=0;
    if (auto* P = Cast<ARunner>(GetPawn()))
    {
        P->ConsumeMovementInputVector();
        P->JumpBufferedUntil=-1;
        P->Release();
        if (IsLocalController() && P->HasActorBegunPlay()) P->FireUp();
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
    if (!HasAuthority() && Row != 2 && Row < 6) return;
    switch (Row)
    {
        case 0:
            Rule = (Rule + 4 + Dir) % 4;
            Target = Survival(Rule) ? 3 : 15;
            Minutes = Survival(Rule) ? 2 : 5;
            break;
        case 1: Arena = (Arena+5+Dir)%5; break;
        case 2: Hero = (Hero + 3 + Dir) % 3; break;
        case 3: Bots = (Bots + 10 + Dir) % 10; break;
        case 4: Target = FMath::Clamp(Target + Dir, 1, 50); break;
        case 5: Minutes = FMath::Clamp(Minutes + Dir, 1, 15); break;
        case 6: Sens = FMath::Clamp(Sens + 0.1f*Dir, .2f, 4.f); break;
        case 7:
            ConsoleCommand(TEXT("TOGGLE_FULLSCREEN"));
            break;
    }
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
    if (Scale > 0 && GetMousePosition(MX,MY))
    {
        MouseX = MX/Scale - 48;
        MouseY = (MY-H*.5f)/Scale + 372;
        if (MouseX>=0 && MouseX<480)
        {
            if (MouseY>=180 && MouseY<548) Hover = int((MouseY-180)/46);
            if (MouseY>=566 && MouseY<622) Hover = 8;
            if (MouseY>=634 && MouseY<684) Hover = MouseX<240 ? 9 : 10;
        }
        if (Hover>=0 && Hover<8 && (Click || Back || MX!=LastX || MY!=LastY)) Row=Hover;
        LastX=MX; LastY=MY;
    }
    if (Click && Hover==10)
    {
        if (ConfirmExit) UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);
        ConfirmExit=true;
        return;
    }
    if (Click || Back || Hover!=10) ConfirmExit=false;
    if (Press(EKeys::Up) || Press(EKeys::W)) Row = (Row + 7) % 8;
    if (Press(EKeys::Down) || Press(EKeys::S)) Row = (Row + 1) % 8;
    if (Press(EKeys::Left) || Press(EKeys::A)) Change(-1);
    if (Press(EKeys::Right) || Press(EKeys::D)) Change(1);
    if (Hover>=0 && Hover<8)
    {
        if (Click || Back) Change(Back || MouseX<246 ? -1 : 1);
        if (Press(EKeys::MouseScrollUp)) Change(1);
        if (Press(EKeys::MouseScrollDown)) Change(-1);
    }
    const bool Start = (Press(EKeys::Enter) && !IsInputKeyDown(EKeys::LeftAlt) && !IsInputKeyDown(EKeys::RightAlt)) || (Click && Hover==8);
    if (Start || (Click && Hover==9 && bSetup))
    {
        if (Start && HasAuthority())
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(Rule,Bots,Target,Minutes,Hero,Arena);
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
    auto* S = GetWorld()->GetGameState<ARelayState>();
    auto* P = Cast<ARunner>(GetPawn());
    if (!S || !P) return;
    auto Press = [&](FKey K){ return WasInputKeyJustPressed(K); };
    if (MenuRequested || (HasAuthority() && S->Phase==Results && !bSetup && Press(EKeys::Enter)))
    {
        MenuRequested = false;
        if (S->Phase==Lobby && HasAuthority()) { ConfirmExit=false; return; }
        bSetup = !bSetup;
        if (bSetup)
        {
            Hero=P->NextHero;
            if (!HasAuthority()) { Rule=S->Rule; Arena=S->Arena; Target=S->Target; Minutes=S->Minutes; Row=2; }
        }
        MouseMode();
        return;
    }
    if (Menu()!=bShowMouseCursor) MouseMode();
    if (Menu()) { MenuInput(); return; }
    if (Press(EKeys::H)) ThirdPerson=!ThirdPerson;
    if (Press(EKeys::G)) P->ChooseHero((P->NextHero+1)%3);
    if (Press(EKeys::LeftBracket)) Sens = FMath::Max(.2f,Sens-.1f);
    if (Press(EKeys::RightBracket)) Sens = FMath::Min(4.f,Sens+.1f);
    if (!P->Active()) return;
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
    if (!Menu()) Super::UpdateRotation(DeltaTime);
}

void URelayMovement::UpdateCharacterStateBeforeMovement(float Dt)
{
    Super::UpdateCharacterStateBeforeMovement(Dt);
    LandedThisMove=false;
    // Use the rotation at the previous movement update, not mouse pixels per render frame.
    // The autonomous client and server both receive the view rotation with the move.
    TurnRate = Dt > SMALL_NUMBER && CharacterOwner ?
        FMath::FindDeltaAngleDegrees(GetLastUpdateRotation().Yaw,CharacterOwner->GetActorRotation().Yaw)/Dt : 0.;
}

bool URelayMovement::CanDelaySendingMove(const FSavedMovePtr& NewMove)
{
    // Do not merge away a turn or a landing boundary during client prediction.
    return !IsFalling() && !LandedThisMove && Super::CanDelaySendingMove(NewMove);
}

void URelayMovement::SetPostLandedPhysics(const FHitResult& Hit)
{
    Super::SetPostLandedPhysics(Hit);
    // PhysFalling may run PhysWalking for a fraction of this same move. Give the
    // next jump a chance to start before applying any ground friction.
    LandedThisMove=true;
}

// Integrate heading separately from speed. Reversing a strafe must not blend
// two opposite velocity vectors through zero. Collisions still use UE sweeps.
FVector Relay::MoveFlat(FVector Flat, FVector Wish, double ViewYaw, double TurnRate, double Dt, double Run, bool Ground)
{
    const double Speed=Flat.Size2D();
    if (Wish.IsNearlyZero())
        return Ground ? Flat.GetSafeNormal2D()*FMath::Max(0.,Speed-14600.*Dt) : Flat;

    const FVector Forward=FRotator(0,ViewYaw,0).Vector();
    const double SideInput=Forward.X*Wish.Y-Forward.Y*Wish.X;
    const double Along=Wish|Forward;
    const bool Strafe=FMath::Abs(SideInput)>.45 && Along>-.35;
    const double Delta=Speed>1 ? FMath::FindDeltaAngleDegrees(Flat.Rotation().Yaw,Wish.Rotation().Yaw) : 0.;
    const double Angle=FMath::Abs(Delta);
    if (Ground)
    {
        if (Speed<Run-.1) return Wish*FMath::Min(Run,Speed+10800.*Dt);
        // A short, capped push when changing lanes. A held key cannot stack it.
        if (Strafe && Angle>24.)
            return Wish*(Speed+FMath::Min(FMath::Max(0.,Run*1.16-Speed),FMath::Min(74.,Angle*1.25)));
        const double Brake=Strafe ? 135. : 4400.;
        return Wish*FMath::Max(Run,Speed-Brake*Dt);
    }

    if (Speed<1.) return Wish*FMath::Min(Run,3600.*Dt);
    if (Strafe)
    {
        // A/D work alone. During a coordinated sweep, follow the view as well
        // as the lateral input. Count arc length only once per movement step.
        const double SideSign=FMath::Sign(SideInput);
        const double Sweep=FMath::Clamp(SideSign*TurnRate,0.,160.);
        const double AimArc=SideSign*Sweep*Dt;
        const double Offset=FMath::UnwindDegrees(Delta-AimArc);
        const double SteerRate=(Along>.45 ? 78. : 118.)*(1.-.55*Sweep/160.);
        const double Steer=FMath::Clamp(Offset,-SteerRate*Dt,SteerRate*Dt);
        const double AngleGain=FMath::Min(1.,Angle/32.);
        const double Accel=Speed<Run ? 2950. : 320.*AngleGain+2.55*Sweep;
        const double Next=Speed+FMath::Min(Accel*Dt,FMath::Max(0.,StrafeLimit-Speed));
        return Flat.RotateAngleAxis(AimArc+Steer,FVector::UpVector)*(Next/Speed);
    }
    if (Along<-.45 && Angle>100.)
        return Flat+(Wish*FMath::Min(3300.*Dt,Speed+Run));
    // Straight hops keep momentum. W can bring the path back towards the view.
    const double Next=Speed+FMath::Min(2050.*Dt,FMath::Max(0.,Run-Speed));
    return Flat.RotateAngleAxis(FMath::Clamp(Delta,-158.*Dt,158.*Dt),FVector::UpVector)*(Next/Speed);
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
    const auto Flat=MoveFlat(FVector(Velocity.X,Velocity.Y,0),Acceleration.GetSafeNormal2D(),
        CharacterOwner->GetActorRotation().Yaw,TurnRate,Dt,BaseSpeed(Pilot ? Pilot->Kit : Eagle),IsMovingOnGround());
    Velocity.X=Flat.X;
    Velocity.Y=Flat.Y;
}

ARunner::ARunner(const FObjectInitializer& Init) :
    Super(Init.SetDefaultSubobjectClass<URelayMovement>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick = true;
    SetReplicates(true);
    SetNetUpdateFrequency(60);
    bAlwaysRelevant = true;
    bUseControllerRotationYaw = true;
    GetCapsuleComponent()->InitCapsuleSize(40, 90);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::Disabled;
    auto* M = GetCharacterMovement();
    M->GravityScale = 1.86f;
    M->JumpZVelocity = 820;
    M->MaxWalkSpeed = 2180;
    M->MaxAcceleration = 13300;
    M->AirControl = 1.f;
    M->FallingLateralFriction = 0;
    M->BrakingDecelerationFalling = 0;
    M->MaxStepHeight = 46;
    M->bOrientRotationToMovement = false;
    Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eyes->SetupAttachment(GetRootComponent());
    Eyes->SetRelativeLocation(FVector(0,0,66));
    Eyes->bUsePawnControlRotation = true;
    Eyes->FieldOfView = 103;
}

void ARunner::BeginPlay()
{
    Super::BeginPlay();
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
    DOREPLIFETIME(ARunner, Shards);
    DOREPLIFETIME(ARunner, Orbs);
    DOREPLIFETIME(ARunner, Charge);
    DOREPLIFETIME(ARunner, SkillAt);
    DOREPLIFETIME(ARunner, UltEnd);
    DOREPLIFETIME(ARunner, ReturnAt);
    DOREPLIFETIME(ARunner, ProtectedUntil);
    DOREPLIFETIME(ARunner, Anchor);
    DOREPLIFETIME(ARunner, AnchorUntil);
    DOREPLIFETIME(ARunner, Bot);
}

void ARunner::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
    Super::CalcCamera(Dt, Out);
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!S) return;
    const auto* PC = Cast<ARelayPC>(GetController());
    if (S->Phase == Lobby)
    {
        const FVector Views[] = {{-2770,-1520,1210},{-2240,-1880,1530},{-2780,1170,1260},
            {-2520,-1430,2000},{-1730,-1910,1530}};
        Out.Location=Views[S->Arena];
        Out.Rotation=(FVector(100,-810,S->Arena ? 75 : 410)-Out.Location).Rotation();
        Out.FOV=82;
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
        if (PC && PC->ThirdPerson)
        {
            FHitResult HitResult;
            const auto Begin = Out.Location;
            const auto End = Begin + Out.Rotation.RotateVector(FVector(-290,55,47));
            FCollisionQueryParams Params(SCENE_QUERY_STAT(RelayView),false,this);
            Out.Location = GetWorld()->SweepSingleByChannel(HitResult,Begin,End,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(14),Params) ? HitResult.Location : End;
            Out.Rotation = (Begin + Out.Rotation.Vector()*2100 - Out.Location).Rotation();
            SetPerspective(FVector::DistSquared(Begin,Out.Location)>95*95);
        }
        else SetPerspective(false);
        Out.FOV += FMath::Max(0.f, float(GetVelocity().Size2D()) - float(RunSpeed))*.004f;
    }
}

void ARunner::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Turn", this, &ARunner::Turn);
    Input->BindAxis("Look", this, &ARunner::Look);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ARunner::Hop);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ARunner::Release);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARunner::FireDown);
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ARunner::FireUp);
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARunner::First);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARunner::Second);
    Input->BindKey(EKeys::Three, IE_Pressed, this, &ARunner::Third);
    Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ARunner::Cycle);
    Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ARunner::Reverse);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ARunner::Skill);
    Input->BindKey(EKeys::Four, IE_Pressed, this, &ARunner::Fourth);
    Input->BindKey(EKeys::Five, IE_Pressed, this, &ARunner::Fifth);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ARunner::OtherPower);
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
    if (Hopping) JumpBufferedUntil=GetWorld()->GetTimeSeconds()+.12f;
}
void ARunner::Release() { Hopping = false; StopJumping(); }
void ARunner::FireDown() { if (Active()) Trigger(true); }
void ARunner::FireUp() { Trigger(false); }
void ARunner::First() { if (Active()) Select(Slots[0]); }
void ARunner::Second() { if (Active()) Select(Slots[1]); }
void ARunner::Third() { if (Active()) Select(Slots[2]); }
void ARunner::Fourth() { if (Active()) Select(Slots[3]); }
void ARunner::Fifth() { if (Active()) Select(Slots[4]); }
bool ARunner::Owns(int Choice) const
{
    return Choice==Blade || Choice==Eagle || Choice==Pulse || (Choice==Fan && Shards>0) || (Choice==Orb && Orbs>0);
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
    JumpBufferedUntil=-1;
    Release();
    if (auto* C = Cast<ARelayPC>(Controller)) C->FlushPressedKeys();
}
void ARunner::Skill() { if (Active()) Ability(false); }
void ARunner::Ultimate() { if (Active()) Ability(true); }
void ARunner::Trigger_Implementation(bool Down)
{
    Firing = Down && Active();
    if (Firing && GetWorld()->GetGameState<ARelayState>()->Now() >= FireAt) Shoot();
    if (Kit==Eagle) Firing=false;
}
void ARunner::Select_Implementation(int32 Choice)
{
    if (!Active()) return;
    if (Owns(Choice)) Kit = Choice;
}

void ARunner::ChooseHero_Implementation(int32 Choice)
{
    if (Choice < 0 || Choice > 2) return;
    NextHero = Choice;
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (S && (S->Phase == Lobby || S->Phase == Ready)) Hero = Choice;
    NotifyPilot(3, Choice);
}

void ARunner::ClearPower()
{
    if (PowerMode==2 && Hero!=2)
    {
        Hero=2;
        Kit=SavedKit;
        Shards=SavedShards;
        Orbs=SavedOrbs;
        SkillAt=AnchorUntil=0;
    }
    UltEnd=0;
    PowerMode=0;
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
    if (!Active() || Replica || Charge<100 || PowerMode) return;
    const float Clock=S->Now();
    const auto Here=GetActorLocation();
    if (Hero==2)
    {
        const auto Eye=Here+FVector(0,0,66);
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
        SavedKit=Kit;
        SavedShards=Shards;
        SavedOrbs=Orbs;
        Hero=Mark->Hero;
        Kit=Mark->Kit;
        Shards=Mark->Shards;
        Orbs=Mark->Orbs;
        SkillAt=AnchorUntil=0;
        PowerMode=2;
        UltEnd=Clock+7;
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
            P->Hit(45,this);
        }
        LaunchCharacter(FVector(0,0,1320),false,true);
    }
    else
    {
        if (AnchorUntil>Clock) TeleportTo(Anchor,GetActorRotation());
        AnchorUntil=SkillAt=0;
        Armor=100;
    }
    Charge=0;
    Effect(GetActorLocation(),GetActorLocation(),6);
}

void ARunner::Ability_Implementation(bool Ult)
{
    if (!Active() || Replica) return;
    const float Clock = GetWorld()->GetGameState<ARelayState>()->Now();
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
            P->Kit=Kit;
            P->Shards=Shards;
            P->Orbs=Orbs;
            P->UltEnd=Clock+16;
            P->SpawnDefaultController();
            if (!P->GetController()) { P->RemoveCopy(); return; }
            P->LaunchCharacter(GetActorRightVector()*950+FVector(0,0,420),true,true);
        }
        Charge=0;
        PowerMode=1;
        UltEnd=Clock+(Hero==2 ? 16 : Hero==0 ? 6 : 5);
        SkillAt=0;
        Effect(GetActorLocation(),GetActorLocation(),6);
        return;
    }
    if (Clock < SkillAt) return;
    if (Hero==2)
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
        if (PowerMode && S->Now()>=UltEnd) ClearPower();
    }
    if (!Active()) return;
    if (IsLocallyControlled() && (Hopping || JumpBufferedUntil>=GetWorld()->GetTimeSeconds()) &&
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
    if (Firing && (Bot || Kit!=Eagle) && S->Now() >= FireAt) Shoot();
    if (GetActorLocation().Z < -400) { HP = 0; S->Frag(this, this); }
}
