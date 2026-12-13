#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Relay.generated.h"

class ARunner;
class UCameraComponent;
class UStaticMeshComponent;

namespace Relay
{
    enum Rule { DM, TDM, LMS, LTS };
    enum Phase { Lobby, Ready, Live, Break, Results };
    enum Item { Med, Shield, Burst, Nova, Pad };
    enum Kit { Pulse, Fan, Orb };
    inline bool Teams(int RuleId) { return RuleId == TDM || RuleId == LTS; }
    inline bool Survival(int RuleId) { return RuleId == LMS || RuleId == LTS; }
    inline const TCHAR* RuleName(int Id)
    {
        const TCHAR* Names[] = { TEXT("Deathmatch"), TEXT("Team Deathmatch"), TEXT("Last Man Standing"), TEXT("Last Team Standing") };
        return Names[FMath::Clamp(Id, 0, 3)];
    }
    inline const TCHAR* Hero(int Id) { return Id == 0 ? TEXT("KITE") : TEXT("ECHO"); }
    inline const TCHAR* KitName(int Id) { return Id == Pulse ? TEXT("PULSE") : Id == Fan ? TEXT("PRISM") : TEXT("NOVA"); }
    inline FLinearColor Ink(uint32 RGB) { return FLinearColor::FromSRGBColor(FColor(RGB >> 16, RGB >> 8, RGB, 255)); }
    inline FLinearColor Side(int Id) { return Ink(Id == 0 ? 0x41ebff : 0xff694b); }
    struct Spot
    {
        FVector Floor;
        Item Kind;
        float Delay;
    };
    const TArray<Spot>& Items();
    const TArray<FVector>& Starts();
    void BuildCourt(UWorld* World);
    void Tint(UStaticMeshComponent* Part, FLinearColor Color, bool Glow = false);
    UStaticMeshComponent* Shape(AActor* Owner, USceneComponent* Parent, int Mesh, FVector P,
        FVector Size, FLinearColor Color, FRotator R = FRotator::ZeroRotator, bool Glow = false);
    void Sound(UWorld* World, int Cue, FVector Pos, bool Local = false);
}

UCLASS()
class ARelayMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARelayMode();
    virtual void InitGameState() override;
    virtual void StartPlay() override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* Player) override;
    virtual void Logout(AController* Exiting) override;
    void BeginMatch(int Rule, int Bots, int Target, int Minutes, int Hero);
    int NextID = 0;
};

UCLASS()
class ARelayState : public AGameStateBase
{
    GENERATED_BODY()
public:
    ARelayState();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated) int32 Rule = 0;
    UPROPERTY(Replicated) int32 Phase = 0;
    UPROPERTY(Replicated) int32 Round = 0;
    UPROPERTY(Replicated) int32 Target = 15;
    UPROPERTY(Replicated) int32 Minutes = 5;
    UPROPERTY(Replicated) int32 Blue = 0;
    UPROPERTY(Replicated) int32 Red = 0;
    UPROPERTY(Replicated) float Until = 0;
    UPROPERTY(Replicated) FString Banner;
    UPROPERTY(Replicated) FString Feed;
    UPROPERTY(Replicated) float FeedUntil = 0;
    UPROPERTY(Replicated) TArray<float> BackAt;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Tokens;
    float Now() const { return GetServerWorldTimeSeconds(); }
    TArray<ARunner*> Roster() const;
    void NewRound();
    void Finish(ARunner* Winner, int Side, bool Draw);
    void Frag(ARunner* Lost, ARunner* By);
    void Respawn(ARunner* Runner);
    void CheckResult();
    void SetPhase(int Value, float Duration);
    void TestTick();
    bool bContested = false;
    bool bTest = false;
    bool bAuto = false;
    float TestTime = 0;
    int TestStep = 0;
};

UCLASS()
class ARelayPC : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void PlayerTick(float Delta) override;
    virtual void BeginPlay() override;
    virtual void UpdateRotation(float DeltaTime) override;
    bool Menu() const;
    void Change(int Dir);
    int Row = 0, Rule = 0, Bots = 5, Target = 15, Minutes = 5, Hero = 0;
    bool bSetup = false;
    float Sens = 1.f;
};

