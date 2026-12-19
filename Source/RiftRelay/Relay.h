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
class UDecalComponent;
class UMaterialInterface;
class UAudioComponent;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class USoundWave;
class UStaticMesh;
class UStaticMeshComponent;

// The three Blender meshes share an origin. Only the receiver changes parents.
USTRUCT()
struct FRelayWeapon
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Frame;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Action=nullptr;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Magazine=nullptr;
};

namespace Relay
{
    enum Rule { DM, TDM, LMS, LTS };
    enum Phase { Lobby, Ready, Live, Break, Results };
    constexpr int Caldera=3, LostFort=5, ArenaCount=LostFort+1;
    constexpr int FortPlayers=16;
    // A seat is reused when somebody leaves. Combat IDs remain unique within a match.
    struct FSeat
    {
        int Slot=INDEX_NONE;
        ARunner* Replace=nullptr;
    };
    FSeat FindSeat(const TArray<ARunner*>& Pilots, bool Elimination);
    int BotCount(int Arena, int Requested, int Humans);
    inline int BotLimit(int Arena) { return Arena==LostFort ? FortPlayers-1 : 9; }
    enum Item { Med, Shield, Burst, Nova, Pad, Core, Rapid, Heart, Aegis };
    constexpr int SuperCap=200, SpawnHP=100, SpawnArmor=50;
    constexpr float CopySeconds=10.f;
    struct FBotProfile
    {
        float ThinkSeconds, Reaction, AimError, EagleError, TriggerChance, HeadChance, EagleInterval, Cadence, SkillChance;
    };
    constexpr FBotProfile BotProfiles[]={
        {.245f,.44f,1.46f,1.32f,.58f,.04f,.95f,2.7f,.025f},
        {.165f,.23f,1.14f,1.23f,.75f,.09f,.71f,2.05f,.045f},
        {.100f,.11f,.68f,1.04f,.93f,.34f,.49f,1.48f,.065f}
    };
    constexpr int Levels=UE_ARRAY_COUNT(BotProfiles);
    constexpr int NormalBots=1;
    inline const TCHAR* LevelName(int Id)
    {
        const TCHAR* Names[]={TEXT("Слабые"),TEXT("Средние"),TEXT("Эксперты")};
        static_assert(UE_ARRAY_COUNT(Names)==Levels);
        return Names[FMath::Clamp(Id,0,Levels-1)];
    }
    constexpr int MenuRows=9, StartButton=MenuRows, ResumeButton=MenuRows+1, QuitButton=MenuRows+2;
    constexpr float RowHeight=41.f;
    FBox2D HeroFrame(float W,float H,bool MapFocus);
    constexpr float SuperDelay=60.f;
    inline bool IsSuper(Item Kind) { return Kind==Heart || Kind==Aegis; }
    constexpr uint32 PickupColors[]={0x5effa6,0x32ccff,0xffcb3f,0xff522b,0x61fffd,0xe079ff,0x68afff,0xff2045,0x21eaff};
    enum Kit { Pulse, Fan, Orb, Blade, Eagle };
    constexpr int Slots[] = {Blade, Eagle, Fan, Pulse, Orb};
    constexpr int SlotCount = UE_ARRAY_COUNT(Slots);
    struct FMagazine { int Size; float Seconds; };
    // Indexed by Kit. A negative count means not collected, zero means empty.
    constexpr FMagazine Magazine[] = {{30,1.45f},{6,1.65f},{4,1.85f},{0,0.f},{7,1.15f}};
    static_assert(UE_ARRAY_COUNT(Magazine)==SlotCount);
    constexpr int WaveKill=-2, FallKill=-3;
    struct FAttack
    {
        int Tool=INDEX_NONE;
        bool Ultimate=false;
    };
    constexpr double EagleNear = 600., EagleFar = 3400.;
    constexpr float BloomRecovery = 15.f, MaxBloom = 12.f, BloomStep = 6.8f;
    constexpr int PrismCoreCount=5, PrismCount=PrismCoreCount+8;
    using FShotRays = TArray<FVector,TInlineAllocator<PrismCount>>;
    int PrismDamage(int Index, bool Head);
    FShotRays ShotRays(int Tool, FRandomStream& Random);
    int EagleDamage(double Distance, bool Head);
    // Input history is advanced once per movement update, not per physics substep.
    struct FStrafe
    {
        int Direction = 0;
        double Idle = 0., BrakeLeft = 0.;
        double Advance(double Lateral, double Dt, bool Ground);
    };
    FVector MoveFlat(FVector Flat, FVector Wish, double ViewYaw, double TurnRate, double Dt, double Run,
        bool Ground, double BrakeFraction = 0.);
    constexpr double RunSpeed = 920., BladeSpeed = 1300., StrafeLimit = 1890.;
    inline double BaseSpeed(int KitId) { return KitId==Blade ? BladeSpeed : RunSpeed; }
    inline uint32 HealthTint(int HP) { return HP>66 ? 0x4aff79 : HP>=25 ? 0xffdc27 : 0xff3f36; }
    inline bool Teams(int RuleId) { return RuleId == TDM || RuleId == LTS; }
    inline bool Survival(int RuleId) { return RuleId == LMS || RuleId == LTS; }
    inline const TCHAR* RuleName(int Id)
    {
        const TCHAR* Names[] = { TEXT("Deathmatch"), TEXT("Team Deathmatch"), TEXT("Last Man Standing"), TEXT("Last Team Standing") };
        return Names[FMath::Clamp(Id, 0, 3)];
    }
    constexpr int Asher=3, RollHero=4, HeroCount=5;
    inline constexpr const TCHAR* ChampionAssets[] = {TEXT("Kite"),TEXT("Echo"),TEXT("Twin"),TEXT("Asher"),TEXT("Roll")};
    static_assert(UE_ARRAY_COUNT(ChampionAssets)==HeroCount);
    constexpr int Jackpot=1, Insurance=3;
    constexpr float AuraSeconds=4.f, AuraCooldown=10.f;
    constexpr float LightInterval=.34f, HeavyInterval=.78f;
    enum class DamageKind : uint8 { Other, Shot, BladeStrike };
    inline bool AuraStops(float Draw) { return Draw<.30f; }
    constexpr int AsherGuard=1, AsherSurge=3;
    constexpr float AsherDuration=6.f;
    constexpr float DuelCooldown=8.f;
    inline const TCHAR* Hero(int Id)
    {
        const TCHAR* Names[HeroCount]={TEXT("KITE"),TEXT("ECHO"),TEXT("TWIN"),TEXT("ASHER"),TEXT("ROLL")};
        return Names[FMath::Clamp(Id,0,HeroCount-1)];
    }
    inline const TCHAR* KitName(int Id) { return Id == Pulse ? TEXT("PULSE") : Id == Fan ? TEXT("PRISM") : Id == Orb ? TEXT("NOVA") : Id == Eagle ? TEXT("DESERT EAGLE") : TEXT("EDGE"); }
    inline FLinearColor Ink(uint32 RGB) { return FLinearColor::FromSRGBColor(FColor(RGB >> 16, RGB >> 8, RGB, 255)); }
    inline FLinearColor Side(int Id) { return Ink(Id == 0 ? 0x41ebff : 0xff694b); }
    struct Spot
    {
        FVector Floor;
        Item Kind;
        float Delay;
    };
    const TArray<Spot>& Items(int Arena);
    const TArray<FVector>& Starts(int Arena=0);
    const TArray<FVector>& FortStarts();
    const TArray<Spot>& FortItems();
    struct FRelayStair { FVector Bottom, Top; };
    const TArray<FRelayStair>& FortStairs();
    const TArray<FRelayStair>& RiftStairs();
    const TArray<FVector>& RiftStarts();
    const TArray<Spot>& RiftItems();
    bool RiftGround(FVector P);
    inline const TCHAR* ArenaName(int Index)
    {
        const TCHAR* Names[] = { TEXT("Храм Сета"), TEXT("Акведук"), TEXT("Палата приливов"), TEXT("Кратер"), TEXT("Бастион"), TEXT("Затерянный Форт") };
        static_assert(UE_ARRAY_COUNT(Names)==ArenaCount);
        return Names[FMath::Clamp(Index,0,ArenaCount-1)];
    }
    enum EffectType { Tracer=0, Spread=1, Launch=2, Explosion=3, Shift=4, Elimination=5,
        Power=6, Pellet=7, Slash=10, EagleTrace=12, CriticalCue=13, HeavySlash=14, ReloadOpen=15, ReloadClose=16, Impact=20, AuraBlock=21, SavedByRoll=22, BladeContact=23 };
    struct Visual
    {
        FVector Origin, End;
        int Kind;
        float Age;
    };
    UStaticMesh* MeshOf(int Kind);
    UStaticMeshComponent* ArmoryPart(USceneComponent* Root, const TCHAR* Name);
    FRelayWeapon BuildWeapon(USceneComponent* Root, int Weapon);
    FVector Muzzle(int Weapon);
    void BuildPickup(USceneComponent* Root, Item Kind);
    void BuildCourt(UWorld* World);
    void WarmAudio();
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
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& Error) override;
    virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options,
        const FUniqueNetIdRepl& UniqueId, FString& Error) override;
    virtual void InitGameState() override;
    virtual void StartPlay() override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* Player) override;
    virtual void Logout(AController* Exiting) override;
    void BeginMatch(int Rule, int Bots, int Target, int Minutes, int Hero, int Arena = 0, int Difficulty = Relay::NormalBots);
    int NextID = 0;
};

