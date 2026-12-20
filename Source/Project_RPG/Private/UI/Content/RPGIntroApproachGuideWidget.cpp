#include "UI/Content/RPGIntroApproachGuideWidget.h"

#include "Component/Progression/RPGIntroApproachObjectiveComponent.h"
#include "Component/UI/QuickSlotComponent.h"
#include "Progression/RPGClassTutorial.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Controller/RPGPlayerController.h"
#include "GameFramework/Pawn.h"
#include "RPGGameplayTags.h"
#include "Skill/QuickSlot/RPGQuickSlotInputBindings.h"

#define LOCTEXT_NAMESPACE "RPGIntroApproachGuideWidget"

const TCHAR* URPGIntroApproachGuideWidget::GetPracticeContentId() const { return TEXT("Progression.Intro1"); }

bool URPGIntroApproachGuideWidget::HasActiveProgress(const APawn* Pawn) const
{
	const auto* Objectives = IsValid(Pawn) ? Pawn->FindComponentByClass<URPGIntroApproachObjectiveComponent>() : nullptr;
	return IsValid(Objectives) && Objectives->IsRegistered() && !Objectives->IsBeingDestroyed()
		&& Objectives->GetApproachProgress().bActive;
}

FText URPGIntroApproachGuideWidget::ReadStepHint(int32 Step, const ARPGPlayerController& Controller) const
{
	if (Step == 0) return LOCTEXT("Start", "파란 01 출발 표시 위로 이동해 주세요.");
	const auto* Tutorial = FRPGClassTutorial::ForGuide(GetDisplayedPawn());
	if (!Tutorial) return FText::GetEmpty();
	const FGameplayTag Skill = Step == 1 ? Tutorial->MovementSkill : Tutorial->AreaPracticeSkill;
	const auto* Pawn = GetDisplayedPawn();
	const auto* Slots = Pawn ? Pawn->FindComponentByClass<UQuickSlotComponent>() : nullptr;
	FText Key;
	bool bSlotted = false;
	if (Slots)
		for (int32 Index = 0; Index < Slots->GetMaxSkillSlots(); ++Index)
		{
			const auto* Content = Slots->GetSkillSlotContent(Index);
			if (Content && Content->AbilityTag == Skill)
			{
				bSlotted = true;
				Key = FRPGQuickSlotInputBindings::ReadKeyLabel(&Controller, true, Index);
				break;
			}
		}
	if (!bSlotted)
		return FText::Format(LOCTEXT("SkillMissing", "로비에서 {0} 스킬을 편성·저장한 뒤 다시 입장해 주세요."),
			Step == 1 ? Tutorial->MovementLabel : Tutorial->PracticeLabel);
	if (Step == 1 && Tutorial->bEvadeBeforeMovementSkill)
	{
		const auto* Objectives = Pawn->FindComponentByClass<URPGIntroApproachObjectiveComponent>();
		if (!Objectives) return FText::GetEmpty();
		if (!Objectives->GetApproachProgress().bEvadedIntoApproach)
		{
			const FKey Roll = Controller.GetCurrentKeyForTag(RPGGameplayTags::InputTag_Roll);
			return Roll.IsValid() ? FText::Format(LOCTEXT("RollIntoZone", "02 접근 표시 밖에서 안쪽으로 [{0}] 회피를 사용하세요. 1m 이상 이동해 안에서 마친 뒤 {1}을 시전하세요."),
				Roll.GetDisplayName(false), Tutorial->MovementLabel)
				: LOCTEXT("RollKeyMissing", "입력 설정에서 회피 키를 확인해 주세요.");
		}
	}
	if (Key.IsEmpty()) return LOCTEXT("KeyMissing", "입력 설정에서 현재 스킬 슬롯의 키를 확인해 주세요.");
	if (Step == 1) return FText::Format(Tutorial->MovementHint, Key);
	return FText::Format(LOCTEXT("AttackSkill", "03 공격 표시 안에서 [{0}] {1} 스킬을 사용하세요. 시작과 정상 종료가 모두 표시 안이어야 합니다."), Key, Tutorial->PracticeLabel);
}

void URPGIntroApproachGuideWidget::ShowCurrentProgress(const ARPGPlayerController& Controller)
{
	const auto* Pawn = GetDisplayedPawn();
	const auto* Objectives = Pawn ? Pawn->FindComponentByClass<URPGIntroApproachObjectiveComponent>() : nullptr;
	if (!IsValid(Objectives) || !HasActiveProgress(Pawn)) { ClearPresentation(); return; }
	if (!Card || !Title || !Hint || Goals.Num() != 3) return;
	const auto Progress = Objectives->GetApproachProgress();
	const bool Completed[] = {Progress.bStartReached, Progress.bApproachCompleted, Progress.bAttackCompleted};
	const auto* Tutorial = FRPGClassTutorial::ForGuide(Pawn);
	if (!Tutorial) { ClearPresentation(); return; }
	const FText Names[] = {LOCTEXT("GoalStart", "01 출발 지점 확인"),
		FText::Format(Tutorial->bEvadeBeforeMovementSkill
			? LOCTEXT("RollAndCast", "02 회피 후 {0}") : LOCTEXT("MoveSkill", "02 {0} 이동"), Tutorial->MovementLabel),
		FText::Format(LOCTEXT("PracticeSkill", "03 {0} 실습"), Tutorial->PracticeLabel)};
	int32 Count = 0, Next = INDEX_NONE;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (Completed[Index]) ++Count; else if (Next == INDEX_NONE) Next = Index;
		const FText Text = FText::Format(Completed[Index] ? LOCTEXT("Done", "[완료] {0}") : LOCTEXT("Pending", "[대기] {0}"), Names[Index]);
		if (!Goals[Index]->GetText().EqualTo(Text)) Goals[Index]->SetText(Text);
		Goals[Index]->SetColorAndOpacity(Completed[Index] ? FLinearColor(.35f, .95f, .6f)
			: Next == Index ? FLinearColor(1.f, .8f, .3f) : FLinearColor(.85f, .85f, .85f));
	}
	const FText NewTitle = FText::Format(LOCTEXT("Title", "입문 1 · 접근 실습 {0}/3"), FText::AsNumber(Count));
	if (!Title->GetText().EqualTo(NewTitle)) Title->SetText(NewTitle);
	const FText NewHint = Progress.IsComplete()
		? LOCTEXT("Complete", "개인 실습 완료! 서버의 파티 완료·정산 확인 뒤 결과 화면에서 로비로 돌아갈 수 있습니다.")
		: ReadStepHint(Next, Controller);
	if (!Hint->GetText().EqualTo(NewHint)) Hint->SetText(NewHint);
	Card->SetVisibility(ESlateVisibility::HitTestInvisible);
	RefreshCompletionActions(Progress.IsComplete());
}

#undef LOCTEXT_NAMESPACE
