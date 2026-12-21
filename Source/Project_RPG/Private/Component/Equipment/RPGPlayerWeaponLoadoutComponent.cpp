#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Combat/RPGCombatControlTypes.h"

#include "Ability/RPGGameplayAbility.h"
#include "Ability/RPGComboSkillAbility.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Misc/PackageName.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Component/Combat/PawnCombatComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "PlayerClass/RPGPlayerClassLoader.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "RPGAbilityTags.h"
#include "RPGGameplayTags.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "TimerManager.h"

namespace RPGAutoStow
{
const FName Section(TEXT("Unequip"));
constexpr float IdleSeconds = 10.f;
FGameplayTag EventTag()
{
	return FGameplayTag::RequestGameplayTag(TEXT("Player.Event.Unequip.GreatSword"));
}
}

URPGPlayerWeaponLoadoutComponent::URPGPlayerWeaponLoadoutComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	AbilityLevelSourceInputTag = RPGGameplayTags::InputTag_EquipWeapon;
	StowMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/Blueprints/Character/Player/Anim/Montage/AM_GreatSword_Equip.AM_GreatSword_Equip")));
}

void URPGPlayerWeaponLoadoutComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Presentation);
}

bool URPGPlayerWeaponLoadoutComponent::HasActiveWeapon() const
{
	return IsRegistered() && IsValid(Presentation.ActiveWeapon);
}

ERPGWeaponCarryState URPGPlayerWeaponLoadoutComponent::GetCarryState() const
{
	return HasActiveWeapon() ? Presentation.CarryState : ERPGWeaponCarryState::Stowed;
}

void URPGPlayerWeaponLoadoutComponent::OnRegister()
{
	Super::OnRegister();
	BindEquipment();
	RefreshLoadout();
}

void URPGPlayerWeaponLoadoutComponent::BeginPlay()
{
	Super::BeginPlay();
	BindEquipment();
	RefreshLoadout();
}

void URPGPlayerWeaponLoadoutComponent::OnUnregister()
{
	ReleaseAutoStow();
	UnbindAnimation();
	if (auto* Equipment = ObservedEquipment.Get())
	{
		Equipment->OnEquipmentSnapshotsChanged.Remove(SnapshotChangedHandle);
		Equipment->OnActiveEquipStateChanged.Remove(StateChangedHandle);
	}
	ObservedEquipment.Reset();
	SnapshotChangedHandle.Reset();
	StateChangedHandle.Reset();
	ReleaseAbilities();
	ReleasePresentation();
	RestoreStartupVisibility();
	Super::OnUnregister();
}

void URPGPlayerWeaponLoadoutComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ReleaseAutoStow();
	UnbindAnimation();
	ReleaseAbilities();
	ReleasePresentation();
	Super::EndPlay(Reason);
}

void URPGPlayerWeaponLoadoutComponent::BindEquipment()
{
	auto* Equipment = GetOwner() ? GetOwner()->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	if (Equipment == ObservedEquipment.Get()) return;
	if (auto* Previous = ObservedEquipment.Get())
	{
		Previous->OnEquipmentSnapshotsChanged.Remove(SnapshotChangedHandle);
		Previous->OnActiveEquipStateChanged.Remove(StateChangedHandle);
	}
	ObservedEquipment = Equipment;
	SnapshotChangedHandle.Reset();
	StateChangedHandle.Reset();
	if (Equipment)
	{
		SnapshotChangedHandle = Equipment->OnEquipmentSnapshotsChanged.AddUObject(this, &ThisClass::RefreshLoadout);
		StateChangedHandle = Equipment->OnActiveEquipStateChanged.AddWeakLambda(
			this, [this](EEquipState, EEquipState) { RefreshLoadout(); });
	}
}

void URPGPlayerWeaponLoadoutComponent::BindAnimation()
{
	const auto* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (ObservedMesh.Get() == Mesh) return;
	UnbindAnimation();
	ObservedMesh = Mesh;
	if (Mesh) Mesh->OnAnimInitialized.AddUniqueDynamic(this, &ThisClass::RefreshPresentation);
}

