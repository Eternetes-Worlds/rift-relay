#include "Relay.h"
#include "Engine/Texture2D.h"
#include "Engine/GameViewportClient.h"
#include "ImageUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "Fonts/SlateFontInfo.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/App.h"

using namespace Relay;

namespace
{
    const FLinearColor White = Ink(0xfff9f0), Muted = Ink(0xa6bdd2), Sun = Ink(0xffc247);
    const FLinearColor Night = Ink(0x101b30), Deep = Ink(0x192c43), Mint = Ink(0x63efd0);
    FLinearColor Fade(FLinearColor C, float A) { C.A=A; return C; }
    // Build one translucent edge texture. Reuse it for hits of every strength.
    UTexture2D* MakeDamageMask()
    {
        constexpr int W=896, H=504;
        TArray<FColor> Pixels;
        Pixels.SetNumUninitialized(W*H);
        for (int y=0;y<H;++y)
        for (int x=0;x<W;++x)
        {
            const float u=(x+.5f)/W, v=(y+.5f)/H;
            const float dx=FMath::Min(u,1-u), dy=FMath::Min(v,1-v);
            const float Depth=FMath::Min(dx*1.5f,dy);
            const float Corner=1.f-FMath::SmoothStep(.02f,.45f,dx+dy);
            if (Depth>.34f) { Pixels[y*W+x]=FColor::Transparent; continue; }
            const FVector2D UV(u*12.,v*6.75);
            const float Noise=FMath::PerlinNoise2D(UV)+.43f*FMath::PerlinNoise2D(UV*3.8)
                +.22f*FMath::PerlinNoise2D(UV*11.4)+.12f*FMath::PerlinNoise2D(UV*33.);
            const float Edge=Depth-.085f*Corner;
            const float Fog=1.f-FMath::SmoothStep(-.045f,.26f,Edge+.07f*Noise);
            const float Clot=1.f-FMath::SmoothStep(.02f,.09f,Edge+.15f*Noise);
            const float Alpha=FMath::Clamp(.69f*Fog+.31f*Clot,0.f,1.f);
            const float Red=FMath::Clamp(215.f-115.f*Clot+64.f*Noise,55.f,240.f);
            Pixels[y*W+x]=FColor(uint8(Red),4,17,uint8(255*Alpha));
        }
        // Asymmetric clusters of fine droplets stay outside the aiming area.
        FRandomStream Rng(3914);
        for (int i=0;i<66;++i)
        {
            const int SideIndex=i%4;
            const float Along=Rng.FRand(), Inset=Rng.FRandRange(.018f,.17f);
            const float X=W*(SideIndex<2 ? (SideIndex ? Inset : 1-Inset) : Along);
            const float Y=H*(SideIndex<2 ? Along : (SideIndex==2 ? Inset : 1-Inset));
            const float Radius=Rng.FRandRange(3.f,13.f);
            for (int j=0;j<8;++j)
            {
                const float R=j ? Radius*Rng.FRandRange(.09f,.38f) : Radius;
                const float CX=X+(j ? Rng.FRandRange(-3.f,3.f)*Radius : 0);
                const float CY=Y+(j ? Rng.FRandRange(-2.f,2.f)*Radius : 0);
                const float Stretch=Rng.FRandRange(.7f,1.6f);
                for (int y=FMath::Max(0,int(CY-2*R-1));y<H && y<=CY+2*R+1;++y)
                for (int x=FMath::Max(0,int(CX-R-1));x<W && x<=CX+R+1;++x)
                {
                    const float D=FMath::Sqrt(FMath::Square(x-CX)+FMath::Square((y-CY)/Stretch));
                    const float A=1-FMath::SmoothStep(R*.66f,R+.7f,D);
                    FColor& C=Pixels[y*W+x];
                    if (A*235>C.A) C=FColor(uint8(110+65*A),3,10,uint8(235*A));
                }
            }
        }
        auto* Mask=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8,NAME_None,
            TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()),Pixels.Num()*sizeof(FColor)));
        if (Mask) Mask->UpdateResource();
        return Mask;
    }
    FString Number(int Value) { return FString::FromInt(Value); }
}

void ARelayHUD::Box(float X, float Y, float W, float H, FLinearColor Color)
{
    DrawRect(Color,X*ScaleUI,Y*ScaleUI,W*ScaleUI,H*ScaleUI);
}

void ARelayHUD::Label(FString Text, float X, float Y, float H, FLinearColor Color, float Align)
{
    struct FLabel : FCanvasTextItem
    {
        using FCanvasTextItem::FCanvasTextItem;
        using FCanvasTextItem::GetTextSize;
    };
    float Size = FMath::Max(8.f, FMath::RoundToFloat(H*ScaleUI*.65f));
    if (!Face) Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    if (!Face) return;
    FSlateFontInfo Font(Face.Get(),Size,H >= 21 ? TEXT("Bold") : TEXT("Regular"));
    FLabel Item(FVector2D(X*ScaleUI,Y*ScaleUI),FText::FromString(Text),Font,Color);
    if (Align > 0) Item.Position.X -= Item.GetTextSize(1.f).X * Align;
    Canvas->DrawItem(Item);
}

void ARelayHUD::BeginPlay()
{
    Super::BeginPlay();
    if (!FApp::CanEverRender()) return;
    // Decode once during loading so opening the setup screen mid-match stays responsive.
    if (FApp::CanEverRender()) DamageMask=MakeDamageMask();
    Logo=FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/TEXT("UI/RiftRelay.png"));
    for (int i=0; i<5; ++i)
    {
        const FString Path=FPaths::ProjectContentDir()/FString::Printf(TEXT("UI/Arena%d.png"),i);
        ArenaPhotos.Add(FImageUtils::ImportFileAsTexture2D(Path));
    }
}

