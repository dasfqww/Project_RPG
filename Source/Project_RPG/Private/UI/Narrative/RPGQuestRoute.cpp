#include "UI/Narrative/RPGQuestRoute.h"
#include "Actor/Narrative/RPGNarrativeNPC.h"
#include "Actor/Narrative/RPGNarrativeInvestigation.h"
#include "Progression/RPGIntroOpportunity.h"
#include "Progression/RPGIntroRescue.h"
#include "Controller/RPGPlayerController.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "Component/Progression/RPGIntroApproachObjectiveComponent.h"
#include "Engine/TriggerBox.h"
#include "Engine/TextRenderActor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Narrative/RPGDialogueManager.h"
#include "Narrative/RPGQuestGuide.h"
#include "RPGInputTags.h"
#include "UI/HUD/RPGHUDLayout.h"
#include "UI/Minimap/RPGPlayerMinimap.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Components/SphereComponent.h"

namespace
{
    FString Range(double Distance)
    {
        return FString::Printf(TEXT("%d m"), FMath::CeilToInt32(Distance / 100.));
    }

    FString RouteTo(const RPGQuestGuide::FGuide* Guide, const RPGQuestGuide::FStep* Step, bool bReport)
    {
        if (Step && !Step->Entry.IsEmpty()) return Step->Entry;
        if (bReport)
            return TEXT("로비  >  인물과 이야기");
        if (!Guide) return TEXT("의뢰 목록에서 위치 확인");
        FString Area, Detail;
        if (!Guide->Region.Split(TEXT("  /  "), &Area, &Detail)) return Guide->Region;
        if (Area == TEXT("로비")) return Guide->Region;
        return TEXT("로비  >  던전 · 파티  >  ") + Area;
    }

    bool Obstructed(const APawn& Pawn, const AActor* Actor, FVector Start, FVector End)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(QuestVisibility), false, &Pawn);
        if (Actor) Params.AddIgnoredActor(Actor);
        return Pawn.GetWorld()->LineTraceTestByChannel(Start, End, ECC_Visibility, Params);
    }
}

void FRPGQuestRoute::CollectPracticeProps(UWorld& InWorld, TArray<TWeakObjectPtr<UPrimitiveComponent>>& Out)
{
    Out.Reset();
    if (!InWorld.GetMapName().EndsWith(TEXT("L_ProgressionIntro1"))) return;
    const FName Arena(TEXT("FirstSlice.Intro1Arena.v1"));
    TArray<FVector> Signs;
    for (TActorIterator<ATextRenderActor> It(&InWorld); It; ++It)
    {
        if (!It->ActorHasTag(Arena)) continue;
        auto* Sign = It->GetTextRender();
        if (!Sign) continue;
        // Some authored signs use 180 degrees of pitch instead of yaw.
        if (It->GetActorUpVector().Z < -.99)
        {
            Sign->SetMobility(EComponentMobility::Movable);
            Sign->SetWorldRotation(FRotator(0.,180.,0.));
            Sign->SetWorldSize(38.f);
        }
        Signs.Add(Sign->GetComponentLocation());
        Out.Add(Sign);
    }
    for (TActorIterator<AStaticMeshActor> It(&InWorld); It; ++It)
    {
        auto* Mesh = It->GetStaticMeshComponent();
        if (!Mesh || !Mesh->GetStaticMesh()) continue;
        if (It->ActorHasTag(Arena))
        {
            // Only free-standing cover. Never hide the perimeter, floor or practice pads.
            const FVector Extent = Mesh->Bounds.BoxExtent;
            if (Extent.Z > 60. && FMath::Max(Extent.X, Extent.Y) < 1000.) Out.Add(Mesh);
            continue;
        }
        // The mine dressing adds an untagged board and two suspension rods to each sign.
        const FName Name = Mesh->GetStaticMesh()->GetFName();
        if (Name != TEXT("SM_WoodPlank02") && Name != TEXT("Cylinder")) continue;
        if (Signs.ContainsByPredicate([Mesh](const FVector& Sign)
        {
            const FVector Offset = (Mesh->GetComponentLocation() - Sign).GetAbs();
            return Offset.X < 20. && Offset.Y < 240. && Offset.Z < 360.;
        })) Out.Add(Mesh);
    }
}

