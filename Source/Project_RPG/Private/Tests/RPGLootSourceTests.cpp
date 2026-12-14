#include "Tests/RPGLootSourceTests.h"
#include "Item/Loot/RPGWorldLoot.h"
#include "Item/Loot/RPGTreasureChest.h"
#include "Item/Loot/RPGLuckyMonster.h"
#include "Item/Loot/RPGLootSourceComponent.h"
#include "Item/Loot/RPGCurrencyLootJournal.h"
#include "Item/PickUp/RPGLootPresentationComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/RPGItemCommandComponent.h"
#include "DataTable/DropItemData.h"
#include "DataAsset/StartUpData/DataAsset_StartUpDataBase.h"
#include "Player/RPGPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffectExtension.h"
#include "AIController.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimMontage.h"
#include "TimerManager.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include <limits>

ARPGLootTestCurrencyPickup::ARPGLootTestCurrencyPickup()
{
#if WITH_DEV_AUTOMATION_TESTS
    CurrencyCode = TEXT("RosterGold"); AmountPerUnit = 7;
#endif
}
ARPGLootTestPawn::ARPGLootTestPawn()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    TestASC=CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("TestASC"));
}
UAbilitySystemComponent* ARPGLootTestPawn::GetAbilitySystemComponent() const { return TestASC; }

