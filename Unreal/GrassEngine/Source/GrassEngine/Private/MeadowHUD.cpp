#include "MeadowWalk.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"

void AGrassMeadowHUD::DrawHUD()
{
    Super::DrawHUD();
    const APlayerController* Controller=GetOwningPlayerController();
    const auto* P=Controller?Cast<AGrassMeadowPawn>(Controller->GetViewTarget()):nullptr;
    // The capture camera and editor previews never draw the walking controls.
    if (!P || !Canvas || !P->IsActorTickEnabled() || (!P->bControls && P->HintTime<=0)) return;

    UFont* Font=UEngine::GetMediumFont();
    if (!Font) return;
    const float Width=Canvas->ClipX, Height=Canvas->ClipY;
    const float S=FMath::Min3(FMath::Clamp(Height/900.f,.85f,2.f),Width/420.f,Height/440.f);
    if (S<=0) return;
    const float Edge=24*S;
    const float Alpha=P->bControls?1.f:FMath::Min(P->HintTime*2.5f,1.f);
    const FLinearColor Ink(.012f,.021f,.018f,.86f*Alpha);
    const FLinearColor Paper(.93f,.96f,.92f,Alpha);
    const FLinearColor Soft(.60f,.68f,.62f,Alpha);
    const FLinearColor Green(.64f,.93f,.39f,Alpha);
    float W,H;
    GetTextSize(TEXT("Mg"),W,H,Font,1);
    const float Base=17.f*S/FMath::Max(H,1.f);

    if (!P->bControls)
    {
        GetTextSize(P->Hint,W,H,Font,Base);
        const float K=FMath::Min(1.f,(Width-2*Edge-36*S)/FMath::Max(1.f,W));
        const float Top=Height-Edge-46*S;
        DrawRect(Ink,Edge,Top,W*K+36*S,46*S);
        DrawText(P->Hint,Paper,Edge+18*S,Top+(46*S-K*H)*.5f,Font,Base*K);
        return;
    }

    const float Top=Height-Edge-422*S;
    DrawRect(Ink,Edge,Top,330*S,422*S);
    const auto Text=[&](const TCHAR* Value,float X,float Y,FLinearColor Color,float Scale=1.f)
    {
        DrawText(Value,Color,Edge+X*S,Top+Y*S,Font,Base*Scale);
    };
    Text(TEXT("Meadow"),18,15,Paper,1.28f);
    Text(TEXT("C    Close"),246,18,Soft,.94f);
    DrawRect(FLinearColor(.20f,.27f,.19f,.6f),Edge+18*S,Top+51*S,294*S,1*S);

    const auto Row=[&](int Index,const TCHAR* Key,const TCHAR* Action,int State=-1)
    {
        const float Y=66+34*Index;
        Text(Key,18,Y,Green);
        Text(Action,115,Y,Paper);
        if (State>=0)
            Text(State?TEXT("On"):TEXT("Off"),280,Y,State?Green:Soft);
    };
    Row(0,TEXT("WASD"),TEXT("Walk"));
    Row(1,TEXT("Shift"),TEXT("Run"));
    Row(2,TEXT("Mouse"),TEXT("Look around"));
    Row(3,TEXT("E / Q"),TEXT("Raise / lower view"));
    Row(4,TEXT("H"),TEXT("Overhead view"),P->bOverhead);
    Row(5,TEXT("B"),TEXT("Breeze"),P->bBreeze);
    Row(6,TEXT("X"),TEXT("Footsteps"),P->bContact);
    Row(7,TEXT("V"),TEXT("Grass shadows"),!P->bLean);
    Row(8,TEXT("R"),TEXT("Return to start"));
    Row(9,TEXT("M"),TEXT("River valley"));
}
