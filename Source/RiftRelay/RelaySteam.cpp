#include "RelaySteam.h"
#include "Relay.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include "Misc/ConfigCacheIni.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

namespace
{
    const FName RelayKey(TEXT("RIFTR"));
    const FString Protocol(TEXT("rift-relay-17"));

    bool IsOurLobby(const FOnlineSessionSettings& Settings)
    {
        FString Marker;
        return Settings.Get(RelayKey,Marker) && Marker==Protocol &&
            Settings.bUsesPresence && Settings.bUseLobbiesIfAvailable &&
            !Settings.bIsLANMatch && !Settings.bShouldAdvertise &&
            !Settings.bAllowJoinViaPresence && !Settings.bAllowJoinViaPresenceFriendsOnly &&
            Settings.bAllowInvites && Settings.NumPublicConnections+Settings.NumPrivateConnections==2;
    }

    CSteamID LobbyId(const IOnlineSessionPtr& Sessions)
    {
        const auto* Session=Sessions ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
        return Session && Session->SessionInfo.IsValid()
            ? CSteamID(FCString::Strtoui64(*Session->GetSessionIdStr(),nullptr,10)) : CSteamID();
    }

    // Only the virtual Steam port of the actual lobby owner is a travel target.
    bool HostAddress(const IOnlineSessionPtr& Sessions, FString& URL)
    {
        const auto Id=LobbyId(Sessions);
        if (!Id.IsLobby() || !SteamMatchmaking() || !Sessions->GetResolvedConnectString(NAME_GameSession,URL))
            return false;
        const auto Owner=SteamMatchmaking()->GetLobbyOwner(Id);
        return Owner.IsValid() && URL==FString::Printf(TEXT("steam.%llu:%d"),Owner.ConvertToUint64(),FURL::UrlConfig.DefaultPort);
    }
}

URelaySteam* URelaySteam::Find(const UWorld* World)
{
    auto* Instance=World ? World->GetGameInstance() : nullptr;
    return Instance ? Instance->GetSubsystem<URelaySteam>() : nullptr;
}

bool URelaySteam::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && FParse::Param(FCommandLine::Get(),TEXT("RRSteam"));
}

void URelaySteam::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    auto* Online=IOnlineSubsystem::Get();
    if (Online && Online->GetSubsystemName()==STEAM_SUBSYSTEM && Online->GetAppId()==TEXT("480") &&
        FConfigCacheIni::GetCustomConfigString()==TEXT("SteamTest"))
        Sessions=Online->GetSessionInterface();
    if (Sessions)
    {
        CreatedHandle=Sessions->OnCreateSessionCompleteDelegates.AddUObject(this,&URelaySteam::Created);
        AcceptedHandle=Sessions->OnSessionUserInviteAcceptedDelegates.AddUObject(this,&URelaySteam::Accepted);
        JoinedHandle=Sessions->OnJoinSessionCompleteDelegates.AddUObject(this,&URelaySteam::Joined);
        NetworkHandle=GEngine->OnNetworkFailure().AddUObject(this,&URelaySteam::NetworkError);
    }
    UE_LOG(LogTemp,Display,TEXT("RR STEAM online=%d"),int(Ready()));
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("RRSteamCheck")))
    {
        CheckStart=FPlatformTime::Seconds();
        CheckHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&URelaySteam::Check),.25f);
    }
#endif
}

void URelaySteam::Deinitialize()
{
#if !UE_BUILD_SHIPPING
    FTSTicker::GetCoreTicker().RemoveTicker(CheckHandle);
#endif
    if (Sessions)
    {
        GEngine->OnNetworkFailure().Remove(NetworkHandle);
        Sessions->OnCreateSessionCompleteDelegates.Remove(CreatedHandle);
        Sessions->OnSessionUserInviteAcceptedDelegates.Remove(AcceptedHandle);
        Sessions->OnJoinSessionCompleteDelegates.Remove(JoinedHandle);
        if (Sessions->GetNamedSession(NAME_GameSession)) Sessions->DestroySession(NAME_GameSession);
        Sessions.Reset();
    }
    Super::Deinitialize();
}

bool URelaySteam::Ready() const
{
    return Sessions && SteamUser() && SteamUser()->BLoggedOn() && SteamMatchmaking() && SteamFriends();
}

