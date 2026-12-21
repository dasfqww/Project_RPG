// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTask_RotateToFaceTarget.h"
#include "Combat/RPGCombatControlTypes.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "AIController.h"
#include "Engine/World.h"

UBTTask_RotateToFaceTarget::UBTTask_RotateToFaceTarget()
{
	NodeName = TEXT("Native Rotate to Face Target Actor");
	AnglePrecision = 10.f;
	RotationInterpSpeed = 5.f;

	bNotifyTick = true;
	bNotifyTaskFinished = true;
	bCreateNodeInstance = false;

	INIT_TASK_NODE_NOTIFY_FLAGS();

	InTargetToFaceKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(ThisClass, InTargetToFaceKey), AActor::StaticClass());
}

void UBTTask_RotateToFaceTarget::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (UBlackboardData* BBAsset=GetBlackboardAsset())
	{
		InTargetToFaceKey.ResolveSelectedKey(*BBAsset);
	}


}

uint16 UBTTask_RotateToFaceTarget::GetInstanceMemorySize() const
{
	return sizeof(FRotateToFaceTargetTaskMemory);
}

FString UBTTask_RotateToFaceTarget::GetStaticDescription() const
{
	const FString KeyDescription = InTargetToFaceKey.SelectedKeyName.ToString();

	return FString::Printf(TEXT("Smoothly rotates to face %s Key until the angle precision: %s is reached"), 
		*KeyDescription, *FString::SanitizeFloat(AnglePrecision));
}

EBTNodeResult::Type UBTTask_RotateToFaceTarget::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	APawn* OwningPawn = OwnerComp.GetAIOwner() ? OwnerComp.GetAIOwner()->GetPawn() : nullptr;
	if (!Blackboard || !IsValid(OwningPawn) || !FMath::IsFinite(TimeoutSeconds) || TimeoutSeconds <= 0.f)
	{
		return EBTNodeResult::Failed;
	}
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(InTargetToFaceKey.SelectedKeyName));

	FRotateToFaceTargetTaskMemory* Memory = CastInstanceNodeMemory<FRotateToFaceTargetTaskMemory>(NodeMemory);
	check(Memory);

	Memory->OwningPawn = OwningPawn;
	Memory->TargetActor = TargetActor;
	Memory->Deadline = OwningPawn->GetWorld()->GetTimeSeconds() + TimeoutSeconds;

	if (!Memory->IsValid() || RPGCombatControl::IsActionBlocked(Memory->OwningPawn.Get()))
	{
		return EBTNodeResult::Failed;
	}

	if (HasReachedAnglePrecision(OwningPawn, TargetActor))
	{
		Memory->Reset();
		return EBTNodeResult::Succeeded;
	}

	return EBTNodeResult::InProgress;
}

void UBTTask_RotateToFaceTarget::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	FRotateToFaceTargetTaskMemory* Memory = CastInstanceNodeMemory<FRotateToFaceTargetTaskMemory>(NodeMemory);

	// Facing is still preparation. Follow a replacement target without extending the timeout.
	const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	Memory->TargetActor = Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(InTargetToFaceKey.SelectedKeyName)) : nullptr;
	if (!Memory->IsValid() || !OwnerComp.GetAIOwner() || OwnerComp.GetAIOwner()->GetPawn() != Memory->OwningPawn.Get() ||
		OwnerComp.GetWorld()->GetTimeSeconds() >= Memory->Deadline || RPGCombatControl::IsActionBlocked(Memory->OwningPawn.Get()))
	{
		Memory->Reset();
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (HasReachedAnglePrecision(Memory->OwningPawn.Get(), Memory->TargetActor.Get()))
	{
		Memory->Reset();
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
	else
	{
		const FVector Offset = Memory->TargetActor->GetActorLocation() - Memory->OwningPawn->GetActorLocation();
		const FRotator Current = Memory->OwningPawn->GetActorRotation();
		const FRotator Desired(Current.Pitch, Offset.Rotation().Yaw, Current.Roll);
		Memory->OwningPawn->SetActorRotation(FMath::RInterpTo(Current, Desired, DeltaSeconds, RotationInterpSpeed));
	}
}

bool UBTTask_RotateToFaceTarget::HasReachedAnglePrecision(APawn* QueryPawn, AActor* TargetActor) const
{
	const FVector Offset = TargetActor->GetActorLocation() - QueryPawn->GetActorLocation();
	return Offset.SizeSquared2D() <= UE_SMALL_NUMBER ||
		FMath::Abs(FMath::FindDeltaAngleDegrees(QueryPawn->GetActorRotation().Yaw, Offset.Rotation().Yaw)) <= AnglePrecision;
}