void URPGPlayerWeaponLoadoutComponent::UnbindAnimation()
{
	if (auto* Mesh = ObservedMesh.Get()) Mesh->OnAnimInitialized.RemoveDynamic(this, &ThisClass::RefreshPresentation);
	ObservedMesh.Reset();
}

bool URPGPlayerWeaponLoadoutComponent::ResolveGrantLevel(const URPGAbilitySystemComponent& ASC, int32& OutLevel) const
{
	OutLevel = 0;
	for (const FGameplayAbilitySpec& Spec : ASC.GetActivatableAbilities())
	{
		if (!Spec.GetDynamicSpecSourceTags().HasTagExact(AbilityLevelSourceInputTag)) continue;
		if (OutLevel != 0 || Spec.Level < 1 || Spec.SourceObject.Get() != GetOwner()) return false;
		OutLevel = Spec.Level;
	}
	return OutLevel > 0;
}

bool URPGPlayerWeaponLoadoutComponent::GrantWeaponAbilities(
	ARPGPlayerWeapon& Weapon, URPGAbilitySystemComponent& ASC, const int32 Level)
{
	TArray<FGameplayAbilitySpec> Specs;
	TSet<FGameplayTag> InputTags;
	const auto* ClassOwner = GetOwner()->FindComponentByClass<URPGPlayerClassComponent>();
	const auto Add = [&](const FRPGPlayerAbilitySet& Entry)
	{
		if (ClassOwner && ClassOwner->RoutesAbilityToClass(Entry.AbilityToGrant.Get(), Entry.InputTag)) return true;
		if (!RPGHitReaction::IsValidPolicy(Entry.HitReactionPolicy) || !RPGCombatControl::IsValidStunDuration(Entry.StunDuration) || !Entry.Knockback.IsValid()) return false;
		if (!Entry.IsValid()) return true; // Preserve the authored empty heavy-attack entry.
		if (InputTags.Contains(Entry.InputTag)) return false;
		for (const FGameplayAbilitySpec& Existing : ASC.GetActivatableAbilities())
		{
			if (Existing.GetDynamicSpecSourceTags().HasTagExact(Entry.InputTag)) return false;
		}
		InputTags.Add(Entry.InputTag);
		FGameplayAbilitySpec& Spec = Specs.AddDefaulted_GetRef();
		return Entry.BuildAbilitySpec(Level, &Weapon, Spec);
	};
	for (const auto& Entry : Weapon.PlayerWeaponData.DefaultWeaponAbilities) if (!Add(Entry)) return false;
	for (const auto& Entry : Weapon.PlayerWeaponData.SpecialWeaponAbilities) if (!Add(Entry)) return false;
	GrantedASC = &ASC;
	GrantedWeapon = &Weapon;
	GrantedLevel = Level;
	for (const FGameplayAbilitySpec& Spec : Specs) GrantedHandles.Add(ASC.GiveAbility(Spec));
	return true;
}

void URPGPlayerWeaponLoadoutComponent::ReleaseAbilities()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (auto* ASC = GrantedASC.Get())
		{
			for (const auto& Handle : GrantedHandles) ASC->ClearAbility(Handle);
		}
	}
	GrantedHandles.Reset();
	GrantedASC.Reset();
	GrantedWeapon.Reset();
	GrantedItemId.Invalidate();
	GrantedLevel = 0;
}

