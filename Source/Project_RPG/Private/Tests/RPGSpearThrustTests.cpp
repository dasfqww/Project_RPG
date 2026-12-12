#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGSpearThrustAbility.h"
#include "Animation/AnimMontage.h"
#include "Components/BoxComponent.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "InputMappingContext.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGSkillDamageSecurityTestFixture.h"
#include "Tests/RPGSpearShieldTestWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearThrustTest, "ProjectRPG.Combat.SpearShield.BasicThrustLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearThrustTest::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* Weapon = Cast<ARPGSpearShieldWeapon>(F.Equip(*this, TEXT("DA_Item_TrainingSpearShield")));
	if (!TestNotNull(TEXT("Knight equipment"), Weapon)) return false;
	FGameplayAbilitySpecHandle Handle;
	for (const FGameplayAbilitySpec& Spec : F.ASC->GetActivatableAbilities())
	{
		if (Spec.SourceObject.Get() == Weapon && Spec.Ability && Spec.Ability->IsA<URPGSpearThrustAbility>())
			Handle = Spec.Handle;
	}
	if (!TestTrue(TEXT("Equipped knight grants its basic attack"), Handle.IsValid())) return false;
	const auto InputTag = RPGGameplayTags::InputTag_LightAttack_GreatSword.GetTag();
	const auto* Config = LoadObject<UDataAsset_InputConfig>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Input/DA_InputConfig.DA_InputConfig"));
	const auto* Context = Weapon->PlayerWeaponData.WeaponInputMappingContext.Get();
	if (!TestNotNull(TEXT("Controller input configuration"), Config) || !TestNotNull(TEXT("Knight context"), Context)) return false;
	TestTrue(TEXT("Knight context binds the controller attack action to the left mouse button"),
		Context->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Entry)
		{
			return Entry.Key == EKeys::LeftMouseButton && Entry.Action && Entry.Action == Config->FindInputActionByTag(InputTag);
		}));
	auto Press = [&]() { F.ASC->OnAbilityInputPressed(InputTag); F.ASC->OnAbilityInputReleased(InputTag); };
	auto Active = [&]() {
		const auto* Spec = F.ASC->FindAbilitySpecFromHandle(Handle);
		return Spec && Spec->IsActive();
	};
	const TCHAR* Package = TEXT("/Game/LocalRPGAnimations/SpearShield/Attack/AM_SpearShieldBasicThrust");
	if (!FPackageName::DoesPackageExist(Package))
	{
		Press();
		TestFalse(TEXT("Missing knight art fails activation"), Active());
		return !HasAnyErrors();
	}
	auto* Montage = LoadObject<UAnimMontage>(nullptr, *(FString(Package) + TEXT(".AM_SpearShieldBasicThrust")));
	if (!TestNotNull(TEXT("Installed knight montage"), Montage)) return false;
	auto SpawnTarget = [&](FVector Offset)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Target = F.World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(F.Player->GetActorLocation() + Offset, FRotator::ZeroRotator, Params);
		auto* Team = F.World->SpawnActor<AAIController>();
		if (Target && Team)
		{
			Team->SetGenericTeamId(FGenericTeamId(1));
			Team->Possess(Target);
			return Target;
		}
		return static_cast<ARPGSkillDamageSecurityTestPawn*>(nullptr);
	};
	auto* First = SpawnTarget(FVector(115, 0, 0));
	auto* Second = SpawnTarget(FVector(172, 0, 0));
	if (!TestNotNull(TEXT("Front enemy"), First) || !TestNotNull(TEXT("Rear enemy"), Second)) return false;
	const float InitialHP = First->Attributes()->GetCurrentHealth();
	const float RearHP = Second->Attributes()->GetCurrentHealth();
	const int32 EndFrames = FMath::CeilToInt((Montage->GetPlayLength() + 1.f) * 60.f);
	int32 HealthLossEvents = 0;
	auto& HealthChanged = First->ASC()->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute());
	const FDelegateHandle Observer = HealthChanged.AddLambda([&](const FOnAttributeChangeData& Change)
	{
		if (Change.NewValue < Change.OldValue) ++HealthLossEvents;
	});
	ON_SCOPE_EXIT { HealthChanged.Remove(Observer); };

	Press();
	if (!TestTrue(TEXT("GAS input starts the equipped attack"), Active())) return false;
	TestTrue(TEXT("Shared player ABP plays the saved montage"), F.Player->GetMesh()->GetAnimInstance()->Montage_IsPlaying(Montage));
	TestEqual(TEXT("Attack draws the equipped spear"), Weapon->GetAttachParentSocketName(), FName(TEXT("hand_r")));
	F.ASC->CancelAbilityHandle(Handle);
	F.Tick(EndFrames);
	TestEqual(TEXT("Cancelling before the cue prevents impact"), First->Attributes()->GetCurrentHealth(), InitialHP);

	Press();
	Press();
	F.Tick(EndFrames);
	const float DamagedHP = First->Attributes()->GetCurrentHealth();
	TestTrue(TEXT("Nearest hostile loses health"), DamagedHP < InitialHP);
	TestEqual(TEXT("Repeated input produces exactly one authoritative damage event"), HealthLossEvents, 1);
	TestEqual(TEXT("Thrust stops at one hostile"), Second->Attributes()->GetCurrentHealth(), RearHP);
	TestFalse(TEXT("Montage completion releases ability"), Active());
	F.Tick(30);
	TestEqual(TEXT("Completed montage cannot apply another hit"), First->Attributes()->GetCurrentHealth(), DamagedHP);

	auto* Wall = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Wall->AddInstanceComponent(Box);
	Box->InitBoxExtent(FVector(5, 100, 150));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(F.Player->GetActorLocation() + FVector(70, 0, 0));
	Press();
	if (!TestTrue(TEXT("Occluded thrust still animates"), Active())) return false;
	F.Tick(EndFrames);
	TestEqual(TEXT("Opaque geometry blocks damage"), First->Attributes()->GetCurrentHealth(), DamagedHP);
	TestEqual(TEXT("Occluded rear enemy stays unharmed"), Second->Attributes()->GetCurrentHealth(), RearHP);
	Wall->Destroy();

	First->SetActorLocation(F.Player->GetActorLocation() + FVector(550, 0, 0));
	Second->SetActorLocation(F.Player->GetActorLocation() + FVector(650, 0, 0));
	Press();
	if (!TestTrue(TEXT("Out-of-range thrust starts"), Active())) return false;
	F.Tick(EndFrames);
	TestEqual(TEXT("Bounded sweep cannot reach a distant enemy"), First->Attributes()->GetCurrentHealth(), DamagedHP);

	First->SetActorLocation(F.Player->GetActorLocation() + FVector(115, 0, 0));
	Press();
	if (!TestTrue(TEXT("Thrust starts before gear switch"), Active()) || !F.Equip(*this, TEXT("DA_Item_BowPlaceholder"))) return false;
	F.Tick(EndFrames);
	TestEqual(TEXT("Replacing the spear before contact prevents damage"), First->Attributes()->GetCurrentHealth(), DamagedHP);
	TestEqual(TEXT("All rejected contacts leave the damage-event count unchanged"), HealthLossEvents, 1);
	TestNull(TEXT("Knight attack grant retires on gear switch"), F.ASC->FindAbilitySpecFromHandle(Handle));
	return !HasAnyErrors();
}

#endif
