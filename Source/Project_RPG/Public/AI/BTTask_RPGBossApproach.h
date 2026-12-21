#pragma once

#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "BTTask_RPGBossApproach.generated.h"

/** Chase the current threat until a ranged opener passes GAS or the melee approach finishes. */
UCLASS()
class PROJECT_RPG_API UBTTask_RPGBossApproach : public UBTTask_MoveTo
{
	GENERATED_BODY()
public:
	explicit UBTTask_RPGBossApproach(const FObjectInitializer& ObjectInitializer);
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

protected:
	virtual EBTNodeResult::Type PerformMoveTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

private:
	bool PrepareOpener(UBehaviorTreeComponent& OwnerComp) const;
};