FString URelaySteam::Status() const
{
    if (!Ready()) return TEXT("Войдите в Steam и перезапустите игру");
    if (!Message.IsEmpty() && (State!=EState::Hosting || SteamMatchmaking()->GetNumLobbyMembers(LobbyId(Sessions))<2))
        return Message;
    if (State==EState::Creating) return TEXT("Создаём закрытое лобби…");
    if (State==EState::Joining) return TEXT("Входим в лобби…");
    if (State==EState::Guest) return TEXT("В гостях  /  по приглашению");
    if (State==EState::Hosting)
    {
        if (GetWorld()->GetNumPlayerControllers()>=2) return TEXT("2 / 2     Друг подключён");
        if (SteamMatchmaking()->GetNumLobbyMembers(LobbyId(Sessions))>1) return TEXT("Друг подключается…");
        return TEXT("1 / 2     F2   Пригласить    /    F3   Друзья");
    }
    return TEXT("F2   Пригласить друга    /    F3   Список друзей");
}

void URelaySteam::Invite(bool InGame)
{
    if (!Ready()) return;
    if (Picking) { Picking=false; return; }
    UsePicker=InGame;
    if (State==EState::Hosting) { ShowDialog(); return; }
    if (State!=EState::Idle || Sessions->GetNamedSession(NAME_GameSession)) return;
    auto* World=GetWorld();
    if (!World || World->GetNetMode()==NM_Client) return;
    Message.Reset();
    State=EState::Creating;
    FOnlineSessionSettings Settings;
    Settings.bUseLobbiesIfAvailable=Settings.bUsesPresence=true;
    Settings.bAllowJoinInProgress=Settings.bAllowInvites=true;
    // Steam uses the sum of both counts as the capacity, including the host.
    // bShouldAdvertise=false selects k_ELobbyTypePrivate.
    Settings.bShouldAdvertise=false;
    Settings.NumPublicConnections=1;
    Settings.NumPrivateConnections=1;
    Settings.Set(RelayKey,Protocol,EOnlineDataAdvertisementType::ViaOnlineService);
    if (!Sessions->CreateSession(0,NAME_GameSession,Settings) && State==EState::Creating)
        Fail(TEXT("Не удалось создать лобби. Повторите F2"));
}

void URelaySteam::Created(FName Name, bool Success)
{
    if (Name!=NAME_GameSession || State!=EState::Creating) return;
    FString URL;
    auto* World=GetWorld();
    if (!Success || !Ready() || !World || !HostAddress(Sessions,URL))
    {
        Fail(TEXT("Лобби недоступно. Повторите F2"));
        return;
    }
    const auto* Driver=GEngine->NetDriverDefinitions.FindByPredicate([](const FNetDriverDefinition& Definition)
        { return Definition.DefName==NAME_GameNetDriver; });
    const FName SteamDriver(TEXT("/Script/SteamSockets.SteamSocketsNetDriver"));
    if (!Driver || Driver->DriverClassName!=SteamDriver || Driver->DriverClassNameFallback!=SteamDriver)
    {
        Fail(TEXT("Запустите игру через Steam Playtest.bat"));
        return;
    }
    FURL ListenURL=World->URL;
    ListenURL.Port=FURL::UrlConfig.DefaultPort;
    if (!World->GetNetDriver() && !World->Listen(ListenURL))
    {
        Fail(TEXT("Steam Sockets недоступен. Перезапустите игру"));
        return;
    }
    State=EState::Hosting;
    UE_LOG(LogTemp,Display,TEXT("RR STEAM private lobby ready driver=%s"),*GetNameSafe(World->GetNetDriver()->GetClass()));
#if !UE_BUILD_SHIPPING
    if (CheckStart>0) return; // the automated check never opens or sends invites
#endif
    ShowDialog();
}

