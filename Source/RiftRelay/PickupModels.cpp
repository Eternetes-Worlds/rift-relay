#include "Relay.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

using namespace Relay;

UStaticMeshComponent* Relay::ArmoryPart(USceneComponent* Root, const TCHAR* Name)
{
    const FString Path=FString::Printf(TEXT("/Game/Effects/Armory/SM_%s.SM_%s"),Name,Name);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
    ensureMsgf(Mesh,TEXT("Missing armory mesh %s"),Name);
    auto* Component=NewObject<UStaticMeshComponent>(Root->GetOwner());
    Component->SetupAttachment(Root);
    Component->SetStaticMesh(Mesh);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetReceivesDecals(false);
    Component->SetCastShadow(false);
    Component->RegisterComponent();
    return Component;
}

namespace
{
    struct FKitArt
    {
        const TCHAR *Frame, *Action, *Magazine;
        FVector Tip;
    };
    const FKitArt Kits[]={
        {TEXT("Pulse"),TEXT("PulseBolt"),TEXT("PulseMag"),{32.3,0,2.92}},
        {TEXT("Prism"),TEXT("PrismPump"),TEXT("PrismMag"),{30.6,0,4.38}},
        {TEXT("Nova"),TEXT("NovaRotor"),TEXT("NovaCell"),{33,0,0}},
        {TEXT("Edge"),nullptr,nullptr,{35.5,0,4.1}},
        {TEXT("Eagle"),TEXT("EagleSlide"),TEXT("EagleMag"),{17.2,0,2.38}}
    };
    static_assert(UE_ARRAY_COUNT(Kits)==SlotCount);
}

FVector Relay::Muzzle(int Weapon) { return Kits[Weapon].Tip; }

FRelayWeapon Relay::BuildWeapon(USceneComponent* Root,int Weapon)
{
    const auto& Art=Kits[Weapon];
    FRelayWeapon Result;
    Result.Frame=ArmoryPart(Root,Art.Frame);
    if (Art.Action) Result.Action=ArmoryPart(Result.Frame,Art.Action);
    if (Art.Magazine) Result.Magazine=ArmoryPart(Result.Frame,Art.Magazine);
    return Result;
}

void Relay::BuildPickup(USceneComponent* Root,Item Kind)
{
    switch (Kind)
    {
        case Med:    ArmoryPart(Root,TEXT("Med")); break;
        case Shield: ArmoryPart(Root,TEXT("Shield")); break;
        case Heart:  ArmoryPart(Root,TEXT("Heart")); break;
        case Aegis:  ArmoryPart(Root,TEXT("Aegis")); break;
        case Core:   ArmoryPart(Root,TEXT("Core")); break;
        case Pad:    ArmoryPart(Root,TEXT("Pad")); break;
        case Rapid:
        case Burst:
        case Nova:
        {
            auto Gun=BuildWeapon(Root,Kind==Rapid ? Pulse : Kind==Burst ? Fan : Orb);
            Gun.Frame->SetRelativeScale3D(FVector(Kind==Nova ? 2.85 : 2.8));
            if (Kind==Nova) Gun.Frame->SetRelativeLocation(FVector(-22,0,0));
            break;
        }
    }
}
