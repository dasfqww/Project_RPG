#include "Actor/Narrative/RPGChapterSeven.h"
#include "Actor/Narrative/RPGChapterOneClue.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Narrative/RPGNarrativeQuestTracking.h"
#include "Narrative/RPGQuestManager.h"
#include "Player/RPGPlayerState.h"

FString ARPGChapterSevenOperation::Objective() const
{
    return Step==0?TEXT("safe"):Step==1?TEXT("brace"):Step==2?TEXT("export"):FString();
}
ARPGChapterSevenOperation::ARPGChapterSevenOperation()
{
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bStartWithTickEnabled=true;PrimaryActorTick.TickInterval=.25f;
    Label=CreateDefaultSubobject<UWidgetComponent>(TEXT("OperationLabel"));Label->SetupAttachment(RootComponent);
    Label->SetRelativeLocation(FVector(0,0,130));Label->SetWidgetSpace(EWidgetSpace::Screen);
    Label->SetDrawAtDesiredSize(true);Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void ARPGChapterSevenOperation::BeginPlay()
{
    TargetId=TEXT("CH01.M07.")+Objective();Super::BeginPlay();if(Nameplate)Nameplate->SetVisibility(false);
}
bool ARPGChapterSevenOperation::CanObserve(APlayerController* PC) const
{
    // No scene/view acknowledgement is submitted. Only this placed operation can
    // enter the existing distance/LOS/living/admission/generation approval path.
    return Step>=0&&Step<=2&&Super::CanObserve(PC);
}
void ARPGChapterSevenOperation::Tick(float Delta)
{
    Super::Tick(Delta);if(GetNetMode()==NM_DedicatedServer)return;
    auto* PC=GetWorld()->GetFirstPlayerController();auto* Local=PC?PC->GetLocalPlayer():nullptr;
    const APawn* Pawn=PC?PC->GetPawn():nullptr;if(!Local||!Pawn){Label->SetVisibility(false);return;}
    Label->SetVisibility(false);
    auto* F=Local->GetSubsystem<URPGNarrativeCoordinator>();const auto* PS=PC->GetPlayerState<ARPGPlayerState>();FGuid Id;
    if(F&&PS&&FGuid::Parse(PS->GetBackendCharacterId(),Id)&&F->GetSelectedCharacterId()==Id&&F->HasCurrentSnapshot())
    {
        const auto Quests=F->GetQuestManager()->GetQuests(Id);
        if(const auto* Q=Quests.FindByPredicate([](const auto& V){return V.QuestId==TEXT("CH01.M07");}))
        {
            const bool Done=Q->CompletedObjectives.Contains(Objective());
            if(Appearance)
            {
                // Personal story staging follows the committed server snapshot,
                // including a new process. It cannot write progress or rewards.
                if(Step==1)Appearance->SetVisibility(!Done);
                if(Step==2)Appearance->SetRelativeLocation(Done?FVector(-2400,-1200,0):FVector::ZeroVector);
            }
            const double Now=FPlatformTime::Seconds();
            if(Q->Status==ERPGQuestStatus::Active&&Now>=NextRefresh&&!F->IsBusy()&&!F->HasPendingChoice()){NextRefresh=Now+2;F->Refresh();}
        }
    }
}
ARPGChapterSevenDaon::ARPGChapterSevenDaon()
{
    DisplayName=NSLOCTEXT("M07","Daon","다온 · 돌아갈 길");
    DialogueEntryIds={TEXT("CH01.M07.Offer"),TEXT("CH01.D07")};
}