void ARelayHUD::MenuPanel(ARelayPC* PC)
{
    const float X=48, Y=HUI*.5f-372, R=WUI-48;
    const auto Steel=Ink(0x152125), Carbon=Ink(0x090f11), Ice=Ink(0x52f6eb), Pale=Ink(0xb0c3c6);
    // The host may browse the next arena during play or on the results screen.
    // Always use the local selection, independent of the replicated live arena.
    Box(0,0,WUI,HUI,Carbon);
    if (auto* Photo=ArenaPhotos.IsValidIndex(PC->Arena) ? ArenaPhotos[PC->Arena].Get() : nullptr)
    {
        const float Zoom=FMath::Max(WUI/Photo->GetSizeX(),HUI/Photo->GetSizeY());
        const float Width=Photo->GetSizeX()*Zoom, Height=Photo->GetSizeY()*Zoom;
        DrawTexture(Photo,(WUI-Width)*.5f*ScaleUI,(HUI-Height)*.5f*ScaleUI,Width*ScaleUI,Height*ScaleUI,0,0,1,1);
    }
    Box(0,0,WUI,HUI,Fade(Carbon,.20f));
    Box(X-2,Y-2,484,748,Fade(Ice,.38f));
    Box(X,Y,480,744,Fade(Carbon,.98f));
    if (Logo)
        DrawTexture(Logo,X*ScaleUI,Y*ScaleUI,480*ScaleUI,150*ScaleUI,0,.222f,1,.556f);
    else Label(TEXT("RIFT  /  RELAY"),X+26,Y+32,54,White);
    Box(X,Y+148,480,1,Fade(Ice,.45f));
    Label(TEXT("V E R S U S    /    11"),X+16,Y+153,16,Ice);
    Label(PC->GetNetMode()==NM_Standalone ? TEXT("ЛОКАЛЬНЫЙ МАТЧ") : PC->HasAuthority()?TEXT("LAN    /    СЕРВЕР"):TEXT("LAN    /    ИГРОК"),X+463,Y+153,15,Pale,1);
    const bool Full=GetWorld()->GetGameViewport() && GetWorld()->GetGameViewport()->IsFullScreenViewport();
    const FString Captions[]={TEXT("Режим"),TEXT("Арена"),TEXT("Герой"),TEXT("Боты"),Survival(PC->Rule)?TEXT("Побед до конца"):TEXT("Фраги до победы"),
        TEXT("Время"),TEXT("Чувствительность"),TEXT("Экран")};
    const FString Values[]={RuleName(PC->Rule),ArenaName(PC->Arena),Hero(PC->Hero), PC->HasAuthority()?Number(PC->Bots):TEXT("Сервер"),
        Number(PC->Target),Number(PC->Minutes)+TEXT(" мин"),FString::Printf(TEXT("%.1f"),PC->Sens),Full?TEXT("Весь экран"):TEXT("В окне")};
    for (int i=0; i<8; ++i)
    {
        const float Top=Y+180+i*46;
        const bool Locked=!PC->HasAuthority() && i!=2 && i<6;
        const bool Hot=PC->Row==i && !Locked;
        Box(X,Top,480,43,Hot?Ink(0x154a4b):Steel);
        if (Hot) Box(X,Top,4,43,Ice);
        Label(Captions[i],X+16,Top+10,19,Hot?White:Pale);
        Label(Values[i],X+326,Top+10,19,Locked?Muted:White,.5f);
        if (!Locked)
        {
            Label(TEXT("<"),X+199,Top+7,23,Hot?Ice:Pale,.5f);
            Label(TEXT(">"),X+455,Top+7,23,Hot?Ice:Pale,.5f);
        }
    }
    Box(X,Y+566,480,56,PC->Hover==8?White:Ice);
    Label(PC->HasAuthority() ? (PC->bSetup ? TEXT("НАЧАТЬ ЗАНОВО") : TEXT("НАЧАТЬ МАТЧ")) : TEXT("ВЫБРАТЬ ГЕРОЯ"),X+20,Y+580,24,Carbon);
    Label(TEXT("ENTER   >>"),X+460,Y+584,18,Carbon,1);
    Box(X,Y+634,234,50,PC->Hover==9 && PC->bSetup?Ink(0x254746):Steel);
    Label(PC->bSetup?TEXT("ПРОДОЛЖИТЬ"):TEXT("W S    /    A D"),X+117,Y+648,19,PC->bSetup?Ice:Pale,.5f);
    Box(X+243,Y+634,237,50,PC->Hover==10?Ink(0x873727):Steel);
    Label(PC->ConfirmExit?TEXT("ТОЧНО ВЫЙТИ?"):TEXT("ВЫЙТИ ИЗ ИГРЫ"),X+361,Y+648,19,White,.5f);
    Label(TEXT("F1 Меню    H Камера    G Герой    R Перезарядка    Ctrl Присед"),X+240,Y+702,16,Pale,.5f);

    const TCHAR* Routes[]={TEXT("Сердце и щит     +100    /    60 с"),TEXT("Виадуки над нижними проходами"),
        TEXT("Колоннады и высокие балконы"),TEXT("Узкие мосты над пропастью"),TEXT("Два форта и обходные пандусы")};
    const TCHAR* Skill[]={TEXT("Рывок по направлению движения"),TEXT("Метка и возврат в течение 5 с"),TEXT("Шаг вбок или обмен с двойником"),
        TEXT("Дуэль • +15% урона друг другу"),TEXT("Аура • 30% шанс блока выстрела • 4 с")};
    const TCHAR* First[]={TEXT("Рывки • нож +25% / +15% • бег +10%"),TEXT("Двойной импульс на 5 с"),TEXT("Двойник под управлением ИИ на 16 с"),
        TEXT("Поглощение 30% • скорость −45% • 6 с"),TEXT("Джекпот • каждое 3-е попадание ×2")};
    const TCHAR* Second[]={TEXT("Ударная волна и взлёт"),TEXT("Полная броня и возврат к метке"),TEXT("Копия героя противника на 7 с"),
        TEXT("Урон по вам +30% • скорость +45% • 6 с"),TEXT("Страховка • спастись с 50 HP • 7 с")};
    const float L=R-416, T=Y+388;
    Box(L,T,416,356,Fade(Carbon,.94f));
    Box(L,T,416,3,Ice);
    Label(FString::Printf(TEXT("0%d    /    %s"),PC->Arena+1,*FString(ArenaName(PC->Arena)).ToUpper()),L+22,T+18,26,White);
    Label(Routes[PC->Arena],L+22,T+56,18,Pale);
    Label(TEXT("Ядро в центре     +25% заряда    /    20 с"),L+22,T+87,18,Ink(0xe4adff));
    Box(L+22,T+125,372,1,Fade(Pale,.25f));
    Label(Hero(PC->Hero),L+22,T+141,28,Ice);
    Label(TEXT("ОДИН ЗАРЯД   /   ДВЕ УЛЬТЫ"),R-21,T+151,14,Pale,1);
    const TCHAR* Names[]={TEXT("Shift"),TEXT("Q"),TEXT("E")};
    const TCHAR* Tips[]={Skill[PC->Hero],First[PC->Hero],Second[PC->Hero]};
    for (int i=0;i<3;++i)
    {
        Box(L+22,T+192+48*i,34,34,Steel);
        Label(Names[i],L+39,T+(i?196:201)+48*i,i?21:14,i?Ice:White,.5f);
        Label(Tips[i],L+70,T+198+48*i,18,White);
    }
}

