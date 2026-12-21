#include "Actor/Narrative/RPGChapterSix.h"
#include "Actor/Narrative/RPGChapterOneClue.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Narrative/RPGNarrativeQuestTracking.h"
#include "Narrative/RPGQuestManager.h"
#include "Player/RPGPlayerState.h"
#include "Progression/RPGCharacterProgressionComponent.h"
#include "Progression/RPGIntroRescue.h"
namespace
{
    bool HasPriorRescue(const APawn* P)
    {
        const auto* C=P?P->FindComponentByClass<URPGCharacterProgressionComponent>():nullptr;
        return C&&C->GetProgressionView().State==ERPGProgressionRestoreState::Ready&&(C->GetProgressionView().Milestones&8)!=0;
    }

}
ARPGChapterSixPatient::ARPGChapterSixPatient()
{
    TargetId=TEXT("CH01.M06.Patient");DisplayName=NSLOCTEXT("M06","Patient","구조 대상");
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bStartWithTickEnabled=true;PrimaryActorTick.TickInterval=.25f;
    Label=CreateDefaultSubobject<UWidgetComponent>(TEXT("PatientPersonalLabel"));Label->SetupAttachment(RootComponent);
    Label->SetRelativeLocation(FVector(0,0,120));Label->SetWidgetSpace(EWidgetSpace::Screen);Label->SetDrawAtDesiredSize(true);Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void ARPGChapterSixPatient::BeginPlay(){Super::BeginPlay();if(Nameplate)Nameplate->SetVisibility(false);}
bool ARPGChapterSixPatient::CanObserve(APlayerController* PC) const
{
    if(!Super::CanObserve(PC))return false;
    const APawn* P=PC?PC->GetPawn():nullptr;const auto* C=P?P->FindComponentByClass<URPGIntroRescueObjectives>():nullptr;
    const auto* M=GetWorld()?GetWorld()->GetAuthGameMode<ARPGIntroRescueGameMode>():nullptr;
    if(!C||!C->IsReady()||!M||HasPriorRescue(P)!=bRecallPoint)return false;
    if(bRecallPoint)return true; // Verified own prior clear; this observation is new personal story only.
    return M->GetSurvivor()&&M->GetSurvivor()->Living()&&M->GetPhase()!=ERPGRescuePhase::Failed;
}
void ARPGChapterSixPatient::Tick(float Delta)
{
    Super::Tick(Delta);if(GetNetMode()==NM_DedicatedServer)return;
    auto* PC=GetWorld()->GetFirstPlayerController();const APawn* P=PC?PC->GetPawn():nullptr;
    if(!PC||!PC->GetLocalPlayer()||!P){Label->SetVisibility(false);return;}
    const bool Relevant=HasPriorRescue(P)==bRecallPoint;
    Label->SetVisibility(false);
    if(Appearance)Appearance->SetVisibility(Relevant);
    // Local focus follows personal presentation; the server independently validates its own state.
    InteractionBounds->SetCollisionEnabled(Relevant?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);

}
ARPGChapterSixDaon::ARPGChapterSixDaon()
{
    DisplayName=NSLOCTEXT("M06","Daon","다온");DialogueEntryIds={TEXT("CH01.M06.Offer"),TEXT("CH01.D06"),TEXT("CH01.D07.Preview")};
    Label=CreateDefaultSubobject<UWidgetComponent>(TEXT("RescuePersonalLabel"));Label->SetupAttachment(RootComponent);
    Label->SetRelativeLocation(FVector(0,0,150));Label->SetWidgetSpace(EWidgetSpace::Screen);Label->SetDrawAtDesiredSize(true);Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void ARPGChapterSixDaon::BeginPlay(){Super::BeginPlay();if(Nameplate)Nameplate->SetVisibility(false);}
void ARPGChapterSixDaon::Tick(float Delta)
{
    Super::Tick(Delta);if(GetNetMode()==NM_DedicatedServer)return;
    auto* PC=GetWorld()->GetFirstPlayerController();const APawn* P=PC?PC->GetPawn():nullptr;
    if(!PC||!PC->GetLocalPlayer()||!P){Label->SetVisibility(false);return;}
    Label->SetVisibility(false);
    auto* F=PC->GetLocalPlayer()->GetSubsystem<URPGNarrativeCoordinator>();const auto* S=PC->GetPlayerState<ARPGPlayerState>();FGuid Id;
    if(F&&S&&FGuid::Parse(S->GetBackendCharacterId(),Id)&&F->GetSelectedCharacterId()==Id&&F->HasCurrentSnapshot())
    {
        const auto Quests=F->GetQuestManager()->GetQuests(Id);
        if(const auto* Q=Quests.FindByPredicate([](const auto& V){return V.QuestId==TEXT("CH01.M06");}))
        {
            if(Q->Status==ERPGQuestStatus::Active)
            {
                const double Now=FPlatformTime::Seconds();if(Now>=NextRefresh&&!F->IsBusy()&&!F->HasPendingChoice()){NextRefresh=Now+2;F->Refresh();}
            }
        }
    }
}