// Snapshots survive respawns, team changes and players leaving the server.
USTRUCT()
struct FRelayFrag
{
    GENERATED_BODY()
    UPROPERTY() FString Killer;
    UPROPERTY() FString Victim;
    UPROPERTY() int32 KillerID=INDEX_NONE;
    UPROPERTY() int32 VictimID=INDEX_NONE;
    UPROPERTY() int32 KillerSide=0;
    UPROPERTY() int32 VictimSide=0;
    UPROPERTY() int32 Tool=Relay::FallKill;
    UPROPERTY() bool Head=false;
    UPROPERTY() bool Ultimate=false;
    UPROPERTY() float At=0.f;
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
    UPROPERTY(ReplicatedUsing=Rebuild) int32 Arena = 0;
    UPROPERTY(Transient) TMap<int32,TObjectPtr<USoundWave>> BattleClips;
    void LoadBattleClips();
    UFUNCTION() void Rebuild();
    void BuildTokens();
    UPROPERTY(Transient) TObjectPtr<AActor> Geometry;
    int Built = -1;
    void AddMark(FVector Point, FVector Normal, bool Blast);
    void ClearMarks();
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ImpactMaterial;
    TArray<TWeakObjectPtr<UDecalComponent>> Marks;
    void AddVisual(FVector From, FVector To, int Kind);
    void UpdateVisuals(float Dt);
    TArray<Relay::Visual> Visuals;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> FXMeshes;
    TArray<TArray<FTransform>> FXTransforms;
    UPROPERTY(Replicated) int32 Rule = 0;
    UPROPERTY(Replicated) int32 Difficulty = Relay::NormalBots;
    const Relay::FBotProfile& BotSettings() const { return Relay::BotProfiles[FMath::Clamp(Difficulty,0,Relay::Levels-1)]; }
    UPROPERTY(Replicated) int32 Phase = 0;
    UPROPERTY(Replicated) int32 Round = 0;
    UPROPERTY(Replicated) int32 Target = 15;
    UPROPERTY(Replicated) int32 Minutes = 5;
    UPROPERTY(Replicated) int32 Blue = 0;
    UPROPERTY(Replicated) int32 Red = 0;
    UPROPERTY(Replicated) float Until = 0;
    UPROPERTY(Replicated) FString Banner;
    UPROPERTY(Replicated) TArray<FRelayFrag> Feed;
    UPROPERTY(Replicated) TArray<float> BackAt;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Tokens;
    float Now() const { return GetServerWorldTimeSeconds(); }
    TArray<ARunner*> Roster(bool Copies = false) const;
    void NewRound();
    void Finish(ARunner* Winner, int Side, bool Draw);
    void Frag(ARunner* Lost, ARunner* By, Relay::FAttack Attack, bool Head=false);
    void Respawn(ARunner* Runner);
    void CheckResult();
    void SetPhase(int Value, float Duration);
    // Ground routes shared by all bots, rebuilt only when the court changes.
    TArray<FVector> Waypoints;
    TArray<TArray<int32>> Links;
    void BuildRoutes();
    bool ClearRoute(FVector From, FVector To) const;
    void TestTick();
    bool bContested = false;
    bool bTest = false;
    bool bAuto = false;
    float TestTime = 0;
    double HopStartX = 0, StraightDistance = 0;
    double StrafeEntry = 0, StrafeLow = 0, StrafeExit = 0;
    int TurnIndex = -1;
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
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void AttachMouse();
    TSharedPtr<class FRelayMouse> Mouse;
    bool PrimaryPressed=false, PrimaryHeld=false, PrimaryReleased=false;
    bool NativePressed=false, NativeReleased=false;
    virtual void FlushPressedKeys() override;
    virtual bool ShouldFlushKeysWhenViewportFocusChanges() const override { return true; }
    void MouseMode();
    bool Menu() const;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> MenuTrack;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> ArenaTrack;
    int MusicArena=INDEX_NONE;
    bool ThirdPerson = false, MenuRequested = false, ConfirmExit = false;
    int Arena = 0, Hover = -1, LastStrafe = 0;
    float MouseX = -1, MouseY = -1, LastX = -1, LastY = -1;
    int Difficulty=Relay::NormalBots;
    bool Spinning=false;
    float HeroYaw=0;
    bool DragHero(float X,float Y,float W,float H,bool Pressed,bool Held);
    void MenuInput();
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
    virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
    virtual void UpdateCharacterStateBeforeMovement(float Dt) override;
    virtual bool CanDelaySendingMove(const FSavedMovePtr& NewMove) override;
    virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
    virtual void PhysFalling(float Dt, int32 Iterations) override;
    virtual void HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta) override;
    virtual void SetPostLandedPhysics(const FHitResult& Hit) override;
    virtual void CalcVelocity(float Dt, float Friction, bool bFluid, float Braking) override;