void ARelayHUD::Scoreboard(ARelayState* S, ARunner* P)
{
    auto Players = S->Roster();
    const float X = WUI/2-332, Y = 110;
    int N = FMath::Min(Players.Num(),12);
    Box(X,Y,664,126+N*35,Fade(Night,.96f));
    Box(X,Y,664,4,Sun);
    Label(S->Phase == Results ? S->Banner : FString(RuleName(S->Rule)).ToUpper(),X+24,Y+18,26,Sun);
    Label(TEXT("ИГРОК"),X+24,Y+66,16,Muted);
    Label(TEXT("ГЕРОЙ"),X+255,Y+66,16,Muted);
    Label(TEXT("ФРАГИ"),X+455,Y+66,16,Muted,1);
    Label(TEXT("СМЕРТИ"),X+549,Y+66,16,Muted,1);
    Label(TEXT("РАУНДЫ"),X+638,Y+66,16,Muted,1);
    Players.Sort([S](const ARunner& A, const ARunner& B)
    {
        if (Teams(S->Rule) && A.Side != B.Side) return A.Side < B.Side;
        if (A.Wins != B.Wins) return A.Wins > B.Wins;
        return A.Kills > B.Kills;
    });
    for(int i=0;i<N;++i)
    {
        auto* R = Players[i];
        float Top = Y+92+35*i;
        Box(X+15,Top,634,32,R == P ? Ink(0x3c5264) : Deep);
        Box(X+15,Top,4,32,Teams(S->Rule) ? Side(R->Side) : Sun);
        Label(R->Alias + (R == P ? TEXT("   /   ВЫ") : R->HP <= 0 ? TEXT("   /   OUT") : TEXT("")),X+29,Top+5,18,White);
        Label(Hero(R->Hero),X+255,Top+6,17,Muted);
        Label(Number(R->Kills),X+455,Top+4,20,White,1);
        Label(Number(R->Falls),X+549,Top+4,20,White,1);
        Label(Number(R->Wins),X+638,Top+4,20,White,1);
    }
    if (S->Phase==Results)
        Label(PlayerOwner->HasAuthority()?TEXT("ENTER    НОВЫЙ МАТЧ"):TEXT("ОЖИДАНИЕ ХОСТА"),WUI/2,Y+99+N*35,18,Mint,.5f);
}

void ARelayHUD::PickupHint(ARelayState* S, ARunner* P, FVector2D Reticle)
{
    FVector Eye;
    FRotator View;
    PlayerOwner->GetPlayerViewPoint(Eye,View);
    const FCollisionQueryParams Sight(SCENE_QUERY_STAT(RelayPickupLabel),false,P);
    double BestScore=1.;
    int Focus=INDEX_NONE;
    FVector2D At=FVector2D::ZeroVector;
    for (int i=0; i<S->Tokens.Num(); ++i)
    {
        const auto* Token=S->Tokens[i].Get();
        if (!Token || !Token->IsVisible() || Items(S->Built)[i].Kind==Core) continue;
        const FVector Point=Token->GetComponentLocation();
        const double Distance=FVector::Dist(Eye,Point);
        if (Distance>2200. || Distance<1.) continue;
        FVector2D Screen;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Point,Screen,true)) continue;
        Screen/=ScaleUI;
        // A distant token should not steal focus from a larger one in front.
        const double Radius=FMath::Clamp(30000./Distance,32.,120.);
        const double Score=(Screen-Reticle).SizeSquared()/(Radius*Radius);
        if (Score>=BestScore || GetWorld()->LineTraceTestByChannel(Eye,Point,ECC_Visibility,Sight)) continue;
        Focus=i;
        BestScore=Score;
        At=Screen;
    }
    if (Focus==INDEX_NONE) return;
    FVector2D Top;
    const FVector Anchor=S->Tokens[Focus]->GetComponentLocation()+FVector(0,0,IsSuper(Items(S->Built)[Focus].Kind) ? 90 : 56);
    if (!PlayerOwner->ProjectWorldLocationToScreen(Anchor,Top,true)) return;
    const Item Kind=Items(S->Built)[Focus].Kind;
    const TCHAR* Names[]={TEXT("ЗДОРОВЬЕ  +35"),TEXT("БРОНЯ  +50"),TEXT("[3]  PRISM"),
        TEXT("[5]  NOVA"),TEXT(""),TEXT(""),TEXT("[4]  PULSE"),
        TEXT("ЗДОРОВЬЕ  +100"),TEXT("БРОНЯ  +100")};
    const float Left=At.X-80;
    const float Above=FMath::Min(Top.Y/ScaleUI-40.,Reticle.Y-72.);
    Box(Left,Above,160,32,Fade(Night,.92f));
    Box(Left,Above+30,160,3,Ink(PickupColors[Kind]));
    Label(Names[Kind],At.X,Above+3,21,White,.5f);
}