void URelaySteam::ShowDialog()
{
    if (SteamMatchmaking()->GetNumLobbyMembers(LobbyId(Sessions))>=2) return;
    Message.Reset();
    const auto UI=IOnlineSubsystem::Get()->GetExternalUIInterface();
    if (!UsePicker && SteamUtils() && SteamUtils()->IsOverlayEnabled() && UI && UI->ShowInviteUI(0,NAME_GameSession))
        return;

    // The overlay can be unavailable for -game launches. Only read the list on demand.
    // Keep a stable snapshot so a presence change cannot move someone under the cursor.
    Friends.Reset();
    constexpr int Flags=k_EFriendFlagImmediate;
    const int Count=SteamFriends()->GetFriendCount(Flags);
    for (int i=0;i<Count;++i)
    {
        const auto Id=SteamFriends()->GetFriendByIndex(i,Flags);
        if (!Id.IsValid()) continue;
        FriendGameInfo_t Activity{};
        const bool Playing=SteamFriends()->GetFriendGamePlayed(Id,&Activity) && Activity.m_gameID.AppID()==480;
        const bool Online=SteamFriends()->GetFriendPersonaState(Id)!=k_EPersonaStateOffline;
        FString Nick=UTF8_TO_TCHAR(SteamFriends()->GetFriendPersonaName(Id));
        Nick.ReplaceInline(TEXT("\n"),TEXT(" "));
        Nick.ReplaceInline(TEXT("\r"),TEXT(" "));
        Friends.Add({Id.ConvertToUint64(),Nick,Playing ? 2 : int(Online)});
    }
    Friends.Sort([](const FFriend& A,const FFriend& B) {
        return A.Priority!=B.Priority ? A.Priority>B.Priority : A.Name<B.Name;
    });
    Selected=INDEX_NONE;
    Picking=true;
}

void URelaySteam::Pick(int Index)
{
    Selected=FMath::Clamp(Index,0,FMath::Max(0,Friends.Num()-1));
}

void URelaySteam::Send()
{
    if (!Picking || !Friends.IsValidIndex(Selected)) return;
#if !UE_BUILD_SHIPPING
    if (CheckStart>0) return;
#endif
    Picking=false;
    if (!Ready() || State!=EState::Hosting) return;
    const auto Id=LobbyId(Sessions);
    if (!Id.IsLobby() || SteamMatchmaking()->GetNumLobbyMembers(Id)>=2) return;
    const CSteamID Recipient(Friends[Selected].Id);
    const bool Sent=SteamFriends()->HasFriend(Recipient,k_EFriendFlagImmediate) &&
        SteamMatchmaking()->InviteUserToLobby(Id,Recipient);
    Message=Sent ? TEXT("Приглашение отправлено    /    F3   Друзья") : TEXT("Не удалось пригласить. Повторите F3");
}

void URelaySteam::Accepted(bool Success, int32 LocalUser, FUniqueNetIdPtr User, const FOnlineSessionSearchResult& Result)
{
    if (State!=EState::Idle || !Ready() || Sessions->GetNamedSession(NAME_GameSession)) return;
    const auto& Owner=Result.Session.OwningUserId;
    if (!Success || LocalUser!=0 || !Result.IsValid() || !IsOurLobby(Result.Session.SessionSettings) ||
        !Owner.IsValid() || !SteamFriends()->HasFriend(CSteamID(FCString::Strtoui64(*Owner->ToString(),nullptr,10)),k_EFriendFlagImmediate))
    {
        Message=TEXT("Проверьте версию игры и приглашение");
        return;
    }
    State=EState::Joining;
    Message.Reset();
    if (!Sessions->JoinSession(0,NAME_GameSession,Result) && State==EState::Joining)
        Fail(TEXT("Не удалось войти. Запросите приглашение"));
}

void URelaySteam::Joined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
    if (Name!=NAME_GameSession || State!=EState::Joining) return;
    FString URL;
    auto* PC=GetGameInstance()->GetFirstLocalPlayerController();
    const auto* Session=Sessions->GetNamedSession(Name);
    if (Result!=EOnJoinSessionCompleteResult::Success || !Ready() || !PC || !Session ||
        !IsOurLobby(Session->SessionSettings) || !HostAddress(Sessions,URL) ||
        SteamMatchmaking()->GetLobbyOwner(LobbyId(Sessions))==SteamUser()->GetSteamID())
    {
        Fail(TEXT("Лобби недоступно или уже заполнено"));
        return;
    }
    State=EState::Guest;
    PC->ClientTravel(URL,TRAVEL_Absolute);
}

