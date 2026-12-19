#include "Relay.h"
#include "CourtBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

using namespace Relay;

const TArray<FVector>& Relay::FortStarts()
{
    // Alternating sides match the server's team assignment. Distribute even
    // small squads across both tiers before filling the second line.
    static const TArray<FVector> P=[] {
        TArray<FVector> Points;
        for (double Y : {-960.,960.,-2920.,2920.})
            for (double Z : {96.,696.})
                for (int S : {-1,1})
                    Points.Add({S*6950.,Y,Z});
        return Points;
    }();
    return P;
}

const TArray<FRelayStair>& Relay::FortStairs()
{
    static const TArray<FRelayStair> Ramps=[] {
        TArray<FRelayStair> Result;
        for (int S : {-1,1})
            for (int V : {-1,1})
            {
                Result.Add({{S*3400.,V*1850.,0},{S*4800.,V*1850.,600}});
                Result.Add({{S*1800.,V*2200.,0},{S*1800.,V*3600.,600}});
            }
        return Result;
    }();
    return Ramps;
}

const TArray<Spot>& Relay::FortItems()
{
    static const TArray<Spot> Layout=[] {
        TArray<Spot> Result;
        for (int S : {-1,1})
        {
            for (int V : {-1,1})
            {
                Result.Add({{S*6040.,V*1730.,0},Rapid,12});
                Result.Add({{S*6680.,V*4100.,0},Med,11});
                Result.Add({{S*3550.,V*3120.,0},Shield,19});
                Result.Add({{S*1630.,V*1060.,0},Med,11});
                Result.Add({{S*1960.,V*4830.,0},Burst,8});
                Result.Add({{S*6180.,V*2120.,600},Burst,8});
                Result.Add({{S*5040.,V*4220.,600},Med,11});
                Result.Add({{S*2530.,V*4600.,600},Rapid,12});
                Result.Add({{S*1120.,V*4880.,600},Shield,19});
            }
            Result.Add({{S*6790.,0,600},Shield,17});
            Result.Add({{S*2880.,0,0},Nova,13});
            Result.Add({{0,S*2110.,600},Med,10});
        }
        Result.Add({{0,-4540,0},Heart,SuperDelay});
        Result.Add({{0,4540,600},Aegis,SuperDelay});
        Result.Add({{0,0,600},Nova,11});
        Result.Add({{0,0,0},Core,20});
        return Result;
    }();
    return Layout;
}

namespace
{
    // Mesh dimensions and origins come from Tools/FortKit.py. Physics uses
    // simple, independently batched shapes so trim never catches a capsule.
    enum EPart { Deck, Curtain, Pier, Cover, Rail, Stair, Arch, Minster, Spire, Window, West, East, Beacon, Fir, Crag, Seal,
        Court, Portal, Sanctum, Chalice, Crown, Canopy, Sentinel, Fountain, Flow, Pine, Range };
    const TCHAR* const Parts[]={TEXT("Deck"),TEXT("Curtain"),TEXT("Pier"),TEXT("Cover"),
        TEXT("Rail"),TEXT("Stair"),TEXT("Arch"),TEXT("Minster"),TEXT("Spire"),TEXT("Window"),
        TEXT("West"),TEXT("East"),TEXT("Beacon"),TEXT("Fir"),TEXT("Crag"),TEXT("Seal"),
        TEXT("Court"),TEXT("Portal"),TEXT("Sanctum"),TEXT("Chalice"),TEXT("Crown"),TEXT("Canopy"),TEXT("Sentinel"),TEXT("Fountain"),TEXT("Flow"),TEXT("Pine"),TEXT("Range")};
    static_assert(UE_ARRAY_COUNT(Parts)==Range+1);
}

