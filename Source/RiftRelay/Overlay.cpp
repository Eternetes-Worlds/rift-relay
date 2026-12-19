#include "Relay.h"
#include "RelaySteam.h"
#include "ChampionBody.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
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
    UTexture2D* MakeStage(bool Soft)
    {
        constexpr int W=600,H=128;
        TArray<FColor> Pixels;
        Pixels.SetNumUninitialized(W*H);
        for (int y=0;y<H;++y)
            for (int x=0;x<W;++x)
            {
                const float R=FMath::Sqrt(FMath::Square((x+.5f)*2/W-1)+FMath::Square((y+.5f)*2/H-1));
                const float Ring=1-FMath::SmoothStep(.002f,.021f,FMath::Abs(R-.77f));
                const float Rim=1-FMath::SmoothStep(.001f,.014f,FMath::Abs(R-.91f));
                const float A=.34f*(1-FMath::SmoothStep(.4f,1.f,R))+.6f*Ring+.25f*Rim;
                const float SoftEdge=FMath::Square(1-FMath::SmoothStep(.05f,1.f,R));
                Pixels[y*W+x]=FColor(255,255,255,uint8(255*(Soft ? SoftEdge : A)));
            }
        auto* Stage=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8,NAME_None,
            TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()),Pixels.Num()*sizeof(FColor)));
        if (Stage) Stage->UpdateResource();
        return Stage;
    }
    struct FLabel : FCanvasTextItem
    {
        using FCanvasTextItem::FCanvasTextItem;
        using FCanvasTextItem::GetTextSize;
    };
    FString Number(int Value) { return FString::FromInt(Value); }
}

void ARelayHUD::Box(float X, float Y, float W, float H, FLinearColor Color)
{
    DrawRect(Color,X*ScaleUI,Y*ScaleUI,W*ScaleUI,H*ScaleUI);
}

void ARelayHUD::Label(FString Text, float X, float Y, float H, FLinearColor Color, float Align)
{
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
    Stage=MakeStage(false);
    Halo=MakeStage(true);
    Logo=FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/TEXT("UI/RiftRelay.png"));
    for (int i=0; i<ArenaCount; ++i)
    {
        const FString Path=FPaths::ProjectContentDir()/FString::Printf(TEXT("UI/Arena%d.png"),i);
        ArenaPhotos.Add(FImageUtils::ImportFileAsTexture2D(Path));
    }
}

