# Multiplayer Raid Monster AI Architecture

서버의 전투 상태·복제는 3~5절, 첫 구현 순서는 6~8절에서 찾는다. 1~9절은 초기 설계다. 진행 상황은 [로드맵 12절](Online_RPG_Development_Roadmap.md#12-현재-현황과-다음-작업-체크리스트-2026-10-20)과 현재 `Source/Project_RPG/`의 `AI/`·`Ability/`·`GameMode/`에서 대조한다.

## 구현과 검증 찾기

SwordManCombo의 현재 실행 경로는 `AIC_RaidSwordManCombo` → `Common/BT_RaidBossTemplate` →
`DA_RaidSwordManCombo`의 전투 페이즈별 `Patterns` → 서버 `RPGBossPatternExecutor` → GAS다.
기존 전용 `BT_RaidSwordManCombo`는 이전 구성을 보존한다. 고정 연격, 접근 및 가중치 설정은
[전투 프로필](BOSS_ENCOUNTER_PROFILES.md#패턴-선택과-예고-표시)에 정리했다.

첫 페이즈는 전방 3연격, 단독 강공격, 돌진, 잡기를 사용한다. HP 70%에 기존 수호자 소환 기믹으로
전환하고 명시적 완료 후 잡기 대신 장판을 사용한다. 전방 3연격은 최초 방향으로 네 번 판정하며
마지막 GA 종료 후 BT에서 0.6초 회복한다. 체력 기믹, 전투 종료, 보스 컨트롤러 변경과 BT 중단은
예약된 후속타를 무효화한다. 조준 대상이 사라져도 전투가 지속되면 확정된 범위 공격은 계속된다.

저장본은 UE 에디터에서 `Scripts/Editor/ConfigureRaidSwordManPatterns.py`로 검사한다.
구성 전환 옵션 `-RPGInstallSwordManPatterns`는 기존 콤보 프리셋에서만 사용한다.
서버 로그 `LogBossPatterns Verbose`에서 패턴 선택, 실행 번호, 단계, 종료 사유를 확인할 수 있다.
같은 실행의 네 번의 예고를 `LogRPGBossAI Verbose`에서 서버와 클라이언트의 패턴 ID, 순번, 원점,
Yaw, 시작·종료 서버 시각으로 대조한다. `ProjectRPG.Boss.Profiles` 아래의 `SwordManFixedCombo`,
`SwordManInterruption`, `PatternRunOwnership`이 고정 연격과 중단·재시도 동작을 검사한다.

### SwordManCombo 검증 (2026-12-22)

`3a43b63f`의 Source·Config·Scripts와 로컬 콘텐츠에 이번 변경을 반영한 분리 UE 5.9 에디터에서
공용 BT, AIC, 정의 에셋을 저장하고 별도 프로세스로 다시 열었다. 보스 자동화 35건이 통과했다.
Iris 전용·리슨 서버에서 각각 원격 클라이언트 두 개로 실제 `bossmap`의 SwordManCombo를 관찰했다.
자연 선택된 연격의 네 예고에서 패턴 ID, 순번, 원점, Yaw와 서버 시각이 모두 일치했다.

별도 전용 서버 검사에서 위치·어그로를 바꿔 첫 타가 빗나간 뒤 정면에 재진입한 참가자만 세 번
피격되는 것을 확인했다. HP 70% 전환과 수호자 처치는 서버에서 유도했다. 연격 취소, 수호자의
이동과 GAS 피해, 양쪽의 목표 진행도, 다음 페이즈 재개를 확인했다. 사망·전멸 후 재시도와
접속 종료는 별도 시나리오로 검사했다. 로컬 NullRHI 검사이며 GPU 출력과 외부 서버 입장 인증은 제외했다.

[기록](RAID_MONSTER_AI_HISTORY.md)에서 관련 절만 읽는다. 예를 들어 소환수의 초기 체력과 무적 해제 순서는 [74절](RAID_MONSTER_AI_HISTORY.md#74-소환-묶음-생성개별-처치의-서버-기믹-이벤트-2026-10-18-소스-구현)에 있다. 과거의 개발용 장비·시험 효과·격리 빌드 결과는 그 실행 범위에 한정한다.

| 주제 | 기록 |
|---|---|
| 상태 복제·어그로·BT→GAS·피해·예고 | [10~18절](RAID_MONSTER_AI_HISTORY.md#10-phase-1-구현-계약-2026-09-10) |
| GameMode·재시도·Pawn 소실·사망 복구 | 19~27절, [이동 RPC 경합](RAID_MONSTER_AI_HISTORY.md#26-pawn-파괴-시-이동-rpc-경합-진단-및-복구-검사-분리-2026-10-06) |
| 자연 전투·페이즈·구르기·기본 공격·대검·구형 AOE | [27~41절](RAID_MONSTER_AI_HISTORY.md#27-플레이어-실제-사망-ability와-기존-pawn-복구-2026-10-06), 포기자 권한 격리는 40절 |
| 사망 정리·몽타주·광폭화·장판·돌진·소환 | [42~60절](RAID_MONSTER_AI_HISTORY.md#42-보스-사망-시-서버-전투-정리와-실제-gas-사망-검증-2026-10-11) |
| 공용 BT·SwordMan 변형·소환수 타깃·도발·페이즈 기믹 | [61~81절](RAID_MONSTER_AI_HISTORY.md#61-새-보스용-공용-btblackboard-템플릿-2026-10-16) |
| 소환 기믹 실전·실패·패턴 분기·UI·콤보 | 82~105절, [실제 보스전 연결](RAID_MONSTER_AI_HISTORY.md#101-실제-보스전의-swordman-소환-기믹-연결-2026-10-23) |
| 제어·상태 이상·면역·착지 | [106~116절](RAID_MONSTER_AI_HISTORY.md#106-공용-스턴과-보스-기본-면역-2026-10-25) |

## 1. 목표

서버 권위 멀티플레이 환경에서 다음을 만족하는 레이드 몬스터 기반을 만든다.

- 여러 플레이어를 대상으로 하는 어그로와 타겟 선택
- HP 및 이벤트 기반 페이즈 전환
- Behavior Tree 기반의 이동·판단·패턴 선택
- Gameplay Ability 기반의 공격·소환·기믹
- 보스 상태와 전투 결과의 안정적인 복제
- 전멸, 리셋, 재시작, 늦은 참가자 동기화

## 2. 현재 코드에서 재사용할 기반

### Project_RPG

- Source/Project_RPG/Private/Controller/RPGAIController.cpp
  - AI Perception, TargetActor 블랙보드 갱신, Crowd Following
- Source/Project_RPG/Private/AI/BTTask_RotateToFaceTarget.cpp
  - 타겟을 향한 회전 Task
- Source/Project_RPG/Private/AI/BTService_OrientToTargetActor.cpp
  - 타겟 방향 회전 Service
- RPG의 AbilitySystem, Attribute, Health, NPC Combat 계층
- Content/Blueprints/Character/NPC 아래의 기존 BT, AIC, Blackboard, EQS 에셋

### D1_SourceCode

- D1_SourceCode/D1Game/AI/D1MonsterAIController.cpp
  - 팀 태도, Perception, Crowd Avoidance, PlayerState 연동
- D1_SourceCode/D1Game/AI/D1MonsterComponent.cpp
  - Game Framework Init State와 AbilitySystem 초기화
- D1_SourceCode/D1Game/Data/D1MonsterData.cpp
  - AI Controller 클래스와 PawnData 매핑
- D1_SourceCode/D1Game/Actors/D1TargetPointMonster.cpp
  - 몬스터 스폰, Controller Possess, PawnData 주입

D1 코드는 D1Game, ALyraPlayerState, ULyraPawnExtensionComponent 등에 의존하므로 현재 RPG 코드에 그대로 포함하지 않는다.

## 3. 권장 런타임 흐름

    Encounter/Spawn
        -> Boss Pawn + AIController
        -> BossAIComponent 초기화
        -> 서버 Perception/Threat 갱신
        -> 서버 Behavior Tree 판단
        -> Gameplay Ability 활성화
        -> 서버 Attribute/GameplayEffect 처리
        -> Replicated State + GameplayCue/Event
        -> 클라이언트 UI, 텔레그래프, 애니메이션, VFX

Behavior Tree는 의사결정과 실행 순서를 담당한다. 페이즈, 어그로, 피해, 소환, 리셋의 최종 권한은 서버와 명시적인 게임플레이 상태 객체가 가진다.

## 4. 핵심 구성 요소

### BossAIComponent

초기에는 다음 상태를 소유하는 복제 가능한 Actor Component를 검토한다.

- 현재 페이즈 ID
- 전투 상태: 대기, 전투, 전멸, 리셋, 사망
- 광폭화 여부
- 현재 패턴 또는 서버 이벤트 ID
- 필요할 경우 현재 대표 타겟
- 페이즈 전환 세대 또는 전투 시작 시퀀스

블랙보드는 이 상태를 조회하거나 판단에 사용할 수 있지만, 복제와 저장의 기준이 되어서는 안 된다.

### Threat/Target 시스템

Perception은 후보 Actor를 제공하는 역할로 제한한다. 별도 서버 시스템이 다음을 결정한다.

- 위협도 누적 및 감소
- 거리, 시야, 사망 여부, 팀 관계 필터
- 도발/타겟 고정/강제 전환
- 타겟 상실 및 전투 이탈
- 전멸 또는 리셋 시 전체 위협도 초기화

### Phase Data

페이즈별 설정은 Data Asset으로 분리하는 방향을 우선한다.

- 진입 조건
- 페이즈 Gameplay Tags
- 사용 가능한 패턴/Ability 목록
- 쿨다운 및 반복 정책
- 페이즈 전환 시 실행할 이벤트
- 무적, 이동 제한, 소환 정책

### Behavior Tree

공용 BT Task/Service/Decorator 후보:

- 타겟 유효성 검사
- 위협도 기반 타겟 선택
- 공격 범위 및 시야 검사
- 페이즈/태그 조건 검사
- Ability 활성화 및 완료 대기
- 공격 전 방향 정렬
- 소환/기믹 실행
- 리셋 및 전투 종료

### Gameplay Ability

공격 판정과 상태 변화는 Ability/GAS 계층에서 처리한다.

- 서버 권위 피해와 GameplayEffect
- 비용, 쿨다운, 차단 태그
- 무적/슈퍼아머/시전 상태
- GameplayCue 기반 VFX/SFX
- 소환 Actor 생성
- 애니메이션 이벤트와 실제 판정 시점 연결

## 5. 복제 계약

| 상태 | 권위 | 클라이언트 처리 |
|---|---|---|
| HP/속성 | 서버 ASC/Attribute | HUD와 상태 표시 |
| 페이즈 | 서버 BossAIComponent | 페이즈 UI와 패턴 표시 |
| 어그로/타겟 | 서버 Threat 시스템 | 타겟 UI가 필요할 때만 복제 |
| 공격 판정 | 서버 Ability/Effect | 결과와 Cue 수신 |
| 텔레그래프 | 서버 이벤트/타임스탬프 | 클라이언트 연출 |
| 소환/장판 | 서버 Spawn/Effect | 복제 Actor 또는 Cue |
| 전멸/리셋 | 서버 Encounter 상태 | 전체 클라이언트 동기화 |

클라이언트가 전달한 타겟, 위치, 적중 결과는 신뢰하지 않는다. 클라이언트 입력이 필요한 기믹도 서버에서 범위와 유효성을 검증한다.

## 6. 첫 번째 수직 슬라이스

처음부터 범용 레이드 프레임워크 전체를 만들지 않고 아래 한 가지 보스로 검증한다.

1. 서버에서 보스 스폰 및 AI 시작
2. 플레이어 감지와 타겟 선택
3. 추적 및 방향 정렬
4. 기본 공격 Ability 실행
5. 서버 피해 적용과 클라이언트 GameplayCue
6. HP 70% 진입 시 2페이즈 전환
7. 페이즈 전환 상태 복제
8. 보스 사망 또는 전멸 후 리셋
9. 늦게 참가한 클라이언트가 현재 상태를 정상 수신

이 수직 슬라이스가 통과한 뒤에 소환, 광폭화, 다중 기믹, 복합 패턴을 추가한다.

## 7. 작업 순서

### Phase 0: 통합 경계 확인

- 현재 Project_RPG 타깃의 빌드와 기존 의존성을 확인한다. D1Game은 참고 소스이며 별도 빌드/모듈 추가를 요구하지 않는다.
- 현재 RPG AI Controller, NPC, GAS, Health, BT 에셋의 실제 연결 확인
- D1 코드 중 포팅할 동작과 제외할 동작 결정

### Phase 1: 상태 기반 만들기

- BossAIComponent의 서버 상태 정의
- Replication 및 OnRep 이벤트 정의
- 전투 시작/종료/리셋 수명주기 정의

### Phase 2: 타겟/어그로

- Perception 후보 수집
- Threat 데이터와 타겟 선택
- 타겟 상실, 사망, 이탈, 전멸 처리

### Phase 3: BT/GAS 연결

- Ability 실행 Task
- Ability 완료/실패/취소 처리
- 페이즈 조건 및 패턴 선택 Service/Decorator

### Phase 4: 페이즈/기믹

- Phase Data Asset
- HP 구간과 이벤트 기반 전환
- 소환, 장판, 무적, 광폭화

### Phase 5: 멀티플레이 검증

- Listen Server + 2명 이상 클라이언트
- Dedicated Server
- 늦은 참가
- 플레이어 이탈
- 전멸/리셋 반복
- 공격 중 페이즈 전환
- 클라이언트와 서버의 이벤트 중복 실행 여부

## 8. 설계 원칙

- D1 코드 전체 이식보다 현재 Project_RPG 계층에 맞춘 동작 포팅을 우선한다.
- 반복되는 규칙은 C++, 보스별 수치와 패턴 조합은 Data Asset/Blueprint로 둔다.
- BT는 상태 저장소가 아니라 의사결정 계층으로 사용한다.
- GAS는 피해와 상태 효과의 권위 계층으로 사용한다.
- 보스마다 별도 Controller를 만들기보다 공용 Controller + Boss Data 구성을 우선 검토한다.
- 모든 중요한 전투 결과는 서버 로그와 재현 가능한 상태 전이로 추적할 수 있어야 한다.

## 9. 아직 결정하지 않은 사항

- Threat는 별도 서버 전용 Actor Component로 분리했다(13절). 타겟 UI 복제 여부는 미결정이다.
- 현재 타겟을 클라이언트 UI에 복제할지
- 패턴 선택을 BT 중심으로 둘지, 서버 BossAIComponent의 Pattern Scheduler와 분리할지
- 보스 Ability를 전부 Blueprint로 시작할지, 공용 Ability Task부터 C++로 만들지
- Encounter Director를 보스별로 둘지 던전/레이드 단위로 둘지
