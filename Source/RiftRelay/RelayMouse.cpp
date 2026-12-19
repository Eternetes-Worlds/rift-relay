#include "Relay.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "UnrealClient.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsApplication.h"
#include "Windows/WindowsHWrapper.h"

// UE already requests raw mouse input for mouselook. Keep the primary button edge
// from that same packet if the viewport doesn't get the corresponding Slate click.
// Never register a device or consume messages. Only the focused game window counts.
class FRelayMouse final : public IWindowsMessageHandler
{
    TWeakPtr<FWindowsApplication> App;
    TWeakObjectPtr<ARelayPC> Owner;
public:
    FRelayMouse(const TSharedPtr<FWindowsApplication>& Application, ARelayPC* PC) : App(Application), Owner(PC)
    {
        Application->AddMessageHandler(*this);
    }

    ~FRelayMouse()
    {
        if (auto Application=App.Pin()) Application->RemoveMessageHandler(*this);
    }

    virtual bool ProcessMessage(HWND Window, uint32 Message, WPARAM W, LPARAM L, int32&) override
    {
        bool Down=Message==WM_LBUTTONDOWN || Message==WM_LBUTTONDBLCLK;
        bool Up=Message==WM_LBUTTONUP;
        if (Message==WM_INPUT && GET_RAWINPUT_CODE_WPARAM(W)==RIM_INPUT)
        {
            RAWINPUT Input{};
            UINT Size=sizeof(Input);
            if (::GetRawInputData(reinterpret_cast<HRAWINPUT>(L),RID_INPUT,&Input,&Size,sizeof(RAWINPUTHEADER))==UINT(-1) ||
                Input.header.dwType!=RIM_TYPEMOUSE) return false;
            const auto Flags=Input.data.mouse.usButtonFlags;
            Down=(Flags & RI_MOUSE_LEFT_BUTTON_DOWN)!=0;
            Up=(Flags & RI_MOUSE_LEFT_BUTTON_UP)!=0;
        }
        if ((!Down && !Up) || !IsInGameThread() || Window!=::GetForegroundWindow()) return false;
        auto* PC=Owner.Get();
        if (!PC || PC->bShowMouseCursor || !PC->GetWorld() || PC->Menu()) return false;
        auto* Client=PC->GetWorld()->GetGameViewport();
        if (!Client || !Client->Viewport || !Client->Viewport->HasFocus() || !Client->Viewport->HasMouseCapture() ||
            Client->IgnoreInput() || (Client->ViewportConsole && Client->ViewportConsole->ConsoleActive())) return false;
        const auto GameWindow=Client->GetWindow();
        const auto Native=GameWindow ? GameWindow->GetNativeWindow() : nullptr;
        if (Native && Native->GetOSWindowHandle()==Window)
        {
            PC->NativePressed|=Down;
            // A press after a release in this frame starts a new hold.
            PC->NativeReleased=Up;
        }
        return false;
    }
};
#endif

void ARelayPC::AttachMouse()
{
#if PLATFORM_WINDOWS
    if (!FSlateApplication::IsInitialized() || !FApp::CanEverRender() || !FApp::IsGame() ||
        !GetWorld()->GetGameViewport() || FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))) return;
    auto App=StaticCastSharedPtr<FWindowsApplication>(FSlateApplication::Get().GetPlatformApplication());
    if (App) Mouse=MakeShared<FRelayMouse>(App,this);
#endif
}

void ARelayPC::EndPlay(const EEndPlayReason::Type Reason)
{
    Mouse.Reset();
    Super::EndPlay(Reason);
}
