#include "Relay.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

using namespace Relay;

namespace
{
    void Finish(UStaticMeshComponent* Part, uint32 RGB)
    {
        static TWeakObjectPtr<UMaterialInterface> Alloy;
        if (!Alloy.IsValid())
            Alloy=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/M_RelayAlloy.M_RelayAlloy"));
        if (!Alloy.IsValid()) { Tint(Part,Ink(RGB)); return; }
        auto* Material=UMaterialInstanceDynamic::Create(Alloy.Get(),Part);
        Material->SetVectorParameterValue(TEXT("Finish"),Ink(RGB));
        Part->SetMaterial(0,Material);
    }

    // X runs along the silhouette, +Y faces the viewer. Batch repeated details
    // per pickup so a whole model can bob and disappear with one parent.
    struct FPickup
    {
        USceneComponent* Root;
        TMap<uint64,UInstancedStaticMeshComponent*> Parts;
        bool Textured=false;
        static constexpr uint32 InkBlue=0x101934, Steel=0x34476a, Ivory=0xfff3d9;
        static constexpr uint32 Ice=0x96ffff, Lime=0x31ffa0, Cyan=0x23cdff;

        void Part(int Mesh, FVector At, FVector Size, uint32 RGB, double Pitch=0, bool Lit=false, double Roll=0)
        {
            const uint64 Key=RGB | (uint64(Mesh)<<32) | (uint64(Lit)<<40);
            auto*& Batch=Parts.FindOrAdd(Key);
            if (!Batch)
            {
                Batch=NewObject<UInstancedStaticMeshComponent>(Root->GetOwner());
                Batch->SetupAttachment(Root);
                UStaticMesh* Surface=MeshOf(Mesh);
                if (Textured && Mesh==0)
                {
                    static TWeakObjectPtr<UStaticMesh> Panel;
                    if (!Panel.IsValid())
                        Panel=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Effects/SM_RelayPanel.SM_RelayPanel"));
                    if (Panel.IsValid()) Surface=Panel.Get();
                }
                Batch->SetStaticMesh(Surface);
                Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Batch->SetCanEverAffectNavigation(false);
                Batch->SetReceivesDecals(false);
                Batch->SetCastShadow(false);
                if (Textured && !Lit) Finish(Batch,RGB);
                else Tint(Batch,Ink(RGB)*(Lit ? 1.45f : 1.f),Lit);
            }
            Batch->AddInstance(FTransform(FRotator(Pitch,0,Roll),At,Size/100.));
        }

        void Box(FVector At, FVector Size, uint32 RGB, double Pitch=0, bool Lit=false)
        {
            Part(0,At,Size,RGB,Pitch,Lit);
        }

        void Tube(double X, double Z, double Length, double Diameter, uint32 RGB, bool Lit=false)
        {
            Part(2,{X,0,Z},{Diameter,Diameter,Length},RGB,90,Lit);
        }

