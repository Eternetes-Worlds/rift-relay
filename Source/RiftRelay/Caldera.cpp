#include "Relay.h"
#include "CourtBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

using namespace Relay;

// Footprint 117 x 88 metres, three times the old 66 x 52 m plan area.
namespace
{
    constexpr double XMax=5850, YMax=4400;
    struct FTier { double X,Y,Z; };
    // Each ring consists of two side decks joined by two transverse corridors.
    constexpr FTier Rings[]={{2100,2350,0},{4100,2100,600},{4100,3150,1200}};
    constexpr double BridgeHalf=370;
}

const TArray<FVector>& Relay::RiftStarts()
{
    static const TArray<FVector> P=[] {
        TArray<FVector> Result;
        for (auto Slot : {FVector(5070,-125,94),FVector(5210,1110,694),FVector(5270,-770,1294),
                       FVector(4960,2840,94),FVector(5150,-3310,694),FVector(5480,3380,1294),
                       FVector(5010,-2820,94),FVector(5200,3210,694)})
            for (int I : {-1,1}) Result.Add({I*Slot.X,Slot.Y,Slot.Z});
        return Result;
    }();
    return P;
}

const TArray<Spot>& Relay::RiftItems()
{
    static const TArray<Spot> Drops=[] {
        TArray<Spot> R;
        for (int X : {-1,1})
        {
            R.Add({{X*3690.,0,0},Rapid,12});
            R.Add({{X*5170.,0,600},Shield,19});
            R.Add({{X*4710.,0,1200},Nova,14});
            for (int Y : {-1,1})
            {
                R.Add({{X*2780.,Y*2930.,0},Burst,8});
                R.Add({{X*4650.,Y*3790.,0},Med,11});
                R.Add({{X*2400.,Y*1830.,0},Shield,19});
                R.Add({{X*2200.,Y*2690.,600},Med,11});
                R.Add({{X*4700.,Y*2170.,600},Burst,8});
                R.Add({{X*3190.,Y*3760.,1200},Rapid,12});
                R.Add({{X*4660.,Y*2030.,1200},Med,11});
            }
        }
        R.Add({{0,-3350,0},Heart,SuperDelay});
        R.Add({{0,3750,1200},Aegis,SuperDelay});
        R.Add({{0,3300,0},Nova,14});
        R.Add({{0,-3710,1200},Shield,17});
        for (int I : {-1,1}) R.Add({{0,I*2980.,600},Rapid,12});
        R.Add({{0,0,0},Core,20});
        return R;
    }();
    return Drops;
}

const TArray<FRelayStair>& Relay::RiftStairs()
{
    static const TArray<FRelayStair> Routes=[] {
        TArray<FRelayStair> R;
        for (int X : {-1,1})
            for (int Y : {-1,1})
            {
                R.Add({{X*2700.,Y*1150.,0},{X*4100.,Y*1150.,600}});
                R.Add({{X*2700.,Y*2560.,600},{X*4100.,Y*2560.,1200}});
            }
        return R;
    }();
    return Routes;
}

bool Relay::RiftGround(FVector P)
{
    const auto& Floor=Rings[FMath::Clamp(FMath::RoundToInt(P.Z/600.),0,2)];
    return FMath::Abs(P.X)>=Floor.X+65 || FMath::Abs(P.Y)>=Floor.Y+65 ||
        (Floor.Z==1200 && FMath::Abs(P.X)<1775 && FMath::Abs(P.Y)>2165) ||
        (Floor.Z==0 && FMath::Abs(P.Y)<BridgeHalf-65);
}