UCLASS()
class URelayMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    virtual void CalcVelocity(float Dt, float Friction, bool bFluid, float Braking) override;
};

UCLASS()
class ARunner : public ACharacter
{
    GENERATED_BODY()
public:
    ARunner(const FObjectInitializer& Init);
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Eyes;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Model;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Hand;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Plates;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Vanes;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Crest;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Legs;
    UPROPERTY(Replicated) int32 ID = -1;
    UPROPERTY(Replicated) FString Alias;
    UPROPERTY(Replicated) int32 Side = 0;
    UPROPERTY(Replicated) int32 Hero = 0;
    UPROPERTY(Replicated) int32 NextHero = 0;
    UPROPERTY(Replicated) int32 HP = 100;
    UPROPERTY(Replicated) int32 Armor = 0;
    UPROPERTY(Replicated) int32 Kills = 0;
    UPROPERTY(Replicated) int32 Falls = 0;
    UPROPERTY(Replicated) int32 Wins = 0;
    UPROPERTY(Replicated) int32 Kit = 0;
    UPROPERTY(Replicated) int32 Shards = 0;
    UPROPERTY(Replicated) int32 Orbs = 0;
    UPROPERTY(Replicated) int32 Charge = 0;
    UPROPERTY(Replicated) float SkillAt = 0;
    UPROPERTY(Replicated) float UltEnd = 0;
    UPROPERTY(Replicated) float ReturnAt = 0;
    UPROPERTY(Replicated) float ProtectedUntil = 0;
    UPROPERTY(Replicated) bool Bot = false;
    UPROPERTY(Replicated) FVector Anchor = FVector::ZeroVector;
    UPROPERTY(Replicated) float AnchorUntil = 0;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Beacon;

    UFUNCTION(Server, Reliable) void Trigger(bool Down);
    UFUNCTION(Server, Reliable) void Select(int32 Choice);
    UFUNCTION(Server, Reliable) void Ability(bool Ultimate);
    UFUNCTION(Server, Reliable) void ChooseHero(int32 Choice);
    UFUNCTION(NetMulticast, Unreliable) void Effect(FVector_NetQuantize From, FVector_NetQuantize To, int32 FX);
    UFUNCTION(Client, Unreliable) void NotifyPilot(int32 Kind, int32 Value);
    bool Active() const;
    bool Foe(const ARunner* Other) const;
    void Hit(int Power, ARunner* Source);
    void Pop(FVector Center);
    void Shoot();
    void Think(float Dt);
    void Pickup();
    void BuildModel();
    void Animate(float Dt);
    void Forward(float V);
    void Right(float V);
    void Turn(float V);
    void Look(float V);
    void Hop();
    void Release();
    void FireDown();
    void FireUp();
    void First();
    void Second();
    void Third();
    void Cycle();
    void Reverse();
    void Skill();
    void Ultimate();
    bool Firing = false, Hopping = false;
    float FireAt = 0, PadAt = 0, ThinkAt = 0, MoveAt = 0, JumpAt = 0;
    FVector Goal = FVector::ZeroVector;
    FRotator BotView = FRotator::ZeroRotator;
    float Kick = 0, Step = 0, HurtAt = -10, MarkAt = -10, MessageUntil = -10;
    FString Message;
    int LastPaint = -1, LastKit = -1;
};

UCLASS()
class ARelayOrb : public AActor
{
    GENERATED_BODY()
public:
    ARelayOrb();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    FVector Flight = FVector::ZeroVector;
};

UCLASS()
class ARelayHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void Box(float X, float Y, float W, float H, FLinearColor Color);
    void Label(FString Text, float X, float Y, float H, FLinearColor Color, float Align = 0);
    void MenuPanel(ARelayPC* PC);
    void Scoreboard(ARelayState* S, ARunner* P);
    void Overlay(ARelayState* S, ARunner* P);
    UPROPERTY(Transient) TObjectPtr<UFont> Face;
    float ScaleUI = 1, WUI = 0, HUI = 0;
};