void ARelayHUD::UpdateStage(ARelayPC* PC,FLinearColor Hue)
{
    if (!FApp::CanEverRender()) return;
    if (!Studio)
    {
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Effects/Champions/M_Stage.M_Stage"));
        if (!ensure(Material)) return;
        // A local, non-colliding display rig. It never joins the match roster.
        SetActorHiddenInGame(false);
        Picture=NewObject<UTextureRenderTarget2D>(this);
        Picture->ClearColor=FLinearColor::Black;
        Picture->InitCustomFormat(768,1152,PF_FloatRGBA,true);
        Picture->UpdateResourceImmediate(true);
        Screen=UMaterialInstanceDynamic::Create(Material,this);
        Screen->SetTextureParameterValue(TEXT("Hero"),Picture);
        const FVector Origin(0,0,8000);
        auto* Pivot=NewObject<USceneComponent>(this);
        Pivot->RegisterComponent();
        Pivot->SetWorldLocation(Origin);
        Mannequin=NewObject<UChampionBody>(this);
        Mannequin->SetupAttachment(Pivot);
        Mannequin->Initialize();
        Mannequin->SetOwnerNoSee(false);
        Mannequin->SetVisibleInSceneCaptureOnly(true);
        Mannequin->SetCastShadow(false);
        Mannequin->RegisterComponent();
        Studio=NewObject<USceneCaptureComponent2D>(this);
        Studio->bCaptureEveryFrame=false;
        Studio->bCaptureOnMovement=false;
        Studio->CaptureSource=SCS_SceneColorHDR;
        Studio->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Studio->ShowOnlyComponent(Mannequin);
        Studio->ShowFlags.SetAtmosphere(false);
        Studio->ShowFlags.SetFog(false);
        Studio->ShowFlags.SetMotionBlur(false);
        Studio->ShowFlags.SetDynamicShadows(false);
        Studio->ShowFlags.SetPostProcessing(false);
        Studio->TextureTarget=Picture;
        Studio->FOVAngle=17.65f;
        Studio->RegisterComponent();
        Studio->SetWorldLocationAndRotation(Origin+FVector(475,0,37),FRotator(-3.85,180,0));
    }
    const double Clock=GetWorld()->GetTimeSeconds();
    const int Id=PC->Hero;
    if (StageHero==Id && Clock<NextPose && !PC->Spinning) return;
    // Render only while the menu is visible. Dragging follows the cursor every frame.
    NextPose=Clock+1./45.;
    if (StageHero!=Id)
    {
        StageHero=Id;
        Mannequin->Dress(Id,Hue);
    }
    const double Facing[]={-19.,12.,-8.,-23.,17.};
    static_assert(UE_ARRAY_COUNT(Facing)==HeroCount);
    Mannequin->GetAttachParent()->SetWorldRotation(FRotator(0,Facing[Id]+PC->HeroYaw,0));
    Mannequin->Pose(nullptr);
    Studio->CaptureSceneDeferred();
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
    Box(0,0,WUI,HUI,Fade(Carbon,PC->Row==1 ? .20f : .63f));
    Box(X-2,Y-2,484,748,Fade(Ice,.38f));
    Box(X,Y,480,744,Fade(Carbon,.98f));
    if (Logo)
        DrawTexture(Logo,X*ScaleUI,Y*ScaleUI,480*ScaleUI,150*ScaleUI,0,.222f,1,.556f);
    else Label(TEXT("RIFT  /  RELAY"),X+26,Y+32,54,White);
    Box(X,Y+148,480,1,Fade(Ice,.45f));
    Label(TEXT("V E R S U S    /    19"),X+16,Y+153,16,Ice);
    auto* Steam=URelaySteam::Find(GetWorld());
    Label(Steam ? TEXT("STEAM    /    ЗАКРЫТЫЙ МАТЧ") : PC->GetNetMode()==NM_Standalone ? TEXT("ЛОКАЛЬНЫЙ МАТЧ") : PC->HasAuthority()?TEXT("LAN    /    СЕРВЕР"):TEXT("LAN    /    ИГРОК"),X+463,Y+153,15,Pale,1);
    if (Steam && Steam->Picking)
    {
        StageHero=INDEX_NONE;
        const int Page=URelaySteam::PageSize, Count=Steam->Friends.Num();
        const int First=Steam->Selected/Page*Page;
        Label(TEXT("ДРУЗЬЯ STEAM"),X+14,Y+187,23,White);
        Label(FString::Printf(TEXT("%d / %d"),Count ? First/Page+1 : 0,(Count+Page-1)/Page),X+461,Y+191,18,Ice,1);
        if (!Count) Label(TEXT("Список друзей пуст или недоступен"),X+240,Y+329,19,Pale,.5f);
        for (int i=First;i<FMath::Min(Count,First+Page);++i)
        {
            const auto& Friend=Steam->Friends[i];
            const float Top=Y+234+(i-First)*51;
            const bool Chosen=Steam->Selected==i;
            Box(X,Top,480,48,Chosen ? Ink(0x154a4b) : PC->Hover==i ? Ink(0x25383d) : Steel);
            if (Chosen) Box(X,Top,4,48,Ice);
            Label(Friend.Name.Len()>18 ? Friend.Name.Left(17)+TEXT("…") : Friend.Name,X+16,Top+11,19,White);
            Label(Friend.Priority==2 ? TEXT("В игре") : Friend.Priority ? TEXT("В сети") : TEXT("Не в сети"),
                X+460,Top+13,16,Friend.Priority ? Ice : Pale,1);
        }
        for (int i=0;i<2;++i)
        {
            Box(X+i*244,Y+548,236,49,Steel);
            Label(i ? TEXT("Далее    >") : TEXT("<    Назад"),X+118+i*244,Y+560,18,Pale,.5f);
        }
        const bool ChosenFriend=Steam->Friends.IsValidIndex(Steam->Selected);
        Box(X,Y+608,480,56,ChosenFriend ? Ice : Steel);
        Label(ChosenFriend ? TEXT("ОТПРАВИТЬ ПРИГЛАШЕНИЕ") : TEXT("ВЫБЕРИТЕ ДРУГА"),X+240,Y+622,22,ChosenFriend ? Carbon : Muted,.5f);
        Box(X,Y+675,480,56,Steel);
        Label(TEXT("ESC    /    ВЕРНУТЬСЯ"),X+240,Y+691,18,Pale,.5f);
        return;
    }
    const bool Full=GetWorld()->GetGameViewport() && GetWorld()->GetGameViewport()->IsFullScreenViewport();
    const FString Captions[]={TEXT("Режим"),TEXT("Арена"),TEXT("Герой"),TEXT("Боты"),TEXT("Сложность"),Survival(PC->Rule)?TEXT("Побед до конца"):TEXT("Фраги до победы"),
        TEXT("Время"),TEXT("Чувствительность"),TEXT("Экран")};
    const FString Values[]={RuleName(PC->Rule),ArenaName(PC->Arena),Hero(PC->Hero), PC->HasAuthority()?Number(PC->Bots):TEXT("Сервер"),
        LevelName(PC->Difficulty),Number(PC->Target),Number(PC->Minutes)+TEXT(" мин"),FString::Printf(TEXT("%.1f"),PC->Sens),Full?TEXT("Весь экран"):TEXT("В окне")};
    static_assert(UE_ARRAY_COUNT(Captions)==MenuRows && UE_ARRAY_COUNT(Values)==MenuRows);
    for (int i=0; i<MenuRows; ++i)
    {
        const float Top=Y+180+i*RowHeight;
        const bool Locked=!PC->HasAuthority() && i!=2 && i<7;
        const bool Hot=PC->Row==i && !Locked;
        Box(X,Top,480,RowHeight-3,Hot?Ink(0x154a4b):Steel);
        if (Hot) Box(X,Top,4,RowHeight-3,Ice);
        Label(Captions[i],X+16,Top+8,19,Hot?White:Pale);
        Label(Values[i],X+326,Top+8,19,Locked?Muted:White,.5f);
        if (!Locked)
        {
            Label(TEXT("<"),X+199,Top+5,23,Hot?Ice:Pale,.5f);
            Label(TEXT(">"),X+455,Top+5,23,Hot?Ice:Pale,.5f);
        }
    }
    Box(X,Y+566,480,56,PC->Hover==StartButton?White:Ice);
    Label(PC->HasAuthority() ? (PC->bSetup ? TEXT("НАЧАТЬ ЗАНОВО") : TEXT("НАЧАТЬ МАТЧ")) : TEXT("ВЫБРАТЬ ГЕРОЯ"),X+20,Y+580,24,Carbon);
    Label(TEXT("ENTER   >>"),X+460,Y+584,18,Carbon,1);
    Box(X,Y+634,234,50,PC->Hover==ResumeButton && PC->bSetup?Ink(0x254746):Steel);
    Label(PC->bSetup?TEXT("ПРОДОЛЖИТЬ"):TEXT("W S    /    A D"),X+117,Y+648,19,PC->bSetup?Ice:Pale,.5f);
    Box(X+243,Y+634,237,50,PC->Hover==QuitButton?Ink(0x873727):Steel);
    Label(PC->ConfirmExit?TEXT("ТОЧНО ВЫЙТИ?"):TEXT("ВЫЙТИ ИЗ ИГРЫ"),X+361,Y+648,19,White,.5f);
    if (Steam)
    {
        Box(X,Y+692,480,43,PC->Hover==QuitButton+1 ? Ink(0x154a4b) : Steel);
        Label(Steam->Status(),X+240,Y+702,17,Ice,.5f);
    }
    else Label(TEXT("F1 Меню    H Камера    G Герой    R Перезарядка    Ctrl Присед"),X+240,Y+702,16,Pale,.5f);

    const TCHAR* Routes[]={TEXT("Сердце и щит     +100    /    60 с"),TEXT("Виадуки над нижними проходами"),
        TEXT("Колоннады и высокие балконы"),TEXT("Лаборатория  •  3 этажа  •  Магма"),TEXT("Два форта и обходные пандусы"),
        TEXT("Два этажа  •  8 на 8  •  TDM и LTS")};
    static_assert(UE_ARRAY_COUNT(Routes)==ArenaCount);
    const TCHAR* Skill[]={TEXT("Рывок по направлению движения"),TEXT("Метка и возврат в течение 5 с"),TEXT("Шаг вбок или обмен с двойником"),
        TEXT("Оба дуэлянта наносят на 15% больше урона"),TEXT("Шанс заблокировать выстрел 30% • 4 с")};
    const TCHAR* First[]={TEXT("Быстрые рывки и усиление ножа • 6 с"),TEXT("Двойной урон или две сферы Nova • 5 с"),TEXT("Создаёт управляемую ИИ копию на 16 с"),
        TEXT("Поглощение 30% • скорость −45% • 6 с"),TEXT("Каждое 3-е прямое попадание ×2 • 6 с")};
    const TCHAR* Second[]={TEXT("Подбрасывает вас и врагов рядом"),TEXT("Броня до 100 и возврат к метке"),TEXT("Копирует врага на 10 с • заряд 100%"),
        TEXT("Урон по вам +30% • скорость +45% • 6 с"),TEXT("Один раз спасает от гибели • 7 с")};
    const TCHAR* Powers[][3]={
        {TEXT("Рывок"),TEXT("Форсаж"),TEXT("Ударная волна")},
        {TEXT("Метка"),TEXT("Двойной импульс"),TEXT("Возврат")},
        {TEXT("Смена мест"),TEXT("Двойник"),TEXT("Копия цели")},
        {TEXT("Дуэль"),TEXT("Поглощение"),TEXT("Разгон")},
        {TEXT("Аура"),TEXT("Джекпот"),TEXT("Страховка")}
    };
    const uint32 Hues[]={0x53fff2,0xd1aeff,0xff86ba,0xff9461,0xc3ff61};
    static_assert(UE_ARRAY_COUNT(Powers)==HeroCount && UE_ARRAY_COUNT(Hues)==HeroCount);
    const int Id=PC->Hero;
    const auto Hue=Ink(Hues[Id]);
    const bool MapFocus=PC->Row==1;
    const float Width=366, L=R-Width;
    const float T=Y+(MapFocus ? 388 : 189);
    UpdateStage(PC,Hue);
    if (Screen)
    {
        const auto Area=HeroFrame(WUI,HUI,MapFocus);
        const float Mid=Area.GetCenter().X, Height=Area.GetSize().Y, Span=Area.GetSize().X;
        const float Base=Area.Max.Y;
        const float Floor=Base-.077f*Height;
        if (Halo && !MapFocus)
        {
            const float Radius=Span*1.15f;
            DrawTexture(Halo,(Mid-Radius)*ScaleUI,(Base-Height*1.13f)*ScaleUI,
                Radius*2*ScaleUI,Height*1.26f*ScaleUI,0,0,1,1,Fade(Carbon,.92f));
            DrawTexture(Halo,(Mid-Span*.64f)*ScaleUI,(Base-Height*.97f)*ScaleUI,
                Span*1.28f*ScaleUI,Height*.94f*ScaleUI,0,0,1,1,Fade(Hue,.23f));
        }
        if (Stage)
        {
            DrawTexture(Stage,(Mid-Span*.5f)*ScaleUI,(Floor-Span*.095f)*ScaleUI,
                Span*ScaleUI,Span*.19f*ScaleUI,0,0,1,1,Fade(Carbon,.98f));
            DrawTexture(Stage,(Mid-Span*.47f)*ScaleUI,(Floor-Span*.081f)*ScaleUI,
                Span*.94f*ScaleUI,Span*.162f*ScaleUI,0,0,1,1,Fade(Hue,.88f));
        }
        DrawMaterialSimple(Screen,Area.Min.X*ScaleUI,Area.Min.Y*ScaleUI,Span*ScaleUI,Height*ScaleUI);
        if (!MapFocus)
        {
            Box(Mid-94,Base-2,188,30,Fade(Carbon,.92f));
            Label(TEXT("ЛКМ    /    ВРАЩАТЬ"),Mid,Base+4,16,PC->Spinning?White:Ice,.5f);
        }
    }
    const float Top=MapFocus ? T : Y+41;
    Box(L,Top,Width,127,Fade(Carbon,.95f));
    Box(L,Top,Width,3,Ice);
    Label(FString::Printf(TEXT("0%d    /    %s"),PC->Arena+1,*FString(ArenaName(PC->Arena)).ToUpper()),L+20,Top+16,24,White);
    Label(Routes[PC->Arena],L+20,Top+55,17,Pale);
    Label(TEXT("Ядро в центре     +25% заряда    /    20 с"),L+20,Top+87,17,Ink(0xe4adff));
    const float Begin=MapFocus ? T+127 : T;
    Box(L,Begin,Width,MapFocus ? 229 : 514,Fade(Carbon,.95f));
    Box(L,Begin,Width,3,Hue);
    const TCHAR* Names[]={TEXT("Shift"),TEXT("Q"),TEXT("E")};
    const TCHAR* Tips[]={Skill[Id],First[Id],Second[Id]};
    if (MapFocus)
    {
        Label(Hero(Id),L+20,Begin+12,26,Hue);
        Label(TEXT("ОДИН ЗАРЯД   /   ДВЕ УЛЬТЫ"),R-20,Begin+21,13,Pale,1);
        for (int i=0;i<3;++i)
        {
            const float At=Begin+60+i*50;
            Box(L+19,At,38,34,Steel);
            Label(Names[i],L+38,At+(i?4:9),i?21:14,i?Hue:White,.5f);
            Label(Tips[i],L+69,At+7,16,White);
        }
        return;
    }
    Label(TEXT("ВЫБОР ГЕРОЯ"),L+22,T+23,15,Pale);
    Label(FString::Printf(TEXT("%02d   /   %02d"),Id+1,HeroCount),R-22,T+22,17,Hue,1);
    Label(Hero(Id),L+19,T+45,53,White);
    const float Bar=(Width-44)/HeroCount;
    for (int j=0;j<HeroCount;++j) Box(L+22+j*Bar,T+121,Bar-4,4,j==Id ? Hue : Ink(0x314146));
    for (int i=0;i<3;++i)
    {
        const float At=T+152+100*i;
        Box(L+22,At,49,32,i ? Steel : Hue);
        Label(Names[i],L+46,At+(i?4:6),i?21:16,i?Hue:Carbon,.5f);
        Label(Powers[Id][i],L+86,At+1,22,White);
        Label(Tips[i],L+22,At+44,17,Pale);
        if (i<2) Box(L+22,At+81,Width-44,1,Fade(Pale,.16f));
    }
    Box(L,T+456,Width,58,Fade(Hue,.10f));
    Label(TEXT("Один заряд на две ульты"),L+22,T+473,18,Hue);
    Label(TEXT("Q   /   E"),R-22,T+473,18,Hue,1);
}