void FRPGQuestRoute::ProtectPracticeView(const TArray<TWeakObjectPtr<UPrimitiveComponent>>& Props,
    const FVector& Eye, const APawn& Pawn, TSet<FPrimitiveComponentId>& Hidden)
{
    const FVector Chest = (Pawn.GetActorLocation() + Pawn.GetPawnViewLocation()) * .5;
    const FVector Ray = Chest - Eye;
    if (Ray.IsNearlyZero()) return;
    for (const auto& Weak : Props)
    {
        const auto* Prop = Weak.Get();
        if (!Prop || !Prop->IsRegistered()) continue;
        if (const auto* Sign = Cast<UTextRenderComponent>(Prop))
        {
            const FVector Center = Sign->GetComponentLocation();
            // Do not show mirrored lettering from the reverse side.
            if (FVector::DotProduct(Eye - Center, Sign->GetForwardVector()) < 0.)
                Hidden.Add(Sign->GetPrimitiveSceneId());
            FBox Bounds = Sign->Bounds.GetBox();
            TArray<const UPrimitiveComponent*, TInlineAllocator<3>> Parts;
            for (const auto& Other : Props)
            {
                const auto* Part = Other.Get();
                if (!Part || !Part->IsRegistered() || Part->GetOwner()->ActorHasTag(TEXT("FirstSlice.Intro1Arena.v1"))) continue;
                if (FMath::Abs(Part->GetComponentLocation().X - Center.X) >= 20.) continue;
                Parts.Add(Part);
                Bounds += Part->Bounds.GetBox();
            }
            // Include the width of the shoulders when the camera skims an edge.
            Bounds = Bounds.ExpandBy(36.);
            if (Bounds.IsInside(Eye) || FMath::LineBoxIntersection(Bounds, Eye, Chest, Ray))
            {
                Hidden.Add(Sign->GetPrimitiveSceneId());
                for (const auto* Part : Parts) Hidden.Add(Part->GetPrimitiveSceneId());
            }
        }
        else if (Prop->GetOwner()->ActorHasTag(TEXT("FirstSlice.Intro1Arena.v1")))
        {
            const FBox Bounds = Prop->Bounds.GetBox().ExpandBy(12.);
            if (Bounds.IsInside(Eye) || FMath::LineBoxIntersection(Bounds, Eye, Chest, Ray))
                Hidden.Add(Prop->GetPrimitiveSceneId());
        }
    }
}

