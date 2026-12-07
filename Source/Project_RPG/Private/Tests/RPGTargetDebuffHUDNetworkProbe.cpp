// Opt-in two-role regression for the server-authored target HUD feed. Fixture GEs only.
#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGBossCharacter.h"
#include "Components/WidgetComponent.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "GameplayEffect/RPGBurnEffect.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "UI/Debuffs/RPGNPCDebuffRowWidget.h"
#include "UI/RPGWidgetBase.h"
#include "Widgets/SWidget.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"

namespace RPGTargetDebuffHUDNetwork
{
struct FProbe
{
    FString Directory;
    double Deadline = FPlatformTime::Seconds() + 300.;
    int32 Stage = 0;
    bool bNPCMode = FParse::Param(FCommandLine::Get(), TEXT("RPGTargetDebuffHUDNPC"));
    TWeakObjectPtr<ARPGNonPlayerCharacter> Boss;
    TWeakObjectPtr<URPGPlayerDebuffBarWidget> Row;
    FActiveGameplayEffectHandle First, Second, Bleed;
    bool Has(const TCHAR* File) const { return IFileManager::Get().FileExists(*(Directory/File)); }
    void Signal(const TCHAR* File) const { FFileHelper::SaveStringToFile(TEXT("ok"), *(Directory/File)); }
    bool Fail(const TCHAR* Reason) const
    {
        UE_LOG(LogTemp, Error, TEXT("TARGET_DEBUFF_HUD_NET_FAIL Stage=%d %s"), Stage, Reason);
        FPlatformMisc::RequestExitWithStatus(false, 1); return false;
    }
    FActiveGameplayEffectHandle Add(UAbilitySystemComponent& ASC, ERPGCombatEffectKind Kind, float Seconds)
    {
        auto Spec = ASC.MakeOutgoingSpec(URPGAdditionalDebuffEffect::StaticClass(), 1, ASC.MakeEffectContext());
        Spec.Data->SetDuration(Seconds, true);
        Spec.Data->DynamicGrantedTags.AddTag(RPGAdditionalDebuff::StatusTag(Kind));
        return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
    }
    bool Server(UWorld& World)
    {
        if (Stage == 0)
        {
            if (!World.GetAuthGameMode() || World.GetAuthGameMode()->GetClass() != AGameModeBase::StaticClass()) return Fail(TEXT("Entry fixture required"));
            const FTransform Transform(FRotator::ZeroRotator, FVector(100,0,200));
            UClass* TargetClass = bNPCMode ? ARPGNonPlayerCharacter::StaticClass() : ARPGBossCharacter::StaticClass();
            Boss = World.SpawnActorDeferred<ARPGNonPlayerCharacter>(TargetClass, Transform,
                nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!Boss.IsValid() || !Boss->TargetDebuffComponent) return Fail(TEXT("Boss spawn"));
            Boss->bAlwaysRelevant = true;
            Boss->AutoPossessAI = EAutoPossessAI::Disabled;
            Boss->FinishSpawning(Transform);
            auto* ASC = Boss->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Boss.Get(), Boss.Get());
            ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
            ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
            First = Add(*ASC, ERPGCombatEffectKind::Poison, 220.f);
            Second = Add(*ASC, ERPGCombatEffectKind::Poison, 220.f);
            Boss->TargetDebuffComponent->RefreshFromAuthority();
            const auto& Initial = Boss->TargetDebuffComponent->GetSnapshot();
            if (!First.IsValid() || !Second.IsValid() || Initial.Num()!=1 || Initial[0].StackCount!=2) return Fail(TEXT("Initial snapshot"));
            Signal(TEXT("ready")); Stage=1;
        }
        if (Stage == 1 && Has(TEXT("client-initial")))
        {
            auto* ASC = Boss->GetAbilitySystemComponent(); ASC->RemoveActiveGameplayEffect(Second);
            Bleed=Add(*ASC, ERPGCombatEffectKind::Bleed, 20.f);
            Boss->TargetDebuffComponent->RefreshFromAuthority(); Stage=2;
        }
        if (Stage == 2 && Has(TEXT("client-changed")))
        {
            auto* ASC = Boss->GetAbilitySystemComponent(); ASC->RemoveActiveGameplayEffect(First); ASC->RemoveActiveGameplayEffect(Bleed);
            Boss->TargetDebuffComponent->RefreshFromAuthority(); Stage=3;
            if (bNPCMode && Boss->TargetDebuffComponent->IsComponentTickEnabled()) return Fail(TEXT("Idle NPC observer did not sleep"));
        }
        if (Stage == 3 && Has(TEXT("client-cleared")))
        {
            Signal(TEXT("server-pass")); UE_LOG(LogTemp, Display, TEXT("TARGET_DEBUFF_HUD_NET_SERVER_PASS"));
            FPlatformMisc::RequestExitWithStatus(false,0); return false;
        }
        return true;
    }
    bool Client(UWorld& World)
    {
        if (!Boss.IsValid()) for (TActorIterator<ARPGNonPlayerCharacter> It(&World); It; ++It)
        {
            if (bNPCMode == !It->IsA<ARPGBossCharacter>()) { Boss=*It; break; }
        }
        if (!Boss.IsValid() || !Boss->TargetDebuffComponent || !Boss->GetAbilitySystemComponent()) return true;
        auto* PC=World.GetFirstPlayerController(); if (!PC || !PC->IsLocalController()) return true;
        if (!Row.IsValid())
        {
            if (bNPCMode)
            {
                // Native NPC fixture has no authored WidgetClass; assign the real existing WBP locally.
                auto* Health = Boss->FindComponentByClass<UWidgetComponent>();
                auto* HealthClass = LoadClass<URPGWidgetBase>(nullptr, TEXT("/Game/Blueprints/UI/NPCWidget/WBP_NPC_HealthBar.WBP_NPC_HealthBar_C"));
                if (!Health || !HealthClass) return Fail(TEXT("NPC health widget fixture"));
                Health->SetWidgetClass(HealthClass); Health->InitWidget();
                auto* Overlay = URPGNPCDebuffRowWidget::AttachBelowHealth(*Health, *Boss->TargetDebuffComponent);
                auto* View = Overlay ? Cast<URPGNPCDebuffRowWidget>(Overlay->GetUserWidgetObject()) : nullptr;
                if (!View || Overlay->GetAttachParent()!=Health || Health->GetUserWidgetObject()->GetClass()!=HealthClass) return Fail(TEXT("NPC overhead row"));
                View->TakeWidget(); Row=View->GetRow();
                UE_LOG(LogTemp, Display, TEXT("TARGET_DEBUFF_HUD_NET_NPC_OVERHEAD Attached=1 OriginalHP=1"));
            }
            else
            {
                Row=CreateWidget<URPGPlayerDebuffBarWidget>(PC, URPGPlayerDebuffBarWidget::StaticClass());
                if (Row.IsValid()) { Row->SetTargetDebuffSource(Boss->TargetDebuffComponent); Row->AddToViewport(); }
            }
            if (!Row.IsValid()) return Fail(TEXT("Client widget"));
        }
        Row->RefreshPresentation();
        const auto& Items=Row->GetDisplayedDebuffs();
        const auto* Poison=Items.FindByPredicate([](const FRPGHUDDebuff& D){return D.Kind==ERPGHUDDebuffKind::Poison;});
        const auto* Blood=Items.FindByPredicate([](const FRPGHUDDebuff& D){return D.Kind==ERPGHUDDebuffKind::Bleed;});
        if (Stage==0 && Items.Num()==1 && Poison && Poison->StackCount==2 && Poison->RemainingSeconds>0. && Poison->RemainingSeconds<=220.)
        {
            if (Boss->GetAbilitySystemComponent()->GetActiveEffects(FGameplayEffectQuery()).Num()!=0) return Fail(TEXT("Minimal ASC unexpectedly contains full GEs"));
            UE_LOG(LogTemp, Display, TEXT("TARGET_DEBUFF_HUD_NET_CLIENT_INITIAL Stacks=%d Time=%g ActiveGE=0"),Poison->StackCount,Poison->RemainingSeconds);
            Signal(TEXT("client-initial")); Stage=1;
        }
        else if (Stage==1 && Items.Num()==2 && Poison && Poison->StackCount==1 && Blood && Blood->StackCount==1 && Blood->RemainingSeconds>0. && Blood->RemainingSeconds<=20.)
        {
            UE_LOG(LogTemp, Display, TEXT("TARGET_DEBUFF_HUD_NET_CLIENT_CHANGED Poison=%d Bleed=%g"),Poison->StackCount,Blood->RemainingSeconds);
            Signal(TEXT("client-changed")); Stage=2;
        }
        else if (Stage==2 && Items.IsEmpty())
        {
            Signal(TEXT("client-cleared")); UE_LOG(LogTemp, Display, TEXT("TARGET_DEBUFF_HUD_NET_CLIENT_PASS"));
            FPlatformMisc::RequestExitWithStatus(false,0); return false;
        }
        return true;
    }
    bool Tick(float)
    {
        if (FPlatformTime::Seconds()>Deadline) return Fail(TEXT("Timeout"));
        if (Directory.IsEmpty() && !FParse::Value(FCommandLine::Get(), TEXT("RPGTargetDebuffHUDDirectory="), Directory)) return Fail(TEXT("Missing directory"));
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* World=Context.World(); if (!World || Context.WorldType!=EWorldType::Game || !World->HasBegunPlay()) continue;
            if (World->GetNetMode()==NM_DedicatedServer) return Server(*World);
            if (World->GetNetMode()==NM_Client) return Client(*World);
        }
        return true;
    }
};
static const FDelegateHandle Registration = FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("RPGTargetDebuffHUDNetwork")))
    {
        auto Probe=MakeShared<FProbe>();
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float Delta){return Probe->Tick(Delta);}),.1f);
    }
});
}
#endif
