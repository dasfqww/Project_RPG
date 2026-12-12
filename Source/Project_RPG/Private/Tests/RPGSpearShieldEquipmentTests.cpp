#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGBowBasicShotAbility.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Components/StaticMeshComponent.h"
#include "Tests/RPGSpearShieldTestWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearShieldEquipmentTest, "ProjectRPG.Item.WeaponLoadout.SpearShieldCarryAndSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearShieldEquipmentTest::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* Weapon = Cast<ARPGSpearShieldWeapon>(F.Equip(*this, TEXT("DA_Item_TrainingSpearShield")));
	if (!TestNotNull(TEXT("Definition installs a native spear and shield actor"), Weapon)) return false;
	auto* Shield = Cast<UStaticMeshComponent>(Weapon->GetDefaultSubobjectByName(TEXT("ShieldMesh")));
	auto* Spear = Weapon->GetWeaponMesh();
	if (!TestNotNull(TEXT("Spear component"), Spear) || !TestNotNull(TEXT("Shield component"), Shield)) return false;
	TestTrue(TEXT("Spear mesh"), Spear->GetStaticMesh() != nullptr);
	TestTrue(TEXT("Shield mesh"), Shield->GetStaticMesh() != nullptr);
	TestNotEqual(TEXT("Spear and shield are separate meshes"), Spear->GetStaticMesh(), Shield->GetStaticMesh());
	TestEqual(TEXT("Cosmetic shield collision is disabled"), Shield->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	auto* Knight = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_SpearShield.AnimLayer_SpearShield_C"));
	if (!TestNotNull(TEXT("Knight layer"), Knight)) return false;
	auto* Mesh = F.Player->GetMesh();
	TestNotNull(TEXT("Equipping installs the knight graph"), Mesh->GetLinkedAnimLayerInstanceByClass(Knight));
	auto CheckCarry = [&](FName SpearSocket, FName ShieldSocket)
	{
		TestEqual(TEXT("Spear attaches to the character mesh"), Weapon->GetRootComponent()->GetAttachParent(), static_cast<USceneComponent*>(Mesh));
		TestEqual(TEXT("Shield attaches independently to the character mesh"), Shield->GetAttachParent(), static_cast<USceneComponent*>(Mesh));
		TestEqual(TEXT("Spear socket"), Weapon->GetAttachParentSocketName(), SpearSocket);
		TestEqual(TEXT("Shield socket"), Shield->GetAttachSocketName(), ShieldSocket);
	};
	CheckCarry(TEXT("WeaponBackSocket"), TEXT("WeaponBackSocket"));
	// Exercise the shared accepted-attack notification before this item receives its first skill.
	F.Loadout->NotifyAttackStarted(GetDefault<URPGBowBasicShotAbility>());
	CheckCarry(TEXT("hand_r"), TEXT("hand_l"));
	F.Tick(625);
	TestEqual(TEXT("Idle timer finishes stowing"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Stowed);
	CheckCarry(TEXT("WeaponBackSocket"), TEXT("WeaponBackSocket"));
	const TWeakObjectPtr<ARPGSpearShieldWeapon> Previous(Weapon);
	for (const TCHAR* Name : { TEXT("DA_Item_BowPlaceholder"), TEXT("DA_Item_GreatSword") })
	{
		auto* Replacement = F.Equip(*this, Name);
		if (!TestNotNull(Name, Replacement)) return false;
		TestFalse(TEXT("Replaced spear and shield actor is retired"), Previous.IsValid());
		TestNull(TEXT("Knight layer leaves the common ABP"), Mesh->GetLinkedAnimLayerInstanceByClass(Knight));
		TestNotNull(TEXT("Replacement owns its linked layer"), Mesh->GetLinkedAnimLayerInstanceByClass(Replacement->PlayerWeaponData.WeaponAnimLayerToLink));
	}
	return !HasAnyErrors();
}

#endif