void FRPGQuestRoute::Update(APlayerController& PC, const FRPGQuestProgress* Quest,
    const FRPGNarrativeTrackingContext& View, bool bOffer, const FString& PreviewOffer)
{
    using namespace RPGQuestGuide;
    PrimaryActor.Reset(); Pins.Reset(); Direction.Reset(); Prompt.Reset(); Offer.Reset(); bOccluded = false;
    auto* Local = PC.GetLocalPlayer();
    auto* Flow = Local ? Local->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
    if (!Flow || !View.bReadable || !Flow->HasCurrentSnapshot() || View.Character != Flow->GetSelectedCharacterId()) return;
    const auto Nodes = Flow->GetDialogueManager()->GetAvailableDialogues();
    const auto* Goal = Quest ? Next(*Quest) : nullptr;
    const auto* StepData = Goal ? Step(*Quest, Goal->Id) : nullptr;
    const bool bReport = Quest && Quest->Status == ERPGQuestStatus::ReadyToReport;
    if (Quest) Direction = RouteTo(Find(Quest->QuestId), StepData, bReport);
    const FRPGDialogueNode* Suggested = nullptr;
    if (!Quest && bOffer)
    {
        for (const auto& Node : Nodes)
            if (Node.QuestAction == ERPGNarrativeQuestAction::Accept && Find(Node.QuestId)
                && (PreviewOffer.IsEmpty() || PreviewOffer == Node.QuestId)
                && (!Suggested || Node.QuestId < Suggested->QuestId)) Suggested = &Node;
        if (Suggested)
        {
            Offer = Find(Suggested->QuestId)->Name;
            Direction = TEXT("로비  >  인물과 이야기  ·  ") + Suggested->Speaker.ToString();
        }
    }
    const APawn* Pawn = PC.GetPawn();
    if (!Pawn) return;
    const double Now = FPlatformTime::Seconds();
    if (World != PC.GetWorld() || Now >= ScanAt)
    {
        World = PC.GetWorld(); ScanAt = Now + 2.;
        Actors.Reset();
        for (TActorIterator<ATriggerBox> It(World.Get()); It; ++It)
            if (It->ActorHasTag(TEXT("Progression.Intro1.Zone.Start")) || It->ActorHasTag(TEXT("Progression.Intro1.Zone.Attack")))
                Actors.Add(*It);
        for (TActorIterator<ARPGIntroOpportunityTarget> It(World.Get()); It; ++It) Actors.Add(*It);
        for (TActorIterator<ARPGIntroRescuePawn> It(World.Get()); It; ++It) Actors.Add(*It);
        for (TActorIterator<ARPGNarrativeNPC> It(World.Get()); It; ++It) Actors.Add(*It);
        for (TActorIterator<ARPGNarrativeInvestigation> It(World.Get()); It; ++It) Actors.Add(*It);
    }
    auto* Controller = Cast<ARPGPlayerController>(&PC);
    const auto* Focus = Controller ? Controller->FindNearbyInteraction() : nullptr;
    const FVector Origin = Pawn->GetActorLocation();
    AActor* Destination = nullptr;
    double Nearest = TNumericLimits<double>::Max();
    int32 Selected = INDEX_NONE;
    for (const auto& Ref : Actors)
    {
        auto* Actor = Ref.Get();
        if (!Actor || Actor->IsActorBeingDestroyed() || !Actor->GetActorEnableCollision()) continue;
        auto* Person = Cast<ARPGNarrativeNPC>(Actor);
        auto* Item = Cast<ARPGNarrativeInvestigation>(Actor);
        const auto* Interaction = Cast<IInteractionInterface>(Actor);
        if (!Interaction || (Item && !Item->GetRootComponent()->IsCollisionEnabled())) continue;
        const double Distance = FVector::Dist(Origin, Actor->GetActorLocation());
        FString Name = Interaction->InteractableData.Name.ToString();
        FString Icon, Hint;
        bool bTarget = false;
        if (Person)
        {
            int32 Best = 0;
            for (const auto& Node : Nodes)
            {
                if (Node.QuestAction == ERPGNarrativeQuestAction::None || !Person->HasEntry(Node.Id)) continue;
                const bool bSelected = (Quest && Quest->QuestId == Node.QuestId) || &Node == Suggested;
                const bool bTurnIn = Node.QuestAction == ERPGNarrativeQuestAction::Report;
                const bool bAccept = Node.QuestAction == ERPGNarrativeQuestAction::Accept;
                const int32 Priority = (bSelected ? 4 : 0) + (bTurnIn ? 3 : bAccept ? 2 : 1);
                if (Priority <= Best) continue;
                Best = Priority;
                Icon = bTurnIn ? TEXT("?") : bAccept ? TEXT("!") : TEXT(">");
                const auto* Info = Find(Node.QuestId);
                Hint = Info ? Kind(Info->Category) + TEXT(" ") : FString();
                Hint += bTurnIn ? TEXT("보고 가능") : bAccept ? TEXT("수락 가능") : TEXT("진행 중");
                bTarget = bSelected && (bTurnIn || bAccept || (StepData && StepData->Target == Node.Id));
                const FString Contact = Interaction->InteractableData.Name.ToString();
                Name = (Contact.Contains(Node.Speaker.ToString()) ? Contact : Node.Speaker.ToString()) + TEXT("  ·  ") + Hint;
            }
            if (StepData && StepData->bSearch && Person->HasEntry(StepData->Target))
            {
                bTarget = true; Icon = TEXT(">"); Name = StepData->Label;
            }
        }
        else if (Item)
        {
            bTarget = StepData && !StepData->Target.IsEmpty() && StepData->Target == Item->GetTargetId();
            if (bTarget) { Icon = TEXT(">"); Name = StepData->Label; }
            if (Actor == Focus)
            {
                Hint = TEXT("관련 의뢰를 먼저 수락하세요");
                for (const auto& Row : View.Quests)
                    for (const auto& Objective : Row.Objectives)
                        if (const auto* Data = Step(Row, Objective.Id); Data && Data->Target == Item->GetTargetId())
                        {
                            Name = Interaction->InteractableData.Name.ToString();
                            if (Name.IsEmpty() || Name == TEXT("조사 대상")) Name = Data->Label;
                            Hint = Objective.bCompleted ? TEXT("조사 완료") :
                                Locked(Row, Objective) ? TEXT("먼저  ·  ") + Summary(Row) : FString();
                        }
            }
        }
        if (Actor == Focus && Controller)
        {
            const FKey Key = Controller->GetCurrentKeyForTag(RPGGameplayTags::InputTag_PickUp_Items);
            if (Item && !Hint.IsEmpty()) Prompt = Name + TEXT("   /   ") + Hint;
            else Prompt = Name + TEXT("   ") + (Key.IsValid() ? TEXT("[") + Key.GetDisplayName().ToString() + TEXT("]  ") :
                FString(TEXT("[키 설정 필요] "))) + Interaction->InteractableData.Action.ToString();
        }
        if (Icon.IsEmpty()) continue;
        const bool bSearch = bTarget && StepData && StepData->bSearch && Distance > 480.;
        FVector Position = Actor->GetActorLocation();
        if (bSearch)
        {
            Position.X = FMath::GridSnap(Position.X, 400.);
            Position.Y = FMath::GridSnap(Position.Y, 400.);
        }
        Pins.Add({Position, Icon, Name, bSearch, false});
        if (bTarget && Distance < Nearest)
        {
            Destination = Actor; Selected = Pins.Num()-1; Nearest = Distance;
        }
    }
    if (StepData && !StepData->Level.IsEmpty() && PC.GetWorld()->GetMapName().Contains(StepData->Level))
    {
        Direction = TEXT("실습·전투 안내에 따라 진행");
        const auto* Rescue = Pawn->FindComponentByClass<URPGIntroRescueObjectives>();
        if (Rescue && Rescue->GetProgress().Phase == ERPGRescuePhase::Escape)
        {
            const auto& Progress = Rescue->GetProgress();
            if (Progress.bEscaped) Direction = TEXT("안전지점에서 동료 대기");
            else
            {
                const bool bInside = FRPGIntroRescueProgress::InsideSafety(Origin);
                const FVector Center = FRPGIntroRescueProgress::SafetyCenter();
                if (bInside)
                {
                    // The server needs a new boundary crossing after the defense ends.
                    Direction = TEXT("안전지점 밖으로 나간 뒤 재진입");
                    Pins.Add({Center + FVector(0.,-280.,0.), TEXT(">"), TEXT("경계 밖으로 이동"), false, true});
                    return;
                }
                Selected = Pins.Add({Center, TEXT(">"), TEXT("탈출 안전지점"), false, false});
            }
        }
        else if (Rescue && Rescue->GetProgress().IsComplete()) Direction = TEXT("탈출 완료  ·  정산 저장 확인 중");
        for (const auto& Ref : Actors)
        {
            auto* Actor = Ref.Get();
            if (!Actor || Actor->IsActorBeingDestroyed()) continue;
            FString TargetName;
            if (Actor->IsA<ARPGIntroOpportunityTarget>()) TargetName = TEXT("공격 기회 실습");
            // Living() requires server authority. Use the replicated role and health for local markers.
            if (const auto* Unit = Cast<ARPGIntroRescuePawn>(Actor); Rescue && Unit && Unit->Health() > 0.f)
            {
                const auto Phase = Rescue->GetProgress().Phase;
                if (Phase == ERPGRescuePhase::Contribution && Unit->GetPracticeRole() == ERPGRescueRole::Contribution)
                    TargetName = TEXT("무력화 대상");
                if (Phase == ERPGRescuePhase::Defense && Unit->GetPracticeRole() == ERPGRescueRole::Survivor)
                    TargetName = TEXT("보호 대상");
            }
            if (TargetName.IsEmpty()) continue;
            Destination = Actor;
            Selected = Pins.Add({Actor->GetActorLocation(), TEXT(">"), TargetName, false, false});
            break;
        }
        if (!StepData->Point.IsZero())
        {
            const auto* Practice = Pawn->FindComponentByClass<URPGIntroApproachObjectiveComponent>();
            const auto Progress = Practice ? Practice->GetApproachProgress() : FRPGIntroApproachProgress{};
            if (Progress.IsComplete()) Direction = TEXT("실습 완료  ·  정산 저장 확인 중");
            else if (!Progress.bStartReached || Progress.bApproachCompleted)
            {
                const FName Tag = Progress.bApproachCompleted ? TEXT("Progression.Intro1.Zone.Attack") : TEXT("Progression.Intro1.Zone.Start");
                for (const auto& Ref : Actors)
                    if (auto* Zone = Ref.Get(); Zone && Zone->ActorHasTag(Tag))
                    {
                        const FString ZoneLabel = Progress.bApproachCompleted ? TEXT("03  회전 베기") : TEXT("01  출발 지점");
                        Selected = Pins.Add({Zone->GetActorLocation(), TEXT(">"), ZoneLabel, false, false});
                        break;
                    }
            }
            else Selected = Pins.Add({StepData->Point, TEXT(">"), TEXT("02  돌진 시작 위치"), false, false});
        }
    }
    if (Selected == INDEX_NONE) return;
    PrimaryActor = Destination;
    auto& Pin = Pins[Selected]; Pin.bPrimary = true;
    FVector Eye; FRotator Rotation; PC.GetPlayerViewPoint(Eye, Rotation);
    const FVector Delta = Pin.Position - Origin;
    const TCHAR* Bearings[] = {TEXT("북"),TEXT("북동"),TEXT("동"),TEXT("남동"),TEXT("남"),TEXT("남서"),TEXT("서"),TEXT("북서")};
    const int32 Sector = (FMath::RoundToInt(Delta.Rotation().Yaw / 45.f) + 8) % 8;
    bOccluded = Obstructed(*Pawn, Destination, Pawn->GetPawnViewLocation(), Pin.Position)
        || Obstructed(*Pawn, Destination, Eye, Pin.Position + FVector(0,0,60));
    Direction = FString(Bearings[Sector]) + TEXT("  ·  ") + Range(Delta.Size()) +
        (Pin.bSearch ? TEXT("  ·  주변 탐색") : bOccluded ? TEXT("  ·  시야 가림") : (Destination && Destination == Focus) || (!Destination && Delta.Size2D() < 120.) ? TEXT("  ·  도착") : TEXT("  ·  가까이 이동"));
}

