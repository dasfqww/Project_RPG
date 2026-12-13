#include "Project_RPGEditorUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "EditorValidatorSubsystem.h"
#include "Editor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_IfThenElse.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "AnimGraphNode_Base.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_SequenceEvaluator.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "EdGraph/EdGraphPin.h"

namespace
{
	bool IsWeaponLayerForActionAuthoring(const UBlueprint* Blueprint)
	{
		if (!IsValid(Blueprint)) return false;
		const FString Name = Blueprint->GetOutermost()->GetName();
		return Name == TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_Bow")
			|| Name == TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_Elementalist")
			|| Name == TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_SpearShield");
	}

	bool IsLocalDirectionalBlendSpace(const UBlendSpace* Profile)
	{
		return IsValid(Profile) && Profile->GetClass() == UBlendSpace::StaticClass()
			&& (Profile->GetOutermost()->GetName() == TEXT("/Game/LocalRPGAnimations/Bow/Directional/BS_BowDirectionalPack")
				|| Profile->GetOutermost()->GetName() == TEXT("/Game/LocalRPGAnimations/Elementalist/Directional/BS_ElementalistDirectionalPack")
				|| Profile->GetOutermost()->GetName() == TEXT("/Game/LocalRPGAnimations/SpearShield/Directional/BS_SpearShieldDirectionalPack"))
			&& Profile->GetBlendSamples().Num() == 36;
	}

	bool IsLocalCommonLocomotionBlendSpace(const UBlendSpace* Profile)
	{
		if (IsLocalDirectionalBlendSpace(Profile)) return true;
		if (!IsValid(Profile) || !Profile->IsA<UBlendSpace1D>()) return false;
		const FString Package = Profile->GetOutermost()->GetName();
		return (Package == TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack") && Profile->GetBlendSamples().Num() == 3)
			|| (Package == TEXT("/Game/LocalRPGAnimations/Common/Sprint/BS_UnarmedPackSprint") && Profile->GetBlendSamples().Num() == 4)
			|| (Package == TEXT("/Game/LocalRPGAnimations/GreatSword/BS_GreatSwordNormalPack") && Profile->GetBlendSamples().Num() == 4)
			|| (Package == TEXT("/Game/LocalRPGAnimations/Bow/BS_BowNormalPack") && Profile->GetBlendSamples().Num() == 4)
			|| (Package == TEXT("/Game/LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack") && Profile->GetBlendSamples().Num() == 4)
			|| (Package == TEXT("/Game/LocalRPGAnimations/SpearShield/BS_SpearShieldNormalPack") && Profile->GetBlendSamples().Num() == 4);
	}
}

bool UProject_RPGEditorUtilities::VerifyCommonLocomotionBlendSpace(UBlendSpace* Profile)
{
	if (!IsLocalCommonLocomotionBlendSpace(Profile)) return false;
	const auto& Samples = Profile->GetBlendSamples();
	const bool bDirectional = IsLocalDirectionalBlendSpace(Profile);
	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const FBlendSample& Sample = Samples[Index];
		if (!IsValid(Sample.Animation) || Sample.SampleValue.ContainsNaN()) return false;
		TArray<FBlendSampleData> Weights;
		int32 Cache = INDEX_NONE;
		if (!Profile->GetSamplesFromBlendInput(Sample.SampleValue, Weights, Cache, false)) return false;
		float ExpectedWeight = 0.f;
		for (const FBlendSampleData& Weight : Weights)
		{
			// Wrapped endpoints may resolve to the identical animation and rate on the opposite seam.
			if (Weight.SampleDataIndex == Index || (bDirectional && Samples.IsValidIndex(Weight.SampleDataIndex)
				&& Samples[Weight.SampleDataIndex].Animation == Sample.Animation
				&& FMath::IsNearlyEqual(Samples[Weight.SampleDataIndex].RateScale, Sample.RateScale)))
				ExpectedWeight += Weight.GetClampedWeight();
		}
		if (!FMath::IsNearlyEqual(ExpectedWeight, 1.f, .01f)) return false;
	}
	return true;
}