void URPGPlayerWeaponLoadoutComponent::RetireStartupResources()
{
	const auto* Combat = GetOwner()->FindComponentByClass<UPawnCombatComponent>();
	auto* ASC = GetOwner()->FindComponentByClass<URPGAbilitySystemComponent>();
	if (!Combat) return;
	for (ARPGWeaponBase* Actor : Combat->GetRegisteredStartupWeapons())
	{
		auto* Weapon = Cast<ARPGPlayerWeapon>(Actor);
		if (!IsValid(Weapon)) continue;
		if (!StartupVisibility.Contains(Weapon)) StartupVisibility.Add(Weapon, Weapon->IsHidden());
		Weapon->SetActorHiddenInGame(true);
		if (!ASC) continue;
		TArray<FGameplayAbilitySpecHandle> Preserved;
		for (const auto& Handle : Weapon->GetGrantedAbilitySpecHandles())
		{
			const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
			const auto* ClassOwner = GetOwner()->FindComponentByClass<URPGPlayerClassComponent>();
			if (Spec && Spec->Ability && ClassOwner && ClassOwner->OwnsAbilitySpec(Handle, Spec->Ability->GetClass()))
			{
				Preserved.Add(Handle);
				continue;
			}
			bool bAuthoredWeaponAbility = false;
			if (Spec && Spec->Ability && Spec->SourceObject.Get() == GetOwner())
			{
				for (const auto& Entry : Weapon->PlayerWeaponData.DefaultWeaponAbilities)
					bAuthoredWeaponAbility |= Entry.IsValid() && Spec->Ability->GetClass() == Entry.AbilityToGrant;
				for (const auto& Entry : Weapon->PlayerWeaponData.SpecialWeaponAbilities)
					bAuthoredWeaponAbility |= Entry.IsValid() && Spec->Ability->GetClass() == Entry.AbilityToGrant;
			}
			if (bAuthoredWeaponAbility) ASC->ClearAbility(Handle);
			else if (Spec) Preserved.Add(Handle);
		}
		Weapon->AssignGrantedAbilitySpecHandles(Preserved);
	}
}

void URPGPlayerWeaponLoadoutComponent::RestoreStartupVisibility()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		for (const auto& Pair : StartupVisibility)
			if (auto* Weapon = Pair.Key.Get()) Weapon->SetActorHiddenInGame(Pair.Value);
	}
	StartupVisibility.Reset();
}

void URPGPlayerWeaponLoadoutComponent::RefreshLoadout()
{
	if (bRefreshing || !GetOwner()) return;
	TGuardValue<bool> Guard(bRefreshing, true);
	BindEquipment();
	if (!GetOwner()->HasAuthority()) { RefreshPresentation(); return; }
	auto* Equipment = ObservedEquipment.Get();
	const bool bNative = Equipment && Equipment->RequiresWeaponSnapshot();
	FRPGEquipmentSnapshot Snapshot;
	auto* Weapon = bNative && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
	// The authored startup sword also stays usable while carried on the back.
	if (!bNative)
	{
		if (auto* Combat = GetOwner()->FindComponentByClass<UPawnCombatComponent>())
		{
			Weapon = Cast<ARPGPlayerWeapon>(Combat->GetCharacterCurrentEquippedWeapon());
			if (!Weapon)
			{
				Weapon = Cast<ARPGPlayerWeapon>(Combat->GetCharacterHasWeaponByTag(RPGGameplayTags::Player_Weapon_GreatSword));
				if (Weapon) Combat->CurrentEquippedWeaponTag = RPGGameplayTags::Player_Weapon_GreatSword;
			}
		}
	}
	if (!IsValid(Weapon)) Weapon = nullptr;
	if (bNative) RetireStartupResources();
	else RestoreStartupVisibility();
	auto* ASC = GetOwner()->FindComponentByClass<URPGAbilitySystemComponent>();
	if (ASC != EventASC.Get())
	{
		ReleaseAutoStow();
		EventASC = ASC;
		if (ASC)
		{
			StowEventHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(RPGAutoStow::EventTag())
				.AddUObject(this, &ThisClass::HandleStowEvent);
		}
	}
	int32 Level = 0;
	const bool bReady = Weapon && ASC && ASC->IsOwnerActorAuthoritative()
		&& ASC->GetAvatarActor() == GetOwner() && ResolveGrantLevel(*ASC, Level);
	if (!bReady || GrantedASC.Get() != ASC || GrantedWeapon.Get() != Weapon
		|| GrantedItemId != Snapshot.ItemId || GrantedLevel != Level)
	{
		ReleaseAbilities();
		if (bReady && GrantWeaponAbilities(*Weapon, *ASC, Level)) GrantedItemId = Snapshot.ItemId;
	}
	// Do not publish usable input/animation for an unready or conflicting loadout.
	ARPGPlayerWeapon* Presented = bReady && GrantedItemId == Snapshot.ItemId ? Weapon : nullptr;
	if (Presentation.bNativeManaged != bNative || Presentation.ActiveWeapon != Presented)
	{
		if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(AutoStowTimer);
		if (auto* Previous = PlayingStowMontage.Get())
		{
			PlayingStowMontage = nullptr;
			if (auto* Character = Cast<ACharacter>(GetOwner()))
				if (auto* Anim = Character->GetMesh()->GetAnimInstance()) Anim->Montage_Stop(.08f, Previous);
		}
		Presentation.CarryState = ERPGWeaponCarryState::Stowed;
		Presentation.bNativeManaged = bNative;
		Presentation.ActiveWeapon = Presented;
		GetOwner()->ForceNetUpdate();
	}
	RefreshPresentation();
	if (auto* ClassOwner = GetOwner()->FindComponentByClass<URPGPlayerClassComponent>()) ClassOwner->RefreshAppliedClass();
}

