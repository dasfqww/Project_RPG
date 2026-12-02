#if WITH_DEV_AUTOMATION_TESTS

#include "AnimNotify/RPGAnimNotify_Footstep.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "SeepPool.h"
#include "Sound/SoundWave.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UObject/Package.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFootstepSurfaceSelectionTest,
	"ProjectRPG.Audio.Footsteps.SurfaceSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFootstepSurfaceSelectionTest::RunTest(const FString& Parameters)
{
	URPGFootstepAudioData* Data = NewObject<URPGFootstepAudioData>();
	USoundWave* Default = NewObject<USoundWave>(Data);
	USoundWave* Dirt = NewObject<USoundWave>(Data);
	USoundWave* Wood = NewObject<USoundWave>(Data);
	Data->DefaultSound = Default;
	Data->SurfaceSounds.FindOrAdd(SurfaceType2).Variants = { nullptr, Dirt };
	Data->SurfaceSounds.FindOrAdd(SurfaceType3).Variants = { Wood };
	Data->SurfaceSounds.FindOrAdd(SurfaceType4).Variants = { nullptr };
	TestEqual(TEXT("Default surface"), Data->ResolveSound(SurfaceType_Default), static_cast<USoundBase*>(Default));
	TestEqual(TEXT("Unmapped surface"), Data->ResolveSound(SurfaceType5), static_cast<USoundBase*>(Default));
	TestEqual(TEXT("Null variants fall back"), Data->ResolveSound(SurfaceType4), static_cast<USoundBase*>(Default));
	for (int32 Sample = 0; Sample < 8; ++Sample)
	{
		TestEqual(TEXT("Dirt ignores null variant"), Data->ResolveSound(SurfaceType2), static_cast<USoundBase*>(Dirt));
		TestEqual(TEXT("Wood is independent of dirt"), Data->ResolveSound(SurfaceType3), static_cast<USoundBase*>(Wood));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFootstepMinePoolTest,
	"ProjectRPG.Audio.Footsteps.MinePuddle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFootstepMinePoolTest::RunTest(const FString& Parameters)
{
	UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Environment/MineWater/M_SeepPool.M_SeepPool"));
	UPhysicalMaterial* Dirt = LoadObject<UPhysicalMaterial>(nullptr,
		TEXT("/Game/Assets/Physics/Footsteps/PM_Footstep_Dirt.PM_Footstep_Dirt"));
	if (!TestNotNull(TEXT("Mine water material"), Water) || !TestNotNull(TEXT("Dirt material"), Dirt)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false,
		MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()), GetTransientPackage());
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ASeepPool* Pool = World->SpawnActor<ASeepPool>(FVector(860, 350, 140), FRotator(0, 76, 0));
	AActor* Ground = World->SpawnActor<AActor>();
	if (TestNotNull(TEXT("Pool"), Pool) && TestNotNull(TEXT("Ground"), Ground))
	{
		UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(Ground);
		Ground->SetRootComponent(Floor);
		Floor->RegisterComponent();
		Pool->SurfaceSize = FVector2D(400, 120);
		Pool->SurfaceMaterial = Water;
		auto SurfaceAt = [&](const FVector& LocalFloor)
		{
			const FVector Point = Pool->GetActorTransform().TransformPosition(LocalFloor);
			FHitResult Hit(Ground, Floor, Point, FVector::UpVector);
			Hit.PhysMaterial = Dirt;
			return URPGAnimNotify_Footstep::ResolveContactSurface(Hit);
		};
		TestEqual(TEXT("Submerged contact on rotated long axis"), SurfaceAt(FVector(140, 0, -1.4)), SurfaceType7);
		TestEqual(TEXT("Dry ground beyond the narrow bank"), SurfaceAt(FVector(0, 56, -1.4)), SurfaceType2);
		TestEqual(TEXT("Dry corner of the water plane"), SurfaceAt(FVector(160, 42, -1.4)), SurfaceType2);
		TestEqual(TEXT("Board above the waterline"), SurfaceAt(FVector(0, 0, 8)), SurfaceType2);
		TestEqual(TEXT("Floor below the pool"), SurfaceAt(FVector(0, 0, -35)), SurfaceType2);
		Pool->SurfaceMaterial = nullptr;
		TestEqual(TEXT("Unconfigured pool uses the ground material"), SurfaceAt(FVector::ZeroVector), SurfaceType2);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFootstepFieldWaterTest,
	"ProjectRPG.Audio.Footsteps.FieldWater",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFootstepFieldWaterTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false,
		MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()), GetTransientPackage());
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	bool bLoaded = false;
	ULevelStreamingDynamic::LoadLevelInstance(World, TEXT("/Game/Maps/RegionTravel/L_Field"),
		FVector::ZeroVector, FRotator::ZeroRotator, bLoaded);
	World->FlushLevelStreaming();
	ACharacter* Character = World->SpawnActor<ACharacter>(FVector(0, 0, 100000), FRotator::ZeroRotator);
	if (TestTrue(TEXT("Field streamed"), bLoaded) && TestNotNull(TEXT("Character"), Character))
	{
		if (FPhysScene* Scene = World->GetPhysicsScene())
		{
			Scene->ProcessDeferredCreatePhysicsState();
			Scene->ProcessAsyncPhysicsStateJobs(true);
		}
		auto CheckStep = [&](const TCHAR* Label, const FVector& Foot, EPhysicalSurface Expected)
		{
			FHitResult Contact;
			if (TestTrue(FString::Printf(TEXT("%s walkable contact"), Label),
				URPGAnimNotify_Footstep::FindContact(*Character, Foot, Contact)))
			{
				TestEqual(Label, URPGAnimNotify_Footstep::ResolveContactSurface(Contact), Expected);
			}
		};
		CheckStep(TEXT("Lake bottom"), FVector(56700, -2020, -170), SurfaceType7);
		CheckStep(TEXT("Flowing riverbed"), FVector(53530, -2760, 119), SurfaceType7);
		CheckStep(TEXT("Exposed gravel bank"), FVector(53530, -2960, 206), SurfaceType4);
		CheckStep(TEXT("Grass beside the river"), FVector(53530, -2550, 210), SurfaceType5);

		FHitResult Riverbed;
		UPhysicalMaterial* Wood = LoadObject<UPhysicalMaterial>(nullptr,
			TEXT("/Game/Assets/Physics/Footsteps/PM_Footstep_Wood.PM_Footstep_Wood"));
		if (TestNotNull(TEXT("Wood surface"), Wood)
			&& URPGAnimNotify_Footstep::FindContact(*Character, FVector(53530, -2760, 119), Riverbed))
		{
			// Check a walkway above this river reach, and a low floor outside its footprint.
			Riverbed.PhysMaterial = Wood;
			Riverbed.ImpactPoint = FVector(53530, -2760, 192);
			TestEqual(TEXT("Walkway above the river"), URPGAnimNotify_Footstep::ResolveContactSurface(Riverbed), SurfaceType3);
			Riverbed.ImpactPoint = FVector(53530, -2320, 100);
			TestEqual(TEXT("Low floor beyond the bank"), URPGAnimNotify_Footstep::ResolveContactSurface(Riverbed), SurfaceType3);
		}
	}
	RPGTestWorld::Destroy(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFootstepTerrainContactTest,
	"ProjectRPG.Audio.Footsteps.TerrainContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFootstepTerrainContactTest::RunTest(const FString& Parameters)
{
	const auto* Data = LoadObject<URPGFootstepAudioData>(nullptr,
		TEXT("/Game/Assets/Sounds/Character/Footsteps/DA_PlayerFootstepAudio.DA_PlayerFootstepAudio"));
	UStaticMesh* Terrain = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Game/Maps/RegionTravel/SM_OutskirtsTerrain.SM_OutskirtsTerrain"));
	if (!TestNotNull(TEXT("Authored audio data"), Data) || !TestNotNull(TEXT("Field terrain"), Terrain))
	{
		return false;
	}
#if WITH_EDITOR
	const TArray<UStaticMesh*> Meshes = { Terrain };
	FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
#endif
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false,
		MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()), GetTransientPackage());
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	AActor* Ground = World->SpawnActor<AActor>();
	ACharacter* Character = World->SpawnActor<ACharacter>(FVector(0, 0, 100000), FRotator::ZeroRotator);
	if (TestNotNull(TEXT("Terrain actor"), Ground) && TestNotNull(TEXT("Character"), Character))
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Ground);
		Ground->SetRootComponent(Mesh);
		Ground->AddInstanceComponent(Mesh);
		Mesh->SetStaticMesh(Terrain);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionResponseToAllChannels(ECR_Block);
		Mesh->RegisterComponent();
		Mesh->UpdateBounds();
		// Finish deferred component registration just as it would complete during world ticks.
		if (FPhysScene* Scene = World->GetPhysicsScene())
		{
			Scene->ProcessDeferredCreatePhysicsState();
			Scene->ProcessAsyncPhysicsStateJobs(true);
		}
		const FBoxSphereBounds Bounds = Mesh->Bounds;
		TMap<TEnumAsByte<EPhysicalSurface>, FVector> Contacts;
		TMap<TEnumAsByte<EPhysicalSurface>, int32> ObservedSurfaces;
		int32 TraceHits = 0;
		AddInfo(FString::Printf(TEXT("Terrain bounds: %s extent %s, collision flag %d, physics state %d"),
			*Bounds.Origin.ToString(), *Bounds.BoxExtent.ToString(),
			Terrain->GetBodySetup() ? int32(Terrain->GetBodySetup()->CollisionTraceFlag) : -1,
			Mesh->IsPhysicsStateCreated()));
		for (const FStaticMaterial& Slot : Terrain->GetStaticMaterials())
		{
			const UPhysicalMaterial* Physical = Slot.MaterialInterface ? Slot.MaterialInterface->GetPhysicalMaterial() : nullptr;
			AddInfo(FString::Printf(TEXT("Terrain material %s: surface %d"), *GetNameSafe(Slot.MaterialInterface),
				int32(UPhysicalMaterial::DetermineSurfaceType(Physical))));
		}
		FCollisionQueryParams Query(SCENE_QUERY_STAT(RPGFootstepTerrainTest), true, Character);
		Query.bReturnPhysicalMaterial = true;
		Query.bReturnFaceIndex = true;
		// Sample the actual authored field mesh, including its stone road and grassy surroundings.
		for (int32 X = 0; X < 49 && Contacts.Num() < 2; ++X)
		{
			for (int32 Y = 0; Y < 49 && Contacts.Num() < 2; ++Y)
			{
				const FVector Center = Bounds.Origin + FVector((X / 48.0 * 2 - 1) * Bounds.BoxExtent.X,
					(Y / 48.0 * 2 - 1) * Bounds.BoxExtent.Y, 0);
				const FVector Vertical(0, 0, Bounds.BoxExtent.Z + 100);
				FHitResult Hit;
				if (World->LineTraceSingleByChannel(Hit, Center + Vertical, Center - Vertical, ECC_Pawn, Query))
				{
					if (TraceHits == 0)
					{
						AddInfo(FString::Printf(TEXT("First hit: %s, face %d, physical material %s"),
							*GetNameSafe(Hit.GetComponent()), Hit.FaceIndex, *GetNameSafe(Hit.PhysMaterial.Get())));
					}
					++TraceHits;
					const EPhysicalSurface Surface = URPGAnimNotify_Footstep::ResolveContactSurface(Hit);
					++ObservedSurfaces.FindOrAdd(Surface);
					if (Surface == SurfaceType1 || Surface == SurfaceType5)
					{
						const FVector Foot = Hit.ImpactPoint + FVector(0, 0, 10);
						FHitResult Contact;
						if (URPGAnimNotify_Footstep::FindContact(*Character, Foot, Contact)
							&& URPGAnimNotify_Footstep::ResolveContactSurface(Contact) == Surface)
						{
							Contacts.FindOrAdd(Surface, Foot);
						}
					}
				}
			}
		}
		AddInfo(FString::Printf(TEXT("Terrain long traces hit %d positions"), TraceHits));
		for (const auto& Entry : ObservedSurfaces)
		{
			AddInfo(FString::Printf(TEXT("Surface %d long trace hits: %d"), int32(Entry.Key.GetValue()), Entry.Value));
		}
		TestTrue(TEXT("Stone road is detected at the foot"), Contacts.Contains(SurfaceType1));
		TestTrue(TEXT("Grassy ground is detected at the foot"), Contacts.Contains(SurfaceType5));
		TestNotNull(TEXT("Stone has audio"), Data->ResolveSound(SurfaceType1));
		TestNotNull(TEXT("Grass has audio"), Data->ResolveSound(SurfaceType5));
		TestNotEqual(TEXT("Road and grass use distinct sound assets"), Data->ResolveSound(SurfaceType1), Data->ResolveSound(SurfaceType5));
		FHitResult NoGround;
		TestFalse(TEXT("Airborne foot cannot hit distant ground"), URPGAnimNotify_Footstep::FindContact(*Character,
			Bounds.Origin + FVector(0, 0, Bounds.BoxExtent.Z + 1000), NoGround));
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
