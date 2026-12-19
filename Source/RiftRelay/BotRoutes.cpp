#include "Relay.h"
#include "Engine/World.h"

using namespace Relay;

// Nodes are foot positions. The first nodes correspond 1:1 to the token array.
bool ARelayState::ClearRoute(FVector From, FVector To) const
{
    if (Arena==LostFort && From.Z>520 && To.Z>520)
    {
        // Sight across an open courtyard is not a bridge.
        const int N=FMath::CeilToInt(FVector::Dist2D(From,To)/70.);
        for (int I=1;I<N;++I)
        {
            const FVector P=FMath::Lerp(From,To,double(I)/N).GetAbs();
            if (P.Y<3635 && P.X>565 && P.X<4835) return false;
        }
    }
    if (Arena==Caldera)
    {
        if (FMath::Abs(From.Z-To.Z)>130) return false;
        const int N=FMath::CeilToInt(FVector::Dist2D(From,To)/65.);
        for (int I=1;I<N;++I)
            if (!RiftGround(FMath::Lerp(From,To,double(I)/N))) return false;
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
    TArray<FIntPoint> Stairs;
    if (Arena==LostFort || Arena==Caldera)
    {
        for (const auto& Run : Arena==Caldera ? RiftStairs() : FortStairs())
        {
            const FVector Margin=(Run.Top-Run.Bottom).GetSafeNormal2D()*155.;
            const int A=Waypoints.Add(Run.Bottom-Margin);
            const int B=Waypoints.Add(Run.Top+Margin);
            Stairs.Emplace(A,B);
        }
    }
    if (Arena==Caldera)
    {
        for (int S : {-1,1})
        {
            Waypoints.Add({S*2050.,0,0});
            Waypoints.Add({S*2540.,0,0});
            Waypoints.Add({S*4580.,0,600});
            for (int V : {-1,1})
            {
                // Both corners of every ring, plus the centre of each hatch.
                for (FVector Foot : {FVector(2450,820,0),FVector(2480,2610,0),FVector(4860,1150,0),
                     FVector(5330,1840,0),FVector(4780,0,0),
                     FVector(4740,2860,0),FVector(1500,3375,0),FVector(3510,2300,0),
                     FVector(3750,3950,0),FVector(990,3320,0),FVector(4700,1150,600),
                     FVector(4975,1880,600),FVector(4710,3010,600),FVector(4600,3820,600),
                     FVector(2590,3340,600),FVector(1590,3250,600),FVector(800,3150,600),
                     FVector(4790,1090,1200),FVector(4975,1690,1200),FVector(4650,2540,1200),
                     FVector(4975,3020,1200),FVector(4590,3260,1200),FVector(5250,3730,1200),FVector(4320,3650,1200),
                     FVector(4100,3775,1200),FVector(3690,3640,1200),
                     FVector(1880,3775,1200),FVector(970,3600,1200),FVector(560,2760,1200)})
                    Waypoints.Add({S*Foot.X,V*Foot.Y,Foot.Z});
            }
        }
    }
    else if (Arena==LostFort)
    {
        for (int S : {-1,1})
        {
            // Approach the super pickups along the centre of all three portals.
            const double Level=S>0 ? 600. : 0.;
            Waypoints.Add({0,S*3390.,Level});
            for (int Side : {-1,1})
                Waypoints.Add({Side*1340.,S*4540.,Level});
            Waypoints.Add({0,S*3960.,600});
            Waypoints.Add({0,S*1480.,0});
            for (int V : {-1,1})
            {
                for (double Z : {0.,600.})
                {
                    Waypoints.Add({S*7020.,V*1020.,Z});
                    Waypoints.Add({S*6830.,V*3010.,Z});
                    Waypoints.Add({S*5600.,V*740.,Z});
                    Waypoints.Add({S*5590.,V*4900.,Z});
                    Waypoints.Add({S*3400.,V*5100.,Z});
                    Waypoints.Add({S*2780.,V*4110.,Z});
                    Waypoints.Add({S*790.,V*4510.,Z});
                }
                Waypoints.Add({S*425.,V*2290.,600});
                Waypoints.Add({S*425.,V*2760.,600});
                Waypoints.Add({S*360.,V*3530.,600});
                Waypoints.Add({S*1100.,V*2880.,0});
                Waypoints.Add({S*1100.,V*1720.,0});
                Waypoints.Add({S*2500.,V*2240.,0});
                Waypoints.Add({S*2790.,V*1610.,0});
                Waypoints.Add({S*4270.,V*870.,0});
                Waypoints.Add({S*4300.,V*2650.,0});
                Waypoints.Add({S*5320.,V*2450.,0});
                Waypoints.Add({S*2600.,V*3420.,0});
                Waypoints.Add({S*700.,V*400.,0});
            }
        }
    }
    else for (int X : {-1,1})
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
            const bool Ramp=Arena!=LostFort && Arena!=Caldera && A.Z!=B.Z && FMath::Abs(A.Y-B.Y)<100 &&
                FMath::Abs(A.Y)>1900 && A.X*B.X>0 && FMath::Abs(A.X-B.X)<920;
            if (!Ramp && (A.Z!=B.Z || !ClearRoute(A,B))) continue;
            Links[i].Add(j);
            Links[j].Add(i);
        }
    for (FIntPoint Pair : Stairs)
    {
        Links[Pair.X].Add(Pair.Y);
        Links[Pair.Y].Add(Pair.X);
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
    if ((S->Arena==LostFort || S->Arena==Caldera) && Feet.Z>20 && Feet.Z<(S->Arena==Caldera ? 1185 : 585))
    {
        // Keep both exits available when recalculating halfway up a staircase.
        const auto& Ramps=S->Arena==Caldera ? RiftStairs() : FortStairs();
        for (int i=0;i<Ramps.Num();++i)
        {
            const auto& Run=Ramps[i];
            if (Feet.Z<Run.Bottom.Z+20 || Feet.Z>Run.Top.Z-15) continue;
            if (FMath::PointDistToSegment(Feet,Run.Bottom,Run.Top)>325.) continue;
            const int A=Layout.Num()+2*i;
            for (int Exit : {A,A+1}) Cost[Exit]=FVector::Dist(Feet,Nodes[Exit]);
        }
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

    // On the large team map, regroup toward contact once equipped instead
    // of repeatedly circling a safe spawn. Aim still requires actual vision.
    if ((S->Arena==Caldera || (S->Arena==LostFort && Teams(S->Rule))) && !Mark && (Owns(Pulse) || Owns(Fan)) &&
        HP>=65 && (Best==INDEX_NONE || Cost[Best]>1950 || LootValue(Layout[Best].Kind)<2.6f))
    {
        FVector Rally=FVector::ZeroVector;
        double Range=1.e12;
        for (const auto* Rival : S->Roster())
        {
            if (Rival==this || Rival->HP<=0 || (Teams(S->Rule) && Rival->Side==Side)) continue;
            const double Gap=FVector::DistSquared(Feet,Rival->GetActorLocation());
            if (Gap<Range) { Range=Gap; Rally=Rival->GetActorLocation(); }
        }
        double Nearest=1.e12;
        for (int i=0;i<N;++i)
        {
            if (Cost[i]<300 || Cost[i]>=1.e8f) continue;
            const double Score=FVector::Dist(Nodes[i],Rally)+.14*Cost[i];
            if (Score<Nearest) { Best=i; Nearest=Score; }
        }
    }
    LootIndex=Layout.IsValidIndex(Best) ? Best : INDEX_NONE;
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
