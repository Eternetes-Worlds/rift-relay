#include "Relay.h"
#include "Engine/World.h"

using namespace Relay;

// Nodes are foot positions. The first nodes correspond 1:1 to the token array.
bool ARelayState::ClearRoute(FVector From, FVector To) const
{
    if (Arena==3)
    {
        // A clear sight line over one of Rift's four pits isn't a run lane.
        const int Steps=FMath::CeilToInt(FVector::Dist2D(From,To)/95.);
        for (int i=1;i<Steps;++i)
        {
            const FVector P=FMath::Lerp(From,To,double(i)/Steps).GetAbs();
            if (P.X>175 && P.X<1490 && P.Y>155 && P.Y<1470) return false;
        }
    }
    const FVector Chest(0,0,119);
    return !GetWorld()->SweepTestByObjectType(From+Chest,To+Chest,FQuat::Identity,
        FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeCapsule(55,78));
}

void ARelayState::BuildRoutes()
{
    Waypoints.Reset();
    Links.Reset();
    for (const Spot& Point:Items(Arena)) Waypoints.Add(Point.Floor);
    for (int X : {-1,1})
    {
        Waypoints.Add({X*1480.,0,0});
        for (int Y : {-1,1})
        {
            Waypoints.Add({X*1500.,Y*1290.,0});
            Waypoints.Add({X*2630.,Y*1330.,0});
            Waypoints.Add({X*1550.,Y*2010.,0});
            Waypoints.Add({X*665.,Y*2010.,320});
            Waypoints.Add({X*1360.,Y*355.,0});
            if (!Arena) Waypoints.Add({X*3730.,Y*1670.,0});
        }
    }
    Links.SetNum(Waypoints.Num());
    for (int i=0;i<Waypoints.Num();++i)
        for (int j=0;j<i;++j)
        {
            const FVector A=Waypoints[i], B=Waypoints[j];
            if (FVector::DistSquared(A,B)>2450*2450) continue;
            const bool Ramp=A.Z!=B.Z && FMath::Abs(A.Y-B.Y)<100 &&
                FMath::Abs(A.Y)>1900 && A.X*B.X>0 && FMath::Abs(A.X-B.X)<920;
            if (!Ramp && (A.Z!=B.Z || !ClearRoute(A,B))) continue;
            Links[i].Add(j);
            Links[j].Add(i);
        }
}

float ARunner::LootValue(Item Kind) const
{
    if (Replica) return 0;
    switch (Kind)
    {
        case Med: return HP<100 ? (HP<=50 ? 6.f : 2.4f) : 0;
        case Heart: return HP<SuperCap ? (HP<=50 ? 7.f : 2.65f) : 0;
        case Shield: return Armor<100 ? (Armor<25 ? 3.6f : 1.65f) : 0;
        case Aegis: return Armor<SuperCap ? 2.55f : 0;
        case Rapid: return Owns(Pulse) ? 0 : 2.9f;
        case Burst: return Owns(Fan) ? 0 : 2.7f;
        case Nova: return Owns(Orb) ? 0 : 2.8f;
        case Core: return Charge<100 ? 1.2f : 0;
        default: return 0;
    }
}

void ARunner::PickRoute(ARelayState* S, ARunner* Mark)
{
    const auto& Nodes=S->Waypoints;
    const auto& Layout=Items(S->Arena);
    const FVector Feet=GetActorLocation()-FVector(0,0,90+PoseOffset());
    const int N=Nodes.Num();
    // Multi-source shortest paths from the visible entrances. No scene queries per edge at runtime.
    TArray<float,TInlineAllocator<64>> Cost;
    TArray<int,TInlineAllocator<64>> Via;
    TBitArray<> Visited(false,N);
    Cost.Init(1.e8f,N);
    Via.Init(INDEX_NONE,N);
    for (int i=0;i<N;++i)
    {
        const double D=FVector::Dist(Feet,Nodes[i]);
        if (D<2350 && Nodes[i].Z<Feet.Z+105 && S->ClearRoute(Feet,Nodes[i])) Cost[i]=D;
    }
    int Best=INDEX_NONE;
    float Priority=0;
    const float Clock=S->Now();
    for (;;)
    {
        int At=INDEX_NONE;
        for (int i=0;i<N;++i)
            if (!Visited[i] && Cost[i]<1.e8f && (At<0 || Cost[i]<Cost[At])) At=i;
        if (At<0) break;
        Visited[At]=true;
        for (int Next:S->Links[At])
        {
            const float Sum=Cost[At]+FVector::Dist(Nodes[At],Nodes[Next]);
            if (Sum<Cost[Next]) { Cost[Next]=Sum; Via[Next]=At; }
        }
        if (!Layout.IsValidIndex(At) || !S->BackAt.IsValidIndex(At) || S->BackAt[At]>Clock) continue;
        const float Value=LootValue(Layout[At].Kind);
        if (!Value || (Mark && Value<3 && Cost[At]>2250)) continue;
        const float Score=Value*(At==LootIndex ? 1.25f : FMath::FRandRange(.88f,1.12f))/(Cost[At]+610);
        if (Score>Priority) { Priority=Score; Best=At; }
    }

    LootIndex=Best;
    Route.Reset();
    if (Best==INDEX_NONE)
    {
        // Circle a visible opponent or patrol a different lane between pickups.
        const FVector Aim=Mark ? (Mark->GetActorLocation()-Feet).GetSafeNormal2D() : GetActorForwardVector();
        const FVector Across=FVector(-Aim.Y,Aim.X,0)*(FMath::RandBool() ? 1. : -1.);
        const FVector Desired=Feet+Across*850.+Aim*(Mark && FVector::Dist2D(Feet,Mark->GetActorLocation())<750 ? -500. : 850.);
        float Nearest=1.e8f;
        for (int i=0;i<N;++i)
        {
            if (Cost[i]<380 || Cost[i]>2800) continue;
            const float Score=FVector::Dist2D(Nodes[i],Desired)+.28f*Cost[i];
            if (Score<Nearest) { Nearest=Score; Best=i; }
        }
    }
    for (int i=Best;i!=INDEX_NONE;i=Via[i]) Route.Add(Nodes[i]);
    Goal=Route.IsEmpty() ? Feet+GetActorRightVector()*340. : Route.Pop(EAllowShrinking::No);
}