void URPGPlayerWeaponLoadoutComponent::OnRep_Presentation()
{
	RefreshPresentation();
}

void URPGPlayerWeaponLoadoutComponent::ApplyInputContext(
	UEnhancedInputLocalPlayerSubsystem* Subsystem, UInputMappingContext* Context)
{
	UEnhancedPlayerInput* PlayerInput = Subsystem ? Subsystem->GetPlayerInput() : nullptr;
	if (InputSubsystem.Get() == Subsystem && InputContext.Get() == Context
		&& BoundPlayerInput.Get() == PlayerInput) return;
	ReleaseInputContext();
	if (!Subsystem || !Context || !PlayerInput) return;
	InputSubsystem = Subsystem;
	BoundPlayerInput = PlayerInput;
	InputContext = Context;
	bHadPreviousInputContext = Subsystem->HasMappingContext(Context, PreviousInputPriority);
	Subsystem->AddMappingContext(Context, 1); // Existing GA_Player_EquipGreatSword priority.
}

void URPGPlayerWeaponLoadoutComponent::ReleaseInputContext()
{
	if (auto* Subsystem = InputSubsystem.Get())
	{
		if (auto* Context = InputContext.Get(); Context && Subsystem->GetPlayerInput() == BoundPlayerInput.Get())
		{
			int32 CurrentPriority = 0;
			if (Subsystem->HasMappingContext(Context, CurrentPriority) && CurrentPriority == 1)
			{
				Subsystem->RemoveMappingContext(Context);
				if (bHadPreviousInputContext) Subsystem->AddMappingContext(Context, PreviousInputPriority);
			}
		}
	}
	InputSubsystem.Reset();
	BoundPlayerInput.Reset();
	InputContext.Reset();
	bHadPreviousInputContext = false;
	PreviousInputPriority = 0;
}

void URPGPlayerWeaponLoadoutComponent::RefreshWeaponAssets(
	ARPGPlayerWeapon* Weapon, URPGPlayerClassLoader* Loader, bool bLocalPlayer)
{
	TArray<TSharedPtr<FRPGSkillAssetLease>> Next;
	if (Weapon && Loader)
	{
		TSet<FSoftObjectPath> Paths;
		// The authority needs the stow event, and peers play the replicated carry state.
		if (Weapon->bUseLegacyStowMontage && !StowMontage.IsNull())
		{
			const auto* Profile = Weapon->GetActionProfile();
			if (!Profile || !Profile->Stow) Paths.Add(StowMontage.ToSoftObjectPath());
		}
		// The authority and the input owner need the notify timing to validate casts.
		// A simulated peer never walks the weapon's ability list.
		if (bLocalPlayer || GetOwner()->HasAuthority())
		{
			const auto GatherTiming = [Loader, &Next](const FRPGPlayerAbilitySet& Entry)
			{
				const auto* Source = Cast<IRPGWeaponMontageSource>(Entry.AbilityToGrant.GetDefaultObject());
				if (!Source) return;
				const auto Path = Source->GetWeaponMontagePath();
				if (!Path.IsValid() || !FPackageName::DoesPackageExist(Path.GetLongPackageName())) return;
				if (auto Lease = Loader->AcquireSkillAsset(Path, URPGPlayerClassLoader::EAssetUse::CastTiming))
					Next.AddUnique(MoveTemp(Lease));
			};
			for (const auto& Entry : Weapon->PlayerWeaponData.DefaultWeaponAbilities) GatherTiming(Entry);
			for (const auto& Entry : Weapon->PlayerWeaponData.SpecialWeaponAbilities) GatherTiming(Entry);
		}
		// Only the input owner warms the first swing. Peers use montage playback.
		if (bLocalPlayer)
		{
			for (const auto& Entry : Weapon->PlayerWeaponData.DefaultWeaponAbilities)
			{
				if (Entry.AbilityToGrant && Entry.AbilityToGrant->IsChildOf(URPGComboSkillAbility::StaticClass()))
					Entry.AbilityToGrant->GetDefaultObject<URPGComboSkillAbility>()->GatherComboPresentation(Paths);
			}
		}
		for (const auto& Path : Paths)
			if (auto Lease = Loader->AcquireSkillAsset(Path)) Next.Add(MoveTemp(Lease));
	}
	WeaponAssets = MoveTemp(Next);
}

