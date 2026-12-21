#include "Component/Combat/RPGCombatControlComponent.h"

#include "AI/RPGBossAIComponent.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"

// Only allocated while this component owns the visual simulation.
struct FRPGAirborneDeathPlayback
{
	TWeakObjectPtr<USkeletalMeshComponent> Mesh;
	FTransform RelativeTransform;
	FCollisionResponseContainer Responses;
	FName Profile;
	ECollisionEnabled::Type Collision;
	ECollisionChannel ObjectType;
	bool bGravity;
	bool bAddedAsset;

	void Restore() const
	{
		auto* Component = Mesh.Get();
		if (!Component || !Component->IsRegistered()) return;
		Component->SetSimulatePhysics(false);
		if (bAddedAsset) Component->SetPhysicsAsset(nullptr);
		Component->SetEnableGravity(bGravity);
		Component->SetCollisionProfileName(Profile);
		Component->SetCollisionObjectType(ObjectType);
		Component->SetCollisionResponseToChannels(Responses);
		Component->SetCollisionEnabled(Collision);
		Component->SetRelativeTransform(RelativeTransform, false, nullptr, ETeleportType::TeleportPhysics);
	}
};

FRPGAirborneDeath URPGCombatControlComponent::CaptureAirborneDeath(const FGameplayEffectContextHandle& Context) const
{
	const auto* NPC = Cast<ARPGNonPlayerCharacter>(GetOwner());
	const auto* Movement = NPC ? NPC->GetCharacterMovement() : nullptr;
	if (!Movement || !NPC->HasAuthority() || NPC->FindComponentByClass<URPGBossAIComponent>()
		|| AirborneState.Phase != ERPGAirbornePhase::Airborne || !Movement->IsFalling() || !bAirborneHasMoved)
	{
		return {};
	}

	// Keep the vertical momentum, including a negative velocity after the apex.
	// The killing blow adds a bounded horizontal kick, never a second launch.
	FVector Velocity = Movement->Velocity;
	if (const AActor* Source = Context.GetEffectCauser(); IsValid(Source) && Source != NPC)
	{
		Velocity += (NPC->GetActorLocation() - Source->GetActorLocation()).GetSafeNormal2D() * 180.f;
	}
	if (Velocity.ContainsNaN()) return {};
	FRPGAirborneDeath Result;
	Result.ExecutionId = AirborneState.ExecutionId;
	Result.Velocity = Velocity.GetClampedToMaxSize(2400.f);
	return Result;
}

void URPGCombatControlComponent::PublishAirborneDeath(const FRPGAirborneDeath& Death)
{
	if (bEnding || !GetOwner()->HasAuthority() || Death.ExecutionId != AirborneState.ExecutionId
		|| AirborneDeath.ExecutionId != 0) return;
	AirborneDeath = Death;
	GetOwner()->ForceNetUpdate();
	OnRep_AirborneDeath();
}

void URPGCombatControlComponent::OnRep_AirborneDeath()
{
	if (!AirborneDeath.ExecutionId)
	{
		ResetAirborneDeath();
		return;
	}
	if (bEnding || AirborneDeathPlayback || GetNetMode() == NM_DedicatedServer) return;
	auto* NPC = Cast<ARPGNonPlayerCharacter>(GetOwner());
	auto* Mesh = NPC ? NPC->GetMesh() : nullptr;
	const auto* Skin = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Skin || !Mesh->IsRegistered() || Mesh->IsAnySimulatingPhysics()) return;

	UPhysicsAsset* Physics = Mesh->GetPhysicsAsset();
	if (!Physics)
	{
		static const FName Guardian(TEXT("SK_Gruntling_Guardian"));
		static const FName Glacer(TEXT("SK_Gruntling_Glacer"));
		if (Skin->GetFName() == Guardian) Physics = GuardianDeathPhysics;
		else if (Skin->GetFName() == Glacer) Physics = GlacerDeathPhysics;
	}
	if (!Physics || Physics->SkeletalBodySetups.Num() < 2 || Physics->ConstraintSetup.IsEmpty()) return;

	// Keep the original mesh and animation instance. The death ability still owns
	// its montage completion, loot, dissolve and destruction on the authority.
	AirborneDeathPlayback = MakeShared<FRPGAirborneDeathPlayback>();
	auto& Previous = *AirborneDeathPlayback;
	Previous.Mesh = Mesh;
	Previous.RelativeTransform = Mesh->GetRelativeTransform();
	Previous.Collision = Mesh->GetCollisionEnabled();
	Previous.Responses = Mesh->GetCollisionResponseToChannels();
	Previous.ObjectType = Mesh->GetCollisionObjectType();
	Previous.Profile = Mesh->GetCollisionProfileName();
	Previous.bGravity = Mesh->IsGravityEnabled();
	Previous.bAddedAsset = !Mesh->GetPhysicsAsset();

	Mesh->SetCollisionObjectType(ECC_PhysicsBody);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	if (Previous.bAddedAsset) Mesh->SetPhysicsAsset(Physics);
	Mesh->SetEnableGravity(true);
	Mesh->SetSimulatePhysics(true);
	if (!Mesh->IsSimulatingPhysics())
	{
		// A listen host's local failure must not cancel the snapshot for peers.
		auto Failed = MoveTemp(AirborneDeathPlayback);
		Failed->Restore();
		return;
	}
	Mesh->SetAllPhysicsLinearVelocity(AirborneDeath.Velocity);
	Mesh->WakeAllRigidBodies();
}

void URPGCombatControlComponent::ResetAirborneDeath()
{
	if (GetOwner() && GetOwner()->HasAuthority()) AirborneDeath = {};
	auto Previous = MoveTemp(AirborneDeathPlayback);
	if (Previous) Previous->Restore();
}