private:
    friend class FRelaySavedMove;
    Relay::FStrafe Strafe;
    double BrakeFraction = 0.;
    double TurnRate = 0;
    bool LandedThisMove = false;
    bool TouchedLip = false;
    double PaceScale = 1.;
};

UCLASS()
class ARunner : public ACharacter
{
    GENERATED_BODY()
public:
    ARunner(const FObjectInitializer& Init);
    virtual void OnStartCrouch(float Adjust, float Scaled) override;
    virtual void OnEndCrouch(float Adjust, float Scaled) override;
    double PoseOffset() const { return bIsCrouched ? -30. : 0.; }
    double ViewOffset() const { return 66.+PoseOffset(); }
    double HeadOffset() const { return 61.+PoseOffset(); }
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Eyes;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> TeamOutline;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Model;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Grip;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> BladeGrip;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Hand;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> SupportArm;
    UPROPERTY(Transient) TObjectPtr<class UChampionBody> Gloves;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
    UPROPERTY(Replicated) TObjectPtr<ARunner> Original;
    UPROPERTY(Replicated) bool Replica = false;
    UPROPERTY(Replicated) int32 PowerMode = 0;
    UPROPERTY(Replicated) float SparkUntil = 0;
    UFUNCTION(Server, Reliable) void Alternative();
    void ClearPower();
    void EndUltimate();
    void UpdatePowers(float Clock);
    UPROPERTY(Replicated) float CopyUntil=0;
    bool UsingPower(float Clock) const { return Replica || UltEnd>Clock || CopyUntil>Clock; }
    void RemoveCopy();
    void SetPerspective(bool Visible);
    void Fourth();
    void Fifth();
    bool Owns(int Choice) const;
    void ScrollKit(int Direction);
    float ShotAt = -10, FragsAt = -10;
    int Dealt = 0, Received = 0, Bearing = -1;
    bool SelfHit = false, BodyShown = false, HeadMark = false;
    int ShotKit = 0;
    bool HeavySwing=false;
    float BlockUntil=0, SaveUntil=0;
    FString Victim;
    UFUNCTION(Client, Unreliable) void ReportHit(int32 Amount, int32 Direction, const FString& Name, bool Head);
    int SavedKit=0;
    TArray<int32> SavedRounds;
    void OtherPower();
    UFUNCTION(Client, Reliable) void ResetControls();
    UPROPERTY(Transient) TObjectPtr<class UChampionBody> Body;
    UPROPERTY(Transient) TArray<FRelayWeapon> WeaponModels;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> AuraRing;
    int32 SpawnSlot=INDEX_NONE; // Server only. Even and odd starts belong to opposite teams.
    UPROPERTY(Replicated) int32 ID = -1;
    UPROPERTY(Replicated) FString Alias;
    UPROPERTY(Replicated) int32 Side = 0;
    UPROPERTY(Replicated) int32 Hero = 0;
    UPROPERTY(Replicated) int32 NextHero = 0;
    UPROPERTY(Replicated) int32 HP = Relay::SpawnHP;
    UPROPERTY(Replicated) int32 Armor = Relay::SpawnArmor;
    UPROPERTY(Replicated) int32 Kills = 0;
    UPROPERTY(Replicated) int32 Falls = 0;
    UPROPERTY(Replicated) int32 Wins = 0;
    UPROPERTY(Replicated) int32 Kit = Relay::Eagle;
    UPROPERTY(Replicated) float FocusAt = 0;
    float EagleSpread(float Clock) const { return FMath::Clamp((FocusAt-Clock)*Relay::BloomRecovery,0.f,Relay::MaxBloom); }
    UPROPERTY(Replicated) TArray<int32> Rounds;
    UPROPERTY(Replicated) float ReloadEnd=0.f;
    float LastReloadProgress=0.f;
    void ResetRounds();
    void Equip(int Choice);
    void StartReload();
    void ReloadKey();
    UFUNCTION(Server, Reliable) void Reload();
    float ReloadProgress(float Clock) const;
    UPROPERTY(Replicated) int32 Charge = 0;
    UPROPERTY(Replicated) float SkillAt = 0;
    UPROPERTY(Replicated) float UltEnd = 0;
    UPROPERTY(Replicated) TObjectPtr<ARunner> DuelOpponent;
    virtual void Destroyed() override;
    void EndDuel();
    void TryDuel(float Clock);
    UPROPERTY(Replicated) float AuraUntil=0;
    UPROPERTY(Replicated) int32 JackpotHits=0;
    FRandomStream AuraRandom;
    bool KiteBoost(float Clock) const { return Hero==0 && UltEnd>Clock; }
    int RollMode(float Clock) const
    {
        if (Hero!=Relay::RollHero || Clock>=UltEnd) return 0;
        return PowerMode;
    }
    int AsherMode(float Clock) const
    {
        if (Hero!=Relay::Asher || UltEnd<=Clock) return 0;
        return PowerMode;
    }
    double Pace(float Clock) const
    {
        if (KiteBoost(Clock)) return 1.10;
        const int Mode=AsherMode(Clock);
        return Mode==Relay::AsherGuard ? .55 : Mode==Relay::AsherSurge ? 1.45 : 1.;
    }
    UPROPERTY(Replicated) float ReturnAt = 0;
    UPROPERTY(Replicated) float DiedAt = -1;
    UPROPERTY(Replicated) float FallDistance = 0;
    UFUNCTION(Server, Reliable) void RequestReturn();
    float DeathAge(float Clock) const { return HP<=0 && DiedAt>=0 ? FMath::Max(0.f,Clock-DiedAt) : 100.f; }
    double FloorDrop(float Age) const;
    bool ShowingDeath(float Clock) const { return DeathAge(Clock)<3.6f; }
    UPROPERTY(Replicated) float ProtectedUntil = 0;
    UPROPERTY(Replicated) bool Bot = false;
    UPROPERTY(Replicated) FVector Anchor = FVector::ZeroVector;
    UPROPERTY(Replicated) float AnchorUntil = 0;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Beacon;

