#include "AI/BTTask_RPGBossApproach.h"

#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossPatternExecutor.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"

UBTTask_RPGBossApproach::UBTTask_RPGBossApproach(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NodeName = TEXT("Approach Boss Target");
	bObserveBlackboardValue = true;
	bReachTestIncludesAgentRadius = false;
	bReachTestIncludesGoalRadius = false;
	AcceptableRadius = 180.f;
	bNotifyTick = true;
	bTickIntervals = true;
}

bool UBTTask_RPGBossApproach::PrepareOpener(UBehaviorTreeComponent& OwnerComp) const
{
	const auto* AI = OwnerComp.GetAIOwner();
	const APawn* Pawn = AI ? AI->GetPawn() : nullptr;
	const auto* Boss = Pawn && Pawn->HasAuthority() ? Pawn->FindComponentByClass<URPGBossAIComponent>() : nullptr;
	const auto* Board = OwnerComp.GetBlackboardComponent();
	APawn* Target = Board ? Cast<APawn>(Board->GetValueAsObject(BlackboardKey.SelectedKeyName)) : nullptr;
	return Boss && Boss->GetPatternExecutor()->PrepareApproach(Target);
}

EBTNodeResult::Type UBTTask_RPGBossApproach::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	SetNextTickTime(NodeMemory, .1f);
	return Super::ExecuteTask(OwnerComp, NodeMemory);
}

EBTNodeResult::Type UBTTask_RPGBossApproach::PerformMoveTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	// MoveTo calls this both on entry and when its Blackboard observer sees a new goal.
	// The target decorator cannot abort the whole branch once a combo has started.
	const auto* Board = OwnerComp.GetBlackboardComponent();
	const bool bHasGoal = Board && IsValid(Cast<APawn>(Board->GetValueAsObject(BlackboardKey.SelectedKeyName)));
	if (bHasGoal && !PrepareOpener(OwnerComp)) return Super::PerformMoveTask(OwnerComp, NodeMemory);
	Super::AbortTask(OwnerComp, NodeMemory);
	return bHasGoal ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}

void UBTTask_RPGBossApproach::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	if (!PrepareOpener(OwnerComp))
	{
		SetNextTickTime(NodeMemory, .1f);
		return;
	}
	// Cancel only this node's path request. MoveTo disables its task-finish observer during abort.
	Super::AbortTask(OwnerComp, NodeMemory);
	FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
}