void ARelayHUD::Scoreboard(ARelayState* S, ARunner* P)
{
    auto Players = S->Roster();
    const bool Last=Survival(S->Rule);
    const int N=FMath::Min(Players.Num(),FortPlayers);
    const float Row=N>14 ? 31.f : 35.f;
    const float X=WUI/2-332, Y=Last ? 149.f : 115.f;
    Box(X,Y,664,126+N*Row,Fade(Night,.96f));
    Box(X,Y,664,4,Sun);
    Label(S->Phase == Results ? S->Banner : FString(RuleName(S->Rule)).ToUpper(),X+24,Y+18,26,Sun);
    Label(TEXT("ИГРОК"),X+24,Y+66,16,Muted);
    Label(TEXT("ГЕРОЙ"),X+190,Y+66,16,Muted);
    if (Last) Label(TEXT("СТАТУС"),X+302,Y+66,16,Muted);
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
        float Top = Y+92+Row*i;
        Box(X+15,Top,634,Row-3,R == P ? Ink(0x3c5264) : Deep);
        Box(X+15,Top,4,Row-3,Teams(S->Rule) ? Side(R->Side) : Sun);
        const bool Out=R->HP<=0;
        Label(R->Alias + (R==P ? TEXT("   /   ВЫ") : TEXT("")),X+29,Top+5,18,Out ? Muted : White);
        Label(Hero(R->Hero),X+190,Top+6,17,Muted);
        if (Last)
        {
            const auto StateColor=Out ? Side(1) : Mint;
            Box(X+292,Top+5,94,22,Fade(StateColor,.13f));
            Label(Out ? TEXT("ВЫБЫЛ") : TEXT("В ИГРЕ"),X+339,Top+6,16,StateColor,.5f);
        }
        else if (Out) Label(TEXT("ПОГИБ"),X+306,Top+6,16,Muted);
        Label(Number(R->Kills),X+455,Top+4,20,White,1);
        Label(Number(R->Falls),X+549,Top+4,20,White,1);
        Label(Number(R->Wins),X+638,Top+4,20,White,1);
    }
    if (S->Phase==Results)
        Label(PlayerOwner->HasAuthority()?TEXT("ENTER    НОВЫЙ МАТЧ"):TEXT("ОЖИДАНИЕ ХОСТА"),WUI/2,Y+99+N*Row,18,Mint,.5f);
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
        if (!Token || !Token->IsVisible()) continue;
        const FVector Point=Token->GetComponentLocation();
        const double Distance=FVector::Dist(Eye,Point);
        if (Distance>2200. || Distance<1.) continue;
        FVector2D Location2D;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Point,Location2D,true)) continue;
        Location2D/=ScaleUI;
        // A distant token should not steal focus from a larger one in front.
        const double Radius=FMath::Clamp(30000./Distance,32.,120.);
        const double Score=(Location2D-Reticle).SizeSquared()/(Radius*Radius);
        if (Score>=BestScore || GetWorld()->LineTraceTestByChannel(Eye,Point,ECC_Visibility,Sight)) continue;
        Focus=i;
        BestScore=Score;
        At=Location2D;
    }
    if (Focus==INDEX_NONE) return;
    FVector2D Top;
    const FVector Anchor=S->Tokens[Focus]->GetComponentLocation()+FVector(0,0,IsSuper(Items(S->Built)[Focus].Kind) ? 90 : 56);
    if (!PlayerOwner->ProjectWorldLocationToScreen(Anchor,Top,true)) return;
    const Item Kind=Items(S->Built)[Focus].Kind;
    const TCHAR* Names[]={TEXT("ЗДОРОВЬЕ  +35"),TEXT("БРОНЯ  +50"),TEXT("[3]  PRISM"),
        TEXT("[5]  NOVA"),TEXT(""),TEXT("УЛЬТА  +25%"),TEXT("[4]  PULSE"),
        TEXT("ЗДОРОВЬЕ  +100"),TEXT("БРОНЯ  +100")};
    const float Left=At.X-80;
    const float Above=FMath::Min(Top.Y/ScaleUI-40.,Reticle.Y-72.);
    Box(Left,Above,160,32,Fade(Night,.92f));
    Box(Left,Above+30,160,3,Ink(PickupColors[Kind]));
    Label(Names[Kind],At.X,Above+3,21,White,.5f);
}

