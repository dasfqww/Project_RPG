#include "UI/Inventory/Projection/RPGItemCommandFeedbackFormatter.h"

#include "Component/RPGItemCommandComponent.h"

namespace
{
FText GetOperationLabel(const FName Operation)
{
	if (Operation == TEXT("Item.Sort")) return NSLOCTEXT("RPGItemFeedback", "Sort", "탭 정렬");
	if (Operation == TEXT("Item.Move"))
		return NSLOCTEXT("RPGItemFeedback", "Move", "아이템 이동");
	if (Operation == TEXT("Item.Swap"))
		return NSLOCTEXT("RPGItemFeedback", "Swap", "자리 교환");
	if (Operation == TEXT("Item.StackTransfer"))
		return NSLOCTEXT("RPGItemFeedback", "Merge", "묶음 합치기");
	if (Operation == TEXT("Item.Split"))
		return NSLOCTEXT("RPGItemFeedback", "Split", "수량 나누기");
	if (Operation == TEXT("Item.Equip"))
		return NSLOCTEXT("RPGItemFeedback", "Equip", "장착");
	if (Operation == TEXT("Item.Unequip"))
		return NSLOCTEXT("RPGItemFeedback", "Unequip", "장착 해제");
	if (Operation == TEXT("Item.Consume"))
		return NSLOCTEXT("RPGItemFeedback", "Consume", "아이템 사용");
	if (Operation == TEXT("Item.ClaimMail"))
		return NSLOCTEXT("RPGItemFeedback", "ClaimMail", "보상 수령");
	if (Operation == TEXT("Item.Pickup"))
		return NSLOCTEXT("RPGItemFeedback", "Pickup", "아이템 줍기");
	return NSLOCTEXT("RPGItemFeedback", "OtherAction", "아이템 처리");
}
}

FText FRPGItemCommandFeedbackFormatter::Build(const FRPGItemCommandClientResult& Result)
{
	FText Outcome;
	switch (Result.Result)
	{
	case ERPGItemCommandResultCode::NoChange:
		Outcome = NSLOCTEXT("RPGItemFeedback", "SortedAlready", "이미 정렬된 탭입니다.");
		break;
	case ERPGItemCommandResultCode::Succeeded:
		Outcome = NSLOCTEXT("RPGItemFeedback", "Succeeded", "완료");
		break;
	case ERPGItemCommandResultCode::AlreadyApplied:
		Outcome = NSLOCTEXT("RPGItemFeedback", "AlreadyApplied",
			"이미 처리한 요청입니다. 중복 적용되지 않았습니다.");
		break;
	case ERPGItemCommandResultCode::InvalidRequest:
		Outcome = NSLOCTEXT("RPGItemFeedback", "InvalidRequest",
			"현재 아이템 상태에서는 사용할 수 없습니다.");
		break;
	case ERPGItemCommandResultCode::Forbidden:
		Outcome = NSLOCTEXT("RPGItemFeedback", "Forbidden", "지금은 이 작업을 할 수 없습니다.");
		break;
	case ERPGItemCommandResultCode::Conflict:
		Outcome = NSLOCTEXT("RPGItemFeedback", "Conflict",
			"아이템이나 위치가 바뀌었습니다. 칸을 확인하고 다시 시도하세요.");
		break;
	case ERPGItemCommandResultCode::BackendRejected:
		Outcome = NSLOCTEXT("RPGItemFeedback", "BackendRejected",
			"요청이 거절됐습니다. 아이템 상태를 확인하세요.");
		break;
	case ERPGItemCommandResultCode::ProtocolError:
		Outcome = NSLOCTEXT("RPGItemFeedback", "ProtocolError",
			"응답을 검증하지 못했습니다. 먼저 가방 상태를 확인하세요.");
		break;
	case ERPGItemCommandResultCode::ServerStateError:
		Outcome = NSLOCTEXT("RPGItemFeedback", "ServerStateError",
			"서버에서 처리할 수 없습니다. 가방 상태를 확인하세요.");
		break;
	case ERPGItemCommandResultCode::Busy:
		Outcome = NSLOCTEXT("RPGItemFeedback", "Busy",
			"다른 요청을 처리하고 있습니다. 잠시 기다려 주세요.");
		break;
	case ERPGItemCommandResultCode::Uncertain:
		Outcome = NSLOCTEXT("RPGItemFeedback", "Uncertain",
			"처리 결과를 확인할 수 없습니다. 다시 시도하기 전에 가방을 확인하세요.");
		break;
	default:
		Outcome = NSLOCTEXT("RPGItemFeedback", "UnknownResult",
			"알 수 없는 응답입니다. 가방 상태를 확인하세요.");
		break;
	}
	return FText::Format(NSLOCTEXT("RPGItemFeedback", "ActionOutcome", "{0}  ·  {1}"),
		GetOperationLabel(Result.Operation), Outcome);
}
