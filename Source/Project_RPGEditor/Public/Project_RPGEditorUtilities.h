#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Project_RPGEditorUtilities.generated.h"

class UBlueprint;
class UEdGraphNode;
class UAnimSequence;
class UBlendSpace;

UCLASS()
class UProject_RPGEditorUtilities : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 특정 경로의 모든 블루프린트를 강제로 다시 컴파일합니다. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor")
	static void CompileAllBlueprintsInPath(FString Path);

	/** 프로젝트 내의 모든 데이터 검증(Validation)을 실행합니다. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor")
	static void RunAllValidations();

	/** Upgrade the audited NPC melee success branch without removing its other hit effects. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor")
	static bool ConfigureNPCMeleeHitReactionBranch(UBlueprint* Blueprint);

	/** Use the AnimGraph editor's supported pin-visibility/reconstruction path. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool ExposeAnimationNodeInput(UEdGraphNode* Node, FName PropertyName);

	/** Add the weapon jump evaluator to the Bow directional graph. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool AddBowWeaponJumpPose(UBlueprint* Blueprint, UAnimSequence* Fallback);

	/** Insert a cosmetic transition evaluator only on the existing unarmed pose branch. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool AddUnarmedTransitionPoseNodes(UBlueprint* Blueprint, UAnimSequence* Fallback);

	/** Add an independent optional 2D branch to the existing Bow family graph. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool AddBowDirectionalPoseNodes(UBlueprint* Blueprint);

	/** Read-only check of the serialized runtime interpolation at every local gait sample. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool VerifyCommonLocomotionBlendSpace(UBlendSpace* Profile);

	/** Rebuild UE's runtime 1D segments or 2D triangulation after scripted local profile changes. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool RebuildCommonLocomotionBlendSpace(UBlendSpace* Profile);
};
