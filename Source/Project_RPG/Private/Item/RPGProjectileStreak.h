#pragma once

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace RPGProjectileStreak
{
	// Constructor only. Crossed strips keep the tail visible from above and from
	// the side. They share the projectile transform, with no independent flight.
	inline void Create(UObject& Owner, USceneComponent& Origin, UMaterialInterface* Material,
		float Length, float Width, float Lead)
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
		if (!Plane.Succeeded() || !Material) return;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			auto* Strip = Owner.CreateDefaultSubobject<UStaticMeshComponent>(Index ? TEXT("VerticalTrail") : TEXT("HorizontalTrail"));
			Strip->SetupAttachment(&Origin);
			Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Strip->SetCanEverAffectNavigation(false);
			Strip->SetGenerateOverlapEvents(false);
			Strip->SetCastShadow(false);
			Strip->bReceivesDecals = false;
			Strip->SetStaticMesh(Plane.Object);
			Strip->SetMaterial(0, Material);
			Strip->SetRelativeLocationAndRotation(FVector(Lead - Length * .5f, 0, 0), FRotator(0, 0, Index * 90.f));
			Strip->SetRelativeScale3D(FVector(Length / 100.f, Width / 100.f, 1.f));
		}
	}
}