namespace
{
    const FLinearColor Gold(1.f,.74f,.30f);
    const FLinearColor Teal(.38f,.95f,.83f);
    const FLinearColor Ink(.024f,.017f,.012f,.93f);

    struct FQuestCanvas
    {
        const FGeometry& Geo;
        FSlateWindowElementList& Out;
        int32 Layer;

        void Line(const TArray<FVector2D>& Points, FLinearColor Color, float Width = 2.f) const
        {
            FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Width);
        }
        void Ring(FVector2D Center, double Radius, FLinearColor Color, float Width) const
        {
            TArray<FVector2D> Points;
            for (int32 I=0; I<=40; ++I)
                Points.Add(Center + FVector2D(FMath::Cos(I*UE_DOUBLE_PI/20.), FMath::Sin(I*UE_DOUBLE_PI/20.)) * Radius);
            Line(Points, Color, Width);
        }
        void Tag(FVector2D Center, const FString& Text, FLinearColor Color, int32 Size = 16) const
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
            const FVector2D Extent = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
            const FVector2D Pad(9,4);
            FSlateDrawElement::MakeBox(Out, Layer+1, Geo.ToPaintGeometry(Extent + Pad*2., FSlateLayoutTransform(Center - Extent*.5 - Pad)),
                FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Ink);
            FSlateDrawElement::MakeText(Out, Layer+2, Geo.ToPaintGeometry(Extent, FSlateLayoutTransform(Center - Extent*.5)),
                Text, Font, ESlateDrawEffect::None, Color);
        }
        void Arrow(FVector2D Center, FVector2D Axis, FLinearColor Color) const
        {
            const FVector2D Side(-Axis.Y, Axis.X);
            const TArray<FVector2D> Points{Center-Axis*8.+Side*9.,Center+Axis*6.,Center-Axis*8.-Side*9.};
            Line(Points, Ink, 9.f); Line(Points, Color, 4.f);
        }
    };
}

