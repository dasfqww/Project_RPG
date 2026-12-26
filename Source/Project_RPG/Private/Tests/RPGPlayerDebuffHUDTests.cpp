#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "UI/Debuffs/RPGDebuffPresentation.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "UI/Debuffs/RPGDebuffIconWidget.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Combat/RPGSlowTypes.h"
#include "Combat/RPGDefenseReductionTypes.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Combat/RPGStaggerTypes.h"
#include "Combat/RPGKnockbackTypes.h"
#include "Combat/RPGAirborneTypes.h"
#include "Combat/RPGBurnTypes.h"
#include "Combat/RPGDamageTakenIncreaseTypes.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "Component/UI/NPCUIComponent.h"
#include "Character/RPGBossCharacter.h"
#include "UI/RPGWidgetBase.h"
#include "UI/Content/RPGBossHealthBar.h"
#include "GameplayEffect/RPGSlowEffect.h"
#include "GameplayEffect/RPGBurnEffect.h"
#include "GameplayEffect/RPGDefenseReductionEffect.h"
#include "GameplayEffect/RPGDamageTakenIncreaseEffect.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"

namespace
{
struct FDebuffFixture
{
	UWorld* World = nullptr;
	TStrongObjectPtr<URPGPlayerDebuffBarWidget> View;
	TSharedPtr<SWidget> Slate;
	bool Init()
	{
		// Isolate the HUD/GAS fixture from project GameInstance subsystem asset scans.
		World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
		if (!World) return false;
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
#if UE_SUPPORT_FOR_ACTOR_TICK_DISABLE
		World->EnableActorTickAndUserCallbacks(true);
#endif
		World->InitializeActorsForPlay(FURL());
		return true;
	}
	UAbilitySystemComponent* Source()
	{
		auto* Pawn = World->SpawnActor<APawn>();
		auto* ASC = NewObject<UAbilitySystemComponent>(Pawn); Pawn->AddInstanceComponent(ASC); ASC->RegisterComponent();
		auto* Attributes = NewObject<URPGAttributeSet>(Pawn);
		Attributes->InitCurrentHealth(100); Attributes->InitMaxHealth(100); Attributes->InitDefense(10); Attributes->InitMoveSpeed(1);
		ASC->AddAttributeSetSubobject(Attributes); ASC->InitAbilityActorInfo(Pawn,Pawn); Pawn->DispatchBeginPlay(); return ASC;
	}
	FActiveGameplayEffectHandle Add(UAbilitySystemComponent& ASC, TSubclassOf<UGameplayEffect> Type, float Duration)
	{
		auto Spec = ASC.MakeOutgoingSpec(Type,1,ASC.MakeEffectContext()); Spec.Data->SetDuration(Duration,true);
		Spec.Data->SetSetByCallerMagnitude(RPGSlow::MagnitudeTag(), .6f);
		Spec.Data->SetSetByCallerMagnitude(RPGDefenseReduction::MagnitudeTag(), .5f);
		return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
	}
	FActiveGameplayEffectHandle AddTagged(UAbilitySystemComponent& ASC, FGameplayTag Tag, float Duration)
	{
		auto Spec = ASC.MakeOutgoingSpec(URPGAdditionalDebuffEffect::StaticClass(), 1, ASC.MakeEffectContext());
		Spec.Data->SetDuration(Duration, true); Spec.Data->DynamicGrantedTags.AddTag(Tag);
		return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
	}
	~FDebuffFixture()
	{
		if (View.IsValid()) { View->SetDebuffSource(nullptr); View->ReleaseSlateResources(true); }
		Slate.Reset(); View.Reset();
		RPGTestWorld::Destroy(World);
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDebuffHUDClockTest, "ProjectRPG.UI.PlayerDebuffs.ActiveEffectsAndClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDebuffHUDClockTest::RunTest(const FString&)
{
	FDebuffFixture F; if (!TestTrue(TEXT("World"),F.Init())) return false;
	auto* ASC = F.Source();
	const auto Short = F.Add(*ASC,URPGBurnEffect::StaticClass(),3);
	auto Long = F.Add(*ASC,URPGBurnEffect::StaticClass(),8);
	const auto Armor = F.Add(*ASC,URPGDefenseReductionEffect::StaticClass(),6);
	const auto Taken = F.Add(*ASC,URPGDamageTakenIncreaseEffect::StaticClass(),5);
	F.Add(*ASC,URPGSlowEffect::StaticClass(),4);
	const double Now = F.World->GetTimeSeconds();
	const auto First = RPGDebuffPresentation::Read(ASC,Now);
	TestEqual(TEXT("Four types, burn layers share one icon"),First.Num(),4);
	const auto* Burn = First.FindByPredicate([](const FRPGHUDDebuff& Item){return Item.Kind==ERPGHUDDebuffKind::Burn;});
	if (!TestNotNull(TEXT("Burn"),Burn)) return false;
	TestTrue(TEXT("Longest active layer supplies the remaining time"),FMath::Abs(Burn->RemainingSeconds-8.)<.02);
	TestEqual(TEXT("Independent burn instances produce the actual stack count"), Burn->StackCount, 2);
	const auto Later = RPGDebuffPresentation::Read(ASC,Now+2.25);
	const auto* LaterBurn = Later.FindByPredicate([](const FRPGHUDDebuff& Item){return Item.Kind==ERPGHUDDebuffKind::Burn;});
	TestTrue(TEXT("Time counts down without a new hit"),LaterBurn && FMath::Abs(LaterBurn->RemainingSeconds-5.75)<.02);
	TestEqual(TEXT("Elapsed UI time cannot remove gameplay effects"),ASC->GetActiveEffects(FGameplayEffectQuery()).Num(),5);
	TestEqual(TEXT("Expired clocks disappear from the projection"),RPGDebuffPresentation::Read(ASC,Now+9.).Num(),0);
	Long = ASC->SetActiveGameplayEffectInhibit(MoveTemp(Long),true,false);
	const auto Inhibited = RPGDebuffPresentation::Read(ASC,Now);
	const auto* Fallback = Inhibited.FindByPredicate([](const FRPGHUDDebuff& Item){return Item.Kind==ERPGHUDDebuffKind::Burn;});
	TestTrue(TEXT("Inhibited layer excluded; shorter active layer remains"),Fallback && FMath::Abs(Fallback->RemainingSeconds-3.)<.02);
	TestTrue(TEXT("Inhibited layer is not counted"), Fallback && Fallback->StackCount == 1);
	ASC->RemoveActiveGameplayEffect(Short);
	TestEqual(TEXT("Cleanse/removal hides last visible layer"),RPGDebuffPresentation::Read(ASC,Now).Num(),3);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(),0);
	TestEqual(TEXT("Death clears the read-only HUD"),RPGDebuffPresentation::Read(ASC,Now).Num(),0);
	TestTrue(TEXT("UI did not remove unrelated gameplay handles"),ASC->GetActiveGameplayEffect(Armor) && ASC->GetActiveGameplayEffect(Taken));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDebuffHUDWidgetTest, "ProjectRPG.UI.PlayerDebuffs.SlotsAndSourceLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDebuffHUDWidgetTest::RunTest(const FString&)
{
	FDebuffFixture F; if (!TestTrue(TEXT("World"),F.Init())) return false;
	auto* A = F.Source(); auto* B = F.Source();
	F.Add(*A,URPGBurnEffect::StaticClass(),8);
	F.View.Reset(NewObject<URPGPlayerDebuffBarWidget>(F.World));
	if (!TestTrue(TEXT("Initialize"),F.View->Initialize())) return false;
	F.View->SetDebuffSource(A); F.Slate=F.View->TakeWidget(); F.View->RefreshPresentation();
	TestEqual(TEXT("Late HUD construction reads the current status"),F.View->GetDisplayedDebuffs().Num(),1);
	F.Add(*A,URPGSlowEffect::StaticClass(),3); F.View->RefreshPresentation();
	TestEqual(TEXT("A newly observed type appends, without moving the previous icon"),F.View->GetDisplayedDebuffs()[0].Kind,ERPGHUDDebuffKind::Burn);
	auto* Row = Cast<UHorizontalBox>(F.View->WidgetTree->FindWidget(TEXT("DebuffList")));
	if (!TestNotNull(TEXT("Real UMG array"),Row)) return false;
	TestEqual(TEXT("One slot per type"),Row->GetChildrenCount(),2);
	TestNotNull(TEXT("Icon exists above its timer"),F.View->WidgetTree->FindWidget(TEXT("DebuffIcon_5")));
	auto* Time = Cast<UTextBlock>(F.View->WidgetTree->FindWidget(TEXT("DebuffTime_5")));
	TestTrue(TEXT("Timer text exists"),Time && !Time->GetText().IsEmpty());
	F.View->SetDebuffSource(B);
	TestEqual(TEXT("Pawn/source replacement clears previous icons"),Row->GetChildrenCount(),0);
	F.Add(*A,URPGDamageTakenIncreaseEffect::StaticClass(),4); F.View->RefreshPresentation();
	TestEqual(TEXT("Old source cannot repopulate the current view"),Row->GetChildrenCount(),0);
	F.Add(*B,URPGDefenseReductionEffect::StaticClass(),5); F.View->RefreshPresentation();
	TestEqual(TEXT("New source status appears"),Row->GetChildrenCount(),1);
	B->GetAvatarActor()->Destroy(); F.View->RefreshPresentation();
	TestEqual(TEXT("Destroyed Pawn leaves no stale icon"),Row->GetChildrenCount(),0);
	F.View->SetDebuffSource(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDebuffHUDAllKindsTest, "ProjectRPG.UI.PlayerDebuffs.TwelveKindsAndTargetSnapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDebuffHUDAllKindsTest::RunTest(const FString&)
{
	FDebuffFixture F; if (!TestTrue(TEXT("World"),F.Init())) return false;
	auto* ASC = F.Source();
	const FGameplayTag Tags[] = {RPGStagger::StatusTag(), RPGCombatControl::StunTag(), RPGKnockback::StatusTag(),
		RPGAirborne::SequenceTag(), RPGSlow::StatusTag(), RPGBurn::StatusTag(), RPGDefenseReduction::StatusTag(),
		RPGDamageTakenIncrease::StatusTag(), RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Poison),
		RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Bleed), RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Silence),
		RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Root)};
	for (const auto Tag : Tags) F.AddTagged(*ASC, Tag, 8.f);
	const auto Extra = F.AddTagged(*ASC, Tags[8], 12.f);
	auto* Target = NewObject<URPGTargetDebuffComponent>(ASC->GetAvatarActor());
	ASC->GetAvatarActor()->AddInstanceComponent(Target); Target->RegisterComponent(); Target->RefreshFromAuthority();
	const auto Initial = Target->GetSnapshot();
	if (!TestEqual(TEXT("Twelve authoritative kinds"), Initial.Num(), 12)) return false;
	TestEqual(TEXT("Poison stack projected"), Initial[8].StackCount, 2);
	TestTrue(TEXT("Longest actual expiry is used"), FMath::IsNearlyEqual(Initial[8].EndServerTime, F.World->GetTimeSeconds()+12., .02));
	Target->RefreshFromAuthority(); TestTrue(TEXT("Unchanged clock does not modify snapshot"), Initial == Target->GetSnapshot());
	F.View.Reset(NewObject<URPGPlayerDebuffBarWidget>(F.World));
	if (!TestTrue(TEXT("Initialize"), F.View->Initialize())) return false;
	F.View->SetTargetDebuffSource(Target); F.Slate = F.View->TakeWidget(); F.View->RefreshPresentation();
	auto* Row = Cast<UHorizontalBox>(F.View->WidgetTree->FindWidget(TEXT("DebuffList")));
	if (!TestNotNull(TEXT("Target row"), Row)) return false;
	TestEqual(TEXT("All twelve slots fit, including IDs 8..11"), Row->GetChildrenCount(), 12);
	TestNotNull(TEXT("Root icon exists"), F.View->WidgetTree->FindWidget(TEXT("DebuffIcon_11")));
	auto* Stack = Cast<UTextBlock>(F.View->WidgetTree->FindWidget(TEXT("DebuffStack_8")));
	TestTrue(TEXT("Poison badge displays two"), Stack && Stack->GetText().ToString() == TEXT("2") && Stack->GetVisibility() != ESlateVisibility::Collapsed);
	ASC->RemoveActiveGameplayEffect(Extra); Target->RefreshFromAuthority(); F.View->RefreshPresentation();
	TestTrue(TEXT("Removing only one layer hides the stack badge"), Stack && Stack->GetVisibility() == ESlateVisibility::Collapsed);
	TestEqual(TEXT("One poison layer keeps its slot"), Row->GetChildrenCount(), 12);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 0.f);
	Target->RefreshFromAuthority(); F.View->RefreshPresentation();
	TestEqual(TEXT("Authoritative death clears the target snapshot"), Target->GetSnapshot().Num(), 0);
	TestEqual(TEXT("Target row clears on death"), Row->GetChildrenCount(), 0);
	F.View->SetDebuffSource(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDebuffHUDArtFeedbackTest, "ProjectRPG.UI.PlayerDebuffs.ArtworkAndFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDebuffHUDArtFeedbackTest::RunTest(const FString&)
{
	FDebuffFixture F; if (!TestTrue(TEXT("World"),F.Init())) return false;
	F.View.Reset(NewObject<URPGPlayerDebuffBarWidget>(F.World));
	if (!TestTrue(TEXT("Initialize"),F.View->Initialize())) return false;
	TArray<FRPGHUDDebuff> Items;
	for (int32 Index=0; Index<int32(ERPGHUDDebuffKind::Count); ++Index)
	{
		auto& Item = Items.AddDefaulted_GetRef(); Item.Kind = ERPGHUDDebuffKind(Index);
		Item.RemainingSeconds=8.; Item.DurationSeconds=10.; Item.StackCount=1;
	}
	F.View->SetExternalPresentation(Items,true); F.Slate=F.View->TakeWidget();
	for (int32 Index=0; Index<Items.Num(); ++Index)
	{
		auto* Icon = Cast<URPGDebuffIconWidget>(F.View->GetWidgetFromName(FName(*FString::Printf(TEXT("DebuffIcon_%d"),Index))));
		TestTrue(TEXT("Each of twelve types loads the cooked-reference texture and receives arrival feedback"),Icon && Icon->HasArtwork() && Icon->GetLastArrivalTime()>=0. && !Icon->IsExpiring());
	}
	auto* Burn = Cast<URPGDebuffIconWidget>(F.View->GetWidgetFromName(TEXT("DebuffIcon_5")));
	if (!TestNotNull(TEXT("Burn icon"),Burn)) return false;
	const double OriginalArrival = Burn->GetLastArrivalTime();
	Items[5].RemainingSeconds=3.; F.View->SetExternalPresentation(Items);
	TestTrue(TEXT("Three seconds marks expiry warning without replaying arrival"),Burn->IsExpiring() && Burn->GetLastArrivalTime()==OriginalArrival);
	Items[5].bTimed=false; F.View->SetExternalPresentation(Items);
	TestFalse(TEXT("Untimed status never receives expiry warning"),Burn->IsExpiring());
	Items[5].bTimed=true; Items[5].RemainingSeconds=8.; Items[5].StackCount=2; F.View->SetExternalPresentation(Items);
	const double StackedArrival=Burn->GetLastArrivalTime();
	TestTrue(TEXT("A newly observed stack receives arrival feedback"),StackedArrival>OriginalArrival && !Burn->IsExpiring());
	F.View->SetExternalPresentation(Items);
	TestEqual(TEXT("Identical snapshot does not restart the animation"),Burn->GetLastArrivalTime(),StackedArrival);
	const FRPGHUDDebuff Saved=Items[5]; Items.RemoveAt(5); F.View->SetExternalPresentation(Items);
	Items.Add(Saved); F.View->SetExternalPresentation(Items);
	TestTrue(TEXT("Returning type reuses its widget with new arrival feedback"),Burn->GetLastArrivalTime()>StackedArrival);
	F.View->SetExternalPresentation(Items,true);
	TestTrue(TEXT("Member/source replacement marks its own newly observed statuses"),Burn->GetLastArrivalTime()>StackedArrival);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDebuffHUDLegacyBossLayoutTest, "ProjectRPG.UI.PlayerDebuffs.BossHealthBarAttachment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDebuffHUDLegacyBossLayoutTest::RunTest(const FString&)
{
	FDebuffFixture F; if (!TestTrue(TEXT("World"),F.Init())) return false;
	auto* Boss = F.World->SpawnActorDeferred<ARPGBossCharacter>(ARPGBossCharacter::StaticClass(), FTransform::Identity,
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!TestNotNull(TEXT("Actual boss base"), Boss)) return false;
	Boss->AutoPossessAI = EAutoPossessAI::Disabled;
	Boss->FinishSpawning(FTransform::Identity);
	TestNotNull(TEXT("Boss owns replicated snapshot component"), Boss->TargetDebuffComponent.Get());
	UClass* HealthClass = LoadClass<URPGWidgetBase>(nullptr, TEXT("/Game/Blueprints/UI/NPCWidget/WBP_DefaultBossHealthBar.WBP_DefaultBossHealthBar_C"));
	if (!TestNotNull(TEXT("Authored boss health widget class"), HealthClass)) return false;
	TStrongObjectPtr<URPGWidgetBase> Health(NewObject<URPGWidgetBase>(F.World, HealthClass));
	if (!TestTrue(TEXT("Initialize actual authored boss health"), Health->Initialize())) return false;
	UWidget* OriginalHP = Health->GetWidgetFromName(TEXT("WBP_BossHpBar"));
	UWidget* OriginalName = Health->GetWidgetFromName(TEXT("BossNameText"));
	Boss->GetNPCUIComponent()->RegisterNPCDrawnWidget(Health.Get());
	auto* Bar = Cast<URPGPlayerDebuffBarWidget>(Health->GetWidgetFromName(TEXT("BossDebuffs")));
	if (!TestNotNull(TEXT("Boss debuff row attached"), Bar)) return false;
	TestTrue(TEXT("Original health and name widgets preserved"), OriginalHP && OriginalName && Health->GetWidgetFromName(TEXT("WBP_BossHpBar")) == OriginalHP && Health->GetWidgetFromName(TEXT("BossNameText")) == OriginalName);
	auto* Bars = Cast<URPGBossHealthBar>(Health->GetWidgetFromName(TEXT("BossHealthBars")));
	if (!TestNotNull(TEXT("Common boss HP bar attached"), Bars)) return false;
	TestTrue(TEXT("Single health presentation"), OriginalHP && OriginalHP->GetVisibility() == ESlateVisibility::Collapsed);
	TestEqual(TEXT("No combat snapshot yet"), Bars->GetBars().Remaining, 0);
	auto* Slot = Cast<UOverlaySlot>(Bar->Slot);
	TestTrue(TEXT("Row sits below authored 80..120 HP bar"), Slot && FMath::IsNearlyEqual(Slot->GetPadding().Top,126.f) && Slot->GetHorizontalAlignment() == HAlign_Center);
	Boss->GetNPCUIComponent()->RegisterNPCDrawnWidget(Health.Get());
	TestTrue(TEXT("Repeated registration does not duplicate UI"), Health->GetWidgetFromName(TEXT("BossDebuffs")) == Bar);
	TestTrue(TEXT("Health bar is reused"), Health->GetWidgetFromName(TEXT("BossHealthBars")) == Bars);
	Boss->GetNPCUIComponent()->RemoveNPCDrawnWidgetsIfAny();
	return true;
}
#endif
