#include "Relay.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "Fonts/SlateFontInfo.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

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

void ARelayHUD::MenuPanel(ARelayPC* PC)
{
    float X = 60, Y = (HUI-664)*.5f;
    Box(0,0,WUI,HUI,Fade(Night,.17f));
    Box(X,Y,474,664,Fade(Night,.966f));
    Box(X,Y,105,6,Sun);
    Box(X+105,Y,369,6,Side(0));
    Label(TEXT("RIFT"),X+28,Y+21,56,White);
    Label(TEXT("RELAY"),X+167,Y+21,56,Sun);
    Label(TEXT("VERSUS    /    ГЕЛИОДРОМ"),X+31,Y+87,19,Mint);
    Label(PC->GetNetMode()==NM_ListenServer ? TEXT("LAN") : TEXT("LOCAL"),X+444,Y+87,18,Muted,1);
    const FString Captions[] = { TEXT("РЕЖИМ"), TEXT("ГЕРОЙ"), TEXT("БОТЫ"), Survival(PC->Rule) ? TEXT("ПОБЕД ДО КОНЦА") : TEXT("ЛИМИТ ФРАГОВ"), TEXT("ВРЕМЯ"), TEXT("МЫШЬ") };
    const FString Values[] = { RuleName(PC->Rule), Hero(PC->Hero), Number(PC->Bots), Number(PC->Target),
        Number(PC->Minutes) + TEXT(" мин"), FString::Printf(TEXT("%.1f"),PC->Sens) };
    for (int i=0; i<6; ++i)
    {
        bool Hot = PC->Row == i;
        float Top = Y+130+i*48;
        Box(X+24,Top,426,44,Hot ? Sun : Deep);
        Label(Captions[i],X+37,Top+13,16,Hot ? Night : Muted);
        Label(Values[i],X+421,Top+9,21,Hot ? Night : White,1);
        if (Hot) Label(TEXT(">"),X+440,Top+10,20,Night,1);
    }
    Label(PC->Hero == 0 ? TEXT("E   Рывок по направлению движения") : TEXT("E   Метка на 5 с, повторно — возврат"),X+29,Y+439,19,White);
    Label(PC->Hero == 0 ? TEXT("Q   Серия рывков в течение 6 с") : TEXT("Q   Двойной импульс на 5 с"),X+29,Y+466,19,White);
    Label(TEXT("W / S    Выбор       A / D    Изменить"),X+29,Y+521,18,Muted);
    Box(X+24,Y+561,426,57,Sun);
    Label(TEXT("ENTER      НАЧАТЬ МАТЧ"),X+237,Y+575,24,Night,.5f);
    Label(TEXT("01   /   ПРОТОТИП"),X+28,Y+632,14,Muted);
    Label(TEXT("ALT + F4    ВЫХОД"),X+445,Y+632,14,Muted,1);
    float R = WUI-46;
    if (WUI > 1000)
    {
        Box(R-300,Y+562,300,102,Fade(Night,.89f));
        Box(R-300,Y+562,5,102,Sun);
        Label(TEXT("01    ГЕЛИОДРОМ"),R-276,Y+576,25,White);
        Label(TEXT("Центр   /   Nova"),R-276,Y+610,17,Sun);
        Label(TEXT("Галереи   /   Броня"),R-276,Y+634,17,Side(0));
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
    auto Players = S->Roster();
    int Best = 0, Alive = 0;
    for (auto* Other : Players)
    {
        if (Other != P) Best = FMath::Max(Best, Last ? Other->Wins : Other->Kills);
        if (Other->HP > 0) Alive++;
        if (Other == P || Other->HP <= 0 || P->HP<=0 || S->Phase != Live) continue;
        if (!PlayerOwner->LineOfSightTo(Other)) continue;
        FVector2D XY;
        if (PlayerOwner->ProjectWorldLocationToScreen(Other->GetActorLocation()+FVector(0,0,115),XY,true))
        {
            auto C = Team ? Side(Other->Side) : Side(1);
            Box(XY.X/ScaleUI-12,XY.Y/ScaleUI-3,24,5,Night);
            Box(XY.X/ScaleUI-11,XY.Y/ScaleUI-2,22,3,C);
        }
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
        for(int i : {-1,1})
        {
            Box(X+10*i-5,Y-2,10,4,Night); Box(X-2,Y+10*i-5,4,10,Night);
            Box(X+10*i-4,Y-1,8,2,White); Box(X-1,Y+10*i-4,2,8,White);
            if (Time-P->MarkAt < .18)
                for(int j : {-1,1}) DrawLine((X+9*i)*ScaleUI,(Y+9*j)*ScaleUI,(X+17*i)*ScaleUI,(Y+17*j)*ScaleUI,Sun,3*ScaleUI);
        }
        Box(X-1.5,Y-1.5,3,3,Sun);
        if (P->MessageUntil>Time)
        {
            Box(X-100,Y+68,200,30,Fade(Night,.83f));
            Label(P->Message,X,Y+71,19,Mint,.5f);
        }
    }
    Box(30,H-117,265,87,Fade(Night,.94f));
    Box(30,H-117,6,87,Team ? Side(P->Side) : Sun);
    Label(Hero(P->Hero),48,H-109,17,Muted);
    Label(TEXT("+ ")+Number(P->HP),47,H-92,34,White);
    Label(TEXT("AP  ")+Number(P->Armor),276,H-86,24,Side(0),1);
    Box(48,H-48,143,7,Deep); Box(48,H-48,1.43*P->HP,7,P->HP<35 ? Side(1) : Mint);
    Box(196,H-48,80,7,Deep); Box(196,H-48,.80*P->Armor,7,Side(0));
    Box(W-277,H-117,247,87,Fade(Night,.94f));
    Label(KitName(P->Kit),W-262,H-107,32,White);
    Label(P->Kit==Pulse?TEXT("--"):Number(P->Kit==Orb?P->Orbs:P->Shards),W-47,H-107,32,Sun,1);
    const TCHAR* Keys[] = {TEXT("1   PL"),TEXT("2   PR"),TEXT("3   NV")};
    for (int i=0;i<3;i++)
    {
        bool Owned = i == Pulse || (i==Fan ? P->Shards>0 : P->Orbs>0);
        Box(W-262+i*75,H-65,69,26,P->Kit==i?Sun:Deep);
        Label(Keys[i],W-228+i*75,H-62,16,P->Kit==i?Night:Owned?White:Muted,.5f);
    }
    bool ReadyUlt = P->Charge >= 100 || P->UltEnd > Now;
    Box(X-137,H-94,132,64,Fade(Night,.94f));
    Box(X+5,H-94,132,64,ReadyUlt?Sun:Fade(Night,.94f));
    FString Action = P->Hero==0 ? TEXT("РЫВОК") : P->AnchorUntil>Now ? TEXT("ВОЗВРАТ") : TEXT("МЕТКА");
    Label(TEXT("E   /   ")+Action,X-71,H-86,15,Muted,.5f);
    Label(P->SkillAt<=Now ? TEXT("ГОТОВО") : FString::Printf(TEXT("%.1f"),P->SkillAt-Now),X-71,H-65,21,Mint,.5f);
    Label(TEXT("Q   /   УЛЬТА"),X+71,H-86,15,ReadyUlt?Night:Muted,.5f);
    Label(P->UltEnd>Now ? FString::Printf(TEXT("%.1f"),P->UltEnd-Now) : Number(P->Charge)+TEXT("%"),X+71,H-65,21,ReadyUlt?Night:White,.5f);
    Box(X+5,H-34,1.32*P->Charge,4,Sun);
    Box(30,27,178,55,Fade(Night,.83f));
    Label(FString::Printf(TEXT("%.1f м/с"),P->GetVelocity().Size2D()/100.),43,32,20,Mint);
    Label(PlayerOwner->HasAuthority()?TEXT("F1   МЕНЮ     TAB   СЧЁТ"):TEXT("H   ГЕРОЙ     TAB   СЧЁТ"),43,58,14,White);
}

void ARelayHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC = Cast<ARelayPC>(PlayerOwner);
    auto* S = GetWorld()->GetGameState<ARelayState>();
    if (!Canvas || !PC || !S) return;
    ScaleUI = FMath::Min(Canvas->SizeY/800.f, Canvas->SizeX/1170.f);
    if (ScaleUI <= 0) return;
    WUI = Canvas->SizeX / ScaleUI;
    HUI = Canvas->SizeY / ScaleUI;
    auto* P = Cast<ARunner>(PC->GetPawn());
    if (PC->Menu()) MenuPanel(PC);
    else if (S->Phase == Lobby || !P) Label(TEXT("ОЖИДАНИЕ ХОСТА   /   H   ГЕРОЙ"),WUI*.5,HUI*.5,26,White,.5f);
    else Overlay(S,P);
#if !UE_BUILD_SHIPPING
    static const bool Preview = FParse::Param(FCommandLine::Get(),TEXT("RRPreview"));
    if (Preview && PC->GetNetMode() == NM_Standalone)
    {
        static int Frame = 0;
        const double Time = GetWorld()->GetTimeSeconds();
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
            FPlatformMisc::RequestExit(false);
        }
    }
#endif
}
