#include "CourtBuilder.h"

namespace
{
    constexpr uint32 Dune=0xd59b63, Limestone=0xf5d7a3, Sun=0xffb835;
    constexpr uint32 Basalt=0x17223b, Lapis=0x20486b, Jade=0x117e84, Ochre=0xb55732;
    constexpr int Ball=1, Drum=2, Pyramid=5, Taper=6;
    const auto Flat=FRotator::ZeroRotator;
}

void FRelayCourt::BuildTemple()
{
    // One uninterrupted collision surface. The two processional aisles connect
    // both courts, so the super pickups have three approaches each.
    Add({0,0,-80},{9800,7000,160},0xdcb98a,true);
    // Ground the skyline beyond the parapets without extending the walkable area.
    Add({0,0,-298},{52000,52000,304},Dune);
    for (int I=0; I<18; ++I)
    {
        const FRotator Yaw(0,I*20,0);
        const double H=1200.+(I*751)%1180;
        Add(Yaw.Vector()*(11800.+1500*(I%3))-FVector(0,0,180),
            {6900,10900,H},I%2 ? Dune : Limestone,false,Yaw,Ball);
    }
    auto Column=[&](double X,double Y,double H,double D)
    {
        Add({X,Y,H*.5},{D,D,H},Limestone,true,Flat,Drum);
        for (double Z : {45.,H-48})
            Add({X,Y,Z},{D+44,D+44,90},Lapis,false,Flat,Drum);
        for (double Z : {100.,142.,H-236,H-178,H-96})
            Add({X,Y,Z},{D+8,D+8,18},Sun,false,Flat,Drum);
        Add({X,Y,H-207},{D+6,D+6,44},Jade,false,Flat,Drum);
        // Lotus capitals and a painted reed fan at the base.
        for (int I=0; I<12; ++I)
        {
            FRotator Yaw(0,I*30,0);
            const auto Axis=Yaw.Vector();
            Add(FVector(X,Y,H-129)+Axis*(D*.49),{65,D*.24,153},I%2 ? Lapis : Jade,false,FRotator(73,Yaw.Yaw,0),Ball);
            Add(FVector(X,Y,221)+Axis*(D*.495),{16,D*.155,155},I%2 ? Jade : Ochre,false,Yaw,Ball);
        }
    };
    // Mirrored winged scarabs in shallow relief on the central cover.
    // These are decoration only, including the trim on the jump ledges.
    for (int X : {-1,1})
        for (int Y : {-1,1})
        {
            const FVector Shrine(X*850.,Y*820.,0);
            for (int Face=0; Face<4; ++Face)
            {
                const FRotator Yaw(0,Face*90,0);
                const FVector Center=Shrine+Yaw.Vector()*(Face%2 ? 214 : 244);
                auto Inlay=[&](FVector At,FVector Size,uint32 Color,double Angle=0.,int Mesh=0)
                {
                    Add(Center+Yaw.RotateVector(At),Size,Color,false,FRotator(0,Yaw.Yaw,Angle),Mesh);
                };
                Inlay({1,0,161},{8,102,102},Sun,45);
                Inlay({6,0,161},{10,87,87},Lapis,45);
                Inlay({14,0,162},{16,66,85},Sun,0,Ball);
                Inlay({17,0,211},{17,31,31},Limestone,0,Ball);
                Inlay({23,0,151},{5,4,50},Lapis);
                for (int V : {-1,1})
                {
                    Inlay({4,V*82.,267},{12,138,9},Sun,-V*14.);
                    for (int J=0; J<6; ++J)
                        Inlay({3,V*(43.+J*20),245.+J*6},{11,14,39.-J*4},Limestone,V*25.);
                }
            }
            // Frame the side galleries with bands and a stepped frieze.
            const double GX=X*606., GY=Y*2310.;
            for (double Z : {366.,471.,1045.,1120.})
                Add({GX,GY,Z},{146,208,37},Z==366 || Z==1120 ? Lapis : Sun);
            for (int J=0; J<5; ++J)
            {
                Add({GX,GY-Y*117.,640.+J*91},{48,14,48},Sun,false,FRotator(45,0,0));
                Add({GX,GY-Y*126.,640.+J*91},{28,7,28},Basalt,false,FRotator(45,0,0));
            }
            for (int J=0; J<7; ++J)
            {
                Add({X*(90.+J*97),Y*2179.,1254},{74,25,42},J%2 ? Sun : Jade);
                Add({X*(90.+J*97),Y*2178.,1294},{29,27,42},Limestone);
            }
            // Flying sun above the side galleries.
            Add({GX,GY,1423},{161,169,152},Sun,false,Flat,Pyramid);
            for (int J=0; J<6; ++J)
                Add({X*(125.+J*70),Y*2172.,1163.+J*7},{55,18,104.-J*11},Sun,false,FRotator(X*20,0,0));
            Add({X*2160.,Y*698.,225},{79,22,79},Lapis,false,FRotator(45,0,0));
            Add({X*2160.,Y*683.,225},{52,11,52},Sun,false,FRotator(45,0,0));
        }
    for (int S : {-1,1})
    {
        Add({0,S*2170.,1183},{167,21,167},Sun,false,Flat,Ball,true);
        Add({0,S*2159.,1183},{112,21,112},Ochre,false,Flat,Ball);
        Add({0,S*2144.,1183},{54,19,54},Sun,false,Flat,Ball,true);
    }
    auto SunDisk=[&](FVector Center, double Radius)
    {
        for (int I=0; I<48; ++I)
        {
            const double T=PI*I/24;
            Add(Center+FVector(0,Radius*FMath::Cos(T),Radius*FMath::Sin(T)),
                {24,Radius*.071,Radius*.116},Sun,false,FRotator(0,0,-I*7.5),0,true);
        }
    };
    for (int S : {-1,1})
    {
        const auto Paint=S<0 ? Ochre : Jade;
        // The high invisible section also keeps launch-pad jumps in bounds.
        // Keep the solid face within 14 cm of the deepest ornament, including
        // above jump height. The old 148 cm recess could hide a whole player.
        Add({S*4900.,0,355},{400,7020,710},Dune,true);
        Add({0,S*3500.,355},{9800,240,710},Dune,true);
        Add({S*4950.,0,1650},{500,7100,3300},1,true);
        Add({0,S*3550.,1650},{10000,340,3300},1,true);
        for (double Z : {94.,606.,716.})
        {
            const double H=Z==94 ? 188 : Z==606 ? 72 : 54;
            const auto Color=Z==94 ? Lapis : Z==606 ? Paint : Limestone;
            Add({S*4820.,0,Z},{252,6910,H},Color);
            Add({0,S*3490.,Z},{9680,244,H},Color);
        }
        // Tall cartouches on the end walls. The ankh and twin chevrons
        // distinguish the red and turquoise shrines at a distance.
        for (int J=-3; J<=3; ++J)
        {
            const double Y=J*941.;
            Add({S*4701.,Y,402},{10,446,475},Basalt);
            Add({S*4697.,Y,398},{8,421,442},Paint);
            for (int V : {-1,1})
                Add({S*4691.,Y+V*187,398},{6,12,414},Sun);
            if (S<0)
            {
                Add({-4692,Y,486},{10,138,169},Sun,false,Flat,Ball);
                Add({-4690,Y,486},{9,89,116},Paint,false,Flat,Ball);
                Add({-4691,Y,323},{8,33,203},Sun);
                Add({-4692,Y,395},{7,225,32},Sun);
            }
            else for (int V : {-1,1})
                for (int K : {0,1,2})
                    Add({4692,Y+V*66,290.+K*99},{10,153,30},Sun,false,FRotator(0,0,-V*24));
        }
        for (int V : {-1,1})
        {
            for (int J=0; J<4; ++J)
                Column(S*4610.,V*(490.+J*905),1020,184);
            for (int J=0; J<5; ++J)
                Column((490.+J*926)*V,S*3270.,896,176);
            // Gatehouses keep a clear sightline along X through the central lane.
            Column(S*3230.,V*546.,1050,224);
            Column(S*3230.,V*1590.,810,247);
            Add({S*3230.,V*1068.,809},{290,1292,117},Lapis,true);
            Add({S*3230.,V*1068.,886},{320,1325,40},Sun,true);
            Add({S*3230.,V*1068.,948},{350,1350,90},Limestone,true);
            Add({S*3230.,V*1068.,1026},{330,1330,67},Paint,true);
            Add({S*2940.,V*2770.,139},{515,404,278},Dune,true);
            Add({S*2940.,V*2770.,259},{541,429,35},Lapis);
            Add({S*2940.,V*2770.,239},{532,423,12},Sun);
            // Obelisks with inset blue enamel and gilded pyramidions.
            const double X=S*3850., Y=V*1350.;
            Add({X,Y,103},{284,284,206},Basalt,true);
            Add({X,Y,193},{295,295,41},Sun);
            Add({X,Y,808},{178,178,1206},1,true);
            Add({X,Y,808},{204,204,1206},Limestone,false,Flat,Taper);
            Add({X,Y,1486},{160,160,150},Sun,false,Flat,Pyramid);
            for (int Side : {-1,1})
            {
                Add({X+Side*90,Y,808},{11,89,1140},Lapis,false,FRotator(Side*1.04,0,0));
                for (int J=0; J<11; ++J)
                    Add({X+Side*(106.-J*1.95),Y,297.+J*100},{11,44,44},Sun,false,FRotator(0,0,45),J%3 ? 0 : Ball);
            }
            // Inlaid routes continue through the upper and lower courtyards.
            for (double Width : {335.,359.})
            {
                Add({S*3770.,V*Width,1},{1810,12,2},Width==335 ? Lapis : Sun);
                Add({S*4170.+V*Width,0,1},{12,6230,2},Width==335 ? Lapis : Sun);
            }
            Add({S*2460.,V*2230.,1},{2020,20,2},Lapis);
            Add({S*2460.,V*2260.,1},{2020,12,2},Sun);
            for (int J=0; J<3; ++J)
            {
                const double Width=3910.-J*770.;
                Add({S*(3400.+J*2470),V*(7410.+J*455),Width*.36-120},
                    {Width,Width,Width*.72},J==0 ? Dune : Limestone,false,FRotator(0,12,0),Pyramid);
            }
        }
        Add({S*3230.,0,1051},{340,1440,158},Dune,true);
        Add({S*3230.,0,1124},{376,1540,51},Lapis,true);
        Add({S*3230.,0,1164},{419,1590,45},Sun,true);
        for (int V : {-1,1})
        {
            const double X=S*3230.+V*179;
            Add({X,0,1056},{41,164,164},Sun,false,Flat,Ball,true);
            for (int Sign : {-1,1})
                for (int K=0; K<10; ++K)
                    Add({X,Sign*(119.+K*57),1034.+K*3},{24,51,127.-K*6},K%2 ? Paint : Lapis,
                        false,FRotator(0,0,Sign*29));
        }
        // A broad sunburst on the floor instead of repeating paving squares.
        for (int J=0; J<32; ++J)
        {
            FRotator R(0,11.25*J,0);
            const FVector Shrine(S*4170.,0,2);
            Add(Shrine+R.Vector()*195.,{J%2 ? 80. : 147.,22,3},J%2 ? Sun : Paint,false,R);
            Add(Shrine+R.Vector()*135.,{22,26,4},Lapis,false,R);
            Add(R.Vector()*(S>0 ? 451. : 576.),{15,S>0 ? 88. : 114.,3},S>0 ? Lapis : Sun,false,R);
        }
    }
    Add({-8970,0,1940},{6100,6100,4392},Dune,false,FRotator(0,17,0),Pyramid);
    SunDisk({6340,40,3430},1150);
    Statue();
}