#if WITH_DEV_AUTOMATION_TESTS
struct FRPGLootSourceTestAccess
{
    static void Freeze(ARPGCurrencyPickup& P, FRPGEconomyTransactionRequest Request, TUniquePtr<FRPGCurrencyLootJournal> Journal)
    { P.Frozen=MoveTemp(Request); P.Journal=MoveTemp(Journal); P.bInFlight=true; }
    static void Receive(ARPGCurrencyPickup& P, FRPGEconomyCommitResult Result) { P.Receive(MoveTemp(Result)); }
    static bool Confirmed(const ARPGCurrencyPickup& P) { return P.bConfirmed; }
};
namespace RPGLootSourceTests
{
struct FFixture
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
    APlayerController* PC = nullptr; ARPGPlayerState* State = nullptr;
    FFixture()
    {
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        PC=World->SpawnActor<ARPGLootTestController>(); State=World->SpawnActor<ARPGPlayerState>(); PC->SetPlayerState(State);
        auto* Pawn=World->SpawnActor<ARPGLootTestPawn>(); PC->Possess(Pawn); Pawn->TestASC->InitAbilityActorInfo(Pawn,Pawn);
        auto* Commands=NewObject<URPGItemCommandComponent>(PC); PC->AddInstanceComponent(Commands); Commands->RegisterComponent();
        State->SetAuthenticatedIdentity(TEXT("10203040-5060-7080-90a0-b0c0d0e0f001"), TEXT("76561198000000001"),
            TEXT("10203040-5060-7080-90a0-b0c0d0e0f002"), 1);
    }
    ~FFixture() { RPGTestWorld::Destroy(World); }
    UDataTable* Table(int32 Quantity=3, float Chance=1)
    {
        auto* T=NewObject<UDataTable>(); T->RowStruct=FItemDropTable::StaticStruct();
        FItemDropTable R; FDropItem D; D.ItemClass=ARPGLootTestCurrencyPickup::StaticClass(); D.DropQuantity=Quantity; D.DropChance=Chance;
        R.DropItemList.Add(D); T->AddRow(TEXT("Loot"),R); return T;
    }
    int32 Count() const { int32 N=0; for(TActorIterator<ARPGCurrencyPickup> I(World);I;++I) if(IsValid(*I)) ++N; return N; }
};
FRPGEconomyTransactionRequest Request()
{
    FRPGEconomyTransactionRequest R; R.RequestId=FGuid::NewGuid(); R.CharacterId=TEXT("10203040-5060-7080-90a0-b0c0d0e0f001");
    R.DungeonSessionId=TEXT("10203040-5060-7080-90a0-b0c0d0e0f002"); R.Operation=TEXT("WorldLoot");
    R.CommandFingerprint=TEXT("world-loot:")+R.RequestId.ToString(EGuidFormats::DigitsWithHyphensLower); R.Reason=TEXT("World.Loot.Currency");
    FRPGCurrencyChange C; C.CurrencyCode=TEXT("RosterGold"); C.Delta=21; R.Changes.Add(C); return R;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGLootChestTest,"ProjectRPG.Item.LootSources.ChestAuthorityAndReentry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGLootChestTest::RunTest(const FString&)
{
    using namespace RPGLootSourceTests; FFixture F;
    auto* Chest=F.World->SpawnActor<ARPGTreasureChest>(); auto* Source=Chest->LootSource.Get();
    Source->DropTable=F.Table(); Source->DropRow=TEXT("Loot");
    Chest->OpeningMontage = NewObject<UAnimMontage>(Chest);
    Chest->ChestMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Chest->SetActorLocation(FVector(0, 0, 35));
    Chest->SetActorScale3D(FVector(.9, .52, .7));
    Chest->TryOpen(F.PC, FGuid::NewGuid());
    TestFalse(TEXT("Rejected opening does not start the lid"), Chest->IsActorTickEnabled());
    TestFalse(TEXT("Wrong identity cannot open"),Source->TryOpen(F.PC,FGuid::NewGuid()));
    APawn* Pawn=F.PC->GetPawn(); Pawn->SetActorLocation(FVector(10000,0,0));
    TestFalse(TEXT("Remote opener rejected"),Source->TryOpen(F.PC,Source->GetSourceId())); Pawn->SetActorLocation(FVector::ZeroVector);
    Chest->SetRole(ROLE_SimulatedProxy);
    TestFalse(TEXT("Client cannot consume source"),Source->TryOpen(F.PC,Source->GetSourceId())); Chest->SetRole(ROLE_Authority);
    bool ReentryAccepted=false;
    const auto Handle=F.World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([&](AActor* A)
    { if(A->IsA<ARPGCurrencyPickup>()) ReentryAccepted |= Source->TryOpen(F.PC,Source->GetSourceId()); }));
    TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
    FTimerManager& Timers = F.World->GetTimerManager();
    Timers.Tick(0.f);
    Chest->TryOpen(F.PC, Source->GetSourceId());
    TestTrue(TEXT("Accepted opening starts the lid"), Chest->IsActorTickEnabled());
    TestFalse(TEXT("Opened chest is unavailable for interaction"),Chest->CanOfferInteraction());
    TestEqual(TEXT("Opening consumes the event immediately"), Source->GetUsedEvents(), 1);
    TestEqual(TEXT("No pickup before the opening animation"), F.Count(), 0);
    TestFalse(TEXT("Another open during the animation is rejected"), Source->TryOpen(F.PC, Source->GetSourceId()));
    // The accepted event owns its original row even if the source changes before release.
    Source->DropTable = F.Table(1);
    for (int32 Step = 0; Step < 50; ++Step) { ++GFrameCounter; Timers.Tick(.02f); }
    TestEqual(TEXT("No pickup while the lid is still opening"), F.Count(), 0);
    for (int32 Step = 0; Step < 10; ++Step) { ++GFrameCounter; Timers.Tick(.02f); }
    F.World->RemoveOnActorSpawnedHandler(Handle);
    TestFalse(TEXT("Spawn callback cannot reopen"),ReentryAccepted);
    TestFalse(TEXT("Second party member/callback cannot reopen"),Source->TryOpen(F.PC,Source->GetSourceId()));
    TestEqual(TEXT("One event and one currency pickup"),Source->GetUsedEvents(),1); TestEqual(TEXT("One pickup"),F.Count(),1);
    for(TActorIterator<ARPGCurrencyPickup> I(F.World);I;++I)
    {
        TestEqual(TEXT("Frozen amount survives source table changes"),I->Amount,21LL);
        TestFalse(TEXT("Flight cannot be claimed"),I->IsAvailableForPickup());
        const auto* Presentation = I->FindComponentByClass<URPGLootPresentationComponent>();
        const auto* FlightProperty = FindFProperty<FStructProperty>(URPGLootPresentationComponent::StaticClass(), TEXT("Flight"));
        if (TestNotNull(TEXT("Pickup presentation"), Presentation) && TestNotNull(TEXT("Flight state"), FlightProperty))
        {
            const auto* Flight = FlightProperty->ContainerPtrToValuePtr<FRPGLootFlight>(Presentation);
            TestTrue(TEXT("Flight starts just below the chest rim"), Flight->Origin.Equals(FVector(0, 0, 65), .1));
        }
    }
    for (int32 Step = 0; Step < 60; ++Step) { ++GFrameCounter; Timers.Tick(.02f); }
    TestEqual(TEXT("Deferred release happens only once"), F.Count(), 1);
    auto* Unanimated = F.World->SpawnActor<ARPGTreasureChest>(FVector(150, 0, 0), FRotator::ZeroRotator);
    Unanimated->LootSource->DropTable = F.Table();
    Unanimated->LootSource->DropRow = TEXT("Loot");
    F.PC->GetPawn()->SetActorLocation(FVector(150, 0, 0));
    Unanimated->TryOpen(F.PC, Unanimated->LootSource->GetSourceId());
    TestEqual(TEXT("A chest without an opening montage still drops immediately"), F.Count(), 2);
    auto* Removed = F.World->SpawnActor<ARPGTreasureChest>(FVector(150, 0, 0), FRotator::ZeroRotator);
    Removed->LootSource->DropTable = F.Table();
    Removed->LootSource->DropRow = TEXT("Loot");
    Removed->OpeningMontage = NewObject<UAnimMontage>(Removed);
    Removed->TryOpen(F.PC, Removed->LootSource->GetSourceId());
    TestEqual(TEXT("The removed chest was reserved"), Removed->LootSource->GetUsedEvents(), 1);
    Removed->Destroy();
    for (int32 Step = 0; Step < 60; ++Step) { ++GFrameCounter; Timers.Tick(.02f); }
    TestEqual(TEXT("Destroying a chest before release cannot spawn loot"), F.Count(), 2);

    FFixture GroundFixture;
    auto* GroundChest = GroundFixture.World->SpawnActor<ARPGTreasureChest>();
    UStaticMesh* Body = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/Props/MineSupplyChest/GameAssets/SM_MineSupplyChest_Body.SM_MineSupplyChest_Body"));
    if (!TestNotNull(TEXT("Production ground-pivot chest mesh"), Body)) return false;
    GroundChest->ChestMesh->SetStaticMesh(Body);
    GroundChest->SetActorScale3D(FVector(1.2));
    GroundFixture.PC->GetPawn()->SetActorLocation(FVector(0, 150, 98));
    const auto MakeBlocker = [&](const FVector& Location, const FVector& Extent)
    {
        AActor* Actor = GroundFixture.World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Box->SetBoxExtent(Extent);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        Actor->SetActorLocation(Location);
        return Actor;
    };
    MakeBlocker(FVector(0, 0, -5), FVector(500, 500, 10));
    FHitResult GroundHit;
    FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(ChestGroundPivotTest), false, GroundFixture.PC->GetPawn());
    GroundQuery.AddIgnoredActor(GroundChest);
    TestTrue(TEXT("Legacy pivot trace hits the floor"), GroundFixture.World->LineTraceSingleByObjectType(
        GroundHit, GroundFixture.PC->GetPawn()->GetActorLocation(), GroundChest->GetActorLocation(),
        FCollisionObjectQueryParams(ECC_WorldStatic), GroundQuery));
    auto* Wall = MakeBlocker(FVector(0, 75, 65), FVector(70, 5, 70));
    TestNull(TEXT("A real wall still blocks access"), RPGWorldLoot::Collector(*GroundChest, GroundFixture.PC));
    Wall->Destroy();
    TestNotNull(TEXT("The body above the floor can be accessed"), RPGWorldLoot::Collector(*GroundChest, GroundFixture.PC));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGTimedLootExclusiveTest,"ProjectRPG.Item.LootSources.TimedPickupExclusive",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGTimedLootExclusiveTest::RunTest(const FString&)
{
    using namespace RPGLootSourceTests;
    FFixture F;
    auto* Other = F.World->SpawnActor<ARPGLootTestController>();
    Other->Possess(F.World->SpawnActor<ARPGLootTestPawn>());
    auto* Commands = NewObject<URPGItemCommandComponent>(Other);
    Other->AddInstanceComponent(Commands);
    Commands->RegisterComponent();
    auto* Pickup = F.World->SpawnActor<ARPGPickUpBase>();
    Pickup->InitItemManifest(FItemManifest{}, NAME_None);
    Pickup->InteractableData.InteractionDuration = 2.f;
    const FGuid DropId = Pickup->GetPickupDropId();
    TestTrue(TEXT("First player can reserve nearby loot"), Pickup->TryBeginServerTimedInteraction(*F.PC));
    TestFalse(TEXT("Reserved pickup is excluded from discovery"), Pickup->CanOfferInteraction());
    TestFalse(TEXT("Second player cannot start looting"), Pickup->TryBeginServerTimedInteraction(*Other));
    TestFalse(TEXT("Second player cannot submit a direct pickup"), Pickup->CanSubmitPickup(Other));
    TestFalse(TEXT("Reservation owner cannot complete early"), Pickup->CanSubmitPickup(F.PC));
    Pickup->EndServerTimedInteraction(FGuid::NewGuid(), false);
    TestFalse(TEXT("Stale drop identity cannot release reservation"), Pickup->CanOfferInteraction());
    Pickup->EndServerTimedInteraction(DropId, false);
    TestTrue(TEXT("Cancellation lets the second player reserve the drop"), Pickup->TryBeginServerTimedInteraction(*Other));
    Pickup->EndServerTimedInteraction(DropId, false);
    TestTrue(TEXT("Released pickup is discoverable again"), Pickup->CanOfferInteraction());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGLootValidationTest,"ProjectRPG.Item.LootSources.InvalidRowsAndNoReroll",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGLootValidationTest::RunTest(const FString&)
{
    using namespace RPGLootSourceTests; FFixture F; auto* C=F.World->SpawnActor<ARPGTreasureChest>(); auto* S=C->LootSource.Get();
    S->DropRow=TEXT("Loot"); S->DropTable=F.Table(0);
    TestFalse(TEXT("Invalid quantity does not consume event"),S->TryOpen(F.PC,S->GetSourceId())); TestEqual(TEXT("Budget unchanged"),S->GetUsedEvents(),0);
    S->DropTable=F.Table(1,std::numeric_limits<float>::quiet_NaN()); TestFalse(TEXT("NaN chance rejected"),S->TryOpen(F.PC,S->GetSourceId()));
    S->DropTable=F.Table(1,0); TestTrue(TEXT("All-miss is a consumed opening"),S->TryOpen(F.PC,S->GetSourceId()));
    S->DropTable=F.Table(); TestFalse(TEXT("Cannot reroll after table changes"),S->TryOpen(F.PC,S->GetSourceId())); TestEqual(TEXT("No miss payout"),F.Count(),0);
    auto* P=F.World->SpawnActor<ARPGLootTestCurrencyPickup>(); P->AmountPerUnit=MAX_int64;
    TestFalse(TEXT("Currency multiplication overflow rejected"),P->CanInitializeServerDropQuantity(2));
    P->AmountPerUnit=7; TestTrue(TEXT("Independent currency payload needs no item manifest"),P->CanInitializeServerDropQuantity(3));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGLootLuckyTest,"ProjectRPG.Item.LootSources.LuckyDamageBudget",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGLootLuckyTest::RunTest(const FString&)
{
    using namespace RPGLootSourceTests; FFixture F;
    auto* NPC=F.World->SpawnActor<ARPGLuckyMonster>(); auto* S=NPC->HitLoot.Get(); S->DropTable=F.Table(); S->DropRow=TEXT("Loot"); S->MaximumEvents=2;
    auto* Startup=NewObject<UDataAsset_StartUpDataBase>(GetTransientPackage());
    FindFProperty<FSoftObjectProperty>(NPC->GetClass(),TEXT("CharacterStartUpData"))->SetPropertyValue_InContainer(NPC,FSoftObjectPtr(Startup));
    auto* AI=F.World->SpawnActor<AAIController>(); AI->SetGenericTeamId(FGenericTeamId(1)); AI->Possess(NPC);
    auto* Source=CastChecked<ARPGLootTestPawn>(F.PC->GetPawn())->TestASC.Get();
    auto* Target=NPC->GetRPGAbilitySystemComponent(); Target->InitAbilityActorInfo(NPC,NPC);
    FGameplayEffectContextHandle Context=Source->MakeEffectContext(); Context.AddInstigator(F.PC->GetPawn(),F.PC->GetPawn());
    FGameplayEffectSpec Spec; Spec.SetContext(Context);
    FGameplayModifierEvaluatedData Eval(URPGAttributeSet::GetTakeDamageAttribute(),EGameplayModOp::Additive,5.f);
    FGameplayEffectModCallbackData Data(Spec,Eval,*Target);
    S->NotifyDamage(Data,10,10); S->NotifyDamage(Data,10,12); S->NotifyDamage(Data,0,0);
    TestEqual(TEXT("Heal/zero/dead never pay"),S->GetUsedEvents(),0);
    AI->SetGenericTeamId(FGenericTeamId(0)); S->NotifyDamage(Data,10,5);
    TestEqual(TEXT("Friendly damage never pays"),S->GetUsedEvents(),0); AI->SetGenericTeamId(FGenericTeamId(1));
    Target->AddAttributeSetSubobject(NPC->GetRPGAttributeSet()); NPC->GetRPGAttributeSet()->SetMaxHealth(100); NPC->GetRPGAttributeSet()->SetCurrentHealth(100);
    auto* Effect=NewObject<UGameplayEffect>(); Effect->DurationPolicy=EGameplayEffectDurationType::Instant;
    FGameplayModifierInfo M; M.Attribute=URPGAttributeSet::GetTakeDamageAttribute(); M.ModifierOp=EGameplayModOp::Override;
    M.ModifierMagnitude=FScalableFloat(5.f); Effect->Modifiers.Add(M);
    Target->ApplyGameplayEffectToSelf(Effect,1,Context);
    TestEqual(TEXT("Actual AttributeSet damage invokes loot"),S->GetUsedEvents(),1); TestEqual(TEXT("First hit pickup"),F.Count(),1);
    Target->ApplyGameplayEffectToSelf(Effect,1,Context); TestEqual(TEXT("Same time damage throttled"),S->GetUsedEvents(),1);
    F.World->TimeSeconds += .2; Target->ApplyGameplayEffectToSelf(Effect,1,Context); TestEqual(TEXT("Next valid hit pays"),S->GetUsedEvents(),2);
    F.World->TimeSeconds += .2; Target->ApplyGameplayEffectToSelf(Effect,1,Context); TestEqual(TEXT("Total budget cannot be exceeded"),F.Count(),2);
    NPC->GetRPGAttributeSet()->SetCurrentHealth(100); F.World->TimeSeconds += .2;
    Target->ApplyGameplayEffectToSelf(Effect,1,Context); TestEqual(TEXT("Healing cannot reset source budget"),F.Count(),2);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGLootJournalTest,"ProjectRPG.Item.LootSources.CurrencyWriteAheadAndReceipt",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGLootJournalTest::RunTest(const FString&)
{
    using namespace RPGLootSourceTests; FFixture F;
    const FString Root=FPaths::ProjectSavedDir()/TEXT("LootSourceTests")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto R=Request(); auto Journal=MakeUnique<FRPGCurrencyLootJournal>();
    TestTrue(TEXT("Original intent persisted before HTTP"),Journal->Create(Root,R));
    FRPGCurrencyLootJournal Concurrent; TestFalse(TEXT("Concurrent actor cannot adopt recipient"),Concurrent.Create(Root,R));
    FGuid Session; FGuid::Parse(R.DungeonSessionId,Session);
    const FString File=Root/Session.ToString(EGuidFormats::Digits)/(R.RequestId.ToString(EGuidFormats::Digits)+TEXT(".json"));
    FString Before; TestTrue(TEXT("Journal readable"),FFileHelper::LoadFileToString(Before,*File));
    auto* P=F.World->SpawnActor<ARPGLootTestCurrencyPickup>(); TestTrue(TEXT("Claim available resting pickup"),P->TryClaimPickup());
    FRPGLootSourceTestAccess::Freeze(*P,R,MoveTemp(Journal));
    FRPGEconomyCommitResult Unknown; Unknown.Status=ERPGEconomyBackendStatus::TransportError;
    FRPGLootSourceTestAccess::Receive(*P,Unknown); TestFalse(TEXT("Unknown response keeps actor locked"),P->IsAvailableForPickup());
    TestTrue(TEXT("Unknown keeps original file"),IFileManager::Get().FileExists(*File));
    FRPGEconomyCommitResult Ok; Ok.Status=ERPGEconomyBackendStatus::AlreadyApplied; Ok.HttpStatusCode=200; Ok.RequestId=R.RequestId;
    Ok.CharacterId=R.CharacterId; Ok.Operation=R.Operation; Ok.CommandFingerprint=R.CommandFingerprint; Ok.Reason=R.Reason;
    FRPGCurrencyChangeResult Change; Change.CurrencyCode=TEXT("RosterGold"); Change.Delta=21; Ok.Changes.Add(Change);
    auto Forged=Ok; Forged.RequestId=FGuid::NewGuid(); FRPGLootSourceTestAccess::Receive(*P,Forged);
    TestFalse(TEXT("Other receipt cannot confirm"),FRPGLootSourceTestAccess::Confirmed(*P));
    FRPGLootSourceTestAccess::Receive(*P,Ok); TestTrue(TEXT("Exact replay confirms"),FRPGLootSourceTestAccess::Confirmed(*P));
    TestTrue(TEXT("Only confirmed pickup removed"),P->IsActorBeingDestroyed()); TestFalse(TEXT("Resolved journal cleared"),IFileManager::Get().FileExists(*File));
    // Only this exact random test root; no links or shared journal state are created by this test.
    IFileManager::Get().DeleteDirectory(*Root,false,true);
    return true;
}
#endif
