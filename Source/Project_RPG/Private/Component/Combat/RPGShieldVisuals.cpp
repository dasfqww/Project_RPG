#include "Component/Combat/RPGShieldComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float ShatterSeconds = .55f;
const FName DirectionParams[] = { TEXT("HitDirection0"), TEXT("HitDirection1"), TEXT("HitDirection2") };
const FName TimeParams[] = { TEXT("HitTime0"), TEXT("HitTime1"), TEXT("HitTime2") };
}

void URPGShieldComponent::LoadVisualAssets()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Magic(TEXT("/Game/Effects/Shields/M_ArcaneShield"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Holy(TEXT("/Game/Effects/Shields/M_HolyShield"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glyph(TEXT("/Game/Effects/Shields/M_HolySeal"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Shards(TEXT("/Game/Effects/Shields/NS_HolyShieldShards"));
	SphereAsset = Sphere.Object;
	PlaneAsset = Plane.Object;
	ArcaneMaterial = Magic.Object;
	HolyMaterial = Holy.Object;
	SealMaterial = Glyph.Object;
	HolyShards = Shards.Object;
}

FVector URPGShieldComponent::GetShieldRadii() const
{
	const auto* Capsule = Cast<UCapsuleComponent>(GetOwner()->GetRootComponent());
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.f;
	const float Width = Capsule ? FMath::Max(HalfHeight * .82f, Capsule->GetScaledCapsuleRadius() + 22.f) : 75.f;
	return FVector(Width, Width, HalfHeight + 5.f);
}

FVector URPGShieldComponent::GetHitDirection(const FHitResult* Hit, const AActor* DamageSource) const
{
	const AActor* Owner = GetOwner();
	FVector Offset = FVector::ZeroVector;
	if (Hit && Hit->GetActor() == Owner && !Hit->ImpactPoint.ContainsNaN())
	{
		Offset = Hit->ImpactPoint - Owner->GetActorLocation();
		if (Offset.IsNearlyZero()) Offset = Hit->ImpactNormal;
	}
	if (Offset.IsNearlyZero() && IsValid(DamageSource))
	{
		Offset = DamageSource->GetActorLocation() - Owner->GetActorLocation();
	}
	const FVector Local = Owner->GetActorQuat().UnrotateVector(Offset) / GetShieldRadii();
	return Local.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
}

void URPGShieldComponent::ShowShell(const ERPGShieldStyle Style, const float StartedAt)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent() || !GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	if (Shell && Style == RenderedStyle && StartedAt == RenderedStart) return;
	RemoveVisuals();

	const FVector Radii = GetShieldRadii();
	const float Now = GetWorld()->GetTimeSeconds();
	const auto* GameState = GetWorld()->GetGameState();
	const float Age = FMath::Max(0.f, (GameState ? GameState->GetServerWorldTimeSeconds() : Now) - StartedAt);

	auto CreateSurface = [&](UStaticMesh* Mesh, UMaterialInterface* Material, FVector Scale, float OffsetZ)
	{
		auto* Surface = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		Surface->SetMobility(EComponentMobility::Movable);
		Surface->SetupAttachment(Owner->GetRootComponent());
		Surface->SetAbsolute(false, false, true);
		Surface->SetRelativeScale3D(Scale);
		const FVector OffsetWorld = Owner->GetActorUpVector() * OffsetZ;
		Surface->SetRelativeLocation(Owner->GetActorTransform().InverseTransformVector(OffsetWorld));
		Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Surface->SetGenerateOverlapEvents(false);
		Surface->SetCanEverAffectNavigation(false);
		Surface->SetCastShadow(false);
		Surface->bReceivesDecals = false;
		Surface->SetStaticMesh(Mesh);
		Surface->SetMaterial(0, Material);
		Surface->RegisterComponent();
		return Surface;
	};

	Shell = CreateSurface(SphereAsset, Style == ERPGShieldStyle::Holy ? HolyMaterial : ArcaneMaterial, Radii / 50.f, 0.f);
	ShellMaterial = Shell->CreateDynamicMaterialInstance(0);
	if (ShellMaterial) ShellMaterial->SetScalarParameterValue(TEXT("StartTime"), Now - Age);
	if (Style == ERPGShieldStyle::Holy)
	{
		Seal = CreateSurface(PlaneAsset, SealMaterial, FVector(Radii.X / 50.f, Radii.Y / 50.f, 1.f), 6.5f - Radii.Z);
		if (auto* Material = Seal->CreateDynamicMaterialInstance(0))
			Material->SetScalarParameterValue(TEXT("StartTime"), Now - Age);
	}
	RenderedStyle = Style;
	RenderedStart = StartedAt;
}

void URPGShieldComponent::RemoveVisuals()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ShatterTimer);
	if (Shell) Shell->DestroyComponent();
	if (Seal) Seal->DestroyComponent();
	Shell = nullptr;
	Seal = nullptr;
	ShellMaterial = nullptr;
	RenderedStart = -1.f;
	NextRipple = 0;
}

void URPGShieldComponent::OnRep_Appearance()
{
	if (!GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	if (Appearance.bActive)
	{
		if (GetWorld()->GetTimerManager().IsTimerActive(ShatterTimer)) RemoveVisuals();
		ShowShell(Appearance.Style, Appearance.StartedAt);
	}
	else if (!GetWorld()->GetTimerManager().IsTimerActive(ShatterTimer))
	{
		RemoveVisuals();
	}
}

void URPGShieldComponent::MulticastShieldHit_Implementation(ERPGShieldStyle Style, FVector_NetQuantizeNormal Direction,
	bool bShattered, float StartedAt)
{
	if (!GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	if (Appearance.bActive && (Appearance.StartedAt > StartedAt ||
		(Appearance.StartedAt == StartedAt && Appearance.Style != Style))) return;
	if (bShattered) ShowShell(Style, StartedAt);
	if (!ShellMaterial || RenderedStyle != Style || RenderedStart != StartedAt) return;

	const float Now = GetWorld()->GetTimeSeconds();
	ShellMaterial->SetVectorParameterValue(DirectionParams[NextRipple], FLinearColor(Direction.X, Direction.Y, Direction.Z));
	ShellMaterial->SetScalarParameterValue(TimeParams[NextRipple], Now);
	NextRipple = (NextRipple + 1) % UE_ARRAY_COUNT(TimeParams);
	if (bShattered)
	{
		ShellMaterial->SetScalarParameterValue(TEXT("BreakTime"), Now);
		if (Seal) Seal->SetVisibility(false);
		if (Style == ERPGShieldStyle::Holy && HolyShards)
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, HolyShards, GetOwner()->GetActorLocation(), FRotator::ZeroRotator,
				GetShieldRadii() / 90.f);
		GetWorld()->GetTimerManager().SetTimer(ShatterTimer, this, &ThisClass::RemoveVisuals, ShatterSeconds, false);
	}
}