void FRPGQuestRoute::PaintMap(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
    FVector2D Center, double Radius, const APawn& Pawn, bool bOverview, bool bTerrain) const
{
    FQuestCanvas Map{Geometry, Elements, Layer};
    double Reach = 1200.;
    if (bOverview)
        for (const auto& Pin : Pins) Reach = FMath::Max(Reach, FVector::Dist2D(Pawn.GetActorLocation(), Pin.Position)+500.);
    if (!bTerrain)
    {
        RPGPlayerMinimap::DrawCompassDisc(Elements,Layer,Geometry,Center,Radius,Ink);
        Map.Layer++;
        Map.Ring(Center, Radius-5., FLinearColor(.38f,.29f,.16f), 1.f);
        Map.Ring(Center, Radius, Gold, 2.f);
        Map.Ring(Center, Radius*.54, FLinearColor(.55f,.43f,.27f,.55f), 1.f);
        Map.Tag(Center-FVector2D(0,Radius), TEXT("북"), Gold, 12);
        const FVector Facing = Pawn.GetActorForwardVector();
        Map.Arrow(Center, FVector2D(Facing.Y,-Facing.X), FLinearColor(.26f,.7f,1.f));
    }
    TArray<FVector2D> Used;
    for (int32 Pass=0; Pass<2; ++Pass)
        for (const auto& Pin : Pins)
        {
            if (Pin.bPrimary != (Pass==0)) continue;
            const FVector Delta = Pin.Position - Pawn.GetActorLocation();
            FVector2D Offset = FVector2D(Delta.Y,-Delta.X) * (Radius/Reach);
            const bool bEdge = Offset.Size() > Radius-16.;
            const FVector2D Axis = Offset.IsNearlyZero() ? FVector2D(0,-1) : Offset.GetSafeNormal();
            Offset = Axis * FMath::Clamp(Offset.Size(), 26., Radius-16.);
            const FVector2D P = Center + Offset;
            if (Used.ContainsByPredicate([&](FVector2D Point){return FVector2D::Distance(Point,P)<32.;})) continue;
            Used.Add(P);
            const auto Color = Pin.Icon == TEXT("?") ? Teal : Gold;
            if (bEdge)
            {
                Map.Arrow(P, Axis, Color);
                if (Pin.bPrimary) Map.Tag(P - Axis * 22., Pin.bSearch ? TEXT("탐") : Pin.Icon, Color, 12);
            }
            else PaintPin(Geometry,Elements,Map.Layer,P,Pin,FMath::Min(400.*Radius/Reach, Radius-Offset.Size()));
        }
}

