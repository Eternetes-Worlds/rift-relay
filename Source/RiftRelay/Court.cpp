#include "Relay.h"
#include "CourtBuilder.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

using namespace Relay;

const TArray<FVector>& Relay::Starts(int Arena)
{
    if (Arena==LostFort) return FortStarts();
    static const TArray<FVector> P = {
        {-2840,0,96}, {2840,0,96}, {-2020,1950,96}, {2020,-1950,96},
        {-2020,-1950,96}, {2020,1950,96}, {-450,2000,416}, {450,-2000,416},
        {-2860,1450,96}, {2860,-1450,96}, {-2860,-1450,96}, {2860,1450,96}
    };
    return P;
}

const TArray<Spot>& Relay::Items(int Arena)
{
    if (Arena==LostFort) return FortItems();
    static const TArray<Spot> Spots = {
        {{0,-690,0},Nova,11}, {{0,-1900,320},Shield,17}, {{0,1900,320},Shield,17},
        {{-1600,-1800,0},Med,11}, {{1600,1800,0},Med,11}, {{1600,-1800,0},Med,11}, {{-1600,1800,0},Med,11},
        {{-1950,0,0},Burst,8}, {{1950,0,0},Burst,8},
        {{-2550,-1700,0},Shield,19}, {{2550,1700,0},Shield,19},
        {{-2550,1700,0},Nova,13}, {{2550,-1700,0},Nova,13},
        {{0,1100,0},Pad,0}, {{0,-1100,0},Pad,0},
        {{-1080,0,0},Med,10}, {{1080,0,0},Med,10}, {{-2710,730,0},Rapid,12}, {{2710,-730,0},Rapid,12},
        {{-2710,-730,0},Rapid,12}, {{2710,730,0},Rapid,12}, {{0,0,0},Core,20}
    };
    // Keep the central charge last, including on the larger temple layout.
    static const TArray<Spot> Temple=[] {
        TArray<Spot> Result=Spots;
        const Spot Center=Result.Pop();
        for (int X : {-1,1})
            for (int Y : {-1,1})
            {
                Result.Add({{X*3750.,Y*2450.,0},Med,11});
                Result.Add({{X*1500.,Y*2950.,0},Shield,19});
            }
        Result.Add({{-4170,0,0},Heart,SuperDelay});
        Result.Add({{4170,0,0},Aegis,SuperDelay});
        Result.Add(Center);
        return Result;
    }();
    return Arena==0 ? Temple : Spots;
}

UStaticMesh* Relay::MeshOf(int Kind)
{
    const TCHAR* Paths[] = { TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Sphere.Sphere"),
        TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone"),
        TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"),
        TEXT("/Game/Effects/SM_SetCap.SM_SetCap"), TEXT("/Game/Effects/SM_SetPylon.SM_SetPylon") };
    static TWeakObjectPtr<UStaticMesh> Cache[UE_ARRAY_COUNT(Paths)];
    if (!Cache[Kind].IsValid()) Cache[Kind]=LoadObject<UStaticMesh>(nullptr,Paths[Kind]);
    return Cache[Kind].Get();
}