void ARelayHUD::TargetTag(const ARunner* Target, bool Team, bool Ally, FVector2D Reticle, float TopLimit)
{
    if (Target->Alias.IsEmpty() || !Face) return;
    const auto Tint=Team ? Side(Target->Side) : White;
    const int Health=FMath::Clamp(Target->HP,0,SuperCap);
    const float Height=Ally ? (Health>100 ? 44.f : 39.f) : 30.f;
    const FString Name=Target->Alias.Left(20);
    const FSlateFontInfo Font(Face.Get(),FMath::Max(8.f,FMath::RoundToFloat(22*ScaleUI*.65f)),TEXT("Bold"));
    FLabel Tag(FVector2D::ZeroVector,FText::FromString(Name),Font,Tint);
    const float TextWidth=Tag.GetTextSize(1.f).X;
    const float Half=FMath::Max(41.f,12.f+TextWidth/(2*ScaleUI));
    FVector2D Anchor;
    const FVector Head=Target->GetActorLocation()+FVector(0,0,Target->HeadOffset()+38.);
    if (PlayerOwner->ProjectWorldLocationToScreen(Head,Anchor,true)) Anchor/=ScaleUI;
    else Anchor=Reticle;
    // Keep a distant tag clear of the reticle, and a close tag below the scoreboard.
    const float X=FMath::Clamp(float(Anchor.X),Half+6,WUI-Half-6);
    const float Y=FMath::Max(TopLimit,float(FMath::Min(Anchor.Y-8.,Reticle.Y-42.)-Height));
    Box(X-Half,Y,Half*2,Height,Fade(Night,.94f));
    Tag.Position=FVector2D(X*ScaleUI-TextWidth*.5f,(Y+1)*ScaleUI);
    Canvas->DrawItem(Tag);
    if (!Ally) return;
    const float Left=X-Half+7, Width=2*Half-14;
    Box(Left,Y+28,Width,6,Deep);
    Box(Left,Y+28,Width*.01f*FMath::Min(Health,100),6,Tint);
    if (Health>100) Box(Left,Y+36,Width*.01f*(Health-100),3,Ink(PickupColors[Heart]));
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
    if ((S->Phase==Results && P->DeathAge(Now)>1.55f) || PlayerOwner->IsInputKeyDown(EKeys::Tab)) { Scoreboard(S,P); return; }
    if (P->HP<=0)
    {
        FString Line=S->Banner;
        if (S->Phase==Live)
        {
            if (Last) Line=TEXT("ВЫ ВЫБЫЛИ    /    TAB    СОСТАВ РАУНДА");
            else if (P->ReturnAt>Now) Line=FString::Printf(TEXT("ВОЗРОЖДЕНИЕ ЧЕРЕЗ  %.1f с"),P->ReturnAt-Now);
            else Line=TEXT("ПРОБЕЛ   /   ЛКМ     ВОЗРОДИТЬСЯ");
        }
        Box(X-217,H-107,434,49,Fade(Night,.94f));
        Label(Line,X,H-97,22,Sun,.5f);
        return;
    }
    if (S->Phase==Break || S->Phase==Ready)
    {
        FString Line = S->Banner;
        if (S->Phase==Ready) Line = FString(TEXT("СТАРТ   /   "))+Number(Sec);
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
        if (Target)
            TargetTag(Target,Team,Team && !Enemy,FVector2D(CX,CY),(Last ? 145.f : 116.f)+(IsValid(P->DuelOpponent) ? 44 : 0));
        else PickupHint(S,P,FVector2D(CX,CY));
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
            const float Top=CY+33;
            const FString Prefix=P->HeadMark ? (Frag?TEXT("ФРАГ В ГОЛОВУ   "):TEXT("В ГОЛОВУ   ")) : (Frag?TEXT("ФРАГ   "):TEXT(""));
            const bool Tagged=Target && Target->Alias==P->Victim;
            const float Half=(P->HeadMark ? 149 : 103)-(Tagged ? 52 : 0);
            Box(CX-Half,Top,2*Half,31,Fade(Night,.84f));
            Label(Prefix+(Tagged ? FString() : P->Victim+TEXT("   "))+TEXT("-")+Number(P->Dealt),CX,Top+3,20,Frag||P->HeadMark?Sun:Mint,.5f);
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
    if (P->CopyUntil>Now)
    {
        const float Top=H-(P->Charge>=100 ? 168 : 132);
        Box(X-119,Top,238,30,Fade(Night,.94f));
        Label(FString::Printf(TEXT("КОПИЯ  /  %s    %.1f с"),Hero(P->Hero),P->CopyUntil-Now),X,Top+4,17,Ink(0xff99ca),.5f);
    }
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

#if !UE_BUILD_SHIPPING
namespace
{
    // One observer, one live poseable character and the actual death camera.
    void MotionPreview(ARelayPC* PC, ARelayState* S, ARunner* P)
    {
        static int Frame=0;
        static double Next=2.8;
        const double Now=S->Now();
        if (Now<Next || FScreenshotRequest::IsScreenshotRequested()) return;
        auto Capture=[](FString Name)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Name+TEXT(".png"),true,false);
        };
        Next=Now+.24;
        if (!Frame)
        {
            S->GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,5,50,5,0);
            S->SetPhase(Live,300);
            S->BackAt.Init(Now+60,Items(0).Num());
            for (auto* Bot:S->Roster())
            {
                Bot->ThinkAt=Bot->MoveAt=1.e6f;
                if (Bot->ID==1)
                {
                    Bot->SetActorLocation({-2180,0,94});
                    Bot->SetActorRotation(FRotator(0,122,0));
                    Bot->BotView=FRotator(0,122,0);
                    Bot->GetController()->SetControlRotation(Bot->BotView);
                }
                Bot->Goal=Bot->GetActorLocation();
            }
            P->SetActorLocation({-2370,0,94});
            PC->SetControlRotation(FRotator(-17,0,0));
        }
        else
        {
            auto* Bot=S->Roster()[1];
            if (Frame<=30)
            {
                const int Index=(Frame-1)/6;
                const int Tool=Slots[Index];
                const FString Name=FString::Printf(TEXT("Pose%d"),Index+1);
                switch ((Frame-1)%6)
                {
                    case 0:
                        Bot->Hero=Index;
                        Bot->Rounds[Tool]=Magazine[Tool].Size;
                        Bot->Equip(Tool);
                        Next=Now+.44;
                        break;
                    case 1: Capture(Name); break;
                    case 2: Bot->Shoot(); Next=Now+(Tool==Blade?.12:.023); break;
                    case 3: Capture(Name+TEXT("Fire")); Next=Now+.46; break;
                    case 4:
                        if (Tool==Blade) Bot->Shoot(true);
                        else Bot->StartReload();
                        Next=Now+(Tool==Blade?.21:.35*Magazine[Tool].Seconds);
                        break;
                    case 5: Capture(Name+TEXT("Action")); break;
                }
            }
            else switch (Frame)
            {
                case 31: Bot->Equip(Eagle); Bot->Crouch(); break;
                case 32: Capture(TEXT("Duck")); break;
                case 33: Bot->UnCrouch(); break;
                case 34: Bot->Jump(); Next=Now+.21; PC->SetControlRotation(FRotator(24,0,0)); break;
                case 35: Capture(TEXT("Air")); Next=Now+1.; break;
                case 36:
                    PC->SetControlRotation(FRotator::ZeroRotator);
                    P->Hit(350,Bot);
                    Next=Now+.37;
                    break;
                case 37: Capture(TEXT("Dying")); Next=Now+.83; break;
                case 38: Capture(TEXT("Down")); Next=Now+1.1; break;
                case 39: Capture(TEXT("Return")); break;
                case 40:
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1.f));
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Released,0.f));
                    break;
                case 41:
                    Bot->Hero=Bot->NextHero;
                    S->Rule=LTS;
                    P->ProtectedUntil=0;
                    P->Hit(350,Bot);
                    S->Roster()[3]->Hit(350,S->Roster()[2]);
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Tab,IE_Pressed,1.f));
                    break;
                case 42: Capture(TEXT("LastTeams")); break;
                case 43: S->Rule=LMS; break;
                case 44: Capture(TEXT("LastSolo")); break;
                case 45:
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Tab,IE_Released,0.f));
                    S->Rule=TDM;
                    S->Respawn(P);
                    P->SetActorLocation({-3030,0,94});
                    PC->SetControlRotation(FRotator(-6,0,0));
                    P->Rounds[Pulse]=Magazine[Pulse].Size;
                    P->Equip(Pulse);
                    PC->ThirdPerson=true;
                    Next=Now+.5;
                    break;
                case 46:
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
                    Next=Now+.29;
                    break;
                case 47: Capture(TEXT("Run")); break;
                case 48:
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
                    P->Equip(Eagle);
                    Next=Now+.08;
                    break;
                case 49: Capture(TEXT("Swap")); break;
                case 50:
                    P->Rounds[Eagle]=4;
                    P->StartReload();
                    Next=Now+.4;
                    break;
                case 51: Capture(TEXT("Shoulder")); break;
                default: FPlatformMisc::RequestExit(false);
            }
        }
        ++Frame;
    }
}
#endif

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
        else if (S->Arena < ArenaCount-1)
        {
            ++S->Arena;
            S->Rebuild();
            CaptureAt = Time + (S->Arena==LostFort || S->Arena==Caldera ? 4.5f : 1.4f);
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
    if (!PC->Menu()) StageHero=INDEX_NONE;
    if (PC->Menu()) MenuPanel(PC);
    else if (S->Phase == Lobby || !P) Label(TEXT("ОЖИДАНИЕ ХОСТА   /   G   ГЕРОЙ"),WUI*.5,HUI*.5,26,White,.5f);
    else Overlay(S,P);
#if !UE_BUILD_SHIPPING
    static const bool RiftPreview=FParse::Param(FCommandLine::Get(),TEXT("RRRiftPreview"));
    if (RiftPreview && PC->GetNetMode()==NM_Standalone && P && S->Arena==Caldera && S->Phase==Live)
    {
        struct FStop { FVector Point; FRotator Facing; const TCHAR* File; };
        static const FStop Views[]={
            {{-2340,-1160,96},{-12,31,0},TEXT("RiftLake")},
            {{-2700,0,96},{9,0,0},TEXT("RiftBridge")},
            {{-362,-2470,96},{3,-67,0},TEXT("RiftHeart")},
            {{-1240,3350,696},{4,17,0},TEXT("RiftLab")},
            {{-4320,-855,696},{0,-92,0},TEXT("RiftLock")},
            {{-200,3180,1296},{5,72,0},TEXT("RiftShield")},
            {{-4500,2530,1296},{5,-24,0},TEXT("RiftDrill")},
            {{-4940,-1270,1296},{6,103,0},TEXT("RiftControl")},
            {{0,2670,696},{4,-90,0},TEXT("RiftCore")},
            {{-2450,-1450,96},{12,195,0},TEXT("RiftSteps")},
            {{-4230,-2540,1296},{-9,38,0},TEXT("RiftView")},
            {{-1750,0,96},{33,-26,0},TEXT("CraterSky")},
            {{-4780,-1020,696},{7,135,0},TEXT("CraterArm")},
            {{-4870,2320,1296},{6,104,0},TEXT("CraterLanding")},
            {{-1750,0,96},{33,-26,0},TEXT("CraterSkyLater")}
        };
        static int Frame=0;
        static double At=0;
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        const double Now=GetWorld()->GetTimeSeconds();
        if (Frame>=UE_ARRAY_COUNT(Views)) { FPlatformMisc::RequestExit(false); return; }
        const auto& View=Views[Frame];
        if (!At)
        {
            P->ProtectedUntil=S->Now()+15;
            P->SetActorLocation(View.Point);
            PC->SetControlRotation(View.Facing);
            At=Now+(Frame==0 ? 5. : .86);
        }
        else if (Now>=At)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(FString(View.File)+TEXT(".png")),true,false);
            ++Frame;
            At=0;
        }
        return;
    }
    static const bool FortPreview=FParse::Param(FCommandLine::Get(),TEXT("RRFortPreview"));
    if (FortPreview && PC->GetNetMode()==NM_Standalone && P && S->Arena==LostFort && S->Phase==Live)
    {
        struct FStop { FVector Point; FRotator Facing; const TCHAR* File; };
        static const FStop Views[]={
            {{-2200,-4470,694},{5,33,0},TEXT("FortGallery")},
            {{-3040,-422,94},{8,14,0},TEXT("FortCourt")},
            {{-2710,1840,94},{13,180,0},TEXT("FortStair")},
            {{-1370,-4540,94},{4,0,0},TEXT("FortHeart")},
            {{-280,-4010,94},{2,-62,0},TEXT("FortChapel")},
            {{-1400,4540,694},{3,0,0},TEXT("FortShield")},
            {{280,4010,694},{3,116,0},TEXT("FortSanctum")},
            {{2400,1900,94},{5,44,0},TEXT("FortSpring")},
            {{-3100,536,94},{11,-155,0},TEXT("FortSentinel")},
            {{-2980,4160,694},{9,0,0},TEXT("FortMountains")},
            {{2300,-3850,694},{14,-90,0},TEXT("FortForest")},
            {{-215,3530,694},{9,-90,0},TEXT("FortSouth")},
            {{465,-4100,694},{9,91,0},TEXT("FortNorth")},
            {{0,95,694},{12,8,0},TEXT("FortRose")}
        };
        static int Frame=0;
        static double At=0;
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        const double Now=GetWorld()->GetTimeSeconds();
        if (Frame>=UE_ARRAY_COUNT(Views))
        {
            if (!At)
            {
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Tab,IE_Pressed,1.f));
                At=Now+.5;
            }
            else if (Now>=At && Frame==UE_ARRAY_COUNT(Views))
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("FortRoster.png"),true,false);
                ++Frame;
            }
            else if (Now>At+.25) FPlatformMisc::RequestExit(false);
            return;
        }
        const auto& View=Views[Frame];
        if (!At)
        {
            P->ProtectedUntil=S->Now()+3;
            P->SetActorLocation(View.Point);
            PC->SetControlRotation(View.Facing);
            At=Now+.85;
        }
        else if (Now>=At)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(FString(View.File)+TEXT(".png")),true,false);
            ++Frame;
            At=0;
        }
        return;
    }
    static const bool Motion=FParse::Param(FCommandLine::Get(),TEXT("RRMotionPreview"));
    if (Motion && PC->GetNetMode()==NM_Standalone && P) { MotionPreview(PC,S,P); return; }
    // Aim at the same lineup before shooting, then compare the four rules from one camera.
    static const bool TeamsPreview=FParse::Param(FCommandLine::Get(),TEXT("RRTeamPreview"));
    if (TeamsPreview && PC->GetNetMode()==NM_Client && P && Teams(S->Rule) && S->Phase==Live)
    {
        static bool Captured=false;
        FVector End;
        if (!Captured && P->Foe(P->AimTarget(End)))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("TeamClient.png"),true,false);
            Captured=true;
        }
    }
    if (TeamsPreview && PC->GetNetMode()==NM_Standalone && P)
    {
        static int Frame=0;
        static double Capture=3;
        const double Now=GetWorld()->GetTimeSeconds();
        if (Now<Capture || FScreenshotRequest::IsScreenshotRequested()) return;
        Capture=Now+.5;
        if (Frame==0)
        {
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,3,50,5,0,0);
            S->SetPhase(Live,300);
            P->SetActorLocation({-2450,0,94});
            PC->SetControlRotation(FRotator(-6,0,0));
            for (auto* Bot : S->Roster())
            {
                if (Bot==P) continue;
                Bot->SetActorLocation({-1900.,Bot->ID==1 ? 0. : Bot->ID==2 ? -185. : 210.,94});
                Bot->GetController()->SetControlRotation(FRotator(0,180,0));
                Bot->Hero=Bot->ID;
                Bot->ThinkAt=Bot->MoveAt=1.e6f;
                Bot->Goal=Bot->GetActorLocation();
            }
            Capture=Now+1.6;
        }
        else if (Frame==2)
        {
            S->Rule=LTS;
            PC->SetControlRotation(FRotator(-6,-18.6,0));
        }
        else if (Frame==4) S->Rule=DM;
        else if (Frame==6) S->Rule=LMS;
        else if (Frame==8) PC->SetControlRotation(FRotator(20,0,0));
        else if (Frame==10)
        {
            S->Rule=TDM;
            PC->SetControlRotation(FRotator(-6,0,0));
            auto* Cover=Shape(S,nullptr,0,{-2060,0,105},{40,130,210},Deep);
            Cover->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Cover->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        }
        else if (Frame<12)
        {
            const TCHAR* Names[]={TEXT("TeamEnemy"),TEXT("TeamAlly"),TEXT("SoloDM"),TEXT("SoloLMS"),
                TEXT("AimClear"),TEXT("TeamCover")};
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString(Names[Frame/2])+TEXT(".png"),true,false);
        }
        else FPlatformMisc::RequestExit(false);
        ++Frame;
        return;
    }
    // Exercise local selection and all five network appearances in a single run.
    static const bool HeroPreview=FParse::Param(FCommandLine::Get(),TEXT("RRHeroPreview"));
    if (HeroPreview && PC->GetNetMode()==NM_Standalone && P)
    {
        static int Frame=0;
        static double Capture=2.5;
        // First-person arms are created lazily on the first live tick after BeginMatch.
        if (Frame==HeroCount*2+4 && P->Gloves)
        {
            P->Hand->SetHiddenInGame(true,true);
            P->Gloves->SetHiddenInGame(true);
        }
        const double Now=GetWorld()->GetTimeSeconds();
        if (Now<Capture || FScreenshotRequest::IsScreenshotRequested()) return;
        Capture=Now+.28;
        if (Frame==0)
        {
            PC->Row=2;
            PC->Hero=0;
        }
        else if (Frame<=HeroCount*2)
        {
            if (Frame%2)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Hero%d.png"),PC->Hero),true,false);
            else PC->Change(1);
        }
        else if (Frame==HeroCount*2+1)
        {
            const auto Area=HeroFrame(WUI,HUI,false);
            const auto Mid=Area.GetCenter();
            PC->DragHero(Mid.X,Mid.Y,WUI,HUI,true,true);
            PC->DragHero(Mid.X+Area.GetSize().X*.72,Mid.Y,WUI,HUI,false,false);
        }
        else if (Frame==HeroCount*2+2)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Rotated.png"),true,false);
        else if (Frame==HeroCount*2+3)
        {
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,HeroCount,50,5,0,0);
            S->SetPhase(Live,300);
            PC->SetControlRotation(FRotator(-10,0,0));
            P->SetActorLocation({-2450,0,94});
            int Id=0;
            for (auto* Bot : S->Roster())
            {
                if (Bot==P) continue;
                Bot->SetActorLocation({-2120.,(Id-2)*130.,94});
                Bot->SetActorRotation(FRotator(0,180,0));
                if (auto* Controller=Bot->GetController()) Controller->SetControlRotation(FRotator(0,180,0));
                const int Tools[]={Pulse,Blade,Eagle,Fan,Orb};
                static_assert(UE_ARRAY_COUNT(Tools)==HeroCount);
                const auto Tool=Tools[Id%HeroCount];
                Bot->Rounds[Tool]=Magazine[Tool].Size;
                Bot->Equip(Tool);
                Bot->Hero=Id++;
                Bot->ThinkAt=Bot->MoveAt=1.e6f;
                Bot->Goal=Bot->GetActorLocation();
            }
            Capture=Now+.8;
        }
        else if (Frame==HeroCount*2+4)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Lineup.png"),true,false);
        else if (Frame<=HeroCount*4+4)
        {
            const int Index=(Frame-HeroCount*2-5)/2;
            if (Frame%2)
            {
                P->Hand->SetHiddenInGame(false,true);
                if (P->Gloves) P->Gloves->SetHiddenInGame(false);
                PC->SetControlRotation(FRotator(0,0,0));
                P->Hero=Index;
                const int Tools[]={Eagle,Blade,Pulse,Fan,Orb};
                P->Rounds[Tools[Index]]=Magazine[Tools[Index]].Size;
                P->Equip(Tools[Index]);
                Capture=Now+.5;
            }
            else FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Hands%d.png"),Index),true,false);
        }
        else if (Frame==HeroCount*4+5)
        {
            GetWorld()->GetAuthGameMode<ARelayMode>()->BeginMatch(TDM,1,50,5,2,0);
            S->SetPhase(Live,300);
            S->BackAt.Init(S->Now()+60,Items(0).Num());
            auto* Bot=S->Roster().Last();
            Bot->Hero=Asher;
            Bot->ThinkAt=Bot->MoveAt=1.e6f;
            Bot->SetActorLocation({4657,0,94});
            Bot->Goal=Bot->GetActorLocation();
            Bot->GetController()->SetControlRotation(FRotator(0,180,0));
            P->SetActorLocation({3960,0,94});
            PC->SetControlRotation(FRotator(-5,0,0));
            P->Charge=100;
        }
        else if (Frame==HeroCount*4+6)
        {
            P->Alternative();
            S->Roster().Last()->Jump();
            Capture=Now+.40;
        }
        else if (Frame==HeroCount*4+7)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Borrow.png"),true,false);
        else FPlatformMisc::RequestExit(false);
        ++Frame;
        return;
    }
    // A repeatable first-person cycle using normal equip, fire and reload paths.
    static const bool Armory=FParse::Param(FCommandLine::Get(),TEXT("RRArmoryPreview"));
    if (Armory && S->bAuto && PC->GetNetMode()==NM_Standalone && P && S->Phase==Live)
    {
        static int Slot=0, Step=0;
        static double At=0;
        const double Now=GetWorld()->GetTimeSeconds();
        if (Now<At || FScreenshotRequest::IsScreenshotRequested()) return;
        if (Slot>=SlotCount) { FPlatformMisc::RequestExit(false); return; }
        const int Tool=Slots[Slot];
        auto Snap=[&](const TCHAR* Label)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/
                FString::Printf(TEXT("Kit%d%s.png"),Slot+1,Label),true,false);
        };
        switch (Step++)
        {
            case 0:
                P->SetActorLocation({-2520,240,94});
                PC->SetControlRotation(FRotator(0,0,0));
                P->Rounds[Tool]=Magazine[Tool].Size;
                P->Equip(Tool);
                P->FireAt=0;
                At=Now+.35;
                break;
            case 1: Snap(TEXT("Idle")); break;
            case 2: P->Shoot(); At=Now+(Tool==Blade?.14:.015); break;
            case 3: Snap(TEXT("Fire")); At=Now+.22; break;
            case 4:
                Snap(TEXT("Return"));
                if (Tool==Blade) Step=9;
                At=Now+.58;
                break;
            case 5:
                P->StartReload();
                At=Now+Magazine[Tool].Seconds*.27;
                break;
            case 6: Snap(TEXT("Open")); At=Now+Magazine[Tool].Seconds*.22; break;
            case 7: Snap(TEXT("Insert")); At=Now+Magazine[Tool].Seconds*.24; break;
            case 8: Snap(TEXT("Close")); At=Now+.65; break;
            case 9:
                P->SetActorLocation({4657,0,94});
                At=Now+.22;
                break;
            default:
                Snap(TEXT("Wall"));
                ++Slot;
                Step=0;
                break;
        }
        return;
    }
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
            {Core,{-285,0,0},TEXT("Core")}, {Pad,{-343,0,0},TEXT("Pad")},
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
            PC->Arena=FMath::Clamp(PC->Arena,0,ArenaCount-1);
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
                if (Frame==19) { Bot->HP=200; Bot->Side=P->Side; }
                if (Frame==21) { Bot->HP=58; Bot->Armor=0; Bot->Side=1-P->Side; }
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
                Pilots[1]->Hit(200,P,false,DamageKind::Shot,{Orb,false});
                Pilots[2]->Hit(200,Pilots[3],false,DamageKind::Shot,{Pulse,true});
                Pilots[5]->Hit(200,P,true,DamageKind::Shot,{Eagle,true});
                P->Rounds[Eagle]=2;
                P->Reload();
                NextShot=Time+.588;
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