bool UProject_RPGEditorUtilities::RebuildCommonLocomotionBlendSpace(UBlendSpace* Profile)
{
	if (!IsLocalCommonLocomotionBlendSpace(Profile)) return false;
	Profile->Modify();
	Profile->ResampleData();
	Profile->MarkPackageDirty();
	return VerifyCommonLocomotionBlendSpace(Profile);
}

static bool InsertSequencePose(UBlueprint* Blueprint, UAnimSequence* Fallback, FName GraphName, FName OutputNode, FName InputPin, FName ExpectedOriginal)
{
	if (!Blueprint || !Fallback) return false;
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	UEdGraph* Graph = nullptr;
	for (UEdGraph* Candidate : Graphs)
	{
		if (Candidate && Candidate->GetFName() == GraphName)
		{
			if (Graph) return false;
			Graph = Candidate;
		}
	}
	if (!Graph || !Graph->GetSchema()) return false;
	UEdGraphNode* Output = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (Node && Node->GetFName() == OutputNode) Output = Node;
	}
	if (!Output) return false;
	UEdGraphPin* Input = Output->FindPin(InputPin, EGPD_Input);
	if (!Input || Input->LinkedTo.Num() != 1) return false;
	UEdGraphPin* OriginalPose = Input->LinkedTo[0];
	if (OriginalPose->GetOwningNode()->GetFName() != ExpectedOriginal) return false;

	Graph->Modify();
	Blueprint->Modify();
	FGraphNodeCreator<UAnimGraphNode_BlendListByBool> BlendCreator(*Graph);
	UAnimGraphNode_BlendListByBool* Blend = BlendCreator.CreateNode(false);
	Blend->NodePosX = Output->NodePosX - 350;
	Blend->NodePosY = Output->NodePosY + 250;
	BlendCreator.Finalize();
	FGraphNodeCreator<UAnimGraphNode_SequenceEvaluator> EvalCreator(*Graph);
	UAnimGraphNode_SequenceEvaluator* Eval = EvalCreator.CreateNode(false);
	Eval->NodePosX = Blend->NodePosX - 360;
	Eval->NodePosY = Blend->NodePosY + 220;
	static_cast<UAnimGraphNode_AssetPlayerBase*>(Eval)->SetAnimationAsset(Fallback);
	EvalCreator.Finalize();
	if (!UProject_RPGEditorUtilities::ExposeAnimationNodeInput(Eval, TEXT("Sequence")) || !UProject_RPGEditorUtilities::ExposeAnimationNodeInput(Eval, TEXT("ExplicitTime"))) return false;
	UEdGraphPin* TransitionPose = Eval->FindPin(TEXT("Pose"), EGPD_Output);
	UEdGraphPin* BlendPose = Blend->FindPin(TEXT("Pose"), EGPD_Output);
	UEdGraphPin* TruePose = Blend->FindPin(TEXT("BlendPose_0"), EGPD_Input);
	UEdGraphPin* FalsePose = Blend->FindPin(TEXT("BlendPose_1"), EGPD_Input);
	if (!TransitionPose || !BlendPose || !TruePose || !FalsePose) return false;
	Input->BreakAllPinLinks();
	const UEdGraphSchema* Schema = Graph->GetSchema();
	const bool bConnected = Schema->TryCreateConnection(OriginalPose, FalsePose)
		&& Schema->TryCreateConnection(TransitionPose, TruePose)
		&& Schema->TryCreateConnection(BlendPose, Input);
	if (bConnected) FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	return bConnected;
}

bool UProject_RPGEditorUtilities::AddUnarmedTransitionPoseNodes(UBlueprint* Blueprint, UAnimSequence* Fallback)
{
	return InsertSequencePose(Blueprint, Fallback, TEXT("AnimGraph"), TEXT("AnimGraphNode_BlendListByBool_0"),
		TEXT("BlendPose_1"), TEXT("AnimGraphNode_StateMachine_0"));
}

bool UProject_RPGEditorUtilities::AddBowWeaponJumpPose(UBlueprint* Blueprint, UAnimSequence* Fallback)
{
	if (!IsWeaponLayerForActionAuthoring(Blueprint)) return false;
	return InsertSequencePose(Blueprint, Fallback, TEXT("ArmedLocomotionState"), TEXT("AnimGraphNode_Root_0"),
		TEXT("Result"), TEXT("AnimGraphNode_BlendListByBool_0"));
}