namespace
{
    enum EPart { Deck, Wall, Gate, Vessel, Console, Case, Pier, Lip, Stair, Truss, Turbine, Mark1, Mark2, Mark3, Drill, Pipe, Crag, Cascade, Lake, Liner, Embers,
        LabDeck, VaultDeck, LabWall, VaultWall, Baffle, Handler, Server, Separator, Ridge };
    const TCHAR* const Parts[]={
        TEXT("Deck"),TEXT("Wall"),TEXT("Gate"),TEXT("Vessel"),TEXT("Console"),
        TEXT("Case"),TEXT("Pier"),TEXT("Lip"),TEXT("Stair"),TEXT("Truss"),
        TEXT("Turbine"),TEXT("Mark1"),TEXT("Mark2"),TEXT("Mark3"),TEXT("Drill"),
        TEXT("Pipe"),TEXT("Crag"),TEXT("Cascade"),TEXT("Lake"),TEXT("Liner"),TEXT("Embers"),
        TEXT("LabDeck"),TEXT("VaultDeck"),TEXT("LabWall"),TEXT("VaultWall"),TEXT("Baffle"),
        TEXT("Handler"),TEXT("Server"),TEXT("Separator"),TEXT("Ridge") };
    static_assert(UE_ARRAY_COUNT(Parts)==Ridge+1);
}

