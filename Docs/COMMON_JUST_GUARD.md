# 공통 저스트 가드 (Common Just Guard)

## 플레이 규칙

- 전 직업의 플레이어 Pawn에 기본 생성되는 `URPGJustGuardComponent`가 방어를 담당한다. 무기 장착, 대검 클래스, 스킬 슬롯, 기존 Block 어빌리티 지급 여부에 의존하지 않는다.
- 기본 키 **C**, 기존 `IA_Block` / `InputTag.MustBeHeld.Block`의 입력 설정 슬롯을 재사용한다. 이제 홀드가 아닌 Enhanced Input Started(한 번의 누름)만 사용한다. 키 재설정은 기존 입력 옵션 경로를 따른다.
- 공격자 위에 청색 **JUST GUARD [키]** 예고가 뜨고, 타격 접근 시 흰색 **GUARD NOW [키]**로 바뀐다. 적의 방어 가능한 투사체는 이동하는 자신의 위치 위에 별도로 예고를 표시한다.
- 서버가 입력을 받은 시점부터 0.32초 동안 단 한 번의 방어 가능한 적중을 무효화한다. 성공하면 다음 입력을 바로 허용하고(입력 사이 최소 0.06초), 실패하면 창 만료 후 0.75초 동안 새 시도를 받지 않는다. 키를 계속 눌러 창을 갱신할 수 없다.
- 스킬 몽타주 실행 중, 행동 제어(기절/경직/넉백/공중 상태), 사망, 무적, 탑승, 아바타 교체/인스턴스 권한 회수 상태에는 공통 방어를 허용하지 않는다. 이미 수락한 입력도 적중 시 다시 확인한다.
- 성공 시 한 번만 기존 금속 충돌음 `SC_BlockedMelee`, `NS_BlockImpact`, Notify 없는 공용 상체 방어 몽타주 `AM_BlockMontage`를 재생한다. 표현용 몽타주는 ASC 승인 스킬 몽타주를 중단하거나 무적 태그·공용 시간 배율을 쓰지 않는다. Pawn 기본값에서 표현 에셋을 교체할 수 있다.

## 기존 C++ / Blueprint 조사와 정리

| 기존 요소 | 이번 책임 정리 |
|---|---|
| `GA_Player_Block` | 기존 무기 지급 BP의 0.25초 막기와 후속 공격/GameplayCue 루트. `BP_PlayerWeapon` 기본 지급에서 제거. 자산·태그는 기존 참조 호환을 위해 보존하고 공통 입력/피해 판정에서 분리한다. |
| `DA_InputConfig`, `IA_Block` | 이미 존재하는 입력 액션과 Tag 재사용. `IMC_Default`에는 이전에 Block 매핑이 없었으며 원본은 보존하고 캐릭터 컨트롤러의 공통 transient 복제 컨텍스트에 C를 기본 매핑한다. `IMC_GreatSword`에는 Block 매핑이 없으므로 수정하지 않는다. |
| `UNPCCombatComponent::OnHitTargetActor` | 기존 방향/Blocking 태그 → SuccessfulBlock 이벤트 분기를 공통 서버 판정으로 교체. 대검 반격 어빌리티의 기존 `TryInterceptWeaponHit` 우선 경로는 그대로 유지. |
| `ARPGProjectileBase::ProcessProjectileImpact` | 기존 방향/Blocking 태그 의존 대신 공통 방어 가능 투사체의 서버 판정. 성공 시 피해 적용과 HitReact 호출을 생략하고 기존 비행 종료만 처리한다. |
| `IsValidBlock`, `Player.Status.Blocking`, `Player.Event.SuccessfulBlock`, 기존 GameplayCue | 레거시 BP 직렬화/참조 호환을 위해 남겨 둔다. 공통 시스템의 권한이나 상태에는 사용하지 않는다. |
| 대검 이단 패링 시제품 | 이번 작업에서 변경하지 않는다. 비출시 시제품의 실행 인자·가드 단계·대검 반격 스킬 정의도 보존한다. |

## 공격 제작 계약

- 기존 NPC 무기/손 타격 몽타주의 `ANS_ToggleWeaponCollision` NotifyState를 공격 단위로 인식한다. 서버가 현재 몽타주의 현재 섹션 안에서 다음 충돌 구간(최대 0.65초 선행)을 관측한다. 가디언 `AM_Guardian_MeleeAttack`의 두 충돌 Notify는 서로 다른 예고/판정 구간이다.
- 최소 0.10초 앞서 예고가 시작된 구간만 방어를 허용한다. 실제 적중 시 동일 몽타주 실행/Notify 구간인지 재확인하므로 취소, 섹션 이동, 즉시 적중, 이전 공격의 예고가 남아 있는 경우는 무효다. 공격에 `NPC.Status.Unblockable` 태그가 있으면 예고와 공통 방어 모두 막는다.
- NPC 발사체는 발사 시 예고를 등록하며, 충돌 이후 즉시 종료한다. 풀 재사용 시 새 발사 상태와 예고를 등록한다. NPC가 아닌 발사체에는 예고가 없다. 발사체의 Telegraph 기본값 `bAllowProjectileGuard`로 opt-out 가능하다. 네트워크에서 복제되지 않는 발사체는 방어 가능으로 승인하지 않는다.
- 본 계약은 기존 무기/손 충돌 및 NPC 투사체 공격 경로에 적용된다. 타격 경로가 다른 AOE, 지속 장판, 순수 GameplayEffect, 별도 보스 기믹은 자동 방어 대상으로 분류하지 않는다. 해당 유형을 공통 저스트 가드로 지정할 때는 피해/반응 전 동일한 권위 경계와 선행 예고를 추가로 연결해야 한다.

