#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Character/RPGPlayerAppearance.h"
#include "Character/RPGPlayer.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Components/NativeWidgetHost.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UI/Inventory/Projection/RPGInventoryProjectionWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPlayerAppearanceTest, "ProjectRPG.Character.PlayerBaseB",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPlayerAppearanceTest::RunTest(const FString&)
{
    auto* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
    auto* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB.SKM_PlayerBaseB"));
    if (!TestTrue(TEXT("Manny and player body load"), Manny && Asset)) return false;
    TestTrue(TEXT("Player wired"), GetDefault<ARPGPlayer>()->FindComponentByClass<URPGPlayerAppearance>() != nullptr);
    TestTrue(TEXT("Skeleton and physics"), Asset->GetSkeleton() == Manny->GetSkeleton() &&
        Asset->GetPhysicsAsset() == Manny->GetPhysicsAsset());
    for (const auto& Socket : Manny->GetMeshOnlySocketList())
    {
        const auto* Other = Asset->FindSocket(Socket->SocketName);
        TestTrue(*Socket->SocketName.ToString(), Other && Other->BoneName == Socket->BoneName &&
            Other->GetSocketLocalTransform().Equals(Socket->GetSocketLocalTransform(), .0001f));
    }
    for (FName Morph : {FName("Preset_A"), FName("Preset_C"), FName("Preset_D"), FName("Blink"), FName("JawOpen"), FName("Body_Warrior")})
        TestTrue(*Morph.ToString(), Asset->FindMorphTarget(Morph) != nullptr);

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    ON_SCOPE_EXIT { Instance->Shutdown(); RPGTestWorld::Destroy(World); };
    auto* Avatar = World->SpawnActor<ACharacter>();
    if (!TestNotNull(TEXT("Avatar"), Avatar)) return false;
    auto* Mesh = Avatar->GetMesh();
    Mesh->SetSkeletalMeshAsset(Manny);
    auto* Skills = NewObject<URPGPlayerSkillComponent>(Avatar);
    Skills->RegisterComponent();
    auto* Appearance = NewObject<URPGPlayerAppearance>(Avatar);
    Appearance->RegisterComponent();
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    if (!TestTrue(TEXT("BeginPlay installs Player B"), Mesh->GetSkeletalMeshAsset() == Asset && Appearance->HasFaceControls()))
        return false;
    auto Restore = [&](FName ClassId)
    {
        auto* Definition = NewObject<URPGPlayerClassDefinition>();
        Definition->ClassId = ClassId;
        FRPGPlayerSkillRestoreData Data;
        Data.ClassId = Definition->GetPrimaryAssetId();
        const uint32 Request = Skills->BeginClassSkillRestore(Data.ClassId);
        TestEqual(TEXT("No class shape while loading"), Mesh->GetMorphTarget(TEXT("Body_Warrior")), 0.f);
        FText Error;
        TestTrue(TEXT("Restore class"), Skills->CompleteClassSkillRestore(Request, Definition, Data, Error));
        return Request;
    };
    const uint32 Warrior = Restore(TEXT("GreatSwordWarrior"));
    TestEqual(TEXT("Warrior after mesh installation"), Mesh->GetMorphTarget(TEXT("Body_Warrior")), 1.f);
    Mesh->SetMorphTarget(TEXT("Blink"), .5f);
    Mesh->SetMorphTarget(TEXT("JawOpen"), .25f);
    for (uint8 Index : {0, 2, 3, 1})
    {
        TestTrue(TEXT("Apply"), URPGPlayerAppearance::ApplyFace(*Mesh, Index));
        TestEqual(TEXT("A"), Mesh->GetMorphTarget(TEXT("Preset_A")), Index == 0 ? 1.f : 0.f);
        TestEqual(TEXT("C"), Mesh->GetMorphTarget(TEXT("Preset_C")), Index == 2 ? 1.f : 0.f);
        TestEqual(TEXT("D"), Mesh->GetMorphTarget(TEXT("Preset_D")), Index == 3 ? 1.f : 0.f);
        TestEqual(TEXT("Keep blink"), Mesh->GetMorphTarget(TEXT("Blink")), .5f);
        TestEqual(TEXT("Keep jaw"), Mesh->GetMorphTarget(TEXT("JawOpen")), .25f);
        TestEqual(TEXT("Keep warrior build"), Mesh->GetMorphTarget(TEXT("Body_Warrior")), 1.f);
    }
    Skills->InvalidateClassSkillRestore(Warrior);
    TestEqual(TEXT("Clear build on rollback"), Mesh->GetMorphTarget(TEXT("Body_Warrior")), 0.f);
    for (FName OtherClass : {FName("BowArcher"), FName("SpearShieldKnight"), FName("Elementalist")})
    {
        const uint32 Request = Restore(OtherClass);
        TestEqual(*OtherClass.ToString(), Mesh->GetMorphTarget(TEXT("Body_Warrior")), 0.f);
        Skills->InvalidateClassSkillRestore(Request);
    }
    TestFalse(TEXT("No arbitrary face IDs"), URPGPlayerAppearance::ApplyFace(*Mesh, 255));
    auto* WindowClass = LoadClass<URPGInventoryProjectionWidget>(nullptr,
        TEXT("/Game/Blueprints/UI/Equipment/Projection/WBP_EquipmentProjection.WBP_EquipmentProjection_C"));
    if (!TestNotNull(TEXT("Equipment window"), WindowClass)) return false;
    auto* Window = NewObject<URPGInventoryProjectionWidget>(GetTransientPackage(), WindowClass);
    if (!TestTrue(TEXT("Window initializes"), Window->Initialize())) return false;
    const auto WindowSlate = Window->TakeWidget();
    const auto* Host = Cast<UNativeWidgetHost>(Window->GetWidgetFromName(TEXT("EquipmentFaceChoices")));
    if (!TestNotNull(TEXT("Face selector mounted"), Host)) return false;
    TestTrue(TEXT("Face controls survive equipment layout attachment"), Host->GetContent().IsValid());
    return true;
}
#endif