void ARelayHUD::Overlay(ARelayState* S, ARunner* P)
{
    const float X=WUI*.5f, Y=HUI*.5f, H=HUI, W=WUI;
    const float Now = S->Now(), Time = GetWorld()->GetTimeSeconds();
    const bool Team = Teams(S->Rule), Last = Survival(S->Rule);
    const int Sec = FMath::Max(0,FMath::CeilToInt(S->Until-Now));
    if (S->Phase==Live && DamageMask && !PlayerOwner->IsInputKeyDown(EKeys::Tab))
    {
        const float Age=Time-P->HurtAt;
        const float Severity=FMath::Clamp(P->Received/65.f,0.f,1.f);
        const float Pulse=1.f-FMath::SmoothStep(.045f,.54f+.32f*Severity,Age);
        const float Critical=P->HP>0 && P->HP<30 ? (.15f+.05f*FMath::Sin(5*Time)) : 0.f;
        const float Alpha=FMath::Max(Critical,Pulse*(.48f+.51f*Severity));
        if (Alpha>.001f)
        {
            const bool Flip=(int(P->HurtAt*1000)&1)!=0;
            DrawTexture(DamageMask,0,0,Canvas->SizeX,Canvas->SizeY,Flip?1:0,0,Flip?-1:1,1,
                FLinearColor(1,1,1,Alpha),BLEND_Translucent);
        }
    }
    auto Players = S->Roster(true);
    int Best = 0, Alive = 0;
    for (auto* Other : Players)
    {
        if (Other != P) Best = FMath::Max(Best, Last ? Other->Wins : Other->Kills);
        if (Other->HP > 0 && !Other->Replica) Alive++;
    }
    Box(X-119,21,238,54,Fade(Night,.94f));
    Box(X-119,21,62,54,Team ? Side(0) : Mint);
    Box(X+57,21,62,54,Side(1));
    Label(Number(Team?S->Blue:(Last?P->Wins:P->Kills)),X-88,29,32,Night,.5f);
    Label(Number(Team?S->Red:Best),X+88,29,32,Night,.5f);
    Label(FString::Printf(TEXT("%02d:%02d"),Sec/60,Sec%60),X,30,30,White,.5f);
    FString Goal = FString(RuleName(S->Rule)).ToUpper()+TEXT("   /   ")+Number(S->Target);
    Box(X-144,78,288,29,Fade(Night,.89f));
    Label(Goal,X,81,18,White,.5f);
    if (Last) Label(FString::Printf(TEXT("РАУНД %d    /    В ИГРЕ %d"),S->Round,Alive),X,115,18,White,.5f);
    DrawFeed(S,P);
    if (S->Phase == Results || PlayerOwner->IsInputKeyDown(EKeys::Tab)) { Scoreboard(S,P); return; }
    if (S->Phase == Break || S->Phase == Ready || P->HP<=0)
    {
        FString Line = S->Banner;
        if (S->Phase==Ready) Line = FString(TEXT("СТАРТ   /   "))+Number(Sec);
        else if (S->Phase==Live) Line = Last ? TEXT("ДО СЛЕДУЮЩЕГО РАУНДА") : FString(TEXT("ВОЗВРАТ   /   "))+Number(FMath::CeilToInt(P->ReturnAt-Now));
        Box(X-236,Y-62,472,64,Fade(Night,.94f));
        Label(Line,X,Y-51,32,Sun,.5f);
    }
    if (S->Phase == Live && P->HP>0)
    {
        float CX=X, CY=Y;
        FVector End;
        auto* Target=P->AimTarget(End);
        const bool Enemy=P->Foe(Target);
        const auto Reticle=Enemy ? Ink(HealthTint(Target->HP)) : White;
        if (Target && !Enemy && Team)
        {
            FVector2D XY;
            if (PlayerOwner->ProjectWorldLocationToScreen(Target->GetActorLocation()+FVector(0,0,Target->HeadOffset()+55.),XY,true))
            {
                const float Left=XY.X/ScaleUI-30, Top=XY.Y/ScaleUI-4;
                Box(Left-2,Top-2,64,10,Night);
                Box(Left,Top,60,6,Deep);
                Box(Left,Top,.60f*Target->HP,6,Side(0));
            }
        }
        if (P->BodyShown)
        {
            FVector2D Projected;
            if (PlayerOwner->ProjectWorldLocationToScreen(End,Projected,true))
            {
                CX=Projected.X/ScaleUI;
                CY=Projected.Y/ScaleUI;
            }
        }
        if (IsValid(P->DuelOpponent))
        {
            // Both pilots see their rival. Only mark the reticle on a direct sight line.
            const bool Locked=Target==P->DuelOpponent;
            const float Top=Last ? 145.f : 122.f;
            const auto Accent=Locked ? Sun : White;
            Box(X-161,Top,322,32,Fade(Night,.93f));
            Box(X-161,Top,4,32,Sun);
            Label(TEXT("ДУЭЛЬ   /   ")+P->DuelOpponent->Alias.Left(14),X-145,Top+6,16,Accent);
            Label(TEXT("+15% ОБОИМ"),X+149,Top+6,16,Sun,1);
            if (Locked)
                for (int i : {-1,1})
                {
                    Box(CX+26*i-2.5f,CY-8,5,16,Night);
                    Box(CX+23*i-5,CY-9,10,4,Night);
                    Box(CX+23*i-5,CY+5,10,4,Night);
                    Box(CX+26*i-1.5f,CY-7,3,14,Sun);
                    Box(CX+23*i-4,CY-8,8,2,Sun);
                    Box(CX+23*i-4,CY+6,8,2,Sun);
                }
        }
        if (!Target) PickupHint(S,P,FVector2D(CX,CY));
        const float Gap=P->Kit==Eagle ? 7+P->EagleSpread(Now)*3.3f : 7+P->Kick*(P->ShotKit==Pulse ? 3 : 8);
        const bool Frag=Time-P->FragsAt<.55f;
        for(int i : {-1,1})
        {
            Box(CX+Gap*i-4,CY-2,8,4,Night); Box(CX-2,CY+Gap*i-4,4,8,Night);
            Box(CX+Gap*i-3,CY-1.5,6,3,Reticle); Box(CX-1.5,CY+Gap*i-3,3,6,Reticle);
            if (Time-P->MarkAt < .24)
                for(int j : {-1,1}) DrawLine((CX+9*i)*ScaleUI,(CY+9*j)*ScaleUI,(CX+19*i)*ScaleUI,(CY+19*j)*ScaleUI,Frag?Side(1):P->HeadMark?Sun:Mint,3*ScaleUI);
        }
        Box(CX-2.5,CY-2.5,5,5,Night);
        Box(CX-1.5,CY-1.5,3,3,Reticle);
        if (Time-P->MarkAt<.55f)
        {
            float Top=CY-62-23*(Time-P->MarkAt);
            const FString Prefix=P->HeadMark ? (Frag?TEXT("ФРАГ В ГОЛОВУ   "):TEXT("В ГОЛОВУ   ")) : (Frag?TEXT("ФРАГ   "):TEXT(""));
            const float Half=P->HeadMark ? 149 : 103;
            Box(CX-Half,Top,2*Half,31,Fade(Night,.84f));
            Label(Prefix+P->Victim+TEXT("   -")+Number(P->Dealt),CX,Top+3,20,Frag||P->HeadMark?Sun:Mint,.5f);
        }
        if (Time-P->HurtAt<.64f)
        {
            Box(X-90,Y+121,180,31,Fade(Night,.9f));
            Label(FString(P->SelfHit?TEXT("САМОУРОН   -"):TEXT("УРОН   -"))+Number(P->Received),X,Y+124,20,Side(1),.5f);
            if (!P->SelfHit)
            {
                float A=FMath::DegreesToRadians(float(P->Bearing-P->GetControlRotation().Yaw));
                for (int j=-5; j<5; ++j)
                {
                    float T=A+.043f*j;
                    DrawLine((X+97*FMath::Sin(T))*ScaleUI,(Y-97*FMath::Cos(T))*ScaleUI,
                        (X+97*FMath::Sin(T+.045f))*ScaleUI,(Y-97*FMath::Cos(T+.045f))*ScaleUI,Side(1),6*ScaleUI);
                }
            }
        }
        if (P->MessageUntil>Time)
        {
            const float Half=P->HintKit==INDEX_NONE ? 165.f : 207.f;
            Box(X-Half,Y+68,Half*2,30,Fade(Night,.83f));
            Label(P->PickupLabel(),X,Y+71,19,Mint,.5f);
        }
    }
    Box(30,H-117,265,87,Fade(Night,.94f));
    Box(30,H-117,6,87,Team ? Side(P->Side) : Sun);
    Label(Hero(P->Hero),48,H-109,17,Muted);
    Label(TEXT("+ ")+Number(P->HP),47,H-92,34,White);
    Label(TEXT("AP  ")+Number(P->Armor),276,H-86,24,Side(0),1);
    Box(48,H-48,143,7,Deep); Box(48,H-48,1.43*FMath::Min(P->HP,100),7,P->HP<35 ? Side(1) : Mint);
    Box(196,H-48,80,7,Deep); Box(196,H-48,.80*FMath::Min(P->Armor,100),7,Side(0));
    if (P->HP>100) Box(48,H-38,1.43*(P->HP-100),4,Ink(PickupColors[Heart]));
    if (P->Armor>100) Box(196,H-38,.80*(P->Armor-100),4,Ink(PickupColors[Aegis]));
    Box(W-320,H-117,290,87,Fade(Night,.94f));
    Label(KitName(P->Kit),W-305,H-106,P->Kit==Eagle ? 23 : 29,White);
    if (P->Kit==Blade)
    {
        const auto Damage=P->KiteBoost(Now) ? TEXT("ЛКМ 43    ПКМ 100") :
            P->Hero==1 && P->UltEnd>Now ? TEXT("ЛКМ 68    ПКМ 160") : TEXT("ЛКМ 34    ПКМ 80");
        Label(Damage,W-47,H-99,18,Sun,1);
    }
    else if (P->Owns(P->Kit))
    {
        const int Capacity=Magazine[P->Kit].Size;
        const int Loaded=P->Rounds[P->Kit];
        const float Progress=P->ReloadProgress(Now);
        const bool Busy=P->ReloadEnd>Now;
        const auto Color=Busy ? Mint : Loaded*4<=Capacity ? Side(1) : Sun;
        Label(Number(Loaded),W-90,H-110,29,Color,1);
        Label(TEXT("/ ")+Number(Capacity),W-47,H-102,18,Muted,1);
        const float Cell=258.f/Capacity;
        for (int i=0;i<Capacity;++i)
            Box(W-305+i*Cell,H-76,Cell-2,4,i<Loaded ? Color : Deep);
        if (S->Phase==Live && P->HP>0 && (Busy || Loaded*4<=Capacity))
        {
            Box(W-281,H-153,251,32,Fade(Night,.94f));
            Label(Busy ? FString::Printf(TEXT("ПЕРЕЗАРЯДКА    %.1f с"),P->ReloadEnd-Now) :
                FString(TEXT("[R]    ПЕРЕЗАРЯДИТЬ")),W-155,H-148,17,Color,.5f);
            if (Busy) Box(W-281,H-124,251*Progress,3,Mint);
        }
    }
    const TCHAR* Keys[] = {TEXT("1  ED"),TEXT("2  DE"),TEXT("3  PR"),TEXT("4  PL"),TEXT("5  NV")};
    for (int i=0;i<SlotCount;++i)
    {
        const bool Equipped=P->Kit==Slots[i];
        Box(W-305+i*53,H-65,49,26,Equipped?Sun:Deep);
        Label(Keys[i],W-280+i*53,H-62,14,Equipped?Night:P->Owns(Slots[i])?White:Muted,.5f);
    }
    bool ReadyUlt = P->Charge >= 100 || P->UltEnd > Now;
    Box(X-137,H-94,132,64,Fade(Night,.94f));
    Box(X+5,H-94,132,64,ReadyUlt?Sun:Fade(Night,.94f));
    const int Mode=P->AsherMode(Now);
    const bool Dueling=P->Hero==Asher && IsValid(P->DuelOpponent);
    const int Fortune=P->RollMode(Now);
    const bool Aura=P->Hero==RollHero && P->AuraUntil>Now;
    if (P->HP>0 && S->Phase==Live && (P->BlockUntil>Time || P->SaveUntil>Time))
    {
        Box(X-119,Y+28,238,30,Fade(Night,.9f));
        Label(P->SaveUntil>Time ? TEXT("СТРАХОВКА   /   50 HP") : TEXT("АУРА   /   БЛОК"),X,Y+32,18,Mint,.5f);
    }
    FString Action = P->Hero==RollHero ? TEXT("АУРА") : P->Hero==Asher ? TEXT("ДУЭЛЬ") : P->Hero==0 ? TEXT("РЫВОК") : P->Hero==2 ? TEXT("СДВИГ") : P->AnchorUntil>Now ? TEXT("ВОЗВРАТ") : TEXT("МЕТКА");
    Label(TEXT("SHIFT / ")+Action,X-71,H-86,14,Muted,.5f);
    const FString Status=Aura ? FString::Printf(TEXT("30%%  %.1f"),P->AuraUntil-Now) : Dueling ? TEXT("+15%") : Mode ? TEXT("БЛОК") :
        P->SkillAt<=Now ? FString(TEXT("ГОТОВО")) : FString::Printf(TEXT("%.1f"),P->SkillAt-Now);
    Label(Status,X-71,H-65,21,Dueling ? Sun : Mode ? Muted : Mint,.5f);
    Label(Fortune==Jackpot ? TEXT("ДЖЕКПОТ") : Fortune==Insurance ? TEXT("СТРАХОВКА") :
        P->KiteBoost(Now) ? TEXT("РЫВКИ") : Mode==AsherGuard ? TEXT("ПОГЛОЩЕНИЕ") : Mode==AsherSurge ? TEXT("РАЗГОН") : TEXT("Q  /  E   УЛЬТА"),X+71,H-86,15,ReadyUlt?Night:Muted,.5f);
    Label(P->UltEnd>Now ? FString::Printf(TEXT("%.1f"),P->UltEnd-Now) : Number(P->Charge)+TEXT("%"),X+71,H-65,21,ReadyUlt?Night:White,.5f);
    if (Fortune==Jackpot)
    {
        for (int i=0;i<3;++i) Box(X+9+i*42,H-37,40,5,i<P->JackpotHits ? Night : Fade(Night,.23f));
    }
    else Box(X+5,H-34,1.32*P->Charge,4,Sun);
    if (P->Charge>=100 && P->UltEnd<=Now)
    {
        Box(X-175,H-132,350,32,Fade(Night,.89f));
        Label(P->Hero==0 ? TEXT("Q  Рывки       E  Волна") : P->Hero==1 ? TEXT("Q  Двойной импульс       E  Броня") :
            P->Hero==RollHero ? TEXT("Q  Джекпот       E  Страховка") :
            P->Hero==Asher ? TEXT("Q  Поглощение       E  Разгон") : TEXT("Q  Двойник       E  Копия цели"),X,H-127,18,Mint,.5f);
    }
    Box(30,27,178,55,Fade(Night,.83f));
    const double Speed=P->GetVelocity().Size2D();
    const bool Boosted=Speed>BaseSpeed(P->Kit)+20;
    Label(FString::Printf(TEXT("%.1f м/с"),Speed/100.),43,32,20,Boosted?Sun:Mint);
    if (P->bIsCrouched) Label(TEXT("CTRL"),195,33,16,Mint,1);
    else if (P->KiteBoost(Now)) Label(TEXT("+10%"),195,33,18,Sun,1);
    else if (Mode) Label(Mode==AsherGuard ? TEXT("−45%") : TEXT("+45%"),195,33,18,Mode==AsherGuard?Mint:Sun,1);
    else if (Boosted) Label(FString::Printf(TEXT("+%.0f%%"),100*(Speed/BaseSpeed(P->Kit)-1)),195,33,18,Sun,1);
    Label(TEXT("F1   МЕНЮ     TAB   СЧЁТ"),43,58,14,White);
}