## 권위 / 파티 독립성

- 입력 RPC에는 대상, 타임스탬프, 성공 결과, 피해량이 없다. 소유 Pawn의 서버가 현재 서버 시간과 생존/행동/권한 상태만으로 시도를 수락한다.
- 예고는 공격자별 복제 상태이고, 여러 피해자에게 공유되지만 피해자가 이를 소비하지 않는다. 타격 소비 상태는 피해자 컴포넌트별이다. 공격자 무기 충돌 중복 제거 역시 각 피해자별로 작동한다.
- 공통 방어 판정은 실제 적대적 서버 충돌에서만 호출한다. 성공하면 해당 피해자에 대한 `Shared.Event.Hit` / 피해 및 피격 반응 호출 자체를 생략한다. 다른 파티원에게 피해를 주는 동일 타격은 정상 처리된다. 성공 이벤트는 해당 플레이어 액터의 관련 클라이언트에만 전달하는 cosmetic multicast다.
- 기존 대검 반격은 그 어빌리티 자신의 승인 조건(정면, 거리, 스킬 활성 몽타주)을 유지하고 공통 시도를 소비하지 않는다. 공통 방어는 반격을 발동시키지 않는다.

## 검증

- `ProjectRPG.Combat.JustGuard.Timing`: 입력 없음, 유효/만료된 창, 소비 및 연속 입력, 회복, 상태 무효화.
- `ProjectRPG.Combat.JustGuard.ParticipantIsolation`: 별도 피해자 입력/소비 및 동일 공격 독립성.
- 비출시 `-RPGJustGuardNetworkProof`: 전용 서버/두 실제 클라이언트, 기존 Guardian 공격 어빌리티 및 무기 충돌, 기존 입력 액션의 Started 바인딩. 소스의 `RPGJustGuardNetworkProbe.cpp` 참조. 검증에서는 결과/피해 이벤트를 합성하지 않는다.

### 재검증 방법 및 2026-12-02 결과

이미 빌드된 독립 RuntimeProject 경로에서 루프백 Iris 전용 서버와 소유/관측 클라이언트를 실행한다. 기존 정상 에디터·DLL, 사용자 디렉터리를 변경하지 않는다.

```powershell
Scripts/Network/Run-JustGuardNetworkTest.ps1 -RuntimeProject <검증용_프로젝트_경로> -Visible
```

- UE 5.8.4에서 본인 변경 번역 단위/생성 코드 컴파일 및 기존 오브젝트 고정 사본과 격리 링크 성공.
- Timing 및 ParticipantIsolation 2/2 성공, 오류·경고 0. 기존 GreatSword BerserkLifecycle 회귀 1/1 성공(기존 진단 로그 수준 경고 10, 오류 0). 대검 반격/이단 패링 소스 변경 없음.
- BP_PlayerWeapon의 기존 기본 어빌리티 6개 중 레거시 Block 지급만 제거하여 5개 유지. 별도 프로세스 재로드 및 BP 컴파일 성공. 입력 원본 DA/IMC는 그대로 두고 복제된 공통 컨텍스트의 C 매핑과 실제 입력 Started 바인딩을 양쪽 클라이언트에서 확인했다.
- 루프백 전용 서버의 기존 GA_Guardian_Melee2 두 번을 실제 무기 충돌로 실행했다. 별도 피해 이벤트/가드 결과 합성 없이 Enhanced Input 액션을 주입했다(자동화이므로 물리 키 수동 조작 시험과 구분).
  - 1회: 가드한 소유 플레이어 HP 100→100, 가드하지 않은 파티원 HP 100→95, 각각 성공 횟수 1/0.
  - 2회: 두 사람이 각각 가드, HP 100→100 및 95→95, 누적 성공 횟수 2/1. 보호된 플레이어의 행동 제어 상태 관측 0.
  - 서버 및 두 클라이언트 모두 성공, 클라이언트 양쪽에서 기존 방어 몽타주 렌더 경로 관측. 무화면/실제 D3D11 화면 실행 모두 성공, 후자는 청색 예고와 성공 불꽃/자세 캡처 보존.
- 로컬 결과: `Saved/BuildChecks/CommonJustGuard01/Completion.json`. 검증 임시 모듈/바이너리는 실행 종료 후 폐기하므로 해시는 당시 증거로만 사용한다. 고지연·패킷 손실 및 각 신규 AOE 제작 경로는 이 검증 범위가 아니다.