#include "Relay.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

using namespace Relay;

void ARelayPC::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController())
    {
        SetInputMode(FInputModeGameOnly());
        bShowMouseCursor = false;
    }
}

bool ARelayPC::Menu() const
{
    auto* S = GetWorld()->GetGameState<ARelayState>();
    return S && HasAuthority() && (S->Phase == Lobby || bSetup);
}

void ARelayPC::Change(int Dir)
{
    switch (Row)
    {
        case 0:
            Rule = (Rule + 4 + Dir) % 4;
            Target = Survival(Rule) ? 3 : 15;
            Minutes = Survival(Rule) ? 2 : 5;
            break;
        case 1: Hero = 1 - Hero; break;
        case 2: Bots = (Bots + 10 + Dir) % 10; break;
        case 3: Target = FMath::Clamp(Target + Dir, 1, 50); break;
        case 4: Minutes = FMath::Clamp(Minutes + Dir, 1, 15); break;
        case 5: Sens = FMath::Clamp(Sens + 0.1f*Dir, .2f, 4.f); break;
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
    if (HasAuthority() && ((Press(EKeys::F1) && S->Phase != Lobby) || (S->Phase == Results && Press(EKeys::Enter) && !bSetup)))
    {
        bSetup = !bSetup;
        P->FireUp();
        P->Release();
        return;
    }
    if (Menu())
    {
        if (Press(EKeys::Up) || Press(EKeys::W)) Row = (Row + 5) % 6;
        if (Press(EKeys::Down) || Press(EKeys::S)) Row = (Row + 1) % 6;
        if (Press(EKeys::Left) || Press(EKeys::A)) Change(-1);
        if (Press(EKeys::Right) || Press(EKeys::D)) Change(1);
        if (Press(EKeys::Enter))
        {
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(Rule, Bots, Target, Minutes, Hero);
            bSetup = false;
        }
    }
    else
    {
        if (Press(EKeys::H)) P->ChooseHero(1 - P->NextHero);
        if (Press(EKeys::LeftBracket)) Sens = FMath::Max(.2f, Sens - .1f);
        if (Press(EKeys::RightBracket)) Sens = FMath::Min(4.f, Sens + .1f);
    }
}

void ARelayPC::UpdateRotation(float DeltaTime)
{
    if (!Menu()) Super::UpdateRotation(DeltaTime);
}

void URelayMovement::CalcVelocity(float Dt, float Friction, bool bFluid, float Braking)
{
    if (!HasValidData() || bFluid || HasAnimRootMotion() || (!IsFalling() && !IsMovingOnGround()))
    {
        Super::CalcVelocity(Dt, Friction, bFluid, Braking);
        return;
    }
    // Accelerate along the requested direction. Turning in the air can add
    // speed even if the previous horizontal momentum exceeded the run speed.
    FVector Horizontal(Velocity.X, Velocity.Y, 0);
    const bool Air = IsFalling();
    if (!Air)
    {
        double V = Horizontal.Size();
        if (V > 0) Horizontal *= FMath::Max(0., V - FMath::Max(V, 280.) * 7.5 * Dt) / V;
    }
    FVector Wish = Acceleration.GetSafeNormal2D();
    const double Cap = Air ? 395. : 1080.;
    const double Delta = FMath::Clamp(Cap - (Horizontal | Wish), 0., (Air ? 3650. : 13300.) * Dt);
    Horizontal = (Horizontal + Wish * Delta).GetClampedToMaxSize(1840);
    Velocity.X = Horizontal.X;
    Velocity.Y = Horizontal.Y;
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
    M->GravityScale = 1.95f;
    M->JumpZVelocity = 865;
    M->MaxWalkSpeed = 1840;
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
    if (S->Phase == Lobby || (PC && PC->Menu()) || S->Phase == Results || HP <= 0)
    {
        const double T = GetWorld()->GetTimeSeconds() * .047;
        const double Arc = HP <= 0 && S->Phase == Live ? T : .4 + .12*FMath::Sin(T);
        Out.Location = FVector(-2980*FMath::Cos(Arc), -2630*FMath::Sin(Arc), HP <= 0 ? 1640 : 1050);
        Out.Rotation = (FVector(80, HP <= 0 ? 0 : -575, 620) - Out.Location).Rotation();
        Out.FOV = 83;
    }
    else Out.FOV += FMath::Max(0.f, float(GetVelocity().Size2D()) - 1060.f)*.006f;
}

void ARunner::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Run", this, &ARunner::Forward);
    Input->BindAxis("Strafe", this, &ARunner::Right);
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
void ARunner::Hop() { Hopping = true; }
void ARunner::Release() { Hopping = false; StopJumping(); }
void ARunner::FireDown() { if (Active()) Trigger(true); }
void ARunner::FireUp() { Trigger(false); }
void ARunner::First() { Select(Pulse); }
void ARunner::Second() { Select(Fan); }
void ARunner::Third() { Select(Orb); }
void ARunner::Cycle() { if (Kit == Pulse && Shards) Second(); else if (Kit != Orb && Orbs) Third(); else First(); }
void ARunner::Reverse() { if (Kit == Pulse && Orbs) Third(); else if (Kit != Fan && Shards) Second(); else First(); }
void ARunner::Skill() { if (Active()) Ability(false); }
void ARunner::Ultimate() { if (Active()) Ability(true); }
void ARunner::Trigger_Implementation(bool Down)
{
    Firing = Down && Active();
    if (Firing && GetWorld()->GetGameState<ARelayState>()->Now() >= FireAt) Shoot();
}
void ARunner::Select_Implementation(int32 Choice)
{
    if (!Active()) return;
    if (Choice == Pulse || (Choice == Fan && Shards > 0) || (Choice == Orb && Orbs > 0)) Kit = Choice;
}

void ARunner::ChooseHero_Implementation(int32 Choice)
{
    if (Choice != 0 && Choice != 1) return;
    NextHero = Choice;
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (S && (S->Phase == Lobby || S->Phase == Ready)) Hero = Choice;
    NotifyPilot(3, Choice);
}

void ARunner::Ability_Implementation(bool Ult)
{
    if (!Active()) return;
    const float Clock = GetWorld()->GetGameState<ARelayState>()->Now();
    if (Ult)
    {
        if (Charge < 100 || Clock < UltEnd) return;
        Charge = 0;
        UltEnd = Clock + (Hero == 0 ? 6 : 5);
        SkillAt = 0;
        Effect(GetActorLocation(), GetActorLocation(), 6);
        return;
    }
    if (Clock < SkillAt) return;
    if (Hero == 0)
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
    if (!Active()) return;
    if (Hopping && IsLocallyControlled() && GetCharacterMovement()->IsMovingOnGround()) Jump();
    if (!HasAuthority()) return;
    if (AnchorUntil > 0 && S->Now() >= AnchorUntil) { AnchorUntil = 0; SkillAt = S->Now() + 3; }
    if (Bot && S->bTest) return;
    if (Bot) Think(Dt);
    Pickup();
    if (Firing && S->Now() >= FireAt) Shoot();
    if (GetActorLocation().Z < -400) { HP = 0; S->Frag(this, this); }
}