void FRelayCourt::BuildRift()
{
    auto Place=[&](EPart Part,FVector P,double Yaw=0.,FVector Scale=FVector::OneVector)
    {
        auto*& Group=Batches.FindOrAdd((1ull<<53)+uint64(Part));
        if (!Group)
        {
            const FString Path=FString::Printf(TEXT("/Game/Effects/Caldera/SM_Rift%s.SM_Rift%s"),Parts[Part],Parts[Part]);
            Group=NewObject<UInstancedStaticMeshComponent>(Root);
            Group->SetMobility(EComponentMobility::Static);
            Group->SetupAttachment(Root->GetRootComponent());
            Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetCanEverAffectNavigation(false);
        }
        if (Part==Cascade || Part==Lake || Part==Embers) Group->SetCastShadow(false);
        Group->AddInstance(FTransform(FRotator(0,Yaw,0),P,Scale));
    };
    auto Firelight=[&](FVector Point,uint32 Tint=0xffae60,float Intensity=53,float Radius=910)
    {
        if (Root->GetNetMode()==NM_DedicatedServer) return;
        auto* Light=NewObject<UPointLightComponent>(Root);
        Light->SetupAttachment(Root->GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(Point);
        Light->SetCastShadows(false);
        Light->SetAttenuationRadius(Radius);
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
    auto Floor=[&](double X,double Y,double W,double D,double Z)
    {
        Solid({X,Y,Z-36},{W,D,72});
        const int NX=FMath::Max(1,FMath::RoundToInt(W/1000));
        const int NY=FMath::Max(1,FMath::RoundToInt(D/1000));
        for (int I=0;I<NX;++I)
            for (int J=0;J<NY;++J)
                Place(Z==600 ? LabDeck : Z==1200 ? VaultDeck : Deck,{X-W*.5+(I+.5)*W/NX,Y-D*.5+(J+.5)*D/NY,Z},0,{W/NX/1000,D/NY/1000,1});
    };
    auto Edge=[&](double X,double Y,double Length,double Yaw,double Z)
    {
        Place(Lip,{X,Y,Z},Yaw,{1,Length/1000,1});
    };
    auto Prop=[&](EPart Type,FVector P,double Yaw=0.)
    {
        FVector Hull=Type==Vessel ? FVector(226,226,522) : Type==Console ?
            FVector(166,349,273) : Type==Pier ? FVector(217,217,528) : FVector(312,385,224);
        if (Type==Handler) Hull={234,394,404};
        if (Type==Server) Hull={204,348,525};
        if (Type==Separator) Hull={213,213,424};
        Place(Type,P,Yaw);
        Solid(P+FVector(0,0,Hull.Z*.5),Hull,FRotator(0,Yaw,0));
    };
    auto Lock=[&](FVector P,double Yaw,double Width)
    {
        const FRotator R(0,Yaw,0);
        const double Scale=Width/1200;
        Place(Gate,P,Yaw,{1,Scale,1});
        for (int I : {-1,1})
            Solid(P+R.RotateVector({0,I*433.*Scale,264}),{142,334*Scale,528},R);
        Solid(P+FVector(0,0,477),{142,Width,102},R);
    };

    auto Cover=[&](double X,double Y,double Yaw,double Scale)
    {
        Place(Baffle,{X,Y,0},Yaw,{1,Scale,1});
        Solid({X,Y,57},{110,318*Scale,114},FRotator(0,Yaw,0));
    };
    // Finish both sides of each interior wall. Local -X faces the atrium.
    auto Divider=[&](FVector Center,double Yaw,double Width)
    {
        const auto Part=Center.Z==600 ? LabWall : VaultWall;
        const FRotator R(0,Yaw,0);
        const FVector Depth=R.Vector()*61.;
        Place(Part,Center-Depth,Yaw,{.62,Width/1000.,1});
        Place(Part,Center+Depth,Yaw+180.,{.62,Width/1000.,1});
        Solid(Center+FVector(0,0,264),{162,Width,528},R);
    };
    auto Window=[&](FVector Base,double Yaw,double Width)
    {
        for (int I : {0,1})
        {
            const double Height=I ? 252 : 112;
            const auto C=Base+FVector(0,0,I ? 528-Height*.5 : Height*.5);
            Place(Truss,C,Yaw,{1,Width/1000.,Height/195});
            Solid(C,{120,Width,Height},FRotator(0,Yaw,0));
            Add(C,{36,Width,Height*.84},0x192331,false,FRotator(0,Yaw,0));
        }
    };

    for (const auto& Tier : Rings)
        for (int S : {-1,1})
        {
            Floor(S*(XMax+Tier.X)/2,0,XMax-Tier.X,YMax*2,Tier.Z);
            Floor(0,S*(YMax+Tier.Y)/2,Tier.X*2,YMax-Tier.Y,Tier.Z);
            if (Tier.Z!=1200) Edge(0,S*Tier.Y,2*Tier.X,90,Tier.Z);
            else for (int I : {-1,1}) Edge(I*2970.,S*Tier.Y,2260,90,Tier.Z);
            if (Tier.Z>0)
                Edge(S*Tier.X,0,2*Tier.Y,0,Tier.Z);
            else for (int V : {-1,1})
                Edge(S*Tier.X,V*(Tier.Y+BridgeHalf)/2,Tier.Y-BridgeHalf,0,0);
        }
    Floor(0,0,4200,BridgeHalf*2,0);
    for (int S : {-1,1}) Edge(0,S*BridgeHalf,4200,90,0);
    for (const auto& Run : RiftStairs())
    {
        const FVector Delta=Run.Top-Run.Bottom;
        const FVector Mid=(Run.Top+Run.Bottom)*.5;
        const auto R=Delta.Rotation();
        Place(Stair,{Mid.X,Mid.Y,Run.Bottom.Z},R.Yaw);
        Solid(Mid-R.RotateVector({0,0,47}),{Delta.Size(),572,112},R);
    }

    // The lower two floors wrap the chasm. An overhanging bridge carries the
    // top row of control rooms. The stair landings connect to enclosed wings.
    for (int S : {-1,1})
    {
        const double Face=S>0 ? 0. : 180.;
        Solid({S*(XMax+80),0,1800},{200,9100,5000});
        Solid({0,S*(YMax+80),1800},{11900,200,5000});
        for (int L=0;L<3;++L)
        {
            const double Z=L*600.;
            const auto Panel=L==0 ? Wall : L==1 ? LabWall : VaultWall;
            for (int J=-4;J<=4;++J)
                Place(Panel,{S*XMax,J*980.,Z},Face,{1,.98,1});
            for (int J=-5;J<=5;++J)
                Place(Panel,{J*1064.,S*YMax,Z},90*S,{1,1.064,1});
            const auto Sign=L==0 ? Mark1 : (L==1 ? Mark2 : Mark3);
            Place(Sign,{S*5750.,0,Z+253},Face,{1,1.9,1.7});
            if (L==1 || (L==0 && S>0) || (L==2 && S<0))
                Place(Sign,{0,S*4300.,Z+260},90*S,{1,1.7,1.5});
            Place(Pipe,{S*5720.,0,Z+478},Face,{.48,4.4,.48});
            Place(Pipe,{0,S*4260.,Z+480},90*S,{.48,6.2,.48});
            for (int T : {-1,1})
            {
                Place(Turbine,{S*5760.,T*2630.,Z+252},Face,{.8,1,.76});
                Place(Turbine,{T*2860.,S*4310.,Z+253},S*90.,{.9,1.3,.77});
                Firelight({S*5280.,T*1420.,Z+366},S>0 ? 0xff7946 : 0x54dfff,71,1070);
            }
        }
        // Thin continuous service bands seal the deck ends on the outer walls.
        for (double Z : {559.,1159.,1759.})
        {
            Place(Truss,{S*5850.,0,Z},Face,{1,8.8,.42});
            Place(Truss,{0,S*4400.,Z},90*S,{1,11.7,.42});
        }

        // Two separate super pickups. The first is low on the hot side,
        // the second in the upper, blue-lit command wing.
        Firelight({0,S*3540.,367},S<0 ? 0xff4624 : 0xff9a52,139,1120);
        Firelight({0,S*3420.,955},0x52d3ff,132,1190);
        Firelight({0,S*3780.,1522},S>0 ? 0x49b8ff : 0xff682f,130,1140);
        Floor(0,S*3775.,8200,1250,1800);
        Floor(S*4975.,0,1750,8800,1800);
        // Extend operations over the lab to roof the second floor.
        Floor(0,S*2625.,3680,1050,1200);
        Floor(0,S*2625.,3680,1050,1800);
        Edge(0,S*2100.,3680,90,1200);
        Window({0,S*2160.,1200},90*S,800);
        Window({0,S*2160.,600},90*S,1000);
        Divider({S*4160.,0,600},Face,1420);
        Divider({S*4160.,0,1200},Face,760);
        Prop(Server,{S*4340.,0,1200},Face+180);
        Place(Mark2,{S*4020.,0,875},Face,{1,1.56,1.45});
        Cover(S*1190.,S*231.,0,.73);
        Firelight({0,S*2570.,1540},S>0 ? 0x2ec9ff : 0xff6a2f,74,910);
        Firelight({S*4710.,0,1570},0x9fe0ff,99,1020);
        // Low observation windows. Each sill doubles as cover.
        for (int V : {-1,1})
        {
            const double X=S*4975.;
            Lock({X,V*1690.,1200},90,1750);
            // The hatches shield each landing from both long sight lines.
            Lock({S*4100.,V*2560.,1200},0,1050);
            Lock({S*4975.,V*3020.,1200},90,1750);
            Lock({S*4100.,V*1150.,600},0,870);
            Divider({S*4160.,V*1840.,600},Face,520);
            Divider({S*4160.,V*1245.,1200},Face,1730);
            Place(Mark3,{S*4020.,V*1060.,1450},Face,{1,1.4,1.4});
            Place(Pipe,{S*3990.,V*1245.,1640},Face,{.45,1.73,.45});
            Lock({S*4100.,V*3775.,1200},0,1250);
            Firelight({S*4680.,V*2840.,1610},S>0 ? 0xff9865 : 0x7adfff,120,1280);
            Lock({X,V*1880.,600},90,1750);
            Lock({S*1470.,V*3375.,0},0,2050);
            Lock({S*1600.,V*3250.,600},0,2300);
            Lock({S*1870.,V*3775.,1200},0,1250);
            Cover(S*3210.,V*1825.,0,1.);
            Cover(S*2080.,V*3600.,0,1.08);
            Cover(S*4870.,V*1810.,90,1.12);
            // Outer column supports and vertical coolant vessels.
            Prop(Pier,{S*4230.,V*1860.,0});
            Prop(Pier,{S*4250.,V*3280.,0});
            Prop(Pier,{S*4250.,V*3230.,600});
            Prop(Separator,{S*5540.,V*1350.,0},Face);
            Prop(Vessel,{S*5420.,V*3800.,600});
            Prop(Server,{S*5650.,V*1260.,1200},Face);
            Prop(Vessel,{S*1040.,V*4030.,600});
            Prop(Vessel,{S*1080.,V*4070.,1200});

            Prop(Console,{S*716.,V*4040.,0},V*90.);
            Prop(Handler,{S*5510.,V*516.,600},Face);
            Prop(Console,{S*5440.,V*490.,1200},Face);
            Prop(Console,{S*2540.,V*4030.,1200},V*90.);
            Prop(Case,{S*3990.,V*550.,0},90);
            Prop(Case,{S*3550.,V*3390.,0});
            Prop(Case,{S*770.,V*2530.,0},90);
            Prop(Handler,{S*1030.,V*2365.,600},-V*90.);
            Prop(Case,{S*3350.,V*3650.,600},90);
            Prop(Case,{S*4710.,V*3700.,1200},90);

            // A narrow window per gallery bay. Keep the stair approaches clear.
            Divider({S*1040.,V*2160.,600},V*90.,1080);
            Window({S*2210.,V*2160.,600},90*V,1050);
            Divider({S*1120.,V*2160.,1200},90*V,1440);
            Divider({S*1770.,V*2625.,1200},Face,1050);
            Place(Mark3,{S*1120.,V*2020.,1450},V*90.,{1,1.5,1.4});
            Place(Pipe,{S*1120.,V*1985.,1626},V*90.,{.54,1.45,.54});
            Place(Mark2,{S*1050.,V*2020.,858},V*90.,{1,1.25,1.2});
            Divider({S*2200.,V*3210.,1200},90*V,640);
            Divider({S*3650.,V*3210.,1200},90*V,640);
            Window({S*2925.,V*3210.,1200},90*V,810);
            Prop(Pier,{S*4000.,V*3210.,1200});
            Firelight({S*2990.,V*3870.,1565},0xbfeeff,90,929);
            Firelight({S*2800.,V*2790.,439},0xff6420,104,998);
            Firelight({S*3980.,V*3590.,984},0x46c9ff,126,1010);
        }
        // Cross girders and heavy suspension cables terminate in rock.
        Place(Pier,{S*5930.,0,1759},0,{1.64,1.75,1.09});
        Place(Truss,{S*4285.,0,2470},90,{2.,7.83,2.});
        Place(Pipe,{S*4295.,0,2656},90,{1.,7.83,1.});
        Solid({S*4285.,0,2470},{7830,210,362});
        Place(Pier,{0,S*4520.,1759},90,{1.44,1.3,.7});
        Place(Truss,{0,S*3495.,2230},0,{1.44,6.37,1.22});
        Solid({0,S*3495.,2230},{155,6370,223});
    }
    // The clinic and the armour vault have permanent beacons, even while
    // their items are on cooldown. The luminous inlays are flush with the deck.
    for (bool Clinic : {true,false})
    {
        const double Z=Clinic ? 0 : 1200;
        const double Y=Clinic ? -3350 : 3750;
        const double Side=Clinic ? -1 : 1;
        const uint32 Lit=Clinic ? 0xff3645 : 0x17e4ff;
        const uint32 Trim=Clinic ? 0xffeded : 0xffbc41;
        const int N=Clinic ? 32 : 6;
        for (int I=0;I<N;++I)
        {
            const FRotator R(0,360.*I/N,0);
            const FVector Offset=R.Vector();
            const double Width=2*FMath::Tan(PI/N);
            for (double H : {1.5,483.})
            {
                const FVector Center(0,Y,Z+H);
                Add(Center+Offset*271.,{57,Width*271.+1,H<10 ? 2. : 53.},0x213040,false,R);
                Add(Center+Offset*264.+FVector(0,0,H<10 ? 1.8 : -28.),
                    {16,Width*259.,4},Lit,false,R,0,true);
                Add(Center+Offset*310.,{7,Width*254.,3},Trim,false,R,0,true);
                if (H>10) Add(Center+Offset*310.+FVector(0,0,21),{16,Width*309.,42},0x384353,false,R);
            }
        }
        Firelight({0,Y,Z+348},Lit,96,855);
        // The rear plate faces the atrium. Draw an ECG trace or shield
        // in local X/Z, with a matching stripe over each entrance.
        Add({0,Side*4260,Z+238},{870,66,384},0x243650);
        Add({0,Side*4220,Z+238},{830,22,352},0x081323);
        auto Trace=[&](FVector2D A,FVector2D B,double Width,uint32 Color)
        {
            const FVector D(B.X-A.X,0,B.Y-A.Y);
            Add({(A.X+B.X)/2,Side*4196,Z+(A.Y+B.Y)/2},{D.Size()+6,14,Width},Color,false,D.Rotation(),0,true);
        };
        for (int V : {-1,1})
        {
            Add({V*(Clinic ? 1470. : 1870.),Y,Z+417},{166,463,14},Lit,false,FRotator::ZeroRotator,0,true);
            if (Clinic)
            {
                Trace({V*386.,230},{V*288.,230},10,Lit);
                Trace({V*288.,230},{V*255.,300},10,Lit);
                Trace({V*255.,300},{V*219.,166},10,Lit);
                Trace({V*219.,166},{V*187.,230},10,Lit);
                Trace({V*187.,230},{V*135.,230},10,Lit);
            }
            else
            {
                Trace({0,387},{V*134.,339},19,Trim);
                Trace({V*134.,339},{V*109.,181},19,Trim);
                Trace({V*109.,181},{0,89},19,Trim);
                for (int J=0;J<3;++J)
                    Trace({V*167.,175.+54*J},{V*(276.+48*J),196.+73*J},20,Lit);
                Trace({0,311},{V*51.,244},16,Lit);
                Trace({V*51.,244},{0,177},16,Lit);
            }
        }
        if (Clinic)
        {
            Trace({0,123},{0,337},72,Trim);
            Trace({-107,230},{107,230},72,Trim);
        }
    }
    Place(Drill,{0,0,824});
    Solid({0,0,986},{285,285,324});
    Solid({0,0,1520},{495,495,752});
    Solid({0,0,2310},{698,698,864});
    for (int J=0;J<8;++J)
    {
        const FRotator Rot(0,45.*J,0);
        Place(Pipe,Rot.RotateVector({388,0,2820}),
            45.*J,{.62,.31,.52});
    }

    // Lava is visual only. The server kills a falling pawn as its feet
    // touch the lake, using the same fall rule as the other arenas.
    for (int S : {-1,1})
    {
        Place(Lake,{0,1340.*S,-490},0,{5.36,2.68,1});
        Place(Embers,{0,1360.*S,-512},S*90.+90.);
        for (int I : {-1,1})
            for (double Y : {445.,2275.})
                Place(Pier,{2180.*I,Y*S,-552},0,{1.14,1.14,.91});
        for (int I : {-1,1})
            for (double Y : {865.,1855.})
                Place(Liner,{2100.*I,Y*S,0},I>0 ? 0. : 180.,{1,.99,1});
        for (int I=-2;I<=2;++I)
        {
            Place(Liner,{840.*I,2350.*S,0},90.*S,{1,.84,1});
            Place(Liner,{840.*I,370.*S,0},-90.*S,{1,.84,1});
        }
        for (int J : {-1,0,1})
            Firelight({J*1580.,S*1190.,41},0xff430a,435,1850);
        Firelight({0,S*680.,1340},0xff531e,434,1690);
    }
    FRandomStream Rim(19931);
    for (int I=0;I<32;++I)
    {
        const double Angle=I*360./32;
        const FRotator R(0,Angle,0);
        const FVector Axis=R.Vector();
        const double D=FMath::Min(7300./FMath::Max(.01,FMath::Abs(Axis.X)),
            5920./FMath::Max(.01,FMath::Abs(Axis.Y)));
        const bool Flow=I%3==1 || I==0 || I==16;
        const FVector Size(1.,Rim.FRandRange(1.02,1.31),Rim.FRandRange(.82,1.23));
        Place(Flow ? Crag : Ridge,Axis*D,Angle,Size);
        Place(Ridge,Axis*(D+2170),Angle+7,{1.44,1.59,Rim.FRandRange(1.11,1.68)});
        if (Flow)
        {
            Place(Cascade,Axis*D,Angle,Size);
            Firelight(Axis*(D-860)+FVector(0,0,2560),0xff3610,2300,2100);
        }
    }
    Add({0,0,0},{10000,10000,10000},0x542019,false,FRotator::ZeroRotator,4,true);
    for (const auto& Pair : Batches)
        if (Pair.Value->GetStaticMesh()==MeshOf(4))
            Pair.Value->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/Caldera/M_RiftSky.M_RiftSky")));
}