    UFUNCTION(Server, Reliable) void Trigger(bool Down, bool Cancel, bool Heavy=false, bool WithJump=false);
    UFUNCTION(Server, Reliable) void Select(int32 Choice);
    UFUNCTION(Server, Reliable) void Ability(bool Ultimate);
    UFUNCTION(Server, Reliable) void ChooseHero(int32 Choice);
    UFUNCTION(NetMulticast, Unreliable) void Effect(FVector_NetQuantize From, FVector_NetQuantize To, int32 FX);
    UFUNCTION(Client, Reliable) void NotifyPilot(int32 Kind, int32 Value);
    ARunner* AimTarget(FVector& End) const;
    bool Active() const;
    bool Foe(const ARunner* Other) const;
    bool HeadOnLine(FVector Start, FVector End, double Radius = 0) const;
    void Hit(int Power, ARunner* Source, bool Head=false, Relay::DamageKind Kind=Relay::DamageKind::Other, Relay::FAttack Attack={});
    void Pop(FVector Center, ARunner* DirectHit=nullptr, bool JumpShot=false, bool HeadHit=false, bool UltimateShot=false);
    UFUNCTION(NetMulticast, Unreliable) void SurfaceHit(FVector_NetQuantize10 Point, FVector_NetQuantizeNormal Normal, bool Blast);
    FRandomStream ShotRandom;
    void ResolveSwing(float Clock);
    FRotator SwingView=FRotator::ZeroRotator;
    float SwingUntil=-1;
    bool SwingHeavy=false, SwingBoost=false, SwingDouble=false;
    void Shoot(bool Heavy=false);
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
    void HeavyDown();
    void HeavyUp();
    void First();
    void Second();
    void Third();
    void Cycle();
    void Reverse();
    void Skill();
    void Ultimate();
    bool Firing = false, HeavyHeld = false, Hopping = false;
    float QueuedUntil=-1, WaitForLiftUntil=-1;
    bool QueuedHeavy=false;
    void CancelShot() { SwingUntil=QueuedUntil=WaitForLiftUntil=-1; QueuedHeavy=false; }
    float JumpBufferedUntil = -1;
    float FireAt = 0, PadAt = 0, ThinkAt = 0, MoveAt = 0, JumpAt = 0;
    FVector Goal = FVector::ZeroVector;
    TArray<FVector> Route;
    int LootIndex=INDEX_NONE;
    void PickRoute(ARelayState* S, ARunner* Mark);
    float LootValue(Relay::Item Kind) const;
    TWeakObjectPtr<ARunner> Tracked;
    float ReactAt=0;
    FRotator BotView = FRotator::ZeroRotator;
    float Kick = 0, Step = 0, HurtAt = -10, MarkAt = -10, MessageUntil = -10;
    FString Message;
    int HintKit = INDEX_NONE;
    FString PickupLabel() const;
    int LastPaint = -1, LastKit = -1;
    float Lowering=0, Collapse=1, AirBlend=0, CrouchBlend=0, Landing=0, Stride=0;
    bool WasAirborne=false;
    FVector SupportPoint=FVector::ZeroVector;
    bool WasAlive = false;
};