bool UProject_RPGEditorUtilities::AddBowDirectionalPoseNodes(UBlueprint* Blueprint)
{
	if (!IsWeaponLayerForActionAuthoring(Blueprint)) return false;
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	UEdGraph* Graph = nullptr;
	for (UEdGraph* Candidate : Graphs)
	{
		if (Candidate && Candidate->GetFName() == TEXT("ArmedLocomotionState"))
		{
			if (Graph) return false;
			Graph = Candidate;
		}
	}
	if (!Graph || !Graph->GetSchema()) return false;
	UEdGraphNode* Root = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
		if (Node && Node->GetFName() == TEXT("AnimGraphNode_Root_0")) Root = Node;
	UEdGraphPin* Input = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
	if (!Input || Input->LinkedTo.Num() != 1) return false;
	UEdGraphPin* NormalPose = Input->LinkedTo[0];
	if (NormalPose->GetOwningNode()->GetFName() != TEXT("AnimGraphNode_BlendSpacePlayer_2")
		|| !Cast<UAnimGraphNode_BlendSpacePlayer>(NormalPose->GetOwningNode())) return false;
	Graph->Modify();
	Blueprint->Modify();
	FGraphNodeCreator<UAnimGraphNode_BlendListByBool> BlendCreator(*Graph);
	UAnimGraphNode_BlendListByBool* Blend = BlendCreator.CreateNode(false);
	Blend->NodePosX = Root->NodePosX - 300;
	Blend->NodePosY = Root->NodePosY;
	BlendCreator.Finalize();
	FGraphNodeCreator<UAnimGraphNode_BlendSpacePlayer> DirectionalCreator(*Graph);
	UAnimGraphNode_BlendSpacePlayer* Directional = DirectionalCreator.CreateNode(false);
	Directional->NodePosX = Blend->NodePosX - 340;
	Directional->NodePosY = Blend->NodePosY - 300;
	// No default asset: the dynamic input keeps both axes visible, and public
	// Blueprints never reference a local licensed or sword-family asset.
	DirectionalCreator.Finalize();
	if (!ExposeAnimationNodeInput(Directional, TEXT("BlendSpace"))
		|| !ExposeAnimationNodeInput(Directional, TEXT("X")) || !ExposeAnimationNodeInput(Directional, TEXT("Y"))) return false;
	UEdGraphPin* TruePose = Blend->FindPin(TEXT("BlendPose_0"), EGPD_Input);
	UEdGraphPin* FalsePose = Blend->FindPin(TEXT("BlendPose_1"), EGPD_Input);
	UEdGraphPin* DirectionalPose = Directional->FindPin(TEXT("Pose"), EGPD_Output);
	UEdGraphPin* BlendPose = Blend->FindPin(TEXT("Pose"), EGPD_Output);
	if (!TruePose || !FalsePose || !DirectionalPose || !BlendPose) return false;
	for (const FName PinName : { FName(TEXT("BlendTime_0")), FName(TEXT("BlendTime_1")) })
		if (UEdGraphPin* Time = Blend->FindPin(PinName, EGPD_Input)) Time->DefaultValue = TEXT("0.1");
	Input->BreakAllPinLinks();
	const UEdGraphSchema* Schema = Graph->GetSchema();
	const bool bConnected = Schema->TryCreateConnection(NormalPose, FalsePose)
		&& Schema->TryCreateConnection(DirectionalPose, TruePose)
		&& Schema->TryCreateConnection(BlendPose, Input);
	if (bConnected) FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	return bConnected;
}

bool UProject_RPGEditorUtilities::ExposeAnimationNodeInput(UEdGraphNode* Node, FName PropertyName)
{
	UAnimGraphNode_Base* AnimNode = Cast<UAnimGraphNode_Base>(Node);
	if (!AnimNode || PropertyName.IsNone()) return false;
	if (AnimNode->FindPin(PropertyName, EGPD_Input)) return true;
	const int32 Index = AnimNode->ShowPinForProperties.IndexOfByPredicate([PropertyName](const FOptionalPinFromProperty& Option)
	{
		return Option.PropertyName == PropertyName && Option.bCanToggleVisibility;
	});
	if (Index == INDEX_NONE) return false;
	AnimNode->Modify();
	AnimNode->SetPinVisibility(true, Index);
	return AnimNode->FindPin(PropertyName, EGPD_Input) != nullptr;
}