void URPGPlayerWeaponLoadoutComponent::ReleasePresentation()
{
	WeaponAssets.Reset();
	BindBladeHeat(nullptr);
	ReleaseInputContext();
	if (auto* Mesh = LinkedMesh.Get())
		if (LinkedLayer && Mesh->GetAnimInstance()) Mesh->UnlinkAnimClassLayers(LinkedLayer);
	LinkedMesh.Reset();
	LinkedAnimInstance.Reset();
	LinkedLayer = nullptr;
	RetiredStartupAnimInstance.Reset();
	RetiredStartupInputSubsystem.Reset();
}

void URPGPlayerWeaponLoadoutComponent::BindBladeHeat(ARPGPlayerWeapon* Weapon)
{
	static const FName HeatTag(TEXT("BerserkBladeHeat"));
	UNiagaraComponent* Next = IsValid(Weapon) && HasBegunPlay() && GetNetMode() != NM_DedicatedServer
		? Weapon->FindComponentByTag<UNiagaraComponent>(HeatTag) : nullptr;
	auto* ASC = Next ? GetOwner()->FindComponentByClass<URPGAbilitySystemComponent>() : nullptr;
	if (BladeHeat.Get() == Next && BladeHeatASC.Get() == ASC) return;

	const FGameplayTag Berserk = RPGGameplayTags::Player_Status_Identity_GreatSword_Ready;
	if (auto* Previous = BladeHeatASC.Get())
		Previous->RegisterGameplayTagEvent(Berserk).Remove(BerserkChangedHandle);
	if (auto* Previous = BladeHeat.Get()) Previous->DeactivateImmediate();
	BladeHeat = Next;
	BladeHeatASC = ASC;
	BerserkChangedHandle.Reset();
	if (ASC)
	{
		BerserkChangedHandle = ASC->RegisterGameplayTagEvent(Berserk).AddUObject(this, &ThisClass::OnBerserkChanged);
		// The tag can arrive before the replicated weapon on a joining client.
		OnBerserkChanged(Berserk, ASC->GetTagCount(Berserk));
	}
}

void URPGPlayerWeaponLoadoutComponent::OnBerserkChanged(FGameplayTag, int32 Count)
{
	if (auto* Effect = BladeHeat.Get())
	{
		if (Count > 0) Effect->Activate();
		else Effect->DeactivateImmediate();
	}
}

