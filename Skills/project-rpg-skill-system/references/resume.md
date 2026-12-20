# 스킬 재개 요약

2026-12-13 기준. [스킬 지침](../SKILL.md)과 [로드맵 12절](../../../Docs/Online_RPG_Development_Roadmap.md#12-현재-현황과-다음-작업-체크리스트-2026-10-20)의 관련 변경·담당을 확인한다. 차이가 있으면 최신 소스를 우선한다.

## 구성과 입력

- [서버](../../../Backend/CHARACTER_PROGRESSION_API.md)가 직업·습득·레벨·SP·연마·슬롯·부여한 GAS Spec을 확인한다. 저장 구성은 인증된 캐릭터에 복원해 소유자에게만 전달한다.
- [스킬바](../../../Docs/PLAYER_HUD_MODULARIZATION.md)는 위 1~4, 아래 Q·E·F·R이다. 드래그 등록·우클릭 해제와 [탑승 전환](../../../Docs/ACTION_BAR_CONTEXT.md)을 지원한다. 시작 시 직업창 자동 표시와 고정 Gladiator 경로는 제거했다.

## 쿨타임

신규 컨테이너 기본값·하한은 1초다. 명시된 긴 기본값에 해금된 초 단위 감소 → 배율 → 하한을 적용한다. 상속 GE를 중복 적용하지 않는다.

[대검 초기값](../../../Docs/PLAYER_PROGRESSION_FIRST_SLICE_V01.md)은 돌진·도약·차지·회전 8·10·12·10초, 마나 0이다. 초기 연마 16개와 회전 종료 타격은 작성했다. 현재 수치는 [구현](../../../Docs/GREATSWORD_PROTOTYPE_IMPLEMENTATION.md)과 에셋에서 확인한다.

## 근거와 한계

- [스킬 검증 이력](../../../Docs/SKILL_AND_TRIPOD_HISTORY.md)에서 10월 10~11일 Iris 2인 선택·거부·SP·원본 차지와 27~29일 저장 구성·종료 타격·기여 HUD를 찾는다. 실제 슬롯 RPC·비소유자 비노출, 손실·거부 예측 보정, 리슨 중복, 조준 실패·취소, 물리 입력·자연 전투는 각각 근거를 확인한다. 이전 PID·DLL·사본을 재사용 가능한 환경으로 가정하지 않는다.
- [훈련](../../../Docs/PLAYER_PROGRESSION_TRAINING.md)·[파티 완료](../../../Docs/PLAYER_PROGRESSION_TRAINING_COMPLETION.md)·[입문](../../../Docs/PLAYER_PROGRESSION_CONTENT_INTEGRATION.md)은 개발 직행과 구분한다.
- 장비 [설치](../../../Docs/PLAYER_PROGRESSION_PACKAGE_INSTALLATION.md)·[강화/이전](../../../Docs/PLAYER_PROGRESSION_EQUIPMENT_TRANSACTIONS.md)·[GAS 피해](../../../Docs/PLAYER_PROGRESSION_EQUIPMENT_GAS.md) 중 11월 2일 피해 100→114→129와 누적 방지 확인은 정상 모듈 범위다. HTTP·PG·실물 입력은 별도다.
- [직업별 로딩](../../../Docs/COOP_ARPG_DESIGN.md)과 [창방패·원소술사](../../../Docs/RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md)의 후속 장비·입력·Iris 결과는 각 문서에서 확인한다.