void FRelayCourt::Add(FVector P, FVector Size, uint32 RGB, bool Solid,
    FRotator R, int Kind, bool Glow)
{
    const bool Shadow=!Glow && RGB!=1 && (Solid || Size.Z>=18);
    uint64 Key = (uint64(Shadow) << 40) | RGB | (uint64(Kind) << 32) | (uint64(Solid) << 38) | (uint64(Glow) << 39);
    auto*& C = Batches.FindOrAdd(Key);
    if (!C)
    {
        const FName BatchName(*FString::Printf(TEXT("Surface_%llu"), Key));
        C = NewObject<UInstancedStaticMeshComponent>(Root,BatchName);
        C->SetNetAddressable();
        C->SetMobility(EComponentMobility::Static);
        C->SetupAttachment(Root->GetRootComponent());
        C->SetStaticMesh(MeshOf(Kind));
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionObjectType(ECC_WorldStatic);
        C->SetCollisionResponseToAllChannels(ECR_Block);
        C->SetCollisionEnabled(Solid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        C->SetCastShadow(Shadow);
        if (RGB == 1) C->SetVisibility(false);
        if (Temple && Kind==4)
            C->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/M_SetSky.M_SetSky")));
        else if (Temple && !Glow && RGB!=1)
        {
            static TWeakObjectPtr<UMaterialInterface> Rock;
            if (!Rock.IsValid())
                Rock=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/M_SetStone.M_SetStone"));
            if (auto* Finish=UMaterialInstanceDynamic::Create(Rock.Get(),C))
            {
                Finish->SetVectorParameterValue(TEXT("Stone"),Ink(RGB));
                C->SetMaterial(0,Finish);
            }
            else Tint(C,Ink(RGB));
        }
        else Tint(C,Ink(RGB) * (Glow ? 1.65f : 1.f),Glow);
    }
    C->AddInstance(FTransform(R, P, Size/100));
}

void Relay::Tint(UStaticMeshComponent* Part, FLinearColor Color, bool Glow)
{
    static TWeakObjectPtr<UMaterialInterface> Parents[2];
    auto& Cached=Parents[Glow?1:0];
    if (!Cached.IsValid()) Cached=LoadObject<UMaterialInterface>(nullptr, Glow ?
        TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial") :
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Parent=Cached.Get();
    if (!Parent) return;
    auto* MID=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
    if (!MID || MID->Parent!=Parent) MID=UMaterialInstanceDynamic::Create(Parent,Part);
    MID->SetVectorParameterValue(TEXT("Color"),Color);
    MID->SetVectorParameterValue(TEXT("BaseColor"),Color);
    Part->SetMaterial(0,MID);
}

UStaticMeshComponent* Relay::Shape(AActor* Owner, USceneComponent* Parent, int Mesh, FVector P,
    FVector Size, FLinearColor Color, FRotator R, bool Glow)
{
    auto* Part = NewObject<UStaticMeshComponent>(Owner);
    Part->SetupAttachment(Parent);
    Part->SetStaticMesh(MeshOf(Mesh));
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetReceivesDecals(false);
    Part->SetCastShadow(!Glow);
    Part->SetCanEverAffectNavigation(false);
    Part->SetRelativeTransform(FTransform(R,P,Size/100));
    Tint(Part,Color,Glow);
    Part->RegisterComponent();
    return Part;
}

static void BuildOriginalCourt(FRelayCourt& Court,int Map)
{
    constexpr uint32 Stone=0xeed5ad, InkBlue=0x203858, Dark=0x15233e;
    constexpr uint32 Gold=0xffac38, Teal=0x15828d, Hot=0xf05439;
    const auto Zero = FRotator::ZeroRotator;

    // Curved trunks and two rows of folded fronds define the skyline.
    auto Palm = [&](FVector Foot, double Height, double Tilt)
    {
        auto Axis = FRotator(0,Tilt,0);
        auto Stem = [&](double T) { return Foot+Axis.RotateVector(FVector(155*T*T,0,Height*T)); };
        for (int n=0; n<9; ++n)
        {
            auto A = Stem(n/9.), B = Stem((n+1)/9.);
            auto Direction = (B-A).Rotation();
            Direction.Pitch -= 90;
            const double Width = 101.-n*4;
            Court.Add((A+B)*.5,{Width,Width,(B-A).Size()+14},n%2?0xa35f3a:0x894627,false,Direction,2);
        }
        const FVector Crown = Stem(1.);
        for (int n=0; n<11; ++n)
        {
            double Angle = Tilt + n*137.;
            const double Rise = n%2 ? 31 : 9;
            const double Length = n%2 ? 202 : 252;
            auto Direction = FRotator(Rise,Angle,0);
            auto End = FRotator(Rise-39.,Angle,0);
            auto Start = Crown + Direction.Vector()*Length;
            auto Color = n%3 == 0 ? 0x167764u : n%3 == 1 ? 0x42a46au : 0x91bb4eu;
            Court.Add((Crown+Start)*.5,{Length*1.35,115,53},Color,false,Direction,1);
            Court.Add(Start+End.Vector()*Length*.44,{Length*1.2,89,32},Color,false,End,1);
        }
    };

    // The pickup lanes and outer galleries are shared across the five arenas.
    const uint32 Floors[]={0xc79973,0x927969,0xb7afaf,0x3e4659,0x997362};
    const uint32 Walls[]={0xc8855a,0x805a4a,0x426078,0x30374f,0x623f45};
    const uint32 Tops[]={0xffe6bc,0xf2cda5,0xf3eddf,0x8cbace,0xd7b690};
    const uint32 Skies[]={0x1eaaeb,0x68b6cb,0x7d93cd,0x382867,0xef976e};
    const uint32 Sand=Walls[Map], Trim=Tops[Map], Sky=Skies[Map];
    auto Deck = [&](double X,double Y,double Z,double W,double D,uint32 Accent)
    {
        Court.Add({X,Y,Z-38},{W,D,76},InkBlue,true);
        Court.Add({X,Y,Z-6},{W-1,D-1,16},Trim);
        Court.Add({X,Y,Z-24},{W+7,D+7,9},Accent,false,Zero,0,true);
    };
    auto Pillar = [&](double X,double Y,double H,double D,uint32 Accent)
    {
        Court.Add({X,Y,H*.5},{D,D,H},Sand,true,Zero,2);
        for (double Z : {32.,H-30}) Court.Add({X,Y,Z},{D+24,D+24,64},Trim,false,Zero,2);
        Court.Add({X,Y,H-82},{D+9,D+9,20},Accent,false,Zero,2,true);
    };
    if (!Map)
    {
        Court.BuildTemple();
        for (int s : {-1,1})
            for (int v : {-1,1})
            {
                Palm({s*4990.,v*2320.,190.},1090.+v*s*123.,v*118.);
                Palm({s*2160.,v*3620.,180.},1030.+v*s*80.,s*123.);
                Palm({s*3830.,v*4120.,260.},1330.+v*s*70.,v*82.);
            }
    }
    else if (Map==3)
    {
        // Four deep wells around the central crossing. Bright lips mark falls.
        for (int s : {-1,1})
        {
            Court.Add({s*2360.,0,-80},{1880,5200,160},Floors[Map],true);
            Court.Add({0,s*2000.,-80},{2840,1200,160},Floors[Map],true);
            for (int t : {-1,1})
            {
                Court.Add({s*840.,t*820.,-510},{1160,1160,18},0xfb395e,false,Zero,0,true);
                for (int v : {-1,1})
                {
                    Court.Add({s*840.+v*588,t*820.,1},{16,1160,3},Hot,false,Zero,0,true);
                    Court.Add({s*840.,t*820.+v*588,1},{1160,16,3},Hot,false,Zero,0,true);
                }
                Deck(s*835.,t*830.,145,390,390,Hot);
                Pillar(s*2010.,t*770.,430,300,Hot);
            }
        }
        Deck(0,0,0,520,2800,Gold);
        for (int s : {-1,1}) Deck(s*840.,0,0,1160,480,Gold);
    }
    else
    {
        Court.Add({0,0,-80},{6600,5200,160},Floors[Map],true);
        for (int i=-6; i<=6; ++i)
            for (int j=-5; j<=5; ++j)
                Court.Add({500.*i,460.*j,0},{494,455,3.0},(i+j)%2 ? Floors[Map]+0x111111 : Floors[Map]+0x1c1c1c);
    }
    for (int s : {-1,1})
    {
        const auto Accent=s<0 ? Teal : Hot;
        if (Map==1)
        {
            // Long north/south viaducts with a high cross lane and low vaults.
            Deck(s*615.,0,320,390,3080,Accent);
            Deck(s*1300.,s*630.,320,980,390,Accent);
            for (int j : {-1,1})
            {
                Pillar(s*615.,j*970.,244,235,Gold);
                Pillar(s*615.,j*385.,244,190,Gold);
                Pillar(s*1850.,j*630.,320,310,Accent);
                Pillar(s*2270.,j*1100.,158,285,Accent);
            }
        }
        else if (Map==2)
        {
            // Staggered balconies around an open duelling floor.
            Deck(s*1550.,0,450,485,2560,Gold);
            for (int j : {-1,1})
            {
                for (int i : {0,1,2}) Pillar(s*1550.,j*(345.+408*i),374,188,Accent);
                Deck(s*925.,j*1320.,370,770,310,Accent);
                Pillar(s*870.,j*1285.,294,222,Gold);
                Pillar(s*2170.,j*900.,175,330,Gold);
                Pillar(s*550.,j*535.,670,180,Accent);
                Court.Add({s*550.,j*535.,735},{122,122,122},Gold,false,FRotator(45,0,45),0,true);
            }
            Deck(0,s*535.,670,1280,195,Gold);
        }
        else if (Map==4)
        {
            // Fortified ends. Flanking ramps bypass the narrow gates.
            Deck(s*2250.,0,415,540,2470,Accent);
            for (int j : {-1,1})
            {
                Court.Add({s*2250.,j*715.,170},{530,710,340},Stone,true);
                Court.Add({s*1978.,j*715.,188},{20,622,205},Accent);
                Court.Add({s*1340.,j*911.,188},{740,364,376},InkBlue,true);
                Deck(s*1340.,j*911.,415,765,375,Accent);
                Court.Add({s*625.,j*911.,187},{836,358,37},Trim,true,FRotator(s*30,0,0));
                Pillar(s*2360.,j*1100.,645,321,Accent);
                for (int i : {0,1,2}) Court.Add({s*2030.,j*(165.+315*i),478},{105,145,126},Sand,true);
            }
        }
    }
    for (int s : {-1,1})
    {
        uint32 Team = s < 0 ? Teal : Hot;
        if (Map)
        {
            Court.Add({s*3340.,0,395},{180,5420,790},Sand,true);
            Court.Add({0,s*2630.,370},{6720,200,740},Sand,true);
            Court.Add({s*3340.,0,811},{230,5420,52},Trim);
            Court.Add({0,s*2630.,756},{6700,240,40},Trim);
            Court.Add({s*3240.,0,95},{32,5160,190},InkBlue);
            Court.Add({0,s*2520.,80},{6520,32,160},InkBlue);
            Court.Add({s*3240.,0,634},{40,5250,72},Team);
            Court.Add({0,s*2520.,585},{6500,40,52},Team);
            // Invisible outer boundary above parapets.
            Court.Add({s*3520.,0,1250},{320,5700,3200},1,true);
            Court.Add({0,s*2810.,1250},{7040,340,3200},1,true);
            for (int j=-3;j<=3;++j)
            {
                double Y = j*766.;
                Court.Add({s*3170.,Y,445},{190,156,890},Stone,true);
                Court.Add({s*3170.,Y,867},{230,224,112},Trim);
                Court.Add({s*3170.,Y,86},{220,205,172},Dark);
                if (j==3) continue;
                Court.Add({s*3240.,Y+383,412},{55,520,380},Dark);
                Court.Add({s*3205.,Y+383,386},{30,454,320},Team);
                for (int k=-1;k<=1;++k)
                    Court.Add({s*3180.,Y+383+k*108,386},{20,26,202},Gold,false,FRotator(0,0,s*24));
            }
            for (int v : {-1,1})
            {
                const double Y = v * 1160.;
                Court.Add({s*3172.,Y,821},{52,60,862},InkBlue);
                Court.Add({s*3172.,Y,1264},{87,94,105},Gold,false,Zero,1);
                Court.Add({s*3165.,Y+v*173.,1167},{19,304,127},Team);
                Court.Add({s*3163.,Y+v*305.,1167},{22,32,126},Gold);
                Court.Add({s*3165.,Y+v*386.,1149},{18,122,91},Team,false,FRotator(0,0,v*18));
            }
        }
        // Raised gallery and two walkable ramps, with two paths under the solar hoops.
        Court.Add({0,s*2040.,144},{1520,1000,288},InkBlue,true);
        Court.Add({0,s*2040.,304},{1526,1006,32},Trim,true);
        Court.Add({0,s*1535.,244},{1510,30,30},Gold,false,Zero,0,true);
        Court.Add({0,s*2040.,321},{1500,955,2},Team);
        for (int t : {-1,1})
        {
            FRotator Angle(-t*24,0,0);
            Court.Add({t*1108.,s*2020.,138},{810,905,46},Stone,true,Angle);
            for (int v : {-1,1}) Court.Add({t*1117.,s*2020.+v*407,164},{780,36,7},Gold,false,Angle);
            if (Map) continue;
            Court.Add({t*850.,s*820.,171},{462,405,342},InkBlue,true);
            Court.Add({t*850.,s*820.,40},{489,424,80},Dark);
            Court.Add({t*850.,s*820.,274},{482,420,108},t < 0 ? Teal : Hot);
            Court.Add({t*850.,s*820.,350},{485,428,32},Trim,true);
            Court.Add({t*850.,s*820.,167},{476,417,20},Gold);
            for (int v : {-1,1})
            {
                Court.Add({t*850.+v*185,s*820.,119},{42,431,196},Dark);
                Court.Add({t*850.+v*188,s*820.,275},{18,425,65},Trim);
                Court.Add({t*850.,s*820.+v*156,109},{481,35,210},Dark);
            }
            Court.Add({t*850.,s*820.,368},{420,374,6},t<0 ? Teal : Hot);
            Court.Add({t*2160.,s*950.,203},{410,480,406},Sand,true);
            Court.Add({t*2160.,s*950.,422},{449,517,32},Stone,true);
            Court.Add({t*2160.,s*950.,345},{428,498,83},InkBlue);
            Court.Add({t*2160.,s*950.,85},{436,504,170},t < 0 ? Teal : Hot);
            Court.Add({t*2160.,s*950.,296},{436,505,13},Gold,false,Zero,0,true);
            // Two approaches to the side towers. The inner shelf catches
            // an apex, the outer one needs a well-timed jump across the sill.
            // One continuous collision face. The decorative overhang can
            // otherwise catch a rising capsule and cancel a glancing jump.
            Court.Add({t*1820.,s*950.,109.5},{264,224,219},Dark,true);
            Court.Add({t*1820.,s*950.,214},{272,234,12},Gold);
            Court.Add({t*2160.,s*1315.,124},{244,246,248},Dark,true);
            Court.Add({t*2160.,s*1315.,255},{252,254,14},Team,true);
            Court.Add({t*2160.,s*2055.,11},{256,108,22},Gold,true);
            for (int k=0;k<3;++k)
                Court.Add({t*(1180.+k*160),s*305.,3},{95,34,4},InkBlue,false,FRotator(0,-t*s*32,0));
            Court.Add({t*606.,s*2310.,785},{130,190,930},Stone,true);
            Court.Add({t*606.,s*2310.,1195},{190,240,126},Gold);
            Court.Add({t*606.,s*2208.,907},{104,21,532},Team);
        }
        if (Map) for (int j=-3;j<=3;++j)
        {
            Court.Add({j*965.,s*2500.,436},{175,162,872},Stone,true);
            Court.Add({j*965.,s*2500.,862},{218,192,85},Trim);
        }
        Court.Add({0,s*2310.,1265},{1460,242,104},InkBlue);
        Court.Add({0,s*2310.,1326},{1560,255,42},Gold);
        Court.Add({0,s*2310.,1175},{880,53,102},Team);
        if (!Map) continue;
        // Backdrops are outside the collision volume.
        for(int i=-2; i<=2; ++i)
        {
            double X = i*1540.+370;
            double H = 1460+320*FMath::Cos(double(i+2*s));
            Court.Add({X,s*3940.,H*.5},{840,830,H},Stone,false,Zero,2);
            Court.Add({X,s*3940.,H},{960,960,178},InkBlue,false,Zero,2);
            Court.Add({X,s*3940.,H+90},{1040,1040,64},Gold,false,Zero,2);
            Court.Add({X,s*3940.,H+105},{925,925,805},Team,false,Zero,1);
            Court.Add({X,s*3940.,H+577},{106,106,210},Gold,false,Zero,3);
        }
    }
    for (int j=0;j<36;++j)
    {
        const double A = j*10.;
        auto Rot = FRotator(0,A,0);
        Court.Add(Rot.RotateVector(FVector(540,0,3)),{27,86,4},j%3 ? InkBlue : Gold,false,Rot);
        if (!Map) continue;
        auto Peak = Rot.RotateVector(FVector(7300+(j%4)*420,0,0));
        auto H = double(1550 + (j*5347)%2040);
        Court.Add(Peak+FVector(0,0,H*.26),{2050,2290,H},j%2 ? 0xb56653 : 0xda8058,false,Rot,2);
        Court.Add(Peak+FVector(0,0,H*.73),{2010,2270,103},0xfbba7a,false,Rot,2);
        Court.Add(Peak+FVector(0,0,H*.81),{1700,1960,H*.18},0xe49462,false,Rot,2);
        Court.Add(Peak+FVector(0,0,H*.91),{1640,1900,70},0xfabc80,false,Rot,2);
        Court.Add(Peak+FVector(0,0,H*.95),{1470,1800,H*.097},0xc77553,false,Rot,2);
        if (j % 4 == 2)
        {
            auto Cloud = Peak*1.7 + FVector(0,0,5050+(j%3)*1300);
            for (int k=-2; k<=2; ++k)
                Court.Add(Cloud+Rot.RotateVector(FVector(0,k*730,0)),{1070,1900,930.-FMath::Abs(k)*308},0xfff8e6,false,Rot,1,true);
        }
    }
    Court.Add({0,0,0},{10000,10000,10000},Sky,false,Zero,4,true);
}

void Relay::BuildCourt(UWorld* World)
{
    FActorSpawnParameters Params;
    auto* State=World->GetGameState<ARelayState>();
    const int Map=State->Arena;
    Params.Name=FName(*FString::Printf(TEXT("RelayCourt_%d"),Map));
    Params.bDeferConstruction = true;
    auto* Actor = World->SpawnActor<AActor>(Params);
    State->Geometry=Actor;
    Actor->SetNetAddressable();
    Actor->FinishSpawning(FTransform::Identity);
    auto* Base = NewObject<USceneComponent>(Actor);
    Base->SetMobility(EComponentMobility::Static);
    Actor->SetRootComponent(Base);
    Base->RegisterComponent();
    FRelayCourt Court{ Actor, Map==0, {} };
    if (Map==LostFort) Court.BuildFort();
    else BuildOriginalCourt(Court,Map);
    const auto Zero=FRotator::ZeroRotator;
    constexpr uint32 Dark=0x15233e, Teal=0x15828d;
    for (auto Spot : Items(Map))
    {
        if (Spot.Kind==Pad) continue;
        const double D = IsSuper(Spot.Kind) ? 212 : 136;
        Court.Add(Spot.Floor+FVector(0,0,5),{D,D,10},Dark,false,Zero,2);
        Court.Add(Spot.Floor+FVector(0,0,11),{D*.85,D*.85,4},PickupColors[Spot.Kind],false,Zero,2,true);
        Court.Add(Spot.Floor+FVector(0,0,14),{D*.67,D*.67,3},Teal,false,Zero,2);
    }
    for (const auto& Pair : Court.Batches) Pair.Value->RegisterComponent();

    if (State->Built>=0) return;
    auto Light = [World](FRotator Rotation, float Power, uint32 Color, bool Shadow)
    {
        auto* Sun = World->SpawnActor<ADirectionalLight>();
        auto* Comp = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
        Comp->SetMobility(EComponentMobility::Movable);
        Sun->SetActorRotation(Rotation);
        Comp->SetIntensity(Power);
        Comp->SetForwardShadingPriority(Shadow ? 1 : 0);
        Comp->SetLightColor(Ink(Color));
        Comp->SetCastShadows(Shadow);
    };
    Light(FRotator(-46,33,0),3.7f,0xffefcf,true);
    Light(FRotator(-33,218,0),1.85f,0xb6ddff,false);
    Light(FRotator(28,-56,0),1.15f,0xffcfad,false);
    Light(FRotator(21,123,0),1.25f,0xc0eaff,false);
    auto* FogActor = World->SpawnActor<AExponentialHeightFog>();
    auto* Fog = FogActor->GetComponent();
    Fog->SetMobility(EComponentMobility::Movable);
    Fog->SetFogDensity(.034f);
    Fog->SetFogHeightFalloff(.25f);
    Fog->SetFogInscatteringColor(Ink(0xffdfba));
    Fog->SetStartDistance(2650);
    Fog->SetFogMaxOpacity(.34f);
}

void ARelayState::Rebuild()
{
    if (Built==Arena) return;
    ClearMarks();
    if (Geometry)
    {
        Geometry->Rename(nullptr,nullptr,REN_DontCreateRedirectors|REN_NonTransactional);
        Geometry->Destroy();
    }
    Tokens.Reset();
    BuildCourt(GetWorld());
    if (HasAuthority()) BuildRoutes();
    Built=Arena;
    UE_LOG(LogTemp,Display,TEXT("RR arena=%d"),Built);
    BuildTokens();
}

void ARelayState::BeginPlay()
{
    Super::BeginPlay();
    SetActorHiddenInGame(false);
    Rebuild();
    if (GetWorld()->AllowAudioPlayback() && GetNetMode()!=NM_DedicatedServer)
    {
        WarmAudio();
        LoadBattleClips();
    }
    if (GetNetMode()!=NM_DedicatedServer)
        ImpactMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/M_RelayImpact.M_RelayImpact"));
}

void ARelayState::BuildTokens()
{
    if (HasAuthority()) BackAt.Init(0,Items(Built).Num());
    if (GetNetMode() == NM_DedicatedServer) return;
    for (const auto& Spot : Items(Built))
    {
        auto* Token = NewObject<USceneComponent>(Geometry.Get());
        Token->RegisterComponent();
        BuildPickup(Token,Spot.Kind);
        if (Spot.Kind==Pad)
        {
            Token->SetWorldLocation(Spot.Floor);
            Tokens.Add(nullptr); // Pads stay on the ground and never respawn.
        }
        else Tokens.Add(Token);
    }
}