void URPGPlayerWeaponLoadoutComponent::RetireStartupPresentation()
{
	const auto* Combat = GetOwner()->FindComponentByClass<UPawnCombatComponent>();
	const auto* Character = Cast<ACharacter>(GetOwner());
	const auto* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	ULocalPlayer* Local = Controller && Controller->IsLocalController() ? Controller->GetLocalPlayer() : nullptr;
	auto* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const bool bRetireInput = Subsystem && RetiredStartupInputSubsystem.Get() != Subsystem;
	const bool bRetireAnimation = AnimInstance && RetiredStartupAnimInstance.Get() != AnimInstance;
	if (!Combat) return;
	for (ARPGWeaponBase* Actor : Combat->GetRegisteredStartupWeapons())
	{
		const auto* Weapon = Cast<ARPGPlayerWeapon>(Actor);
		if (!IsValid(Weapon)) continue;
		if (bRetireInput && Weapon->PlayerWeaponData.WeaponInputMappingContext)
			Subsystem->RemoveMappingContext(Weapon->PlayerWeaponData.WeaponInputMappingContext);
		if (bRetireAnimation && Weapon->PlayerWeaponData.WeaponAnimLayerToLink)
		{
			Character->GetMesh()->UnlinkAnimClassLayers(Weapon->PlayerWeaponData.WeaponAnimLayerToLink);
			// The equipped sword can reuse the startup layer. RefreshPresentation
			// must relink it even if the mesh and animation instance did not change.
			if (LinkedAnimInstance.Get() == AnimInstance && LinkedLayer == Weapon->PlayerWeaponData.WeaponAnimLayerToLink)
				LinkedLayer = nullptr;
		}
	}
	RetiredStartupInputSubsystem = Subsystem;
	RetiredStartupAnimInstance = AnimInstance;
}

void URPGPlayerWeaponLoadoutComponent::RefreshPresentation()
{
	if (!GetOwner() || bRefreshingPresentation) return;
	TGuardValue<bool> Guard(bRefreshingPresentation, true);
	BindAnimation();
	if (!Presentation.bNativeManaged && !Presentation.ActiveWeapon) { ReleasePresentation(); return; }
	BindBladeHeat(Presentation.ActiveWeapon.Get());
	if (Presentation.bNativeManaged) RetireStartupPresentation(); // Retry on possession/animation initialization.
	const auto* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	auto* Weapon = IsValid(Presentation.ActiveWeapon) ? Presentation.ActiveWeapon.Get() : nullptr;
	const TSubclassOf<URPGPlayerLinkedAnimLayer> Layer = Weapon ? Weapon->PlayerWeaponData.WeaponAnimLayerToLink : nullptr;
	if (LinkedMesh.Get() != Mesh || LinkedLayer != Layer || LinkedAnimInstance.Get() != AnimInstance)
	{
		if (auto* Previous = LinkedMesh.Get())
			if (LinkedLayer && Previous->GetAnimInstance()) Previous->UnlinkAnimClassLayers(LinkedLayer);
		LinkedMesh = Mesh;
		LinkedAnimInstance = AnimInstance;
		LinkedLayer = Layer;
		if (Mesh && Layer && AnimInstance) Mesh->LinkAnimClassLayers(Layer);
	}
	const auto* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	ULocalPlayer* Local = Controller && Controller->IsLocalController() ? Controller->GetLocalPlayer() : nullptr;
	RefreshWeaponAssets(Weapon, UGameInstance::GetSubsystem<URPGPlayerClassLoader>(
		GetWorld() ? GetWorld()->GetGameInstance() : nullptr), Local != nullptr && GetNetMode() != NM_DedicatedServer);
	ApplyInputContext(Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr,
		Weapon ? Weapon->PlayerWeaponData.WeaponInputMappingContext.Get() : nullptr);
	ApplyCarryPresentation();
}

bool URPGPlayerWeaponLoadoutComponent::IsAttackAbility(const UGameplayAbility* Ability)
{
	return Ability && (Ability->IsA<URPGComboSkillAbility>() || Ability->IsA<URPGGameplayAbility_SkillContainer>()
		|| Ability->GetAssetTags().HasTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack"))));
}

void URPGPlayerWeaponLoadoutComponent::NotifyAttackStarted(const UGameplayAbility* Ability)
{
	if (!IsAttackAbility(Ability) || !GetOwner() || IsDungeonGameplayRevoked(GetOwner())
		|| !Presentation.ActiveWeapon) return;
	const auto* Pawn = Cast<APawn>(GetOwner());
	if (!GetOwner()->HasAuthority() && (!Pawn || !Pawn->IsLocallyControlled())) return;
	Presentation.CarryState = ERPGWeaponCarryState::Drawn;
	ApplyCarryPresentation(); // Before the attack's Blueprint/montage can open weapon collision.
	if (GetOwner()->HasAuthority())
	{
		GetOwner()->ForceNetUpdate();
		ScheduleAutoStow(RPGAutoStow::IdleSeconds);
	}
}

void URPGPlayerWeaponLoadoutComponent::ScheduleAutoStow(const float Delay)
{
	if (GetWorld()) GetWorld()->GetTimerManager().SetTimer(AutoStowTimer, this, &ThisClass::TryAutoStow, Delay, false);
}

void URPGPlayerWeaponLoadoutComponent::RequestWeaponDraw()
{
	const auto* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled())
		|| GetCarryState() != ERPGWeaponCarryState::Stowed || !HasActiveWeapon()) return;
	const auto* Profile = Presentation.ActiveWeapon->GetActionProfile();
	if (Profile && Profile->Draw) ServerRequestWeaponDraw();
}