void FRPGQuestRoute::PaintPin(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
    FVector2D Point, const FRPGQuestPin& Pin, double SearchRadius) const
{
    FQuestCanvas Map{Geometry, Elements, Layer};
    const auto Color = Pin.Icon == TEXT("?") ? Teal : Gold;
    if (Pin.bSearch) Map.Ring(Point, SearchRadius, Gold, 3.f);
    if (Pin.bPrimary) Map.Ring(Point, 16., Color, 2.f);
    Map.Tag(Point, Pin.bSearch ? TEXT("탐") : Pin.Icon, Color, 13);
}

void FRPGQuestRoute::PaintWorld(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
    APlayerController& PC) const
{
    const APawn* Pawn = PC.GetPawn();
    if (!Pawn) return;
    const FVector2D Size = Geometry.GetLocalSize();
    const FVector2D Center = Size*.5;
    FQuestCanvas Canvas{Geometry, Elements, Layer};
    const bool bTerrain = RPGPlayerMinimap::SupportsWorld(PC.GetWorld());
    if (!Pins.IsEmpty() && !bTerrain && Size.Y >= 835.)
        PaintMap(Geometry, Elements, Layer, FVector2D(Size.X-164., 660.), 100., *Pawn, false, false);
    Canvas.Layer += 4;
    if (!Prompt.IsEmpty()) Canvas.Tag({Center.X, Size.Y-252.}, Prompt, Teal, 17);
    const auto* Pin = Primary();
    if (!Pin || (!Prompt.IsEmpty() && !Pin->bSearch && FVector::Dist(Pin->Position, Pawn->GetActorLocation()) < 110.)) return;
    FVector2D Point;
    FVector Eye; FRotator Rotation; PC.GetPlayerViewPoint(Eye, Rotation);
    const float Scale = UWidgetLayoutLibrary::GetViewportScale(&PC);
    const bool bProjected = Scale > 0.f && PC.ProjectWorldLocationToScreen(Pin->Position + FVector(0,0,105), Point, true);
    const FVector Delta = Pin->Position-Pawn->GetActorLocation();
    const FVector2D HalfExtent(FMath::Max(140., Center.X-475.), FMath::Max(120.,Center.Y-325.));
    const FVector2D Origin(Center.X, Center.Y-110.);
    FVector2D V;
    if (bProjected) V = Point/Scale-Origin;
    else
    {
        const auto Local = FRotator(0, Rotation.Yaw, 0).UnrotateVector(Delta);
        V = FVector2D(Local.Y, -Local.X);
    }
    const bool bEdge = !bProjected || FMath::Abs(V.X) > HalfExtent.X || FMath::Abs(V.Y) > HalfExtent.Y;
    if (bEdge)
    {
        if (V.IsNearlyZero()) V = FVector2D(0,1);
        V /= FMath::Max(FMath::Abs(V.X)/HalfExtent.X,FMath::Abs(V.Y)/HalfExtent.Y);
    }
    FVector2D Position = Origin+V;
    if (FMath::Abs(Position.X-Center.X) < 225. && Position.Y > Center.Y-270.)
        Position.X = Center.X + (V.X < 0. ? -235. : 235.);
    const FLinearColor Color = Pin->Icon == TEXT("?") ? Teal : Gold;
    const FString What = bOccluded ? TEXT("시야 가림") : Pin->bSearch ? TEXT("탐색 범위") :
        Pin->Icon == TEXT(">") ? Pin->Name : Pin->Icon + TEXT("  ") + Pin->Name;
    Canvas.Tag(Position, What + TEXT("   ") + Range(Delta.Size()), Color, 15);
    const FVector2D Tip = Position+FVector2D(0,33);
    if (bEdge) Canvas.Arrow(Tip,V.GetSafeNormal(),Color);
    else if (!bOccluded)
    {
        const FVector2D Anchor = Point/Scale;
        Canvas.Line({Tip,Anchor},Ink,4.f);
        Canvas.Line({Tip,Anchor},Color,2.f);
        const float Pulse = 1.f + .12f * FMath::Sin(float(PC.GetWorld()->GetTimeSeconds())*3.f);
        Canvas.Ring(Anchor, Pulse*(Pin->bSearch ? 31. : 12.), Ink, 7.f);
        Canvas.Ring(Anchor, Pulse*(Pin->bSearch ? 31. : 12.), Color, 3.f);
    }
}
