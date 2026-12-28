// Included only in the temporary editor test project by moving_transitions.py.
    // Isolated moving-camera fixture. Runs in the editor's game renderer.
    // A single clump stays still. Vary either camera distance or lens.
    void Travel()
    {
        constexpr int LastStep=170;
        const bool Fast=FParse::Param(FCommandLine::Get(),TEXT("GrassTravelStop"));
        const bool Zoom=FParse::Param(FCommandLine::Get(),TEXT("GrassTravelZoom"));
        // Zoom crosses the three projected thresholds. The cull is in metres.
        const int Legs=Zoom ? 12 : (Fast ? 4 : 16);
        constexpr float Fov=65.f, Scale=.64f;
        if(Stage==Legs){ Done(); return; }
        const bool Returning=bool(Stage&1),Flower=bool(Stage&2);
        const int Level=Stage/4;
        auto* Group=Flower?Field->SeedHeads.Get():Field->Grass.Get();
        // Let both of UE’s half-second LOD history samples settle after a cut.
        const int Warm=120;
        const int Step=Frame-Warm;
        const float Screen=GrassModel::Levels[FMath::Min(Level+1,3)].screen;
        const float Projection=(16.f/9)/FMath::Tan(FMath::DegreesToRadians(.5f*Fov));
        // These are fixed reference distances in cm, independent of the
        // assets being tested. Both runs take exactly the same path.
        const float Distance=Level==3?7150.f:Projection*(Flower?69.174f:59.988f)*Scale/Screen;
        if(Frame==0)
        {
            Camera->GetCameraComponent()->SetFieldOfView(Fov);
            Field->SetWind(FVector2D(1,0),0,0);
            for (auto* Batch:{Field->Grass.Get(),Field->SeedHeads.Get()})
            {
                Batch->bAutoRebuildTreeOnInstanceChanges=false;
                Batch->SetCastShadow(false);
                Batch->ClearInstances();
                if(Batch==Group)
                {
                    const FTransform T(FRotator(0,Flower?23:0,0),FVector(0,0,212));
                    const int Index=Batch->AddInstance(T);
                    Batch->SetCustomDataValue(Index,0,.4f,false);
                    Batch->SetCustomDataValue(Index,1,45.f,false);
                }
                Batch->bAutoRebuildTreeOnInstanceChanges=true;
                Batch->BuildTreeIfOutdated(false,true);
            }
            Group->SetLODDistanceScale(Scale);
            Group->SetCustomPrimitiveDataFloat(0,GrassBlend::ProjectionRadius(*Group,Group->GetAverageScale(),Scale));
            GrassBlend::Range(*Group,7150.f);
            UE_LOG(LogTemp, Display, TEXT("Grass travel leg %d cm %.4f clumps %d"),
                   Stage,Distance,Group->GetInstanceCount());
        }
        // The faster run stops on frame 90. Keep recording 80 more frames
        // to catch a late change after the player has stopped moving.
        const int LastMove=Fast ? 90 : LastStep;
        const int Sample=FMath::Clamp(Step,0,LastMove);
        const int Along=Returning ? LastMove-Sample : Sample;
        const FRotator View(-24,90,0);
        const float Arm=Zoom ? Distance : Distance*(.5f+(Fast?.015f:.005f)*Along);
        if(Zoom) Camera->GetCameraComponent()->SetFieldOfView(48.f+.20f*Along);
        Camera->SetActorLocationAndRotation(FVector(0,0,245)-Arm*View.Vector(),View);
        ++Frame;
        if(Step<0)return;
        static uint64 LastCapture=0;
        if(Step && GFrameCounter!=LastCapture+1)
            UE_LOG(LogTemp,Error,TEXT("Missing travel frame at step %d"),Step);
        LastCapture=GFrameCounter;
        Snapshot(FString::Printf(TEXT("travel-%02d-%03d"),Stage,Step));
        if(Step==LastStep){ Frame=0; ++Stage; }
    }