void URPGPlayerWeaponLoadoutComponent::ServerRequestWeaponDraw_Implementation()
{
	// A local target lock can request a visual draw. The server chooses the
	// equipped weapon and montage and grants no tag, target, or attack authority.
	if (!GetOwner() || !GetOwner()->HasAuthority() || !HasActiveWeapon()
		|| Presentation.CarryState != ERPGWeaponCarryState::Stowed || IsDungeonGameplayRevoked(GetOwner())
		|| RPGCombatControl::IsActionBlocked(GetOwner())
		|| !EventASC.IsValid() || EventASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)) return;
	const auto* Profile = Presentation.ActiveWeapon->GetActionProfile();
	const auto* Character = Cast<ACharacter>(GetOwner());
	auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Profile || !Profile->Draw || !Anim || Anim->IsAnyMontagePlaying()
		|| !Character->GetCharacterMovement() || !Character->GetCharacterMovement()->IsMovingOnGround()) return;
	Presentation.CarryState = ERPGWeaponCarryState::Drawing;
	ApplyCarryPresentation();
	GetOwner()->ForceNetUpdate();
}

void URPGPlayerWeaponLoadoutComponent::TryAutoStow()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Presentation.ActiveWeapon
		|| Presentation.CarryState != ERPGWeaponCarryState::Drawn || IsDungeonGameplayRevoked(GetOwner())) return;
	const auto* ASC = EventASC.Get();
	if (!ASC || ASC->GetAvatarActor() != GetOwner() || ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)) return;
	bool bBusy = RPGCombatControl::IsActionBlocked(GetOwner());
	for (const auto& Spec : ASC->GetActivatableAbilities()) bBusy |= Spec.IsActive() && IsAttackAbility(Spec.Ability);
	const auto* Character = Cast<ACharacter>(GetOwner());
	auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (bBusy || (Anim && Anim->IsAnyMontagePlaying()))
	{
		ScheduleAutoStow(0.25f); // A long hold/cast/reaction must finish before the idle animation.
		return;
	}
	// A different weapon family must not play the legacy sword montage.
	const auto* Profile = Presentation.ActiveWeapon->GetActionProfile();
	if (Anim && (!Profile || !Profile->Stow) && Presentation.ActiveWeapon->bUseLegacyStowMontage
		&& !StowMontage.IsNull() && !StowMontage.IsValid()
		&& !UAssetManager::GetStreamableManager().IsAsyncLoadComplete(StowMontage.ToSoftObjectPath()))
	{
		// Do not skip the authored attach event merely because the stream is still in flight.
		ScheduleAutoStow(0.25f);
		return;
	}
	Presentation.CarryState = (Profile && Profile->Stow) || Presentation.ActiveWeapon->bUseLegacyStowMontage
		? ERPGWeaponCarryState::Sheathing : ERPGWeaponCarryState::Stowed;
	ApplyCarryPresentation();
	GetOwner()->ForceNetUpdate();
}

