---
name: project-rpg-skill-system
description: Project_RPG 플레이어 GAS 스킬의 시전 정책·연마·키 유지 콤보·3인칭 조준과 UI를 구현하거나 검토한다. D1 이식·보스 AI·백엔드는 제외한다.
---

# 플레이어 스킬

[공통 지침](../../AGENTS.md)을 따른다. 재개·진행도 질문은 [요약](references/resume.md)의 해당 항목과 최신 소스를 대조한다. 설계는 [스킬 계약](../../Docs/SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md), 실행 근거는 [이력](../../Docs/SKILL_AND_TRIPOD_HISTORY.md)에서 해당 절만 찾는다. 과거 기록은 ‘트라이포드’로도 검색한다.

## 범위

- 사용자 합의(2026-10-16·19)에 따라 요청 기능과 확인된 누락·결함 구현을 우선한다. 필요하면 관련 최소 컴파일만 한다. 테스트·PIE·다인 검증·검증 도구는 명시 요청 또는 구현을 막는 오류 해결에 꼭 필요할 때만 진행한다. **콤보 키 해제와 노티파이 직전 경계의 실플레이 확인은 사용자 보류**다.
- 에셋 수정·에디터 실행 권한을 가정하지 않는다. 에디터 독점·MCP·재시작을 전제로 삼지 않는다. 검증을 위한 우회 환경이나 불필요한 추상화·FastArray·전체 분해를 추가하지 않는다. 추가 작업은 기존 수단이 부족한 이유를 밝히고 범위 확대 전 사용자에게 확인한다.

## 구현 위치와 계약

`Source/Project_RPG/{Public,Private}/` 기준이다. **스킬 연마**는 네이티브 `SkillRefinement` 타입·`Refinement` 멤버를 쓴다. 구 Tripod 이름의 Core Redirect, JSON `tripods`, 안정 ID·WBP 경로·CLI·로그 호환을 유지한다.

- `Skill/RPGSkillDefinition`은 공유 데이터다. 실행 상태·타이머를 두지 않는다. `RPGSkillRuntimeTypes`의 RuntimeSpec은 활성화 때 레벨·연마·수치·정책을 고정한다. 중간 변경은 다음 시전에 반영한다.
- `Skill/RPGGameplayAbility_SkillContainer`는 활성화·예측·커밋·종료를 조율한다. 즉발·홀딩·차지·지점·콤보·체인·캐스팅과 연마 교체는 `RPGSkillExecution*`, `RPGSkillTargeting*`, 시전별 `RPGSkillAction`/AbilityTask에 맡긴다. 조합별 Ability나 UI 하드코딩을 피한다.
- `Component/RPGAbilitySystemComponent`, `Ability/RPGPlayerGameplayAbility`·`RPGComboSkillAbility`에서 키 유지·쿨타임을 확인한다. 콤보는 유효한 애니메이션 이벤트 구간에서만 다음 세션으로 넘기며 전체 재시전을 막는다. [쿨타임 규칙](references/resume.md#쿨타임)을 따른다.
- `Component/Skill/RPGPlayerSkillComponent`, `Skill/RPGSkillCatalogSubsystem`에서 레벨·SP·연마의 서버 검증과 소유자 전용 복제를 확인한다. 피해는 서버가 확정한다. `UI/Skill/RPGSkillRefinement*`, `UI/MVVM/RPGSkillViewModel`, `UI/ViewModel/RPGSkillSlotViewModel`, `Component/UI/RPGSkillWindowComponent`는 요청·표시·거부 시 복원, 백뷰 조준·지점 지정 취소와 커서·입력 잠금 복원을 확인한다.

## 검증·인계

검증이 필요한 경우 `Private/Tests/RPGSkill{RuntimeSpecTests,WindowInputTests,RefinementNetworkProbe}*`와 `ProjectRPG.Skill` 해당 항목을 찾는다. RPC·복제는 `Scripts/Network/Run-IrisMultiClientTest.ps1`의 지원 여부를 확인한다. 배치는 기존 PIE에서 최소 확인하고 물리 입력·커서는 최신 정상 빌드에서 확인한다. 재검사는 변경·실패 근거가 있을 때 다음 빌드에 묶는다.

핸들러 호출과 물리 클릭, OnRep 직접 호출과 복제, 격리 링크와 정상 빌드, 임시·운영 Definition을 구분한다. GAS 종료는 종료 이벤트로 확인한다. 종료 후 스냅샷 초기화는 정상이다. 인계 시 요약에 날짜·구현·실제 검증 근거·미확인·다음 일만 갱신하고 상세 이력은 계약에만 둔다.