        void Weapon(int WeaponId)
        {
            Textured=true;
            const bool Rifle=WeaponId==Pulse, Twin=WeaponId==Fan;
            const uint32 Paint=Rifle ? 0x2862e4 : Twin ? 0xffa112 : 0xe63821;
            const uint32 Beam=Rifle ? 0x50caff : Twin ? 0xffd234 : 0xff5321;
            const uint32 Nickel=0x96adc1;
            // Layered frame, sloping rear grip and open hand guard.
            Box({-16,0,5},{66,22,26},InkBlue);
            Box({-33,0,-15},{15,15,37},Steel,-21);
            Box({-39,0,-31},{18,18,6},InkBlue,-12);
            Box({-20,0,-17},{23,8,4},InkBlue);
            Box({-10,0,-11},{4,8,15},InkBlue,-14);
            Box({-20,0,-9},{4,6,9},Beam,16,true);
            Box({-19,0,17},{58,24,10},Ivory);
            Box({-20,0,6},{51,25,15},Paint);
            Box({-43,0,7},{9,26,27},Steel,-12);
            for (int Side : {-1,1})
            {
                Box({-21,13.*Side,7},{34,2,9},InkBlue);
                for (int j=0; j<3; ++j)
                    Box({-32.+10*j,14.2*Side,7},{6,1,6},Beam,-18,true);
            }

            // Inset status strip, fasteners, broken trim and raised dorsal ribs.
            Box({-43,0,19},{7,27,4},Nickel,-12);
            Box({-39,0,22.6},{6,19,1.8},Paint);
            for (int Sign : {-1,1})
            {
                Part(2,{-40,Sign*7.,23.6},{2.6,2.6,.7},InkBlue);
                Box({-40,Sign*7.,24.},{1.7,.5,.3},Nickel);
                Box({-30,Sign*10.,22.6},{10,1.5,1.6},InkBlue);
                Box({-30,Sign*10.,23.5},{6,1,.4},Beam,0,true);
            }
            for (int j=0; j<4; ++j)
            {
                Box({-37.+j*1.9,0,-24.+j*5},{16,16,2},InkBlue,-12);
                Box({-32.+j*5.,0,22.4},{2.7,21,1.8},Steel);
            }
            for (int Sign : {-1,1})
            {
                Box({-18,12.4*Sign,17},{34,1.6,5},Steel);
                Box({-19,13.4*Sign,17},{19,1,1.4},Beam,0,true);
                Box({-19,13.3*Sign,-1},{34,1.5,3},Nickel);
                for (double X : {-43.,-3.})
                {
                    Part(2,{X,13.5*Sign,7},{4.5,4.5,2},Nickel,0,false,90);
                    Box({X,14.7*Sign,7},{3,1,1},InkBlue,28);
                }
                for (int j=0;j<3;++j)
                    Box({-9.+j*2.5,13.5*Sign,17},{1.2,1,3.5},Ivory,-22);
            }
            // Rear-facing illuminated instrument panel, visible in first person.
            Box({-48,0,10},{4,22,15},InkBlue);
            Box({-50.2,0,11},{1,16,8},Steel);
            Box({-51,0,11},{1,14,6},InkBlue);
            for (int j=-1;j<=1;++j) Box({-51.7,j*4.,11},{1,2.4,3.4},Beam,0,true);
            if (Rifle)
            {
                // Long split silhouette, raised optic and three blue power cells.
                Box({-62,0,12},{40,16,11},Paint);
                Box({-65,0,1},{40,12,7},Steel,21);
                Box({-82,0,2},{10,20,34},InkBlue,-9);
                Box({-77,0,7},{4,21,20},Beam,-9,true);
                Box({-13,0,24},{27,11,6},InkBlue);
                Tube(-13,31,25,12,Steel);
                Tube(-25,31,5,16,InkBlue);
                Tube(-28,31,2,14,Nickel);
                Tube(-29.2,31,1.5,12,InkBlue);
                Tube(-30,31,1,9,0x226282);
                Tube(-30.6,31,.8,4,Beam,true);
                for (int j=0;j<4;++j) Tube(-20.+j*3.,31,1.6,13,InkBlue);
                for (int j=0;j<6;++j) Box({8.+j*7,0,24},{4,15,3},Steel);
                for (int j=0;j<3;++j) Box({-55.-j*7,0,12},{3,17,9},Steel,-20);
                Box({-62,0,18},{32,13,3},Nickel);
                Tube(1,31,4,14,Beam,true);
                Box({-13,0,31},{15,13,3},Beam,0,true);
                Box({8,0,-17},{20,17,34},InkBlue,14);
                Box({12,0,-32},{22,20,7},Paint,14);
                Box({8,0,-17},{11,18,18},Beam,14,true);
                Tube(49,9,65,12,InkBlue);
                Box({29,0,9},{44,25,24},Paint);
                Box({29,0,20},{43,21,6},Ivory);
                Box({30,0,5},{42,26,6},Beam,0,true);
                for (int j=0; j<3; ++j) Box({20.+10*j,0,11},{4,27,15},InkBlue,-20);
                Tube(57,9,7,16,Beam,true);
                Tube(78,9,23,19,Steel);
                Tube(83,9,5,20,Beam,true);
                Tube(90,9,3,12,InkBlue);
                Tube(92,9,1.5,7,Beam,true);
                for (int j=0;j<3;++j) Tube(69.+j*4,9,1.6,20,InkBlue);
                Box({46,0,12},{7,28,25},Steel,8);
                Box({47,0,14},{3,29,19},Nickel,8);
            }
            else if (Twin)
            {
                // Two stacked luminous apertures and a ribbed amber slide.
                Box({-56,0,4},{37,19,19},Paint,13);
                Box({-70,0,-3},{13,22,34},InkBlue,-12);
                Box({-66,0,-1},{6,23,25},Beam,-12,true);
                Box({-26,0,24},{18,15,8},Steel);
                Box({-27,0,28},{15,12,2},Nickel);
                for (int Sign : {-1,1})
                {
                    Box({-31,Sign*6.,29},{9,4,6},InkBlue);
                    Box({-36,Sign*6.,29},{1,2,3},Beam,0,true);
                }
                Box({-57,0,5},{11,21,18},Steel,13);
                Box({-57,0,5},{4,22,16},Ivory,13);
                Box({37,0,31},{52,9,4},InkBlue);
                Box({37,0,33},{47,4,1},Nickel);
                for (int j=0;j<5;++j) Box({25.+j*7,0,32},{3,12,4},Steel);
                for (double Z : {1.,20.})
                {
                    Tube(40,Z,65,20,InkBlue);
                    Tube(47,Z,37,21,Paint);
                    Tube(41,Z,4,22,Steel);
                    Tube(48,Z,4,22,Steel);
                    Tube(61,Z,5,22,Beam,true);
                    Tube(70,Z,9,23,Steel);
                    Tube(75,Z,3,17,Beam,true);
                    Tube(77,Z,2,11,InkBlue);
                }
                Box({13,0,10},{19,26,42},Steel,-9);
                Box({13,0,32},{20,23,4},Nickel);
                Box({13,0,34},{15,18,3},InkBlue);
                for (int j=-1;j<=1;++j) Box({13,j*5.,36},{10,2.5,1},Beam,0,true);
                Box({13,0,10},{8,27,39},Beam,-9,true);
                Box({34,0,-11},{46,28,16},Paint);
                Box({34,0,-19},{37,24,6},InkBlue);
                for (int j=0; j<4; ++j) Box({20.+9*j,0,-11},{4,30,13},InkBlue,12);
            }
            else
            {
                // Large turbine housing with an exposed spherical energy core.
                Box({-53,0,4},{16,29,38},Paint);
                Box({-60,0,4},{7,32,41},InkBlue);
                Box({-19,0,33},{39,13,6},Steel);
                for (int Sign : {-1,1}) Box({-19.+17*Sign,0,26},{6,13,15},Steel,Sign*18.);
                Box({-62,0,6},{5,24,23},Steel);
                Box({-65,0,6},{3,19,15},InkBlue);
                for (int j=-1;j<=1;++j) Box({-67,0,6.+j*4},{1,12,2},Beam,0,true);
                for (int j=0;j<5;++j) Box({-31.+j*6,0,36},{3,15,2},Nickel);
                Tube(34,4,68,46,InkBlue);
                Tube(47,4,5,55,Nickel);
                for (int i=0;i<12;++i)
                {
                    const double A=PI*i/6.;
                    Part(0,{66,31.*FMath::Cos(A),4.+31.*FMath::Sin(A)},{9,5,6},InkBlue,0,false,-i*30.);
                }
                Tube(26,4,47,53,Paint);
                Tube(58,4,10,55,Ivory);
                Tube(70,4,16,63,Steel);
                Tube(74,4,5,65,Beam,true);
                Tube(79,4,3,51,InkBlue);
                Tube(81,4,3,36,Beam,true);
                Tube(83,4,3,26,InkBlue);
                Part(2,{24,0,4},{48,48,54},InkBlue,0,false,90);
                for (int i=0; i<8; ++i)
                {
                    const double Angle=PI*i/4.;
                    Box({24.+19*FMath::Cos(Angle),0,4.+19*FMath::Sin(Angle)},{4,55,3},Beam,i*45.,true);
                }
                Part(1,{24,0,4},{38,68,38},Beam,0,true);
                Part(2,{24,0,4},{17,17,69},Ivory,0,true,90);
                for (int Sign : {-1,1}) Box({27,0,4.+27*Sign},{47,21,7},Steel);
            }
        }

