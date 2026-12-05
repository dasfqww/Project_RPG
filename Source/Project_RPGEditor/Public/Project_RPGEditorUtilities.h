#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Project_RPGEditorUtilities.generated.h"

class UBlueprint;
class UEdGraphNode;
class UAnimSequence;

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

	/** Insert a cosmetic transition evaluator only on the existing unarmed pose branch. */
	UFUNCTION(BlueprintCallable, Category = "ProjectRPG|Editor|Animation")
	static bool AddUnarmedTransitionPoseNodes(UBlueprint* Blueprint, UAnimSequence* Fallback);
};