bool URelaySteam::Allows(const FString& Address, const FUniqueNetIdRepl& PlayerId) const
{
    if (State!=EState::Hosting || !Ready() || !PlayerId.IsValid() || GetWorld()->GetNumPlayerControllers()>=2) return false;
    const auto Id=LobbyId(Sessions);
    if (!Id.IsLobby() || SteamMatchmaking()->GetLobbyOwner(Id)!=SteamUser()->GetSteamID()) return false;
    // The address comes from SteamSockets. A client-supplied player ID alone isn't proof of membership.
    FString Remote,Port;
    if (!Address.Split(TEXT(":"),&Remote,&Port)) Remote=Address;
    if (Remote!=PlayerId.ToString()) return false;
    const int Count=SteamMatchmaking()->GetNumLobbyMembers(Id);
    for (int i=0;i<Count;++i)
    {
        auto Member=SteamMatchmaking()->GetLobbyMemberByIndex(Id,i);
        if (Member.IsValid() && Member!=SteamUser()->GetSteamID() && SteamFriends()->HasFriend(Member,k_EFriendFlagImmediate) &&
            Remote==FString::Printf(TEXT("%llu"),Member.ConvertToUint64())) return true;
    }
    return false;
}

void ARelayMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& Error)
{
    Super::PreLogin(Options,Address,UniqueId,Error);
    if (auto* Steam=URelaySteam::Find(GetWorld()); Steam && !Steam->Allows(Address,UniqueId))
        Error=TEXT("Join via your private Rift Relay Steam invite.");
}

void URelaySteam::Fail(const TCHAR* Reason)
{
    UE_LOG(LogTemp,Warning,TEXT("RR STEAM %s"),Reason);
    Message=Reason;
    State=EState::Idle;
    Picking=false;
    if (Sessions && Sessions->GetNamedSession(NAME_GameSession)) Sessions->DestroySession(NAME_GameSession);
}

void URelaySteam::NetworkError(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Kind, const FString& Reason)
{
    if (State==EState::Guest && (!World || World->GetGameInstance()==GetGameInstance()))
        Fail(TEXT("Связь потеряна. Запросите приглашение"));
}

#if !UE_BUILD_SHIPPING
bool URelaySteam::Check(float Delta)
{
    const double Age=FPlatformTime::Seconds()-CheckStart;
    auto* PC=GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (Age<6 || (!PC && Age<35)) return true;
    const bool Preview=FParse::Param(FCommandLine::Get(),TEXT("RRSteamPreview"));
    if (Preview && Age<6.25)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SteamTest.png"),true,false);
        return true;
    }
    if (PC && State==EState::Idle && Message.IsEmpty() && Ready())
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F2,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F2,IE_Released,0.f));
    }
    if ((State==EState::Creating || FScreenshotRequest::IsScreenshotRequested()) && Age<35) return true;
    if (Preview && State==EState::Hosting && !Picking && PC)
    {
        // Never capture real names in the automated menu preview.
        Friends={{0,TEXT("Pilot 02"),2},{0,TEXT("Pilot 03"),1},{0,TEXT("Pilot 04"),0}};
        Pick(1);
        Picking=true;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SteamFriends.png"),true,false);
        return true;
    }
    auto* Session=Sessions ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
    const auto Id=LobbyId(Sessions);
    FOnlineSessionSettings Foreign;
    if (Session) Foreign=Session->SessionSettings;
    Foreign.Set(RelayKey,FString(TEXT("other-app")),EOnlineDataAdvertisementType::ViaOnlineService);
    const bool Ok=State==EState::Hosting && Session && IsOurLobby(Session->SessionSettings) && !IsOurLobby(Foreign) &&
        GetWorld()->GetNetMode()==NM_ListenServer && GetWorld()->GetNetDriver()->GetClass()->GetName()==TEXT("SteamSocketsNetDriver") &&
        SteamMatchmaking()->GetLobbyMemberLimit(Id)==2 && SteamMatchmaking()->GetNumLobbyMembers(Id)==1 &&
        !Allows(TEXT("127.0.0.1"),FUniqueNetIdRepl()) && Session->OwningUserId.IsValid() &&
        !Allows(Session->OwningUserId->ToString(),FUniqueNetIdRepl(Session->OwningUserId));
    UE_LOG(LogTemp,Display,TEXT("RR STEAM overlay=%d"),int(Ready() && SteamUtils() && SteamUtils()->IsOverlayEnabled()));
    UE_LOG(LogTemp,Display,TEXT("RR STEAM CHECK private two-seat host=%d"),int(Ok));
    FPlatformMisc::RequestExitWithStatus(false,Ok ? 0 : 1);
    return false;
}
#endif