void ARelayHUD::DrawFeed(const ARelayState* S,const ARunner* P)
{
    const bool Team=Teams(S->Rule);
    const float Clock=S->Now();
    for (int i=0;i<S->Feed.Num();++i)
    {
        const auto& F=S->Feed[i];
        const float Age=Clock-F.At;
        if (Age>=7.f) continue;
        const float Alpha=1.f-FMath::SmoothStep(6.f,7.f,Age);
        const float Right=WUI-30+14*(1-FMath::SmoothStep(0.f,.16f,Age));
        const float Top=22+i*38;
        const float Mid=Top+17;
        const bool Self=F.KillerID==INDEX_NONE;
        const bool Scored=!Self && F.KillerID==P->ID;
        const bool Lost=F.VictimID==P->ID;
        const auto Accent=Scored ? Mint : Lost ? Side(1) : Muted;
        const auto Attacker=Team ? Side(F.KillerSide) : Scored ? Mint : White;
        const auto Victim=Team ? Side(F.VictimSide) : Lost ? Side(1) : White;
        const float Left=Right-391;
        Box(Left,Top,391,34,Fade(Night,.91f*Alpha));
        Box(Left,Top,4,34,Fade(Accent,Alpha));
        Label(Self ? TEXT("САМ") : F.Killer,Left+15,Top+6,18,Fade(Attacker,Alpha));
        Label(F.Victim,Right-12,Top+6,18,Fade(Victim,Alpha),1);
        const TCHAR* Cause=F.Tool==FallKill ? TEXT("ПАДЕНИЕ") : F.Tool==WaveKill ? TEXT("ВОЛНА") : KitName(F.Tool);
        const int Icons=int(F.Head)+int(F.Ultimate);
        const float Center=Left+190-Icons*12;
        Box(Center-56,Top+4,112,26,Fade(Deep,Alpha));
        Label(Cause,Center,Top+8,15,Fade(White,Alpha),.5f);
        const auto Line=[&](float X,float Y,float X2,float Y2,FLinearColor Color,float Stroke=2.f)
        {
            DrawLine(X*ScaleUI,Y*ScaleUI,X2*ScaleUI,Y2*ScaleUI,Fade(Color,Alpha),Stroke*ScaleUI);
        };
        float Icon=Center+71;
        if (F.Head)
        {
            const auto Red=Ink(0xff7965);
            for (int j=0;j<16;++j)
            {
                const float A=j*PI/8, B=(j+1)*PI/8;
                Line(Icon+7*FMath::Cos(A),Mid+7*FMath::Sin(A),Icon+7*FMath::Cos(B),Mid+7*FMath::Sin(B),Red);
            }
            for (int Sign : {-1,1})
            {
                Line(Icon+3*Sign,Mid,Icon+10*Sign,Mid,Red);
                Line(Icon,Mid+3*Sign,Icon,Mid+10*Sign,Red);
            }
            Box(Icon-1.5,Mid-1.5,3,3,Fade(Red,Alpha));
            Icon+=24;
        }
        if (F.Ultimate)
        {
            Line(Icon+4,Mid-10,Icon-5,Mid+1,Sun,3);
            Line(Icon-6,Mid+1,Icon+6,Mid-1,Sun,3);
            Line(Icon+5,Mid-1,Icon-4,Mid+10,Sun,3);
            Icon+=24;
        }
        Line(Icon-2,Mid-5,Icon+3,Mid,Muted);
        Line(Icon+3,Mid,Icon-2,Mid+5,Muted);
    }
}

void ARelayHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC = Cast<ARelayPC>(PlayerOwner);
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!Canvas || !PC || !S) return;
#if !UE_BUILD_SHIPPING
    // Capture the actual arenas without UI. Runtime menus only change the selected photo.
    static const bool MakePreviews = FParse::Param(FCommandLine::Get(),TEXT("RRMakePreviews"));
    if (MakePreviews && PC->GetNetMode()==NM_Standalone && S->Phase==Lobby)
    {
        static float CaptureAt = 3;
        static bool Pending = false;
        const float Time = GetWorld()->GetTimeSeconds();
        if (Time < CaptureAt || FScreenshotRequest::IsScreenshotRequested()) return;
        if (!Pending)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Arena%d.png"),S->Arena),false,false);
            CaptureAt = Time + .25f;
            Pending = true;
        }
        else if (S->Arena < 4)
        {
            ++S->Arena;
            S->Rebuild();
            CaptureAt = Time + 1.4f;
            Pending = false;
        }
        else FPlatformMisc::RequestExit(false);
        return;
    }
#endif
    ScaleUI = FMath::Min(Canvas->SizeY/800.f, Canvas->SizeX/1170.f);
    if (ScaleUI <= 0) return;
    WUI = Canvas->SizeX / ScaleUI;
    HUI = Canvas->SizeY / ScaleUI;
    auto* P = Cast<ARunner>(PC->GetPawn());
    if (PC->Menu()) MenuPanel(PC);
    else if (S->Phase == Lobby || !P) Label(TEXT("ОЖИДАНИЕ ХОСТА   /   G   ГЕРОЙ"),WUI*.5,HUI*.5,26,White,.5f);
    else Overlay(S,P);