void FRelayCourt::BuildFort()
{
    auto Place=[&](EPart Part,FVector P,double Yaw=0.,FVector Scale=FVector::OneVector)
    {
        auto*& Group=Batches.FindOrAdd((1ull<<52)+uint64(Part));
        if (!Group)
        {
            const FString Path=FString::Printf(TEXT("/Game/Effects/Fort/SM_Fort%s.SM_Fort%s"),Parts[Part],Parts[Part]);
            Group=NewObject<UInstancedStaticMeshComponent>(Root);
            Group->SetMobility(EComponentMobility::Static);
            Group->SetupAttachment(Root->GetRootComponent());
            Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetCanEverAffectNavigation(false);
        }
        Group->AddInstance(FTransform(FRotator(0,Yaw,0),P,Scale));
    };
    auto Firelight=[&](FVector Point,uint32 Tint=0xffae60,float Intensity=53)
    {
        if (Root->GetNetMode()==NM_DedicatedServer) return;
        auto* Light=NewObject<UPointLightComponent>(Root);
        Light->SetupAttachment(Root->GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(Point);
        Light->SetCastShadows(false);
        Light->SetAttenuationRadius(790);
        Light->SetLightColor(Ink(Tint));
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetIntensity(Intensity);
        Light->SetSourceRadius(42);
        Light->RegisterComponent();
    };
    auto Solid=[&](FVector P,FVector Size,FRotator Angle=FRotator::ZeroRotator)
    {
        Add(P,Size,1,true,Angle);
    };
    auto Terrace=[&](double X,double Y,double W,double D,double Z)
    {
        Solid({X,Y,Z-40},{W,D,80});
        const int NX=FMath::Max(1,FMath::RoundToInt(W/1600));
        const int NY=FMath::Max(1,FMath::RoundToInt(D/1600));
        for (int I=0;I<NX;++I)
            for (int J=0;J<NY;++J)
                Place(Z==0. ? Court : Deck,{X-W*.5+(I+.5)*W/NX,Y-D*.5+(J+.5)*D/NY,Z},0,{W/NX/1600,D/NY/1600,1});
    };
    auto Block=[&](double X,double Y,double Z,double Yaw=0.)
    {
        Place(Cover,{X,Y,Z},Yaw);
        Solid({X,Y,Z+115},{340,594,230},FRotator(0,Yaw,0));
        for (int V : {-1,1})
            Solid(FVector(X,Y,Z+258)+FRotator(0,Yaw,0).RotateVector({0,V*234.,0}),
                {332,116,56},FRotator(0,Yaw,0));
    };
    auto Parapet=[&](double X,double Y,double Yaw)
    {
        Place(Rail,{X,Y,600},Yaw);
        Solid({X,Y,648},{82,600,96},FRotator(0,Yaw,0));
        for (int V : {-1,1})
            Solid(FVector(X,Y,726)+FRotator(0,Yaw,0).RotateVector({0,V*228.,0}),
                {80,138,60},FRotator(0,Yaw,0));
    };
    Terrace(0,0,16000,11200,0);
    Terrace(0,0,1200,7200,600);
    for (int S : {-1,1})
    {
        Terrace(0,S*4600.,16000,2000,600);
        Terrace(S*6400.,0,3200,7200,600);
    }
    for (const auto& Run : FortStairs())
    {
        const FVector Mid=(Run.Top+Run.Bottom)*.5;
        const FVector Delta=Run.Top-Run.Bottom;
        const FRotator R=Delta.Rotation();
        Place(Stair,{Mid.X,Mid.Y,0},R.Yaw);
        // A continuous incline covers the risers, with a sealed underside.
        Solid(Mid-R.RotateVector({0,0,27}),{Delta.Size(),644,74},R);
        for (int I=1;I<15;++I)
        {
            const FVector P=Run.Bottom+Delta*((I+.5)/15.);
            const double Height=40.*I;
            Solid({P.X,P.Y,Height*.5},{94,638,Height},FRotator(0,R.Yaw,0));
        }
    }

    // Inlaid stars mark the crossing and the two relics on opposite levels.
    for (double Z : {0.,600.}) Place(Seal,{0,0,Z});
    Place(Seal,{0,4540,600});
    Place(Seal,{0,-4540,0});
    for (int S : {-1,1})
    {
        Place(Seal,{S*2770.,0,0});
        Place(Seal,{S*6820.,0,600});
    }

    // Three matched arches at each relic. Hulls stay inside the stonework,
    // with an unobstructed central span for capsules and a stepped arch soffit.
    auto Door=[&](FVector P,double Yaw)
    {
        Place(Portal,P,Yaw);
        const FRotator R(0,Yaw,0);
        auto Masonry=[&](double Y,double Z,double W,double H)
        {
            Solid(P+R.RotateVector({0,Y,Z}),{92,W,H},R);
        };
        for (int I : {-1,1})
        {
            Masonry(I*540.,260,540,520);
            Masonry(I*240.,420,60,200);
            Masonry(I*153.,456,114,128);
        }
        Masonry(0,480,192,80);
    };
    for (int Wing : {-1,1})
    {
        const double Z=Wing>0 ? 600. : 0.;
        const FVector C(0,Wing*4540.,Z);
        const double Facing=Wing>0 ? 0. : 180.;
        Place(Sanctum,C,Facing);
        Place(Wing>0 ? Crown : Chalice,C,Facing);
        Door(C-FVector(0,810.*Wing,0),Wing*90.);
        for (int Side : {-1,1}) Door(C+FVector(Side*810.,0,0),Side>0 ? 0. : 180.);
        Solid(C+FVector(0,870.*Wing,260),{1680,278,520});
        Firelight(C+FVector(0,0,363),0xffd18c,105);
        Firelight(C+FVector(0,532.*Wing,228),Wing>0 ? 0x79cbff : 0xff613e,88);
        if (Wing>0)
        {
            Place(Canopy,C+FVector(0,0,520));
            Solid(C+FVector(0,0,549),{1730,1730,114});
            for (int I=0;I<9;++I)
            {
                const double Width=1740.-166*I;
                Solid(C+FVector(0,0,627.+46*I),{Width,Width,46});
            }
            Solid(C+FVector(0,0,1150),{246,246,348});
        }
    }

    auto Guardian=[&](FVector P,double Yaw)
    {
        Place(Sentinel,P,Yaw);
        Solid(P+FVector(0,0,106),{324,324,212});
        Solid(P+FVector(0,0,305),{171,199,186});
        Solid(P+FVector(0,0,463),{174,257,148});
        Solid(P+FVector(0,0,599),{105,101,124});
        Solid(P+FRotator(0,Yaw,0).RotateVector({-103,0,346}),{54,71,255});
    };
    auto Spring=[&](FVector P)
    {
        Place(Fountain,P);
        Place(Flow,P);
        // The circular rim is low cover, with the bowls on a narrower shaft.
        for (double Angle : {0.,45.,90.,135.})
            Solid(P+FVector(0,0,55),{485,202,110},FRotator(0,Angle,0));
        Solid(P+FVector(0,0,171),{218,218,122});
        Solid(P+FVector(0,0,279),{108,108,140});
    };

    // Three transverse arcades. Each has a central vault and two side exits.
    for (double X : {-5280.,0.,5280.})
    {
        Place(Arch,{X,0,0},0,{2.1,4.23,1});
        for (int S : {-1,1})
        {
            for (double Y : {1010.,3060.,5050.})
            {
                if (X==0. && S<0 && Y==5050.) continue;
                Place(Pier,{X,S*Y,0});
                Solid({X,S*Y,260},{262,262,520});
                const double Face=X>0 ? -1. : 1.;
                const FVector Lamp(X+Face*148,S*Y,125);
                Place(Beacon,Lamp,0,FVector(.58));
                Firelight(Lamp+FVector(Face*101.,0,162));
                if (X!=0.) Place(X>0 ? East : West,{X+Face*129,S*Y,60},X>0 ? 0. : 180.,FVector(.64));
            }
            // Block only the high arch crown, leaving an unobstructed lintel.
            Solid({X,S*804.,371},{155,154,294});
            Place(Arch,{X,S*2035.,0},0,{2.,4.31,1});
            if (X!=0. || S>0) Place(Arch,{X,S*4055.,0},0,{2.,4.18,1});
        }
    }
    for (int S : {-1,1})
    {
        const double End=S*8000.;
        const double Facing=S==1 ? 0. : 180.;
        const auto Crest=S==1 ? East : West;
        // The tall outer barrier is above the highest launch reachable in play.
        Solid({S*8200.,0,2550},{400,11600,5400});
        Solid({0,S*5800.,2550},{16400,400,5400});
        for (int J=-3;J<=3;++J)
            Place(Curtain,{S*8130.,J*1600.,0},Facing);
        for (int J=0;J<10;++J)
            Place(Curtain,{-7200.+J*1600,S*5730.,0},S*90.);
        Place(Minster,{End+S*492.,0,0},Facing,{1,1.38,1.24});
        Place(Crest,{S*7970.,0,732},Facing,{1.45,1.45,1.45});
        if (S<0) Place(Window,{0,S*5550.,594},S*90.);
        Place(Spire,{0,S*6130.,-180},0,{1.23,1.23,.86});

        // Sight breaks at the edge of each base protect both spawn levels.
        Block(S*5900.,0,0);
        Guardian({S*5900.,0,600},Facing);
        Guardian({S*3920.,0,0},Facing);
        Block(0,S*2760.,600,90);
        for (int V : {-1,1})
        {
            Place(Arch,{S*4980.,V*2010.,600},0,{1.9,4.24,1.51});
            Place(Spire,{S*8460.,V*1940.,0},0,{1.18,1.18,1.21});
            Place(Spire,{S*8230.,V*5840.,-200},0,{1.54,1.54,1.38});
            Place(Spire,{S*3830.,V*6020.,0},0,{1.,1.,.79});
            for (double Y : {1260.,2860.,4460.})
            {
                Place(Window,{S*7960.,V*Y,588},Facing);
                Place(Crest,{S*7930.,V*Y,8},Facing,{1,.85,.85});
            }
            for (double X : {960.,2770.,4860.,6900.})
            {
                Place(Window,{S*X,V*5550.,570},V*90.);
                Place(Crest,{S*X,V*5550.,12},V*90.,{1,.87,.87});
            }
            Place(Crest,{S*3840.,V*5540.,746},V*90.);
            // Inset wall piers, with heraldry facing the middle.
            for (double Y : {1050.,2970.})
            {
                const FVector Base(S*4980.,V*Y,600);
                Place(Pier,Base,0,{1.23,1.23,1.42});
                Place(Crest,Base+FVector(-S*164.,0,85),Facing);
                Place(Beacon,Base+FVector(0,0,738));
                Solid(Base+FVector(0,0,369),{336,336,738});
                Solid(Base+FVector(0,0,932),{128,128,388});
            }
            for (double X : {2890.,4190.})
            {
                Place(Pier,{S*X,V*3810.,0});
                Solid({S*X,V*3810.,260},{262,262,520});
            }
            Spring({S*3100.,V*2770.,0});
            Block(S*2860.,V*1050.,0,90);
            Block(S*4110.,V*4720.,0,90);
            if (V>0) Block(S*1080.,V*3930.,0);
            Block(S*3510.,V*4460.,600);
            Block(S*5890.,V*3240.,600,90);
            Block(S*6630.,V*4770.,600,90);
            Parapet(S*553.,V*1210.,0);
            Parapet(S*3060.,V*3652.,90.);
            if (V<0) Parapet(S*930.,V*3652.,90.);
            Parapet(S*4850.,V*445.,0.);
            // Lanterns on the bridge piers mark the crossing from either base.
            Place(Beacon,{S*519.,V*1606.,600});
            Solid({S*519.,V*1606.,799},{110,110,398});
            Firelight({S*519.,V*1606.,912});
            Place(Arch,{S*3540.,V*3810.,0},90,{1.8,2.52,1.});
            Place(Beacon,{S*3490.,V*3630.,600},0,FVector(.69));
            Solid({S*3490.,V*3630.,729},{78,78,258});
        }
    }

    // North is the glacier. The southern forest rises in three bands,
    // with mixed heights, so each flank has a distinctive skyline.
    FRandomStream Forest(2512);
    for (int Layer=0;Layer<2;++Layer)
        for (int I=-2;I<=2;++I)
        {
            const double T=I*.54+.16*Layer;
            const double D=13700.+Layer*6400.;
            Place(Range,{D*FMath::Sin(T),D*FMath::Cos(T),-460},-FMath::RadiansToDegrees(T),
                {1.19+.23*Layer,1.08,Forest.FRandRange(1.03,1.49)+Layer*.48});
        }
    for (int I=0;I<9;++I)
    {
        const double A=I*UE_DOUBLE_PI/8;
        Place(Crag,{15400.*FMath::Cos(A),15400.*FMath::Sin(A),-400},I*41.,{1.2,1.08,.76});
    }
    for (int L=0;L<3;++L)
        for (int I=-25;I<=25;++I)
        {
            const double A=(I+Forest.FRandRange(-.35,.35))*.075;
            const double D=7790.+L*2290.+Forest.FRandRange(-360.,460.)+FMath::Abs(FMath::Sin(A))*2760.;
            const double Height=Forest.FRandRange(1.63,2.38)+L*.61+.18*FMath::Sin(I*1.3);
            const FVector P(D*FMath::Sin(A),-D*FMath::Cos(A),-210.);
            Place(Pine,P,I*137.,{Height*.63,Height*.63,Height});
            Place(Fir,P+FVector(440.,-340.,0.),I*57.,FVector(Height*.96));
        }
    Add({0,0,-280},{48000,48000,130},0x243b35);
    Add({0,0,0},{10000,10000,10000},0x203659,false,FRotator::ZeroRotator,4,true);
    for (const auto& Pair : Batches)
        if (Pair.Value->GetStaticMesh()==MeshOf(4))
            Pair.Value->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/Fort/M_FortSky.M_FortSky")));
}