        void SunHeart()
        {
            // Nested ruby cabochons and a gold silhouette, visible from both sides.
            for (int Layer=0; Layer<3; ++Layer)
            {
                const double R=1.-Layer*.095;
                const double Depth=28.+Layer*8;
                const uint32 Color=Layer==0 ? InkBlue : Layer==1 ? 0xffc552 : 0xdc002f;
                Box({0,0,-15*R},{88*R,Depth,88*R},Color,45,Layer==2);
                for (int S : {-1,1})
                    Part(2,{S*31.*R,0,16*R},{88*R,88*R,Depth+.25},Color,0,Layer==2,90);
            }
            for (int S : {-1,1})
            {
                Box({0,S*28.,4},{15,6,54},Ivory,0,true);
                Box({0,S*28.,4},{54,6,15},Ivory,0,true);
                Part(1,{-31,S*23.,38},{19,7,9},Ivory,33,true);
            }
        }

        void SunShield()
        {
            Textured=true;
            constexpr uint32 Gold=0xffb837;
            for (int Layer=0; Layer<4; ++Layer)
            {
                const double R=1.-Layer*.105;
                const uint32 Color=Layer==0 ? InkBlue : Layer==1 ? Gold : Layer==2 ? Cyan : 0x073177;
                Box({0,0,26*R},{136*R,24.+Layer*5,73*R},Color,0,Layer==2);
                Box({0,0,-11*R},{96*R,24.+Layer*5,96*R},Color,45,Layer==2);
            }
            for (int S : {-1,1})
            {
                Box({S*32.,0,64},{72,33,12},Gold,-S*12.);
                Box({S*23.,0,-20},{54,43,9},Gold,S*37.);
                for (int J=0; J<3; ++J)
                    Box({S*(67.-J*4),0,29.-J*15},{48.-J*5,15,9},Gold,S*24.);
            }
            Box({0,0,13},{40,43,40},Gold,45);
            Box({0,0,13},{29,48,29},Ice,45,true);
            Box({0,0,13},{17,51,17},Cyan,45,true);
        }