#if !UE_BUILD_SHIPPING
    static const bool PickupPreview=FParse::Param(FCommandLine::Get(),TEXT("RRPickupPreview"));
    if (PickupPreview && S->bAuto && PC->GetNetMode()==NM_Standalone && P && S->Phase==Live)
    {
        // Review each silhouette in the actual arena, including a long sightline.
        struct FView { Item Kind; FVector Offset; const TCHAR* Name; };
        static const FView Views[]={
            {Rapid,{0,-265,0},TEXT("Pulse")}, {Burst,{-265,0,0},TEXT("Prism")},
            {Nova,{0,265,0},TEXT("Nova")}, {Med,{-260,0,0},TEXT("Med")},
            {Shield,{-260,0,0},TEXT("Shield")}, {Burst,{-880,0,0},TEXT("Distance")},
            {Heart,{380,0,0},TEXT("Heart")}, {Aegis,{-380,0,0},TEXT("Aegis")},
            {Rapid,{0,-265,0},TEXT("ThirdPerson")}
        };
        static int Index=0;
        static double CaptureAt=0;
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (Index>=UE_ARRAY_COUNT(Views)) { FPlatformMisc::RequestExit(false); return; }
        const auto& View=Views[Index];
        if (!CaptureAt)
        {
            if (IsSuper(View.Kind) && S->Built!=0) { ++Index; return; }
            const auto* SpotInfo=Items(S->Built).FindByPredicate([&](const Spot& Point){ return Point.Kind==View.Kind; });
            if (!SpotInfo) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            for (int ItemKit : {Pulse,Fan,Orb}) P->Rounds[ItemKit]=Magazine[ItemKit].Size;
            PC->ThirdPerson=Index==UE_ARRAY_COUNT(Views)-1;
            P->Select(View.Kind==Rapid ? Pulse : View.Kind==Burst ? Fan : View.Kind==Nova ? Orb : Eagle);
            P->SetActorLocation(SpotInfo->Floor+View.Offset+FVector(0,0,94));
            PC->SetControlRotation((-View.Offset-FVector(0,0,64)).Rotation());
            CaptureAt=GetWorld()->GetTimeSeconds()+.8;
        }
        else if (GetWorld()->GetTimeSeconds()>=CaptureAt)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Pickup%s.png"),View.Name),false,false);
            ++Index;
            CaptureAt=0;
        }
        return;
    }
    static const bool Preview = FParse::Param(FCommandLine::Get(),TEXT("RRPreview"));
    if (Preview && PC->GetNetMode() == NM_Standalone)
    {
        static int Frame = 0;
        static double NextShot = 0;
        const double Time = GetWorld()->GetTimeSeconds();
        if (Frame==0)
        {
            FParse::Value(FCommandLine::Get(),TEXT("RRPreviewArena="),PC->Arena);
            PC->Arena=FMath::Clamp(PC->Arena,0,4);
        }
        if (Frame == 0 && Time > 3)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Menu.png"),true,false);
            Frame++;
        }
        else if (Frame == 1 && Time > 4)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Enter,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame == 2 && Time > 4.3)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Enter,IE_Released,0.f));
            Frame++;
        }
        else if (Frame == 3 && Time > 7.3)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame == 4 && Time > 8.37)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Match.png"),true,false);
            UE_LOG(LogTemp, Display, TEXT("RR PREVIEW phase=%d speed=%.1f x=%.1f"),S->Phase,P->GetVelocity().Size2D(),P->GetActorLocation().X);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
            Frame++;
        }
        else if (Frame == 5 && Time > 8.6)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame == 6 && Time > 9)
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL first_jump_z=%.1f ammo=%d"),P->GetActorLocation().Z,P->Rounds[Fan]);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton,IE_Released,0.f));
            Frame++;
        }
        else if (Frame == 7 && Time > 9.9)
        {
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL next_jump_z=%.1f"),P->GetActorLocation().Z);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Released,0.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::H,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame==8 && Time>10.55)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F1,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame==9 && Time>10.85)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Pause.png"),true,false);
            S->SetPhase(Results,0);
            PC->Row=1;
            PC->Change(1);
            Frame++;
        }
        else if (Frame==10 && Time>11.25)
        {
            UE_LOG(LogTemp,Display,TEXT("RR PREVIEW third=%d menu=%d cursor=%d"),int(PC->ThirdPerson),int(PC->Menu()),int(PC->bShowMouseCursor));
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("NextArena.png"),true,false);
            UE_LOG(LogTemp,Display,TEXT("RR PREVIEW results selected=%d live=%d photo=%d"),PC->Arena,S->Built,
                int(ArenaPhotos.IsValidIndex(PC->Arena) && ArenaPhotos[PC->Arena]!=nullptr));
            Frame++;
        }
        else if (Frame==11 && Time>11.6)
        {
            PC->Bots=0;
            PC->Hero=2;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Enter,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame==12 && Time>14.9)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl,IE_Pressed,1.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame==13 && Time>15.5)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Third.png"),true,false);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::H,IE_Released,0.f));
            Frame++;
        }
        else if (Frame==14 && Time>15.65)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl,IE_Released,0.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::H,IE_Pressed,1.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::One,IE_Pressed,1.f));
            Frame++;
        }
        else if (Frame==15 && Time>15.70)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Swap.png"),true,false);
            Frame++;
        }
        else if (Frame==16 && Time>16)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Edge.png"),true,false);
            Frame++;
        }
        else if (Frame==17 && Time>16.3)
        {
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,1,15,1,0,0);
            S->SetPhase(Live,60);
            auto* Bot=S->Roster().Last();
            Bot->ThinkAt=Bot->MoveAt=1.e6f;
            Bot->SetActorLocation(P->GetActorLocation()+FVector(525,0,0));
            Bot->Goal=Bot->GetActorLocation();
            PC->SetControlRotation(FRotator(-4,0,0));
            NextShot=Time+.5;
            Frame++;
        }
        else if (Frame>=18 && Frame<31 && Time>=NextShot)
        {
            // Keep the frame capture cost outside the animation timing interval.
            if (Frame%2==0)
            {
                const TCHAR* Shots[]={TEXT("Healthy"),TEXT("Ally"),TEXT("Wounded"),TEXT("Critical"),TEXT("Frag"),TEXT("Blast"),TEXT("Smoke")};
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(FString(Shots[(Frame-18)/2])+TEXT(".png")),true,false);
                NextShot=Time+.04;
            }
            else
            {
                auto* Bot=S->Roster().Last();
                if (Frame==19) { Bot->HP=58; Bot->Side=P->Side; }
                if (Frame==21) Bot->Side=1-P->Side;
                if (Frame==23) Bot->Hit(38,P);
                if (Frame==25)
                {
                    PC->SetControlRotation((Bot->GetActorLocation()-P->GetActorLocation()-FVector(0,0,5)).Rotation());
                    P->Trigger(true,false);
                    P->Trigger(false,false);
                    UE_LOG(LogTemp,Display,TEXT("RR PREVIEW head=%d hp=%d"),int(P->HeadMark),Bot->HP);
                }
                if (Frame==27) P->Pop(P->GetActorLocation()+FVector(830,0,-58));
                NextShot=Time+(Frame==23?.08:Frame==25?.31:Frame==27?.14:.18);
            }
            Frame++;
        }
        else if (Frame==31)
        {
            P->SetActorLocation({-2160,-270,94});
            PC->SetControlRotation(FRotator(-14,-90,0));
            P->First();
            NextShot=Time+.5;
            Frame++;
        }
        else if (Frame>=32 && Time>=NextShot)
        {
            switch (Frame++)
            {
            case 32:
                P->Shoot();
                NextShot=Time+.14;
                break;
            case 33:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Slash.png"),true,false);
                NextShot=Time+.4;
                break;
            case 34:
                P->Shoot(true);
                NextShot=Time+.21;
                break;
            case 35:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("HeavySlash.png"),true,false);
                NextShot=Time+.65;
                break;
            case 36:
                P->Second();
                PC->SetControlRotation(FRotator(-4,-104,0));
                P->Shoot();
                NextShot=Time+.4;
                break;
            case 37:
                P->Rounds[Orb]=3;
                P->Fifth();
                PC->SetControlRotation(FRotator(2,-83,0));
                P->Shoot();
                NextShot=Time+1.25;
                break;
            case 38:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Marks.png"),true,false);
                NextShot=Time+.2;
                break;
            case 39:
            {
                PC->ThirdPerson=false;
                GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(DM,1,15,1,Asher,0);
                S->SetPhase(Live,60);
                auto* Bot=S->Roster().Last();
                Bot->ThinkAt=Bot->MoveAt=1.e6f;
                Bot->SetActorLocation(P->GetActorLocation()+FVector(1380,0,0));
                Bot->Goal=Bot->GetActorLocation();
                PC->SetControlRotation(FRotator::ZeroRotator);
                P->Charge=100;
                P->Ability(true);
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
                NextShot=Time+.5;
                break;
            }
            case 40:
                UE_LOG(LogTemp,Display,TEXT("RR ASHER guard speed=%.1f"),P->GetVelocity().Size2D());
                P->Hit(84,S->Roster().Last());
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
                NextShot=Time+.11;
                break;
            case 41:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("AsherHit.png"),true,false);
                NextShot=Time+.25;
                break;
            case 42:
                PC->ThirdPerson=true;
                NextShot=Time+.6;
                break;
            case 43:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("AsherGuard.png"),true,false);
                NextShot=Time+.18;
                break;
            case 44:
            {
                P->ClearPower();
                PC->ThirdPerson=false;
                auto* Rival=S->Roster().Last();
                Rival->ProtectedUntil=0;
                Rival->SetActorLocation(P->GetActorLocation()+FVector(710,-250,0));
                Rival->Goal=Rival->GetActorLocation();
                PC->SetControlRotation((Rival->GetActorLocation()-P->GetActorLocation()-FVector(0,0,P->ViewOffset())).Rotation());
                P->Ability(false);
                NextShot=Time+.5;
                break;
            }
            case 45:
                UE_LOG(LogTemp,Display,TEXT("RR ASHER duel active=%d"),int(P->DuelOpponent!=nullptr));
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("AsherDuel.png"),true,false);
                NextShot=Time+.25;
                break;
            case 46:
                PC->ThirdPerson=true;
                PC->SetControlRotation(FRotator::ZeroRotator);
                P->Charge=100;
                P->Alternative();
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
                NextShot=Time+.4;
                break;
            case 47:
                UE_LOG(LogTemp,Display,TEXT("RR ASHER surge speed=%.1f"),P->GetVelocity().Size2D());
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("AsherSurge.png"),true,false);
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
                NextShot=Time+.2;
                break;
            case 48:
                S->Finish(P,0,false);
                NextShot=Time+.35;
                break;
            case 49:
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Enter,IE_Pressed,1.f));
                NextShot=Time+.9;
                break;
            case 50:
                UE_LOG(LogTemp,Display,TEXT("RR ASHER results menu=%d music=%d"),int(PC->Menu()),int(PC->MenuTrack!=nullptr));
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("AsherMenu.png"),true,false);
                NextShot=Time+.25;
                break;
            case 51:
                PC->bSetup=false;
                PC->ThirdPerson=true;
                GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(DM,0,15,1,RollHero,0);
                S->SetPhase(Live,60);
                PC->SetControlRotation(FRotator::ZeroRotator);
                P->Ability(false);
                P->Charge=100;
                P->Ability(true);
                PC->SetControlRotation(FRotator(-6,18,0));
                NextShot=Time+.5;
                break;
            case 52:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Roll.png"),true,false);
                NextShot=Time+.25;
                break;
            case 53:
            {
                PC->ThirdPerson=false;
                GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,5,50,5,0,0);
                S->SetPhase(Live,300);
                S->BackAt.Init(S->Now()+60,Items(S->Built).Num());
                PC->SetControlRotation(FRotator(0,14,0));
                auto Pilots=S->Roster();
                for (auto* Pilot : Pilots)
                {
                    Pilot->ProtectedUntil=0;
                    Pilot->ThinkAt=Pilot->MoveAt=1.e6f;
                    Pilot->Goal=Pilot->GetActorLocation();
                }
                Pilots[1]->Hit(200,P,false,false,DamageKind::Shot,{Orb,false});
                Pilots[2]->Hit(200,Pilots[3],false,false,DamageKind::Shot,{Pulse,true});
                Pilots[5]->Hit(200,P,true,true,DamageKind::Shot,{Eagle,true});
                P->Rounds[Eagle]=2;
                P->Reload();
                NextShot=Time+.49;
                break;
            }
            case 54:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Reload.png"),true,false);
                NextShot=Time+.8;
                break;
            case 55:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Feed.png"),true,false);
                NextShot=Time+.15;
                break;
            case 56:
                P->Rounds[Pulse]=0;
                P->Fourth();
                NextShot=Time+.73;
                break;
            case 57:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ReloadPulse.png"),true,false);
                NextShot=Time+.25;
                break;
            case 58:
                P->Rounds[Fan]=0;
                P->Third();
                NextShot=Time+.92;
                break;
            case 59:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ReloadPrism.png"),true,false);
                NextShot=Time+.25;
                break;
            case 60:
                P->Rounds[Orb]=0;
                P->Fifth();
                NextShot=Time+1.02;
                break;
            case 61:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ReloadNova.png"),true,false);
                NextShot=Time+.25;
                break;
            default:
                FPlatformMisc::RequestExit(false);
            }
        }
    }
#endif
}
