# 스킬 및 연마 효과 모듈 아키텍처

[스킬 지침](../Skills/project-rpg-skill-system/SKILL.md)과 [재개 요약](../Skills/project-rpg-skill-system/references/resume.md)에서 현재 구현을 찾는다. 설계는 1~7절, 실행 근거는 [8절](#8-현재-작업-및-남은-필수-확인)에서 필요한 항목만 읽는다. 과거 체크박스는 최신 소스와 [로드맵 12절](Online_RPG_Development_Roadmap.md#12-현재-현황과-다음-작업-체크리스트-2026-10-20)에서 대조한다.

## 2026-11-18 스킬 연마 네이티브 명칭 전환

- **스킬 연마**의 단계는 연마 1·2·3단계, 선택지는 연마 효과다. 해금 표시에 스킬 레벨을 병기한다.
- `URPGSkillRefinementBoard/Button`·`FRPGSkillRefinementTier/Option`과 `Refinement` 멤버를 쓴다. 이전 Tripod 이름은 Core Redirect로 연결한다. JSON `tripods`, 안정 ID, WBP 경로, CLI·로그·작성 스크립트 파일명은 유지한다. [호환성과 검증 범위](SKILL_AND_TRIPOD_HISTORY.md#2026-11-18-스킬-연마-네이티브-명칭-전환).
- [직업 설계 8~9절](PLAYABLE_CLASS_DESIGN_DIRECTION.md)의 기본안은 직업당 액티브 12~16개 중 8개 장착이다. 구형 5직업 선택과 미사용 D1 스킬 제거는 [D1 정리 기록](D1_PVE_MIGRATION_STATUS_AND_ROADMAP.md)을 따른다. 전체 D1 전환은 보류한다.

## 1. 목표

> 2026-10-25 영속 성장 복원: 서버 성장 기록을 인증된 Pawn의 기존 성장 → 클래스 부여 → 8슬롯 경계에 공급하는 소스를 연결했다. 안정적인 스킬 연마 ID, 고유 능력 해금과 전투 Pawn의 저장 구성 잠금을 반영한다. 기존 대검 안정 ID `GreatSwordWarrior`와 서버 초안 ID의 명시적 변환도 추가했다. UHT·소스 컴파일 `-NoLink`는 통과했으며 새 모듈 링크·실제 실행은 미실행이다. 실제 옵션·고유 능력 데이터와 실행/검증 범위는 [성장 API의 UE 계약](../Backend/CHARACTER_PROGRESSION_API.md#6-ue-서버-복원-연결--2026-10-25)을 따른다.

스킬 수와 스킬 연마 조합이 늘어나도 다음을 유지한다.

- 타기팅, 피해, 상태이상, 연출을 서로 독립적으로 교체할 수 있다.
- 스킬 연마 조합마다 GameplayAbility 서브클래스를 만들지 않는다.
- 서버와 클라이언트가 동일한 활성화 입력을 사용한다.
- DataAsset과 AnimNotify 같은 공유 객체에는 실행 중인 상태를 저장하지 않는다.
- D1 직렬화 호환 코드는 어댑터 경계에 두고 신규 스킬 코어로 퍼뜨리지 않는다.

## 2. 초기 설계 당시 확인된 문제 (2026-07-20)

아래는 초기 문제 목록이다. 현재 구현/검증 여부는 6절과 8절을 기준으로 판단한다. D1 정리 범위는 문서 상단의 최신 기록을 따른다.

- `RPGPlayerSkillAbilities.cpp` 하나가 여러 플레이어 직업 스킬의 수명주기, 타기팅, 피해, 상태이상, 연출을 함께 소유한다.
- `URPGSkillDefinition`, `URPGSkillAction`, 스킬 연마 UI가 존재하지만 D1 이식 Ability와 연결되지 않았다.
- `URPGSkillConfig`와 `URPGSkillDefinition`이 비슷한 데이터를 중복 정의한다.
- `FRPGSkillModifier`, `RefinementTag`, Montage/VFX Override 데이터가 실행 경로에서 실제로 소비되지 않았다.
- `URPGPlayerSkillComponent`가 플레이어에 구성되거나 서버 권한으로 복제되지 않아 선택값을 신뢰할 수 없다.
- `OverrideActionClass`만으로 모든 변형을 처리하면 스킬 연마 조합 수만큼 클래스가 증가한다.

## 3. 책임 경계

```text
PlayerSkillComponent (서버 권한 선택 상태)
                  |
                  v
SkillDefinition (공유 불변 데이터)
                  |
                  v
RuntimeSpec Resolver (활성화 시 1회 해석)
                  |
                  v
GameplayAbility Container (수명주기/예측/커밋)
        |                 |                  |
        v                 v                  v
 Target Module       Effect Module     Presentation Module
```

### GameplayAbility

- 활성화, 커밋, 취소, Prediction Key, AbilityTask 수명주기만 관리한다.
- 직접 Sphere/Box Trace나 상태이상 타이머를 계속 추가하지 않는다.

### SkillDefinition

- 기본 Action, 수치, 몽타주, VFX, 연마 효과 선택지를 보관한다.
- 실행 중 상태를 절대 저장하지 않는다.
- 신규 스킬의 단일 데이터 원본으로 사용한다.

### RuntimeSpec

- 스킬 활성화 시작 시 한 번 생성하는 불변 스냅샷이다.
- 스킬 레벨, 유효한 스킬 연마 인덱스, 분기 태그, 합성 수치 배율, 최종 Action/Montage/VFX를 보관한다.
- 같은 StatTag의 배율은 티어 순서대로 곱한다.
- 잘못되었거나 레벨이 부족한 선택은 `INDEX_NONE`으로 정규화한다.

### Action 및 향후 Feature Module

- Action은 활성화별 UObject 인스턴스이므로 타이머와 임시 상태를 소유할 수 있다.
- 타기팅, 효과, 연출은 작은 Feature Module/AbilityTask로 추가 분리한다.
- 공유 Definition이나 Module CDO에는 HitActors, TimerHandle 같은 런타임 상태를 두지 않는다.

## 4. 스킬 연마 구성 규칙

스킬 연마는 우선 다음 세 수단을 조합한다.

1. `StatModifiers`: 피해, 범위, 쿨다운 같은 수치 배율
2. `RefinementTag`: 관통, 폭발, 다단히트 같은 실행 분기
3. Montage/VFX Override: 표현 교체

전체 실행 방식이 완전히 달라질 때만 `OverrideActionClass`를 사용한다. 예를 들어 투사체 수 증가나 폭발 추가 때문에 새 Action 클래스를 만들지 않고, 태그와 Feature Module 조합으로 처리한다.

## 5. 네트워크 원칙

- 연마 효과 선택과 스킬 레벨은 서버 권한 상태로 관리한다. 현재 구현은 소유자 전용 `TArray`/revision 복제이며, FastArray 전환은 성능상 필요가 확인될 때 검토한다.
- Ability 활성화 시 서버와 예측 클라이언트는 복제된 선택값으로 각각 RuntimeSpec을 만든다.
- 피해, 상태이상, 드롭, 스폰은 서버만 확정한다.
- 클라이언트 TargetData를 사용하는 스킬은 Prediction Key와 서버 공간 검증을 반드시 통과한다.
- 활성화 도중 선택이 바뀌어도 이미 실행 중인 RuntimeSpec은 변경하지 않는다.

## 6. 단계별 전환

### 단계 A — RuntimeSpec 기반 정리

- [x] RuntimeSpec 타입 추가
- [x] 스킬 연마 레벨/인덱스 검증 및 수치 배율 합성
- [x] RefinementTag, Action, Montage, VFX 최종 해석
- [x] SkillContainer와 ChargeAction이 RuntimeSpec을 소비
- [x] `URPGSkillDefinition`을 신규 스킬의 단일 원본으로 확정
- [x] Editor `-NoLink` UHT/C++ 빌드 및 Game 타깃 전체 링크 성공

### 단계 B — 선택 상태 네트워크화

- [x] `URPGPlayerSkillComponent`를 `ARPGPlayer`의 기본 컴포넌트로 구성
- [x] 스킬 레벨/연마 효과 선택 서버 RPC 구현
- [x] 소유자 전용 선택/SP/revision 복제 및 OnRep UI 갱신 구현
- [x] 서버에서 SP, 티어 레벨과 OptionIndex 재검증 구현
- [x] 스킬창 생성 시 플레이어 컴포넌트와 공용 카탈로그 자동 연결
- [x] UI ViewModel 레벨 명령 → 서버 RPC → 소유자 복제 → 양쪽 실행 레벨 반영 → 초기화/SP 환급을 서버+2클라이언트에서 검증
- [x] ViewModel 연마 효과 선택/변경 및 거부된 낙관적 변경 복원을 서버+2클라이언트에서 검증
- [x] SP 부족 요청 거부 및 다른 소유자의 선택/SP/revision 비노출을 서버+2클라이언트에서 검증
- [ ] 실제 스킬창 버튼과 표시를 멀티클라이언트 PIE에서 검증

구현 체크와 실제 네트워크 검증 완료는 구분한다. `PlayerSelectionSnapshot`의 OnRep 직접 호출은 복제 전송을 검증하지 않으며, 레벨/SP 전송은 별도 `-VerifySkillProgression` 네트워크 테스트로 확인했다.

### 단계 C — 실행 Feature 분리

- [ ] Target Module: Self, WeaponTrace, Shape, Ground, Actor, Projectile
- [ ] Effect Module: Damage, Stun, Knockback, Buff, Spawn
- [ ] Presentation Module: Montage, Niagara, GameplayCue, Camera
- [ ] 공통 실행 Context와 단계별 훅 정의

### 단계 D — D1 이식 스킬 전환 (보류 / 현재 범위 제외)

사용자 요청에 따라 기존 D1 소스와 이식 스킬은 그대로 유지한다. 과거 계획의 Whirlwind Slash 파일럿, Shield Bash/Ground Breaker 모듈화, Projectile/AOE 전환, `RPGPlayerSkillAbilities.cpp` 분해는 현재 남은 작업에 포함하지 않는다.

### 단계 E — 검증 자동화

- [x] Definition의 기본 필드, 티어/옵션 수, 수치 Modifier 구조 검증기 추가
- [ ] 모든 Definition 에셋에 대한 일괄 검증 실행 및 수정
- [ ] 서버/클라이언트 RuntimeSpec 해시 일치 확인
- [ ] 스킬 연마 조합별 피해/범위/투사체 수 자동 테스트
- [ ] Listen Server에서 중복 피해와 GameplayCue 검증

## 7. 당장 지킬 규칙

- 신규 스킬 데이터는 `URPGSkillConfig`에 추가하지 않는다.
- 새 트라이포드를 만들기 전에 기존 StatTag 또는 Feature로 표현 가능한지 확인한다.
- 하나의 트라이포드 때문에 기존 Ability에 직접 `if`를 추가하지 않는다.
- 스킬 활성화 후에는 `URPGPlayerSkillComponent`를 다시 조회하지 않고 RuntimeSpec만 사용한다.
- D1 호환 속성명은 호환 Ability/Adapter에 보존하고 신규 모듈 API 이름과 분리한다.

## 8. 현재 작업 및 남은 필수 확인

[실행 기록](SKILL_AND_TRIPOD_HISTORY.md)은 해당 시점의 모듈·입력·검증 환경별 근거다. 아래 항목이나 `rg -n '^### .*검색어'`로 해당 절을 찾는다.

- 10월 4~11일 — [SP·소유자 복제](SKILL_AND_TRIPOD_HISTORY.md#sp-부족--소유자-전용-복제-검증-2026-10-04), 버튼–RPC–GAS, [원본 쿨타임](SKILL_AND_TRIPOD_HISTORY.md#원본-definition의-쿨타임-예측복제-검증-2026-10-11)
- 10월 12~25일 — [스킬창 배치](SKILL_AND_TRIPOD_HISTORY.md#스킬창-desired-레이아웃-2026-10-12), 입력·커서, 퀵슬롯 아이콘과 [RPC](SKILL_AND_TRIPOD_HISTORY.md#2026-10-25-실제-클라이언트-퀵슬롯-rpcowneronly-관측)
- 10월 25~29일 — 아래 대검 저장 항목, [실제 적중과 투지](SKILL_AND_TRIPOD_HISTORY.md#2026-10-27-저장-구성의-실제-적중과-투지-해방-연결), [누적 기여 HUD](SKILL_AND_TRIPOD_HISTORY.md#2026-10-29-누적-기여-hud의-실제-전투-관측)

### 2026-10-25 대검 개발용 기록 공급과 콘텐츠 생성 준비

[대검 4개 스킬을 재사용하는 직업·개발 프로필 초기화](SKILL_AND_TRIPOD_HISTORY.md#2026-10-25-대검-개발용-기록-공급과-콘텐츠-생성-준비)

### 2026-10-26 투지 해방 바인딩과 차지 4레벨 선택 저장

[대검 고유 능력과 차지 4레벨 선택 2개](SKILL_AND_TRIPOD_HISTORY.md#2026-10-26-투지-해방-바인딩과-차지-4레벨-선택-저장)

### 2026-10-26 범위 배율의 실제 HitQuery 연결

[RuntimeSpec의 `Shared.Stat.Radius`를 HitQuery에 적용](SKILL_AND_TRIPOD_HISTORY.md#2026-10-26-범위-배율의-실제-hitquery-연결)

### 2026-10-26 도약 범위 선택 실제 저장

[JumpSmash의 4·7레벨 범위 선택](SKILL_AND_TRIPOD_HISTORY.md#2026-10-26-도약-범위-선택-실제-저장)

### 2026-10-26 회전 베기 7레벨 범위 선택 저장

[WhirlWind의 `WideArea` 반경 배율 1.2](SKILL_AND_TRIPOD_HISTORY.md#2026-10-26-회전-베기-7레벨-범위-선택-저장)

### 2026-10-26 회전 4레벨 이동 선택 런타임 연결

[홀딩 이동 제한과 이동 속도 배율](SKILL_AND_TRIPOD_HISTORY.md#2026-10-26-회전-4레벨-이동-선택-런타임-연결)

### 2026-10-27 회전 4레벨 이동 선택 실제 저장

[이동 중 시전자 위치를 따라가는 판정 설정](SKILL_AND_TRIPOD_HISTORY.md#2026-10-27-회전-4레벨-이동-선택-실제-저장)

### 2026-10-27 돌진 거리 선택 연결과 실제 저장

[AssultBlade의 `LongReach`·`ExtraReach`](SKILL_AND_TRIPOD_HISTORY.md#2026-10-27-돌진-거리-선택-연결과-실제-저장)

### 2026-10-27 대검 첫 전투 쿨타임과 돌진 회복 선택

[초기 쿨타임과 돌진 회복 효과](SKILL_AND_TRIPOD_HISTORY.md#2026-10-27-대검-첫-전투-쿨타임과-돌진-회복-선택)

### 2026-10-27 차지와 도약의 기여 선택 및 공통 수신기

[차지·도약 기여 선택의 공통 수신 경로](SKILL_AND_TRIPOD_HISTORY.md#2026-10-27-차지와-도약의-기여-선택-및-공통-수신기)

### 2026-10-28 회전 종료 타격 선택 실제 저장

[WhirlWind 정의와 종료 몽타주 적용](SKILL_AND_TRIPOD_HISTORY.md#2026-10-28-회전-종료-타격-선택-실제-저장)

### 2026-10-28 네 번째 스킬 입력과 HUD 슬롯 실제 연결

[네 번째 입력 액션과 HUD 슬롯 연결](SKILL_AND_TRIPOD_HISTORY.md#2026-10-28-네-번째-스킬-입력과-hud-슬롯-실제-연결)
