#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Character/RPGBossCharacter.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayEffect/RPGBurnEffect.h"
#include "Misc/AutomationTest.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UI/Debuffs/RPGNPCDebuffRowWidget.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "UI/RPGWidgetBase.h"
#include "Widgets/SWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGNPCDebuffHUDTest, "ProjectRPG.UI.NPCDebuffs.OverheadAndLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGNPCDebuffHUDTest::RunTest(const FString&)
{
	struct FWorldScope { UWorld* World = nullptr; ~FWorldScope() { RPGTestWorld::Destroy(World); } } Scope;
	UWorld* World = Scope.World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay(); World->GetWorldSettings()->NotifyBeginPlay();
	UClass* HealthClass = LoadClass<URPGWidgetBase>(nullptr, TEXT("/Game/Blueprints/UI/NPCWidget/WBP_NPC_HealthBar.WBP_NPC_HealthBar_C"));
	if (!TestNotNull(TEXT("Authored NPC health bar class"), HealthClass)) return false;
	const FTransform Transform(FRotator::ZeroRotator, FVector(0,0,200));
	auto Spawn = [&](UClass* Class, FVector Location)
	{
		const FTransform At(FRotator::ZeroRotator, Location);
		auto* Pawn = World->SpawnActorDeferred<ARPGNonPlayerCharacter>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Pawn) return Pawn;
		Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
		auto* Health = Pawn->FindComponentByClass<UWidgetComponent>();
		if (Health)
		{
			Health->SetWidgetClass(HealthClass);
			Health->SetWidgetSpace(EWidgetSpace::Screen);
			Health->SetDrawSize(FVector2D(500,500));
			Health->SetPivot(FVector2D(.5,.5));
			// Reproduce an authored health widget that blocks the trace between two allies.
			Health->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Health->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
		Pawn->FinishSpawning(At);
		TestTrue(TEXT("NPC and boss health displays cannot intercept line of sight"),
			Health && Health->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		return Pawn;
	};
	auto* NPC = Spawn(ARPGNonPlayerCharacter::StaticClass(), Transform.GetLocation());
	if (!TestNotNull(TEXT("NPC"), NPC)) return false;
	const FName Tag(TEXT("RPGNPCDebuffRow"));
	const auto Attached = NPC->GetComponentsByTag(UWidgetComponent::StaticClass(), Tag);
	if (!TestEqual(TEXT("One overhead row"), Attached.Num(), 1)) return false;
	auto* Overlay = Cast<UWidgetComponent>(Attached[0]);
	auto* Health = Cast<UWidgetComponent>(Overlay->GetAttachParent());
	if (!TestNotNull(TEXT("Attached to original health component"), Health)) return false;
	TestEqual(TEXT("Original health widget class remains"), Health->GetUserWidgetObject()->GetClass(), HealthClass);
	TestEqual(TEXT("Health component draw size preserved"), Health->GetDrawSize(), FVector2D(500,500));
	TestTrue(TEXT("Shared anchor and screen projection"), Overlay->GetRelativeLocation().IsNearlyZero() && Overlay->GetWidgetSpace() == Health->GetWidgetSpace());
	const auto Pivot = Overlay->GetPivot();
	const double RowTop = -Pivot.Y * Overlay->GetDrawSize().Y;
	TestTrue(FString::Printf(TEXT("Row begins four units below actual centered 18-unit HP bar (observed %.2f)"), RowTop), FMath::IsNearlyEqual(RowTop,13.,.2));
	TestTrue(TEXT("No collision or input focus"), Overlay->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Repeated attachment is idempotent"), URPGNPCDebuffRowWidget::AttachBelowHealth(*Health,*NPC->TargetDebuffComponent) == Overlay);
	auto* View = Cast<URPGNPCDebuffRowWidget>(Overlay->GetUserWidgetObject());
	if (!TestNotNull(TEXT("Compact view"), View)) return false;
	const auto Slate = View->TakeWidget();
	auto* Feed = NPC->TargetDebuffComponent.Get();
	auto* ASC = NPC->GetAbilitySystemComponent();
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(),100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(),100.f);
	Feed->RefreshFromAuthority();
	TestFalse(TEXT("Idle NPC does not poll GAS"),Feed->IsComponentTickEnabled());
	auto Add = [&]() { auto Spec = ASC->MakeOutgoingSpec(URPGAdditionalDebuffEffect::StaticClass(),1,ASC->MakeEffectContext()); Spec.Data->SetDuration(8.f,true); Spec.Data->DynamicGrantedTags.AddTag(RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Poison)); return ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data); };
	const auto First = Add(), Second = Add();
	TestTrue(TEXT("Actual effect application wakes idle observer"), Feed->IsComponentTickEnabled());
	Feed->RefreshFromAuthority(); View->GetRow()->RefreshPresentation();
	const auto& Rows = View->GetRow()->GetDisplayedDebuffs();
	TestTrue(TEXT("NPC row shows authoritative poison layers"), Rows.Num()==1 && Rows[0].Kind==ERPGHUDDebuffKind::Poison && Rows[0].StackCount==2);
	ASC->RemoveActiveGameplayEffect(First); Feed->RefreshFromAuthority(); View->GetRow()->RefreshPresentation();
	TestTrue(TEXT("Removal keeps only remaining active layer"), Rows.Num()==1 && Rows[0].StackCount==1);
	ASC->RemoveActiveGameplayEffect(Second); Feed->RefreshFromAuthority(); View->GetRow()->RefreshPresentation();
	TestTrue(TEXT("Final removal clears row and stops polling"), Rows.IsEmpty() && !Feed->IsComponentTickEnabled());
	auto* Boss = Spawn(ARPGBossCharacter::StaticClass(), FVector(300,0,200));
	if (!TestNotNull(TEXT("Boss"), Boss)) return false;
	TInlineComponentArray<URPGTargetDebuffComponent*> BossFeeds(Boss);
	TestEqual(TEXT("Boss retains one shared feed"), BossFeeds.Num(),1);
	TestEqual(TEXT("Boss does not get duplicate overhead row"), Boss->GetComponentsByTag(UWidgetComponent::StaticClass(),Tag).Num(),0);
	return true;
}
#endif
