# 작업 재개 요약

[작업 지침](../../../AGENTS.md)과 [로드맵 12절](../../../Docs/Online_RPG_Development_Roadmap.md#12-현재-현황과-다음-작업-체크리스트-2026-10-20)에서 최신 담당과 진행 상태를 먼저 확인한다. 아래는 2026-12-13까지의 구현을 찾기 위한 안내다.

## 완료한 범위

- **스킬 연마**는 네이티브 `URPGSkillRefinementBoard/Button`, `FRPGSkillRefinementTier/Option`, `Refinement`를 쓴다. 구 에셋은 Core Redirect로 연결한다. 서버 JSON `tripods`, 안정 ID, WBP 경로, CLI와 로그의 이전 명칭은 호환을 위해 유지한다.
- 서버가 직업·습득·레벨·SP·연마·슬롯과 부여한 GAS Spec을 확인한다. 로비에서 저장한 구성을 인증된 캐릭터에 복원하고 소유자에게만 전달한다. 시전할 때 Definition과 선택을 RuntimeSpec으로 고정한다. [스킬 계약](../../../Docs/SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md)과 [성장 API](../../../Backend/CHARACTER_PROGRESSION_API.md)를 참조한다.
- 신규 컨테이너의 쿨타임 기본값과 최솟값은 1초다. 명시된 긴 기본값을 유지하고 해금한 선택의 초 단위 감소 후 배율과 하한을 적용한다. 상속된 쿨타임 GE를 중복 적용하지 않는다.
- [대검 첫 구간](../../../Docs/PLAYER_PROGRESSION_FIRST_SLICE_V01.md)의 돌진·도약·차지·회전 기준은 각각 8·10·12·10초, 마나 0이다. 초기 연마 16개와 회전 종료 타격을 작성했다. 초기 수치는 밸런스 가설이다. [대검 구현](../../../Docs/GREATSWORD_PROTOTYPE_IMPLEMENTATION.md)과 실제 에셋에서 후속 변경을 확인한다.
- [좌측 스킬바](../../../Docs/PLAYER_HUD_MODULARIZATION.md)는 위 1·2·3·4, 아래 Q·E·F·R의 8칸이다. 습득한 스킬을 끌어 등록하고 우클릭으로 해제한다. [상태별 액션바](../../../Docs/ACTION_BAR_CONTEXT.md)가 탑승 전환을 처리한다. 시작 시 직업창 자동 표시와 고정 Gladiator 경로는 제거했다.

## 다음 작업과 남은 한계

- 콤보 키 해제와 노티파이 직전 경계의 실제 플레이 확인은 사용자 요청으로 보류한다. D1 전환·FastArray 최적화·전체 모듈 분해는 요청 없이 진행하지 않는다.
- 변경한 경로에 따라 실제 슬롯 등록 RPC와 비소유자 비노출, 거부·손실 시 예측 보정, 리슨 서버 중복, 조준 실패·취소, 물리 입력과 자연 전투의 근거를 구분한다. 예전 핸들러·모의 호출, 합성 입력, 임시 Definition 결과를 확장 해석하지 않는다.
- 과거 PID·포트·DLL·제거한 사본을 현재 환경으로 가정하지 않는다. GUI가 필요한 경우에만 에디터와 MCP 연결을 다시 확인한다.

## 필요한 경우에만 여는 증거

- 2026-10-10~11 전용 서버와 Iris 클라이언트 2개의 선택·거절·SP·원본 차지 쿨타임, 10-27~29 저장 구성·종료 타격·기여 HUD는 [스킬 계약 8절](../../../Docs/SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md)에서 해당 제목만 찾는다.
- [훈련 목표](../../../Docs/PLAYER_PROGRESSION_TRAINING.md)와 [파티 완료](../../../Docs/PLAYER_PROGRESSION_TRAINING_COMPLETION.md), [입문 콘텐츠](../../../Docs/PLAYER_PROGRESSION_CONTENT_INTEGRATION.md)는 개발 직행 프로필과 구분한다.
- 장비는 [설치](../../../Docs/PLAYER_PROGRESSION_PACKAGE_INSTALLATION.md)·[강화와 이전](../../../Docs/PLAYER_PROGRESSION_EQUIPMENT_TRANSACTIONS.md)·[GAS 피해](../../../Docs/PLAYER_PROGRESSION_EQUIPMENT_GAS.md)를 구분한다. 11-02 정상 모듈의 피해 100→114→129와 반복 누적 방지 확인은 HTTP·PG·실물 입력 통합과 별개다.
- 후속 [직업별 로딩](../../../Docs/COOP_ARPG_DESIGN.md)과 [창방패·원소술사](../../../Docs/RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md)의 장비·입력·Iris 결과는 각 문서에서 확인한다.