void URPGPlayerWeaponLoadoutComponent::ApplyCarryPresentation()
{
	const auto* Character = Cast<ACharacter>(GetOwner());
	auto* Mesh = Character ? Character->GetMesh() : nullptr;
	auto* Weapon = Presentation.ActiveWeapon.Get();
	if (!Mesh || !IsValid(Weapon)) return;
	auto* Anim = Mesh->GetAnimInstance();
	const bool bDrawing = Presentation.CarryState == ERPGWeaponCarryState::Drawing;
	const bool bSheathing = Presentation.CarryState == ERPGWeaponCarryState::Sheathing;
	const auto* Profile = Weapon->GetActionProfile();
	UAnimMontage* Desired = nullptr;
	bool bLegacy = false;
	if (bDrawing && Profile) Desired = Profile->Draw;
	if (bSheathing)
	{
		Desired = Profile ? Profile->Stow.Get() : nullptr;
		if (!Desired && Weapon->bUseLegacyStowMontage)
		{
			Desired = StowMontage.Get();
			bLegacy = true;
		}
	}
	if (PlayingStowMontage && Desired != PlayingStowMontage && Presentation.CarryState != ERPGWeaponCarryState::Stowed)
	{
		UAnimMontage* Previous = PlayingStowMontage;
		PlayingStowMontage = nullptr;
		if (Anim) Anim->Montage_Stop(.08f, Previous);
	}
	if ((bDrawing || bSheathing) && !PlayingStowMontage)
	{
		if (Anim && Desired && (!bLegacy || Desired->GetSectionIndex(RPGAutoStow::Section) != INDEX_NONE)
			&& !Anim->IsAnyMontagePlaying() && Anim->Montage_Play(Desired) > 0.f)
		{
			PlayingStowMontage = Desired;
			if (bLegacy) Anim->Montage_JumpToSection(RPGAutoStow::Section, Desired);
			FOnMontageEnded End;
			End.BindUObject(this, &ThisClass::HandleStowMontageEnded);
			Anim->Montage_SetEndDelegate(End, Desired);
		}
		else if (GetOwner()->HasAuthority())
		{
			Presentation.CarryState = bDrawing ? ERPGWeaponCarryState::Drawn : ERPGWeaponCarryState::Stowed;
			if (bDrawing) ScheduleAutoStow(RPGAutoStow::IdleSeconds);
			GetOwner()->ForceNetUpdate();
		}
	}
	// Hand attachment persists through sheathing, and starts at the first frame of the draw half.
	const bool bDrawn = Presentation.CarryState != ERPGWeaponCarryState::Stowed;
	Weapon->ApplyCarryAttachment(*Mesh, bDrawn);
}

void URPGPlayerWeaponLoadoutComponent::HandleStowEvent(const FGameplayEventData*)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Presentation.CarryState != ERPGWeaponCarryState::Sheathing
		|| !PlayingStowMontage || !Presentation.ActiveWeapon || !Presentation.ActiveWeapon->bUseLegacyStowMontage) return;
	Presentation.CarryState = ERPGWeaponCarryState::Stowed;
	ApplyCarryPresentation();
	GetOwner()->ForceNetUpdate();
}

void URPGPlayerWeaponLoadoutComponent::HandleStowMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	if (PlayingStowMontage != Montage) return;
	PlayingStowMontage = nullptr;
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (Presentation.CarryState == ERPGWeaponCarryState::Drawing)
	{
		Presentation.CarryState = ERPGWeaponCarryState::Drawn;
		ApplyCarryPresentation();
		GetOwner()->ForceNetUpdate();
		ScheduleAutoStow(RPGAutoStow::IdleSeconds);
		return;
	}
	if (Presentation.CarryState != ERPGWeaponCarryState::Sheathing) return;
	Presentation.CarryState = bInterrupted ? ERPGWeaponCarryState::Drawn : ERPGWeaponCarryState::Stowed;
	ApplyCarryPresentation(); // Completion fallback for a montage with a missing/disabled notify.
	GetOwner()->ForceNetUpdate();
	if (bInterrupted) ScheduleAutoStow(0.25f);
}

void URPGPlayerWeaponLoadoutComponent::ReleaseAutoStow()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(AutoStowTimer);
	if (auto* ASC = EventASC.Get())
	{
		if (auto* Event = ASC->GenericGameplayEventCallbacks.Find(RPGAutoStow::EventTag())) Event->Remove(StowEventHandle);
	}
	EventASC.Reset();
	StowEventHandle.Reset();
	if (auto* Character = Cast<ACharacter>(GetOwner()))
		if (auto* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
		{
			auto* Previous = PlayingStowMontage.Get();
			PlayingStowMontage = nullptr;
			if (Previous) Anim->Montage_Stop(0.f, Previous);
		}
}