// Set faces along the processional axis. All sculpture is outside the arena.
void FRelayCourt::Statue()
{
    const FVector Origin(5770,0,0);
    const FRotator Turn(0,38,0);
    auto Form=[&](FVector P,FVector Scale,uint32 Tint,int Mesh=Ball,FRotator Tilt=FRotator::ZeroRotator,bool Glow=false)
    {
        Add(Origin+Turn.RotateVector(P),Scale,Tint,false,(Turn.Quaternion()*Tilt.Quaternion()).Rotator(),Mesh,Glow);
    };
    constexpr uint32 Onyx=0x202239, Edge=0x363654, Copper=0xce7834;
    Add({5770,0,486},{1640,2530,972},Basalt);
    Add({5770,0,944},{1670,2560,98},Sun);
    Form({0,0,1550},{870,1130,1190},Limestone,Taper);
    Form({0,0,2040},{772,989,272},Sun,Drum);
    Form({0,0,2100},{785,1008,84},Lapis,Drum);
    Form({-386,0,1570},{68,409,932},Lapis,0,FRotator(-5,0,0));
    Form({-441,0,1810},{46,225,225},Sun,0,FRotator(0,0,45));
    Form({0,0,2580},{734,1015,1290},Onyx);
    Form({0,0,2890},{861,1590,812},Onyx);
    Form({0,0,3310},{632,636,626},Onyx,Drum);
    for (int S : {-1,1})
    {
        Form({-228,S*291.,2850},{485,717,407},Edge);
        Form({-10,S*760.,2860},{643,586,586},Onyx);
        Form({-21,S*884.,2485},{474,458,1010},Onyx,Ball,FRotator(0,0,S*15));
        Form({-21,S*921.,2410},{448,487,189},Sun,Drum,FRotator(0,0,S*15));
        Form({-21,S*927.,2379},{454,497,62},Jade,Drum,FRotator(0,0,S*15));
        Form({-295,S*967.,2290},{834,344,394},Edge,Ball,FRotator(-29,0,0));
        Form({-517,S*967.,2407},{374,417,216},Sun,Drum,FRotator(62,0,0));
        Form({-698,S*967.,2481},{382,342,409},Onyx);
        for (int I=0; I<4; ++I)
            Form({-829,S*965.,2358.+I*80},{160,275,90},Edge);
    }
    // Broad collar, alternating lapis and gold inlays.
    for (int I=0; I<7; ++I)
        Form({-132,0,2965.+I*52},{1120.-I*67,1610.-I*111,128},I%2 ? (I==3 ? Jade : Lapis) : Sun,
            Drum,FRotator(29,0,0));
    Form({-516,0,2600},{79,212,212},Sun,0,FRotator(0,0,45));
    Form({-567,0,2600},{53,122,122},Jade,0,FRotator(0,0,45));
    // Nemes, high rectangular ears, amber eyes and the characteristic bent snout.
    Form({5,0,3660},{906,881,913},Onyx);
    for (int S : {-1,1})
    {
        Form({48,S*407.,3500},{591,247,879},Lapis,0,FRotator(0,0,S*12));
        for (int I=0; I<8; ++I)
            Form({48,S*(482.-I*18),3168.+I*88},{610,262,36},Sun,0,FRotator(0,0,S*12));
        Form({-74,S*277.,4210},{192,207,766},Onyx,0,FRotator(-9,0,S*12));
        Form({-185,S*297.,4282},{39,113,558},Copper,0,FRotator(-9,0,S*12));
        Form({-30,S*346.,4562},{216,243,102},Sun,0,FRotator(-9,0,S*12));
        Form({-292,S*217.,3718},{350,282,434},Onyx);
        Form({-429,S*233.,3802},{152,273,122},Sun,Ball,FRotator(0,0,-S*22));
        Form({-465,S*221.,3802},{137,180,69},0xff6923,Ball,FRotator(0,0,-S*22),true);
        Form({-450,S*226.,3895},{150,362,105},Onyx,0,FRotator(0,0,-S*22));
    }
    Form({-368,0,4003},{158,147,147},Sun,0,FRotator(0,0,45));
    Form({-452,0,3637},{607,434,403},Onyx,Ball,FRotator(15,0,0));
    Form({-735,0,3520},{562,283,249},Edge,Ball,FRotator(26,0,0));
    Form({-951,0,3371},{221,236,190},Onyx,Ball,FRotator(36,0,0));
    Form({-650,0,3415},{639,225,89},Copper,Ball,FRotator(22,0,0));
    // A tall ceremonial staff and an open ankh held in the other hand.
    Form({-713,967,2520},{80,80,3300},Sun,Drum);
    Form({-713,967,4170},{219,219,141},Jade,Drum);
    Form({-713,967,4386},{254,254,336},Sun,Pyramid);
    Form({-713,-967,2498},{92,92,842},Sun,Drum);
    Form({-713,-967,2776},{95,551,92},Sun,0);
    for (int I=0; I<32; ++I)
    {
        const double A=PI*I/16;
        Form({-713,-967.+162*FMath::Cos(A),3026.+227*FMath::Sin(A)},{87,80,90},Sun,Ball);
    }
}
