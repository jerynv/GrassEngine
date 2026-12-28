#include "ValleyWalk.h"
#include "RiverValley.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"

void AValleyHUD::DrawHUD()
{
    Super::DrawHUD();
    const APlayerController* PC=GetOwningPlayerController();
    const auto* P=PC?Cast<AValleyWalker>(PC->GetViewTarget()):nullptr;
    if(!P || !P->Field.IsValid() || !P->Field->GetBasin() || !Canvas) return;
    if(!P->bControls && !P->bGuide && !P->bTyping && P->Timer<=0) return;
    UFont* Font=UEngine::GetMediumFont();
    if(!Font) return;
    const float Width=Canvas->ClipX,Height=Canvas->ClipY;
    const float S=FMath::Min3(FMath::Clamp(Height/900.f,.89f,2.3f),Width/640.f,Height/768.f);
    if(S<=0) return;
    const float Alpha=P->bControls || P->bTyping || P->bGuide?1.f:FMath::Min(P->Timer*2.3f,1.f);
    const FLinearColor Back(.007f,.017f,.015f,.87f*Alpha);
    const FLinearColor Paper(.95f,.96f,.88f,Alpha);
    const FLinearColor Key(.65f,.84f,.42f,Alpha);
    const FLinearColor Dim(.62f,.69f,.64f,Alpha);
    const FLinearColor Line(.24f,.34f,.26f,.37f*Alpha);
    const TCHAR* Seasons[]={TEXT("Spring"),TEXT("Summer"),TEXT("Autumn"),TEXT("Winter")};
    const auto& F=*P->Field.Get();
    const FString Title=FString::Printf(TEXT("%s    /    %s    /    %d"),*F.RegionName(),Seasons[int(F.Season)],F.Seed);
    float TW,TH;
    GetTextSize(TEXT("Mg"),TW,TH,Font,1);
    const float Base=17.f*S/FMath::Max(1.f,TH);
    const bool Reading=P->bGuide && !P->bControls && !P->bTyping;
    const float H=P->bControls?732.f:Reading?117.f:83.f;
    const float Left=28*S,Top=Height-(H+28)*S;
    auto Text=[&](const FString& Value,float X,float Y,FLinearColor Color,float Scale=1.f)
    {
        DrawText(Value,Color,Left+X*S,Top+Y*S,Font,Base*Scale);
    };
    if(P->bTyping || !P->bControls)
    {
        const FString Lines=P->bTyping?TEXT("Enter   Generate       G   Cancel       Signed 32-bit number"):
                            P->bGuide?P->SpecimenInfo():P->Toast;
        const FString Label=P->bTyping ? FString(TEXT("Seed     "))+P->Typed+TEXT("_") :
                            Reading ? P->GuideLabel():Title;
        float W,Ht;
        GetTextSize(Lines,W,Ht,Font,Base);
        float LabelW,LabelH;
        GetTextSize(Label,LabelW,LabelH,Font,Base*1.1f);
        W=FMath::Max(W,LabelW);
        if(Reading) W=FMath::Max(W,454*S);
        const float K=FMath::Min(1.f,(Width-2*Left-40*S)/FMath::Max(1.f,W));
        DrawRect(Back,Left,Top,FMath::Max(308*S,40*S+W*K),H*S);
        Text(Label,20,14,Key,1.1f*K);
        Text(Lines,20,47,Paper,K);
        if(Reading) Text(TEXT("[  ]    Change plant       J    Tree state       F    Close"),20,81,Dim,K);
        return;
    }
    DrawRect(Back,Left,Top,423*S,H*S);
    Text(TEXT("River Valley"),20,16,Paper,1.31f);
    Text(TEXT("C    Close"),330,21,Dim,.92f);
    GetTextSize(Title,TW,TH,Font,Base);
    Text(Title,20,51,Key,FMath::Min(1.f,376*S/FMath::Max(TW,1.f)));
    DrawRect(Line,Left+20*S,Top+83*S,383*S,S);
    auto Row=[&](int I,const TCHAR* Button,const TCHAR* Action,int State=-1)
    {
        const float Y=95+I*25;
        Text(Button,20,Y,Key);
        Text(Action,135,Y,Paper);
        if(State>=0) Text(State?TEXT("On"):TEXT("Off"),368,Y,State?Key:Dim);
    };
    Row(0,TEXT("WASD"),TEXT("Walk      /      Shift to run"));
    Row(1,TEXT("Mouse"),TEXT("Look around"));
    Row(2,TEXT("E / Q"),TEXT("Raise or lower view"));
    if(F.bHighlands) Row(3,TEXT("1 – 4 / 5"),TEXT("Viewpoints / Follow trail"));
    else Row(3,TEXT("1 – 9 / 0"),TEXT("Viewpoints / Lower river"));
    Row(4,TEXT("H / O"),F.bHighlands?TEXT("Map / Next stop"):TEXT("Map / Mountain views"));
    Row(5,TEXT("T"),TEXT("Cycle seasons"));
    Row(6,TEXT("N / P"),TEXT("Next or previous seed"));
    Row(7,TEXT("G"),TEXT("Enter a seed"));
    Row(8,TEXT("F / [ ]"),TEXT("Field guide / Browse"),P->bGuide);
    Row(9,TEXT("X"),TEXT("Footsteps"),P->bFoot);
    Row(10,TEXT("B"),TEXT("Wind"),P->bWind);
    Row(11,TEXT("V"),TEXT("Grass shadows"),P->bShadow);
    Row(12,TEXT("R / M"),TEXT("Reset view / Open meadow"));
    Row(13,TEXT("J"),TEXT("Visit another growth state"));
    Row(14,TEXT("L / U"),TEXT("River tour / All habitats"),P->TourTime>=0);
    Row(15,TEXT("K"),*P->LightName());
    Row(16,TEXT("Y / I"),F.bHighlands?TEXT("Habitat / Highland tour"):TEXT("Habitat / Mountain tour"));
    Row(17,TEXT("- / ="),TEXT("Lower / Raise mountains"));
    Row(18,TEXT("Space / Z"),TEXT("Sky view / Change clouds"));
    Row(19,TEXT("Comma / Dot"),*FString::Printf(TEXT("Cloud seed    %d"),P->CloudSeed()));
    Row(20,TEXT("Shift Z"),TEXT("Follow seasonal weather"));
    Row(21,TEXT("Enter"),TEXT("Start or stop the sky tour"));
    Row(22,TEXT("Hold  \\"),TEXT("Compare with original sky"));
    Row(23,TEXT("Tab / End"),F.bHighlands?TEXT("River / Climb to summit"):TEXT("Highlands / Climb to summit"));
    DrawRect(Line,Left+20*S,Top+683*S,383*S,S);
    Text(FString::Printf(TEXT("%d trees     %d shrubs     %d herbs"),F.Trees,F.Shrubs,F.Herbs),20,695,Dim,.89f);
}
