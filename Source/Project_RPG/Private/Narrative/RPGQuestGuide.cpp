#include "Narrative/RPGQuestGuide.h"

namespace RPGQuestGuide
{
const TArray<FGuide>& Catalog()
{
    static const TArray<FGuide> Guides = {
        {TEXT("CH01.M01"), TEXT("끊긴 연락"), TEXT("미라 · 로엔"), TEXT("로비  /  인물과 이야기"),
         TEXT("연락이 끊긴 폐광의 소식을 듣고 출발 준비를 마치세요."),
         {{TEXT("contact"), TEXT("미라에게 연락 두절 소식 듣기"), TEXT("CH01.D01")},
          {TEXT("preparation"), TEXT("로엔에게 현장 준비 배우기"), TEXT("CH01.D02"), TEXT("contact")}}},
        {TEXT("CH01.M02"), TEXT("현장에 설 자격"), TEXT("로엔"), TEXT("로비  /  훈련"),
         TEXT("현장에 나서기 전 훈련을 통과하세요. 이전 성공 기록도 인정됩니다."),
         {{TEXT("training"), TEXT("훈련 실습 완료 후 정산"), {}, {}, false, TEXT("L_ProgressionTraining")}}},
        {TEXT("CH01.M03"), TEXT("안쪽에서 남긴 흔적"), TEXT("미라 · 현장 연락소"), TEXT("입문 1  /  폐광 외곽"),
         TEXT("출발 지점에서 서쪽 등불 아래 수레를 찾으세요. 선로를 따라 북쪽으로 가면 버팀대와 점검 통로가 나옵니다."),
         {{TEXT("cart"), TEXT("폐광에서 짐수레 찾기"), TEXT("CH01.CL01"), {}, true, {}, {}, {}, TEXT("짐은 그대로다. 사람들은 갱도 쪽으로 움직였다.")},
          {TEXT("brace"), TEXT("안쪽 버팀대 조사"), TEXT("CH01.CL02"), TEXT("cart"), true, {}, {}, {}, TEXT("버팀대는 안쪽에서 걸었다. 누군가 일부러 길을 막았다.")},
          {TEXT("signal"), TEXT("점검 통로 생존 신호 확인"), TEXT("CH01.CL03"), TEXT("brace"), true, {}, {}, {}, TEXT("똑… 똑… 안쪽에서 응답이 돌아온다. 사람이 남아 있는 것 같다.")}}},
        {TEXT("CH01.M04"), TEXT("접근로 확보"), TEXT("현장 목표"), TEXT("입문 1  /  북쪽 실습장"),
         TEXT("로비에서 회전 베기를 편성하세요. 02 표시 밖에서 돌진해 안쪽에 도착한 뒤, 03 안에서 회전 베기를 사용하세요."),
         {{TEXT("approach"), TEXT("접근·회전 실습 성공 후 정산"), {}, {}, false, TEXT("L_ProgressionIntro1"), FVector(-170,0,100)}}},
        {TEXT("CH01.M05"), TEXT("생존자의 증언"), TEXT("현장 목표 · 다온"), TEXT("입문 2  /  북동쪽 점검실"),
         TEXT("다온을 찾은 뒤 다시 말을 걸어 봉쇄 이유를 들으세요. 서로 다른 공격 기회에 두 번 적중하고 실습을 마치세요."),
         {{TEXT("discovery"), TEXT("점검실에서 다온 찾기"), TEXT("CH01.D05"), {}, true},
          {TEXT("testimony"), TEXT("다온의 구조 요청 듣기"), TEXT("CH01.D05"), TEXT("discovery")},
          {TEXT("opportunity"), TEXT("공격 기회 실습 성공 후 정산"), {}, {}, false, TEXT("L_ProgressionIntro2")}}},
        {TEXT("CH01.M06"), TEXT("함께 열어야 하는 길"), TEXT("다온 · 생존자"), TEXT("입문 3  /  구조 현장"),
         TEXT("다온의 설명을 듣고 부상자를 확인하세요. 이미 실습을 마쳤다면 북동쪽 대피실로 가세요."),
         {{TEXT("briefing"), TEXT("다온에게 구조 순서 듣기"), TEXT("CH01.D06"), {}, false, {}, FVector::ZeroVector, TEXT("로비  >  인물과 이야기  ·  다온")},
          {TEXT("survivors"), TEXT("부상자 상태 확인"), TEXT("CH01.M06.Patient"), TEXT("briefing")},
          {TEXT("rescue"), TEXT("보호·생존 탈출 후 정산"), {}, {}, false, TEXT("L_ProgressionIntro3")}}},
        {TEXT("CH01.M07"), TEXT("돌아갈 길"), TEXT("다온 · 생존자"), TEXT("첫 보스 일반  /  반출 현장"),
         TEXT("첫 보스를 일반 난이도로 처치하고 정산하세요. 로비에서 반출 현장으로 입장해 안전을 확인하고 환자를 옮기세요."),
         {{TEXT("boss"), TEXT("첫 보스 일반 성공 후 정산"), {}, {}, false, TEXT("L_ChapterOneBoss")},
          {TEXT("safe"), TEXT("주갱도 안전 확인"), TEXT("CH01.M07.safe"), TEXT("boss"), false, {}, FVector::ZeroVector, TEXT("로비  >  던전 · 파티  >  반출 현장")},
          {TEXT("brace"), TEXT("봉쇄 버팀대 해체"), TEXT("CH01.M07.brace"), TEXT("safe"), false, {}, FVector::ZeroVector, TEXT("로비  >  던전 · 파티  >  반출 현장")},
          {TEXT("export"), TEXT("대피실 환자 반출"), TEXT("CH01.M07.export"), TEXT("brace"), false, {}, FVector::ZeroVector, TEXT("로비  >  던전 · 파티  >  반출 현장")}}},
        {TEXT("CH01.M08"), TEXT("돌아온 사람들"), TEXT("미라"), TEXT("로비  /  인물과 이야기"),
         TEXT("미라에게 구조 결과를 전한 뒤 마지막 보고를 마치세요."),
         {{TEXT("debrief"), TEXT("미라에게 구조 결과 전하기"), TEXT("CH01.D08")}},
         TEXT("폐광의 실종자 완료 기록 · 후일담 개방")},
        {TEXT("CH01.S01"), TEXT("남겨진 장갑"), TEXT("유나"), TEXT("입문 1  /  서쪽 작업장"),
         TEXT("출발지 서쪽의 유나를 도와 매듭과 이름표로 장갑 주인을 찾으세요. 순서는 자유입니다."),
         {{TEXT("glove"), TEXT("장갑 끈 이중 매듭 조사"), TEXT("CH01.S01.Glove"), {}, true},
          {TEXT("nameplate"), TEXT("작업대 이름표 확인"), TEXT("CH01.S01.Nameplate"), {}, true}},
         TEXT("유나의 후일담 개방"), ERPGQuestCategory::Side},
        {TEXT("CH01.S02"), TEXT("장부 속의 부탁"), TEXT("미라"), TEXT("입문 1  /  서쪽 작업장"),
         TEXT("명단과 장부를 조사하세요. 두 기록이 확인되면 의뢰에 보관된 장부를 미라에게 전달할 수 있습니다."),
         {{TEXT("roster"), TEXT("운송 인원 명단 확인"), TEXT("CH01.S02.Roster"), {}, true},
          {TEXT("ledger"), TEXT("광석 운송 장부 조사"), TEXT("CH01.S02.Ledger"), {}, true}},
         TEXT("미라의 식사 이야기 개방"), ERPGQuestCategory::Side}
    };
    return Guides;
}

const FGuide* Find(const FString& Id)
{
    return Catalog().FindByPredicate([&](const FGuide& Guide){ return Guide.Id == Id; });
}

const FStep* Step(const FRPGQuestProgress& Quest, const FString& Objective)
{
    const FGuide* Guide = Find(Quest.QuestId);
    return Guide ? Guide->Steps.FindByPredicate([&](const FStep& Row){ return Row.Id == Objective; }) : nullptr;
}

bool Locked(const FRPGQuestProgress& Quest, const FRPGQuestObjectiveView& Objective)
{
    const FStep* Row = Step(Quest, Objective.Id);
    return Row && !Row->Requires.IsEmpty() && !Quest.CompletedObjectives.Contains(Row->Requires);
}

const FRPGQuestObjectiveView* Next(const FRPGQuestProgress& Quest)
{
    if (Quest.Status != ERPGQuestStatus::Active) return nullptr;
    if (const auto* Guide = Find(Quest.QuestId))
        for (const auto& Row : Guide->Steps)
            for (const auto& Goal : Quest.Objectives)
                if (Goal.Id == Row.Id && !Goal.bCompleted && !Locked(Quest, Goal)) return &Goal;
    return Quest.Objectives.FindByPredicate([&](const auto& Goal){ return !Goal.bCompleted && !Locked(Quest, Goal); });
}

FString Label(const FRPGQuestProgress& Quest, const FRPGQuestObjectiveView& Objective)
{
    const FStep* Row = Step(Quest, Objective.Id);
    FString Text = Row ? Row->Label : Objective.Text.ToString();
    if (Objective.bHasCount)
        Text += FString::Printf(TEXT("  (%d/%d)"), Objective.CurrentCount, Objective.RequiredCount);
    return Text;
}

FString Summary(const FRPGQuestProgress& Quest)
{
    if (Quest.Status == ERPGQuestStatus::Completed) return TEXT("완료");
    if (Quest.Status == ERPGQuestStatus::ReadyToReport)
    {
        const auto* Guide = Find(Quest.QuestId);
        return Guide ? Guide->Contact + TEXT("에게 보고 가능") : TEXT("의뢰를 보고해 주세요");
    }
    if (const auto* Goal = Next(Quest)) return Label(Quest, *Goal);
    return TEXT("진행 확인 중");
}

FString Kind(ERPGQuestCategory Category)
{
    return Category == ERPGQuestCategory::Side ? TEXT("서브") :
        Category == ERPGQuestCategory::Main ? TEXT("메인") : TEXT("의뢰");
}

FString Change(const FRPGQuestProgress* Previous, const FRPGQuestProgress& Current)
{
    const FString Name = Current.Title.ToString();
    TArray<FString> Lines;
    if (!Previous && Current.Status != ERPGQuestStatus::Completed) Lines.Add(TEXT("의뢰 수락   ·   ") + Name);
    if (Previous)
        for (const auto& Goal : Current.Objectives)
        {
            const auto* Old = Previous->Objectives.FindByPredicate([&](const auto& Item){ return Item.Id == Goal.Id; });
            if (!Old || Old->bCompleted) continue;
            if (Goal.bCompleted)
            {
                Lines.Add(TEXT("목표 달성   ·   ") + Label(Current, Goal));
                if (const auto* Data = Step(Current,Goal.Id); Data && !Data->Finding.IsEmpty())
                    Lines.Add(Data->Finding);
            }
            else if (Goal.bHasCount && Old->CurrentCount < Goal.CurrentCount) Lines.Add(TEXT("진행   ·   ") + Label(Current, Goal));
        }
    if (Current.Status == ERPGQuestStatus::Completed)
    {
        if (Previous && Previous->Status != Current.Status) Lines.Add(TEXT("의뢰 완료   ·   ") + Name);
    }
    else if (Current.Status == ERPGQuestStatus::ReadyToReport)
    {
        if (!Previous || Previous->Status != Current.Status) Lines.Add(Summary(Current));
    }
    else if (!Previous || Summary(*Previous) != Summary(Current))
        if (!Previous || !Next(*Previous) || !Next(Current) || Next(*Previous)->Id != Next(Current)->Id)
            Lines.Add(TEXT("다음   ·   ") + Summary(Current));
    return FString::Join(Lines, TEXT("\n"));
}
}