        void Medkit()
        {
            Box({0,0,37},{37,13,7},InkBlue);
            for (int Sign : {-1,1}) Box({Sign*16.,0,29},{7,13,15},InkBlue);
            Box({0,0,-3},{85,31,51},InkBlue);
            Box({0,0,-3},{73,30,63},InkBlue);
            Box({0,0,-3},{78,33,45},Ivory);
            Box({0,0,-3},{68,33,55},Ivory);
            Box({0,0,-3},{49,35,49},0x00664d);
            Box({0,0,-3},{15,38,40},Lime,0,true);
            Box({0,0,-3},{40,37,15},Lime,0,true);
            for (int Sign : {-1,1})
            {
                Box({37.*Sign,0,-3},{10,35,33},0x00664d);
                Box({37.*Sign,0,-3},{6,36,22},Lime,0,true);
                for (int Row : {-1,1}) Box({35.*Sign,0,-3.+21*Row},{14,35,12},Steel);
            }
        }

        void Armor()
        {
            // Broad crown over a tapered V. Nested chevrons read from either side.
            Box({0,0,13},{82,23,43},InkBlue);
            Box({0,0,-6},{57,23,57},InkBlue,45);
            Box({0,0,13},{72,25,33},Cyan,0,true);
            Box({0,0,-5},{49,25,49},Cyan,45,true);
            Box({0,0,14},{61,27,22},0x1746a5);
            Box({0,0,-4},{40,27,40},0x1746a5,45);
            for (int Sign : {-1,1})
            {
                Box({Sign*19.,0,32},{43,29,9},Ivory,-Sign*10.);
                Box({Sign*11.,0,10},{28,30,10},Ice,Sign*28.,true);
                Box({Sign*8.,0,-6},{21,30,8},Ice,Sign*28.,true);
            }
        }
    };
}

void Relay::BuildWeapon(USceneComponent* Root, int Weapon)
{
    FPickup Model{Root,{}};
    Model.Weapon(Weapon);
    for (auto& Pair : Model.Parts) Pair.Value->RegisterComponent();
}

void Relay::BuildPickup(USceneComponent* Root, Item Kind)
{
    FPickup Model{Root,{}};
    if (Kind==Med) Model.Medkit();
    else if (Kind==Shield) Model.Armor();
    else if (Kind==Heart) Model.SunHeart();
    else if (Kind==Aegis) Model.SunShield();
    else return BuildWeapon(Root,Kind==Rapid ? Pulse : Kind==Burst ? Fan : Orb);
    for (auto& Pair : Model.Parts) Pair.Value->RegisterComponent();
}
