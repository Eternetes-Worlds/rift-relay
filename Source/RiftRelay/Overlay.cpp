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
    Label(TEXT("V E R S U S    /    08"),X+16,Y+153,16,Ice);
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
    Label(TEXT("F1  Меню     H  Камера     G  Герой     1  Нож     Ctrl  Присед"),X+240,Y+702,16,Pale,.5f);

    const TCHAR* Routes[]={TEXT("Площадки и боковые трамплины"),TEXT("Виадуки над нижними проходами"),
        TEXT("Колоннады и высокие балконы"),TEXT("Узкие мосты над пропастью"),TEXT("Два форта и обходные пандусы")};
    const TCHAR* Skill[]={TEXT("Рывок по направлению движения"),TEXT("Метка и возврат в течение 5 с"),TEXT("Шаг вбок или обмен с двойником")};
    const TCHAR* First[]={TEXT("Быстрые рывки на 6 с"),TEXT("Двойной импульс на 5 с"),TEXT("Двойник под управлением ИИ на 16 с")};
    const TCHAR* Second[]={TEXT("Ударная волна и взлёт"),TEXT("Полная броня и возврат к метке"),TEXT("Копия героя противника на 7 с")};
    const float L=R-416, T=Y+388;
    Box(L,T,416,356,Fade(Carbon,.94f));
    Box(L,T,416,3,Ice);
    Label(FString::Printf(TEXT("0%d    /    %s"),PC->Arena+1,*FString(ArenaName(PC->Arena)).ToUpper()),L+22,T+18,26,White);
    Label(Routes[PC->Arena],L+22,T+56,18,Pale);
    Label(TEXT("Ядро в центре     +25% заряда    /    20 с"),L+22,T+87,18,Ink(0xe4adff));
    Box(L+22,T+125,372,1,Fade(Pale,.25f));
    Label(Hero(PC->Hero),L+22,T+141,28,Ice);
    Label(TEXT("ОДИН ЗАРЯД   /   ДВЕ УЛЬТЫ"),R-21,T+151,14,Pale,1);
    const TCHAR* Names[]={TEXT("E"),TEXT("Q"),TEXT("R")};
    const TCHAR* Tips[]={Skill[PC->Hero],First[PC->Hero],Second[PC->Hero]};
    for (int i=0;i<3;++i)
    {
        Box(L+22,T+192+48*i,34,34,Steel);
        Label(Names[i],L+39,T+196+48*i,21,i?Ice:White,.5f);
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

void ARelayHUD::Overlay(ARelayState* S, ARunner* P)
{
    const float X=WUI*.5f, Y=HUI*.5f, H=HUI, W=WUI;
    const float Now = S->Now(), Time = GetWorld()->GetTimeSeconds();
    const bool Team = Teams(S->Rule), Last = Survival(S->Rule);
    const int Sec = FMath::Max(0,FMath::CeilToInt(S->Until-Now));
    if (Time-P->HurtAt < .32f)
    {
        auto C = Fade(Side(1),.6f - 1.8f*(Time-P->HurtAt));
        Box(0,0,W,9,C); Box(0,H-9,W,9,C); Box(0,0,9,H,C); Box(W-9,0,9,H,C);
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
    if (S->FeedUntil>Now)
    {
        Box(W-291,30,261,33,Fade(Night,.87f));
        Label(S->Feed,W-40,36,18,White,1);
    }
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
    Box(48,H-48,143,7,Deep); Box(48,H-48,1.43*P->HP,7,P->HP<35 ? Side(1) : Mint);
    Box(196,H-48,80,7,Deep); Box(196,H-48,.80*P->Armor,7,Side(0));
    Box(W-320,H-117,290,87,Fade(Night,.94f));
    Label(KitName(P->Kit),W-305,H-106,P->Kit==Eagle ? 26 : 31,White);
    Label(P->Kit==Orb?Number(P->Orbs):P->Kit==Fan?Number(P->Shards):P->Kit==Pulse?Number(P->Cells):TEXT("--"),W-47,H-107,30,Sun,1);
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
    FString Action = P->Hero==0 ? TEXT("РЫВОК") : P->Hero==2 ? TEXT("СДВИГ") : P->AnchorUntil>Now ? TEXT("ВОЗВРАТ") : TEXT("МЕТКА");
    Label(TEXT("E   /   ")+Action,X-71,H-86,15,Muted,.5f);
    Label(P->SkillAt<=Now ? TEXT("ГОТОВО") : FString::Printf(TEXT("%.1f"),P->SkillAt-Now),X-71,H-65,21,Mint,.5f);
    Label(TEXT("Q  /  R   УЛЬТА"),X+71,H-86,15,ReadyUlt?Night:Muted,.5f);
    Label(P->UltEnd>Now ? FString::Printf(TEXT("%.1f"),P->UltEnd-Now) : Number(P->Charge)+TEXT("%"),X+71,H-65,21,ReadyUlt?Night:White,.5f);
    Box(X+5,H-34,1.32*P->Charge,4,Sun);
    if (P->Charge>=100 && P->UltEnd<=Now)
    {
        Box(X-175,H-132,350,32,Fade(Night,.89f));
        Label(P->Hero==0 ? TEXT("Q  Рывки       R  Волна") : P->Hero==1 ? TEXT("Q  Двойной импульс       R  Броня") :
            TEXT("Q  Двойник       R  Копия цели"),X,H-127,18,Mint,.5f);
    }
    Box(30,27,178,55,Fade(Night,.83f));
    const double Speed=P->GetVelocity().Size2D();
    const bool Boosted=Speed>BaseSpeed(P->Kit)+20;
    Label(FString::Printf(TEXT("%.1f м/с"),Speed/100.),43,32,20,Boosted?Sun:Mint);
    if (P->bIsCrouched) Label(TEXT("CTRL"),195,33,16,Mint,1);
    else if (Boosted) Label(FString::Printf(TEXT("+%.0f%%"),100*(Speed/BaseSpeed(P->Kit)-1)),195,33,18,Sun,1);
    Label(TEXT("F1   МЕНЮ     TAB   СЧЁТ"),43,58,14,White);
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
            UE_LOG(LogTemp,Display,TEXT("RR CONTROL first_jump_z=%.1f ammo=%d"),P->GetActorLocation().Z,P->Shards);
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
                P->Second();
                PC->SetControlRotation(FRotator(-4,-104,0));
                P->Shoot();
                NextShot=Time+.4;
                break;
            case 35:
                P->Orbs=3;
                P->Fifth();
                PC->SetControlRotation(FRotator(2,-83,0));
                P->Shoot();
                NextShot=Time+1.25;
                break;
            case 36:
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Marks.png"),true,false);
                NextShot=Time+.2;
                break;
            default:
                FPlatformMisc::RequestExit(false);
            }
        }
    }
#endif
}