void UProject_RPGEditorUtilities::CompileAllBlueprintsInPath(FString Path)
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	TArray<FAssetData> AssetDataList;
	AssetRegistryModule.Get().GetAssetsByPath(*Path, AssetDataList, true);

	for (const FAssetData& AssetData : AssetDataList)
	{
		if (UBlueprint* BP = Cast<UBlueprint>(AssetData.GetAsset()))
		{
			FKismetEditorUtilities::CompileBlueprint(BP);
		}
	}
}

void UProject_RPGEditorUtilities::RunAllValidations()
{
	if (!GEditor) return;

	TArray<FAssetData> AllAssets;
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	AssetRegistryModule.Get().GetAssetsByPath(TEXT("/Game"), AllAssets, true);

	if (AllAssets.Num() > 0)
	{
		UEditorValidatorSubsystem* ValidationSubsystem = GEditor->GetEditorSubsystem<UEditorValidatorSubsystem>();
		if (ValidationSubsystem)
		{
			FValidateAssetsSettings Settings;
			FValidateAssetsResults Results;
			ValidationSubsystem->ValidateAssetsWithSettings(AllAssets, Settings, Results);
		}
	}
}

bool UProject_RPGEditorUtilities::ConfigureNPCMeleeHitReactionBranch(UBlueprint* Blueprint)
{
	if (!Blueprint || Blueprint->GetPathName() !=
		TEXT("/Game/Blueprints/Character/Shared/GameplayAbility/GA_NPC_MeleeAttack_Base.GA_NPC_MeleeAttack_Base")) return false;
	UEdGraph* Graph = nullptr;
	for (UEdGraph* Candidate : Blueprint->FunctionGraphs)
		if (Candidate && Candidate->GetFName() == TEXT("HandleApplyDamage")) Graph = Candidate;
	if (!Graph) return false;
	UK2Node_CallFunction* Apply = nullptr;
	UK2Node_CallFunction* Send = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		auto* Call = Cast<UK2Node_CallFunction>(Node);
		if (!Call) continue;
		if (Call->FunctionReference.GetMemberName() == TEXT("BP_ApplyEffectSpecHandleToTarget"))
		{
			if (Apply) return false;
			Apply = Call;
		}
		if (Call->FunctionReference.GetMemberName() == TEXT("SendGameplayEventToActor"))
		{
			if (Send) return false;
			Send = Call;
		}
	}
	if (!Apply || !Send) return false;
	Blueprint->Modify();
	Graph->Modify();
	Apply->ReconstructNode();
	UEdGraphPin* Condition = Apply->FindPin(TEXT("bOutUseLegacyHitReaction"), EGPD_Output);
	UEdGraphPin* SendExec = Send->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input);
	if (!Condition || !SendExec || SendExec->LinkedTo.Num() != 1) return false;
	// Idempotent when rerunning the editor script on the migrated package.
	if (auto* Existing = Cast<UK2Node_IfThenElse>(SendExec->LinkedTo[0]->GetOwningNode()))
		return Existing->GetConditionPin()->LinkedTo.Contains(Condition)
			&& Existing->GetElsePin()->LinkedTo.IsEmpty();
	UEdGraphPin* Previous = SendExec->LinkedTo[0];
	const UEdGraphSchema_K2* Schema = Cast<UEdGraphSchema_K2>(Graph->GetSchema());
	if (!Schema || Previous->Direction != EGPD_Output || Previous->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) return false;
	auto* Branch = NewObject<UK2Node_IfThenElse>(Graph);
	Graph->AddNode(Branch, false, false);
	Branch->CreateNewGuid();
	Branch->PostPlacedNewNode();
	Branch->AllocateDefaultPins();
	Branch->NodePosX = Send->NodePosX - 220;
	Branch->NodePosY = Send->NodePosY;
	Previous->BreakLinkTo(SendExec);
	if (!Schema->TryCreateConnection(Previous, Branch->GetExecPin())
		|| !Schema->TryCreateConnection(Condition, Branch->GetConditionPin())
		|| !Schema->TryCreateConnection(Branch->GetThenPin(), SendExec)) return false;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}
