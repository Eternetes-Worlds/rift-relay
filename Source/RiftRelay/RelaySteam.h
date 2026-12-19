#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "RelaySteam.generated.h"

// Lives across the guest's ClientTravel. Only instantiated by the Steam test launcher.
UCLASS()
class URelaySteam : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    void Invite(bool InGame=false);
    struct FFriend
    {
        uint64 Id;
        FString Name;
        int Priority;
    };
    static constexpr int PageSize=6;
    bool Picking=false;
    int Selected=0;
    TArray<FFriend> Friends;
    void Pick(int Index);
    void Send();
    FString Status() const;
    bool Allows(const FString& Address, const FUniqueNetIdRepl& PlayerId) const;
    static URelaySteam* Find(const UWorld* World);
private:
    enum class EState { Idle, Creating, Hosting, Joining, Guest };
    EState State=EState::Idle;
    FString Message;
    IOnlineSessionPtr Sessions;
    FDelegateHandle CreatedHandle, AcceptedHandle, JoinedHandle, NetworkHandle;
    void Created(FName Name, bool Success);
    void Accepted(bool Success, int32 LocalUser, FUniqueNetIdPtr User, const FOnlineSessionSearchResult& Result);
    void Joined(FName Name, EOnJoinSessionCompleteResult::Type Result);
    void NetworkError(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Kind, const FString& Reason);
    bool Ready() const;
    void Fail(const TCHAR* Reason);
    bool UsePicker=false;
    void ShowDialog();
#if !UE_BUILD_SHIPPING
    bool Check(float Delta);
    double CheckStart=0;
    FTSTicker::FDelegateHandle CheckHandle;
#endif
};