UCLASS()
class ARelayOrb : public AActor
{
    GENERATED_BODY()
public:
    ARelayOrb();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Visual;
    void UpdateBolt();
    bool JumpShot = false;
    bool UltimateShot = false;
    FVector Flight = FVector::ZeroVector;
};

UCLASS()
class ARelayHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void DrawHUD() override;
private:
    void Box(float X, float Y, float W, float H, FLinearColor Color);
    void Label(FString Text, float X, float Y, float H, FLinearColor Color, float Align = 0);
    void MenuPanel(ARelayPC* PC);
    void Scoreboard(ARelayState* S, ARunner* P);
    void PickupHint(ARelayState* S, ARunner* P, FVector2D Reticle);
    void TargetTag(const ARunner* Target, bool Team, bool Ally, FVector2D Reticle, float TopLimit);
    void DrawFeed(const ARelayState* S, const ARunner* P);
    void Overlay(ARelayState* S, ARunner* P);
    UPROPERTY(Transient) TObjectPtr<UFont> Face;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Logo;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> DamageMask;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> ArenaPhotos;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Stage;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Halo;
    void UpdateStage(ARelayPC* PC, FLinearColor Hue);
    UPROPERTY(Transient) TObjectPtr<UChampionBody> Mannequin;
    UPROPERTY(Transient) TObjectPtr<class USceneCaptureComponent2D> Studio;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Screen;
    UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> Picture;
    double NextPose=0;
    int StageHero=INDEX_NONE;
    float ScaleUI = 1, WUI = 0, HUI = 0;
};
