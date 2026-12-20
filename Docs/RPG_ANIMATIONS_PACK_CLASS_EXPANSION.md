# RPG 애니메이션 팩 기반 직업 확장 가이드

- 조사 기준: 프로젝트의 2026-12-06 기록 및 로컬 콘텐츠 디렉터리.
- 상태: 보유 에셋 조사와 제작 방향 제안. 신규 직업의 확정 설계나 구현 완료 기록이 아니다.
- 선행 문서: [플레이어블 직업 설계 방향](PLAYABLE_CLASS_DESIGN_DIRECTION.md), [공통 이동 애니메이션 프로필](COMMON_LOCOMOTION_PACK.md), [스킬·연마 모듈화 구조](SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md).

## 1. 목표와 기본 방향

보유한 `RPG_Animations_Pack`을 활용해 기존 대검 전사에 이어 다양한 무기와 직업을 제작한다. 새 직업마다 캐릭터나 공통 전투 시스템을 다시 구현하는 대신, 공통 이동·스킬·성장 구조에 직업 전용 무기, 애니메이션, 스킬과 고유 능력을 연결한다.

기존 직업 설계 문서의 방향을 유지한다. 모든 직업은 혼자서도 공격과 기본 생존이 가능하고, 파티에서는 각자의 공격 기회와 생존을 보조한다. 전투 편성은 최대 8개, 선택 가능한 액티브 스킬은 최종 12~16개를 기본안으로 하며, 기본 공격·회피·직업별 고유 능력은 별도다. 추가 직업명·스킬·고유 능력·출시 순서는 후보이며 별도 확정이 필요하다.

## 2. 보유 에셋 구성

원본 경로는 `Content/Characters/Animations/Packs/RPG_Animations_Pack/Anims/`이다. 아래 수치는 해당 디렉터리의 하위 `.uasset` 파일 집계이며, 방향별 변형, 콤보, Root Motion/InPlace 버전 등을 포함한다. 서로 다른 독립 모션의 수나 실제 사용 가능성이 검증된 수는 아니다.

| 계열 | 파일 수 | 확인된 폴더와 활용 방향 |
|---|---:|---|
| `Base_Move` | 1,045 | 대기, 걷기·달리기·질주, 점프, 구르기, 웅크리기 |
| `TwoHand_Base` | 1,183 | 양손 무기 이동, 공격, 돌진, 방어, 패리, 스킬, 무기 전환 |
| `TwoHand_Up` | 1,048 | 다른 양손 무기 자세와 이동·공격·스킬 |
| `OneHand_Base` | 1,274 | 한손 무기 이동, 공격, 스킬, 방패, 무기 전환 |
| `OneHand_Up` | 1,164 | 다른 한손 무기 자세와 이동·공격·방패 스킬 |
| `Spear` | 2,471 | 창 이동, 공격, 투척, 회피, 방패, 스킬 |
| `Bow` | 983 | 활 이동, 공격, 점프·구르기 공격, 회피, 스킬, 무기 전환 |
| `Magic` | 30 | 마법 공격 15종과 각 InPlace 버전 |
| `Actions` | 232 | 상자, 운반, 제작, 낚시, 채광, 채집 등 상호작용 |
| `NPC` | 154 | 대화, 앉기, 인사, 대기 등 |
| `Hit` / `Dead_Pose` / `Enemy_Attack` / `Torch` | 91 / 16 / 44 / 821 | 피격·사망, 적 공격, 조명 도구 등 |

## 3. 이미 구현된 활용 사례

### 3.1 플레이어 이동

아래 여섯 작업은 기존 구현 및 검증 기록에 완료로 남아 있으며, 로컬 파생 에셋도 존재한다.

| 작업 | 구성 | 파생 에셋 수 | 기능 커밋 |
|---|---|---:|---|
| 공통 비무장 이동 | Idle/Walk/Run 및 1D BlendSpace | 4 | `aa989a7f` |
| 이동 전환 | 출발, 정지, 이동 중 좌·우 급선회와 반전 | 5 | `f046c046` |
| 점프·착지 | 정지/이동 이륙, 공중, 속도별 착지 | 6 | `7838249f` |
| 비무장 질주 | Sprint 및 확장 BlendSpace | 2 | `a413d41f` |
| 제자리 회전 | 좌·우 45°/90°/135°, 180° | 7 | `3aef71de` |
| 대검 일반 무장 이동 | Idle/Walk/Run/Sprint 및 1D BlendSpace | 5 | `d5986ae6` |

이 여섯 작업의 파생 에셋 29개(시퀀스 26개, BlendSpace 3개)는 `Content/LocalRPGAnimations/Common/` 및 `Content/LocalRPGAnimations/GreatSword/`에 있다. Manny 체인 이름 기반 리타게팅, Root Motion 해제·Root Lock, 반복 이동의 표면 발소리 및 보폭에 맞춘 재생률 조절을 적용했다. 기존 `ABP_Player`, `ALI_Player`와 대검 전용 AnimLayer를 활용한다. 선택형 로컬 프로필을 찾을 수 없을 때의 기존 이동 폴백도 유지한다. 이후 궁수 일반 무장 이동의 신규 파생 에셋 5개와 별도 레이어는 9절에 기록한다.

대검 적용은 일반 무장 이동에 한정한다. 기존 폭주·타깃 고정 이동은 그대로이며, 공통 비무장 웅크리기는 보류 상태다. 이동 자동화·빌드·그래프 검증의 상세 범위와 이후 남은 시각적 품질·실제 다인 이동·쿠킹 검증은 [공통 이동 계약](COMMON_LOCOMOTION_PACK.md)을 따른다.

### 3.2 상호작용·NPC

| 기능 | 원본 모션 | 연결된 파생 에셋/사용 위치 |
|---|---|---|
| 폐광 보급 상자 개봉 | `Actions/Chest/InPlace/AS_Chest_Open_1_InPlace` | `A_SupplyChestOpen`, `AM_SupplyChestOpen` |
| 폐광 보급 물약 줍기 | `Actions/Carry/AS_Carry_A_PickUp` | `A_SupplyPotionPickup`, `AM_SupplyPotionPickup` |
| 유나 대화 제스처 | `NPC/Dialogue/AS_Dialogue_1` | `A_YunaDialogue`, 입문 1 맵의 유나 |

상자와 물약은 `Content/Blueprints/Character/Player/Anim/Interaction/`, 유나의 시퀀스는 `Content/Maps/Progression/`에 존재한다. [월드 루팅 계약](ITEM_LOOT_SOURCES.md)과 [시나리오 저작 문서](NARRATIVE_CONTENT_AUTHORING.md)에 연결 및 검증 내역이 기술되어 있다.

## 4. 직업별 활용 후보

적합도는 확인된 파일 구성과 구현 부담을 기준으로 한 상대적 제안이다. 실제 무기 그립·포즈, 공격 타이밍, 모션 전환, 스킬별 연출은 에디터에서 후보를 직접 재생해 확인한다.

| 직업 후보 | 활용 계열 | 전투 콘셉트 | 적합도 및 보완점 |
|---|---|---|---|
| 대검 전사 | `TwoHand_Base`, `TwoHand_Up` | 강한 한 방, 차지, 폭주 | 매우 높음. 기존 직업 및 일반 무장 이동 활용 |
| 궁수 | `Bow` | 이동 사격, 집중 조준, 거리 조절 | 매우 높음. 활·화살 메시/소켓, 발사 타이밍과 투사체 구현 필요 |
| 창방패 기사 | `Spear`, `Spear/Shield` | 가드, 반격, 관통 연격 | 매우 높음. 창·방패 동시 장착/그립과 직업 자원 확인 필요 |
| 원소술사 | `Magic`, `Base_Move` | 화염·냉기 주문 연계, 범위 제어 | 높음. 지팡이 자세, 시전 이동, 반복 시전 및 주문 VFX 보강 가능성 |
| 한손검 검사 | `OneHand_Base`, `OneHand_Up` | 빠른 공격, 연계, 기동성 | 매우 높음. 두 자세 계열 중 그립과 일관된 실루엣 선택 |
| 창술사 | `Spear` | 긴 사거리, 연속 공격, 방향성 | 매우 높음. 창방패와 공격/방어 구조 차별화 |
| 검방패 기사 | `OneHand_Base/Shield`, `OneHand_Up/Shield` | 근거리 방어·반격, 방패 스킬 | 매우 높음. 창방패와의 차별화 및 동시 장착 검증 |
| 성직자 | `Magic`, 공통 모션 | 공격과 보호·회복 연계 | 보통. 전용 보호·회복 제스처 및 시각효과 보강 가능성 |
| 쌍검 암살자 | 기존 한손·공통 모션 참고 | 짧은 연계, 기동성 | 낮음. 전용 쌍검 계열이 확인되지 않아 양손 그립·공격 동작 추가 제작 필요 |

### 초기 직업 4종의 설계 연결

기존 설계가 제안한 대검 전사·궁수·창방패 기사·원소술사를 우선 후보로 유지한다. 아래 모션 계열은 해당 스킬을 제작할 때 살펴볼 후보이며, 이름만 보고 개별 모션을 확정하지 않는다.

| 직업 | 기존 중심 스킬 및 고유 능력 후보 | 모션 조사 시작점 |
|---|---|---|
| 대검 전사 | 돌진 베기, 도약 강타, 차지 슬래시, 회전 베기 및 기존 투지/폭주 | 기존 스킬을 보존하고 `TwoHand_Base/Skills`, `Attack_Dash`, `Block`, `Weapon_Parry`에서 추가 후보 확인 |
| 궁수 | 후퇴 사격, 연속 사격, 관통 사격, 올가미 덫, 집중 조준 | `Bow/Attack_A~E`, `Attack_Roll`, `Attack_Jump`, `Skill`, `Movement`, `Dodge` 및 상호작용 동작 |
| 창방패 기사 | 진격 찌르기, 받아치기, 관통 연격, 방벽 전개, 방패 자세 | `Spear/Attack_A~G`, `Skills`, `Shield`, `Dodge`; 실제 창·방패 손 배치 검토 |
| 원소술사 | 화염탄, 서리 파동, 화염 지대, 얼음창, 원소 융합 | `Magic/AS_Magic_Attack_1~15`, `Magic/InPlace`, 공통 이동 및 별도 시전 포즈 후보 |

## 5. 추천 제작 순서

1. 기존 대검 전사의 이동·전투 연결을 기준 사례로 활용한다.
2. 궁수: 팩에 활 전용 이동, 구르기·점프 사격, `AS_Bow_Skill_1`~`11`이 있어 첫 원거리 직업 후보로 적합하다. 근거리 대검과 다른 무기/투사체/시전 구조를 공통 시스템에 연결해 본다.
3. 창방패 기사: 창과 방패 전용 모션을 활용해 장비 및 방어·반격 중심 직업을 구체화한다.
4. 원소술사: 마법 동작과 주문 효과를 연계하고 부족한 전용 무장 이동·시전 포즈를 확인한다.
5. 한손검 검사 및 창술사: 기존 근접 공격과 차별화되는 연계·거리 운용을 중심으로 확장한다.
6. 검방패 기사·성직자·쌍검 암살자는 역할 중복과 추가 모션 제작 부담을 고려해 후속 후보로 검토한다.

이는 제작 순서 제안이며 기존 로드맵의 출시 직업 수나 작업 우선순위를 변경하지 않는다. 실제 착수 전 최신 담당 예약과 기능 계약을 확인한다.

## 6. 신규 직업 제작 시 공통 구조 재사용

| 영역 | 기존 구조 | 직업 추가 시 작성·확인할 것 |
|---|---|---|
| 이동 애니메이션 | `ABP_Player`, `ALI_Player`, `URPGPlayerAnimInstance` | 비무장 프로필 재사용, 직업 무장 이동만 전용 데이터 연결 |
| 무기 애니메이션 | `URPGPlayerLinkedAnimLayer`, 대검 전용 `AnimLayer_GreatSword` | 무기 계열 전용 Linked AnimLayer, 무장/수납·타깃 고정·회피·공격 연결 |
| 직업 정의 | `URPGPlayerClassDefinition`, `URPGPlayerClassComponent` | ClassId, 허용 무기, 직업 스킬 목록, 기본 편성, 고유 능력 |
| 전투 및 스킬 | GAS, 기존 Skill Definition/Ability, 공통 전투 판정 | Montage, Notify, 스킬 효과, 비용·쿨타임·연마, 직업 고유 실행 규칙 |
| 성장과 UI | 기존 직업별 성장/생성/편성 계약 | 서버 직업 등록·초기 장비·습득/해금·고유 게이지, 공통 UI 연결 |

현재 확인된 실제 직업 정의는 `Content/Blueprints/GameData/PlayerClass/DA_Class_GreatSwordWarrior.uasset`이며, 기존 대검 계열 외에 궁수의 독립 애니메이션 계열을 9절과 같이 추가했다. 신규 플레이 가능한 직업 정의 및 장비는 위 확장 계약에 맞춰 별도로 작성해야 한다. 기존 장비 열거형에는 Bow, Staff, Shield, OneHandSword, GreatSword 등이 있지만 Spear는 별도 항목이 없으므로 창 계열 구현 시 장비 식별·저장 호환성과 무기/방패 조합을 확인해야 한다.

공통 Player나 UI에 직업별 분기를 반복해서 추가하지 않고, 직업·무기 데이터와 전용 실행 모듈을 통해 확장한다. 기존 직업의 저장·전투·스킬 편성과 폴백을 보존한다.

## 7. 직업별 애니메이션 제작 작업 흐름

- [ ] **모션 선정**: 원본 폴더와 미리보기를 확인해 Idle/Walk/Run/Sprint, 방향 이동, 무기 전환, 회피·피격, 기본 공격과 우선 스킬 후보를 목록화한다.
- [ ] **리타게팅**: 기존 Manny 체인 이름 기반 리타게팅 도구를 재사용하고, 원본을 수정하지 않으며 그립·루트·체인·발 접촉을 확인한다.
- [ ] **무장 이동 작성**: 별도 직업/무기 계열 프로필과 Linked AnimLayer에 연결하고, 이동 속도에 따른 보폭·재생률·BlendSpace 보간 및 안전한 폴백을 점검한다.
- [ ] **전투 모션 연결**: 기본 공격·회피와 중심 스킬 4개 내외부터 Montage/Notify 및 서버 권위의 스킬 실행을 연결한다. 이후 8개 편성과 고유 능력을 완성하고 12~16개 후보로 확장한다.
- [ ] **직업 연결**: 직업 정의, 허용 무기, 장비 외형·소켓, 성장/캐릭터 생성/편성, 직업별 고유 능력 및 UI를 연결한다.
- [ ] **검증**: 에셋·그래프 저장/재로드와 컴파일, 실제 게임 화면에서 몸·무기 접촉, 보폭·발 미끄러짐, 동작 연결, 전투 중단, 서버 및 소유/관찰 클라이언트를 확인하고 누락 폴백 및 패키지 쿠킹을 별도 검증한다.

모션 후보 목록에는 직업, 모션 역할, 원본 경로, 파생 경로, 그립/슬롯, Root Motion 사용 여부, Notify/시전 구간, 구현 및 검증 상태를 남긴다. 에셋 파일 이름만으로 실제 동작이나 스킬 타격 타이밍을 확정하지 않는다.

## 8. 원본 팩 관리와 배포 주의사항

- `Content/Characters/Animations/Packs/RPG_Animations_Pack/` 및 `Content/LocalRPGAnimations/`는 현재 `.gitignore`에서 추적 제외된다. 보유한 원본 팩과 로컬 파생 모션을 무단 배포하지 않는다.
- 기존 공통 이동 저작·연결 스크립트(`ConfigureCommonLocomotionPack.py`, `BindCommonLocomotionProfile.py`, `ConfigureGreatSwordLocomotionPack.py`, `BindGreatSwordLocomotionProfile.py`)의 독립 물리 프로젝트 저작, 읽기 전용 검사, 기존 파일 보호 방식을 참고한다.
- 로컬 프로필이 없는 환경에서 기존 공통 이동이 정상 작동하는지 유지한다. 신규 직업의 필수 모션·장비가 누락된 경우의 동작과 배포 허용 범위는 해당 직업의 구현 계약으로 정한다.
- 실제 출시 빌드에서 로컬 프로필을 사용하려면 명시적인 쿠킹 입력과 에셋 사용·배포 권한 확인이 필요하다. 문서 작성만으로 쿠킹이나 시각 검증 완료를 주장하지 않는다.

## 9. 궁수 구현 1단계: 일반 무장 이동 (2026-12-06)

`MasterAnimLayer_Bow`는 공통 `ALI_Player`를 구현하는 독립 네이티브 `URPGPlayerLinkedAnimLayer`의 Blueprint 계열 루트다. `AnimLayer_Bow`는 이를 상속하는 데이터 전용 자식으로, 로컬 선택 경로에 활 이동 프로필을 지정한다. `MasterAnimLayer_Player`나 기존 대검 계열을 상속하지 않으며 공유 `ABP_Player`의 무기/비무장 선택, Montage 슬롯 및 무기 로드아웃의 기존 `WeaponAnimLayerToLink` 연동은 그대로 사용한다. 무기 계열 변화 시 기존 `LinkAnimClassLayers`/`UnlinkAnimClassLayers` 경로를 사용한다.

이 단계의 범위는 일반 전방 무장 이동이었다. 당시 일반 및 타깃 고정 상태 모두 일반 이동 표현을 사용했으며, 이후 11절에서 Bow 전용 방향 이동을 추가한다. 대검의 폭주나 방향 이동 에셋을 참조하지 않는다. 로컬 프로필이 없다면 기존 공개 `BS_Unarmed`를 중립 폴백으로 사용한다. 이는 동작을 안전하게 유지하기 위한 임시 롤백 포즈이며 완성된 활 그립은 아니다. 이 단계에서 새 직업 생성, 실제 활/화살 무기 액터, 기본 공격·스킬, 서버 성장·편성은 활성화하지 않았다.

| 로컬 시퀀스 | 팩 원본 | 기준 속도(cm/s) | 재생률 |
|---|---|---:|---:|
| `A_BowIdle` | `Bow/Movement/Idle/Idle/AS_Bow_Idle_A` | 0 | 1.0 |
| `A_BowWalk` | `Bow/Movement/Walk/Base/InPlace/AS_Bow_Walk_F_InPlace` | 164.45 | 1.0 |
| `A_BowRun` | `Bow/Movement/Run/Base/InPlace/AS_Bow_Run_F_InPlace` | 400 | 0.81174 |
| `A_BowSprint` | `Bow/Movement/Sprint/Base/A/InPlace/AS_Bow_Sprint_A_F_InPlace` | 560 | 0.83039 |

`Content/LocalRPGAnimations/Bow/BS_BowNormalPack.uasset`는 위 4개 InPlace/Root Lock 시퀀스를 사용하는 1D GroundSpeed 프로필이다. 원본 이동량 기반 속도는 걷기 164.45, 달리기 492.77, 질주 674.38cm/s이며 기존 이동 속도에 맞춰 재생률을 조정했다. 걷기·달리기·질주의 양발에는 기존 표면 발소리 노티파이가 있으며, 정지에는 없다. 기존 `GetArmedNormalLocomotion` native 캐시가 선택을 담당한다. 공개 Bow 레이어 두 개와 기존 공통 구조는 로컬 원본 팩/파생 에셋의 하드·소프트 패키지 의존성을 만들지 않는다.

`Scripts/Editor/ConfigureBowLocomotionPack.py`는 기본 `verify` 읽기 전용, 명시적인 독립 물리 프로젝트(`RPG_PACK_PRIVATE_ROOT`)의 `author`, `clips`, `profile` 단계에서만 신규 파생 에셋을 작성한다. `Scripts/Editor/BindBowLocomotionProfile.py`는 기본 저장본 검증이며 `RPG_PACK_BIND=1`에서 새 계열 2개만 작성한다. 기존 에셋은 덮어쓰지 않는다. 기존 1D BlendSpace resampling 유틸리티는 위 Bow 프로필 한 경로를 추가 허용하며, 게임 런타임 코드는 변경하지 않았다.

검증 범위는 프로필 저장/새 프로세스 재로드, 실제 ABP 클래스/플레이어 메시와 무기 인스턴스 테스트 fixture의 동적 Bow 연결·대검 복귀, 일반 포즈의 평가 시간 및 400~560cm/s 보간, 발소리 노티파이, 무장/수납, 프로필 누락 폴백이다. 실제 활 무기와 손의 접촉, GPU 시각 품질, 실제 다인 플레이, 타깃 고정 사방향 이동과 패키지 쿠킹은 후속으로 검증한다.

UE 5.8 Editor 빌드와 새 프로세스 저장본 재로드 성공. 독립 사본에서 Animation 자동화 12개 모두 성공(실패 0, 엔진 연결 확인 HTTP 타임아웃 경고 1), 프로필을 제외한 새 프로세스 및 원본 프로젝트의 실제 설치 DLL에서도 각각 12/12 성공(실패·검사 경고 0). 검증한 공개 레이어 2개 및 로컬 프로필/모션 5개를 해시 일치로 원본에 설치했으며 이전 공통·대검·팩 입력 725개 파일의 해시를 보존했다. 로컬 결과: `Saved/BuildChecks/BowLocomotion01/Completion.json`.

## 10. 궁수 구현 2단계: 임시 활 외형과 무기 휴대 데이터

`SM_BowPlaceholder`는 빠르게 장비 외형을 확인할 수 있도록 만든 단순한 비기능성 판상 장식 메시다. 전용 공격, 시뮬레이션 또는 투사체가 없고 실제 활의 제작 정보나 물리적 설계를 뜻하지 않는다. `BP_PlayerBow`는 기존 대검 Blueprint를 상속하지 않고 같은 `ARPGPlayerWeapon` 네이티브 부모에서 독립적으로 구성하며, `WeaponAnimLayerToLink`에 기존 `AnimLayer_Bow`를 설정한다.

`ARPGPlayerWeapon`의 휴대 표현 데이터에서 발도/수납 소켓, 상대 이동·회전 및 기존 수납 몽타주 사용 여부를 지정한다. 기본값은 기존 대검의 `WeaponHandSocket`/`WeaponBackSocket`, 단위 변환, 기존 몽타주 유지다. 임시 Bow 계열은 왼손 본 `hand_l`을 따라가고 `WeaponBackSocket`에 수납한다. 궁수 전용 수납 몽타주가 없는 동안 기존 대검의 수납 동작을 재생하지 않고 서버의 기존 자동 수납 시점에 바로 수납한다. 공통 ABP, 대검 그래프, 이동/복제/공격 승인 규칙은 변경하지 않는다.

`DA_Item_BowPlaceholder`는 `GameItem.Equipment.Weapon.Bow`라는 독립 개발용 장비 정의이며 양손 무기 식별, 기존 무기 세트 슬롯, 해당 BP 및 초기 수납 소켓을 지정한다. 이 단계에서는 기본 공격·입력·스킬·성장·캐릭터 생성·백엔드 품목 지급을 활성화하지 않는다. 실제 직업 장비 설정은 후속에 연결한다.

`Scripts/Editor/ConfigureBowEquipment.py`는 독립 물리 프로젝트에서만 임시 장식 메시와 Bow BP/정의를 신규 작성한다. 기본은 저장본 읽기 검증이다. 사용자 요청대로 임시 외형의 실제 인게임 시각 품질, 최종 그립·수납 변환, 방향 이동과 직업 전투 기능은 별도 후속 범위로 유지한다.

검증: 독립 엔진 프로젝트에서 장식 메시를 작성·재로드했고, 공동 정상 빌드에서 생성된 게임 모듈을 해시 고정한 별도 RuntimeProject에서 BP와 장비 정의를 작성·재로드했다. 엔진 데이터 검증 `Valid=1` 및 기존 대검·공통 ABP/팩 비참조를 확인했다. 실제 Bow 아이템 정의가 가리키는 Bow BP와 기존 플레이어 메시의 네이티브 자동화 검사에서 왼손 부착, 10초 뒤 등 수납, 공통 무장 포즈·Bow 레이어 평가·대검 복귀와 실제 장식 메시 충돌 비활성화를 확인했다. `ProjectRPG.Animation` 12/12(오류·경고 0), `ProjectRPG.Item.WeaponLoadout` 5/5 성공(기존 모형/등록 경고 7, 오류 0). 검증한 세 에셋은 해시 일치로 원본 프로젝트에 설치했다. 이 검증은 실제 서버 아이템 지급이나 직업 선택, GPU 그립 품질 및 다인 전투 검증을 의미하지 않는다. 근거: `Saved/BuildChecks/BowEquipment02/Completion.json`.

## 11. 궁수 구현 3단계: 타깃 고정 방향 이동

기존 `MasterAnimLayer_Bow`의 일반 무장 분기 출력은 그대로 유지하고 `ArmedLocomotionState`의 최종 출력 앞에 0.1초 블렌드 선택기를 추가한다. 타깃 고정 태그 `Player.Status.TargetLock`의 게임 스레드 캡처, 유효한 선택형 방향 프로필, 스켈레톤 호환을 모두 만족할 때만 별도 2D 플레이어 노드를 사용한다. 일반 무장·프로필 누락·잠금 해제 시 기존 일반 이동으로 복귀한다. 대검 폭주 태그는 Bow의 방향 전환을 제어하지 않으며 공통 ABP, ALI, 대검 레이어, 이동 권위 및 장비/공격 규칙은 그대로다.

`OptionalArmedDirectionalLocomotionPath`는 기본 빈 문자열이고 `AnimLayer_Bow`에서만 `/Game/LocalRPGAnimations/Bow/Directional/BS_BowDirectionalPack.BS_BowDirectionalPack`을 설정한다. 해당 프로필은 초기화 시 한 번만 읽어 캐시하고 클래스·스켈레톤·축 범위·36개 샘플·Root Lock·재생률·방향 랩 경계가 유효할 때 사용한다. `GetArmedLocomotionDirection`은 기존 메인 인스턴스의 계산된 `LocomotionDirection`을 읽고, 속도는 기존 `GroundSpeed` 입력을 공유한다. 게임플레이 ASC 탐색이나 로드 작업을 평가 스레드에 추가하지 않는다.

| X 속도(cm/s) | Y 방향(도) | 사용 모션 |
|---:|---|---|
| 0 | -180~180, 45 간격 | 기존 Bow Idle 전체 방향 공통 |
| 160 | 8방향 및 후방 양 경계 | 전후좌우·대각선 Walk |
| 400 | 동일 | 전후좌우·대각선 Run |
| 560 | 동일 | 전방 기존 Sprint, 그 외 Run의 재생률 보정 |

방향은 기존 UE 계산 기준으로 전방 0, 좌측 -90, 우측 +90, 후방 ±180이며 두 후방 경계에 같은 모션/재생률을 넣어 랩 입력을 보존한다. 전방 모션 네 개는 이전 에셋을 그대로 사용한다. `ConfigureBowDirectionalLocomotion.py`는 나머지 14개 방향별 Walk/Run을 같은 Manny 스켈레톤으로 리타게팅하고 양발 표면 발소리, InPlace/Root Lock을 적용한다. 원본 이동량을 실제 측정해 각 속도에 맞게 재생률을 조정한다. 16종 걷기/달리기 원본의 방향은 전방 기준 최대 약 1.0도 이내의 차이로 확인했다. 560cm/s의 전방 외 표현은 별도의 전용 질주가 아니라 속도에 맞춘 Run으로, 빠른 후방/측면 동작의 시각적 타당성은 이후 플레이 튜닝에 속한다.

`BindBowDirectionalLocomotion.py`는 기존 Bow Blueprint의 물리적 사본 두 개에만 방향 분기를 저작한다. 공개 BP는 2D 로컬 프로필의 하드·소프트 패키지 참조를 갖지 않는다. `BindBowLocomotionProfile.py`의 검증은 추가한 다섯 노드만 정규화해 이전 일반 이동 연결을 보존하는지 확인한다. 새 2D 에셋의 런타임 삼각 분할도 재계산·검증한다. 팩 원본과 새 파생 15개 에셋은 계속 Git 제외로 유지한다.

검증: UE 5.8 Editor UHT/23작업 빌드 성공, 독립 프로젝트 저장본을 새 프로세스에서 재로드해 프로필·그래프 검증 결과가 동일했다. 실제 Bow 액터 및 공유 ABP가 설치된 물리 이동 fixture에서 캐릭터의 정면을 유지한 채 전·후·좌·우 이동 입력이 실제 2D 플레이어의 X 속도와 Y 방향에 전달되는지 확인했다. 36개 샘플의 엔진 가중치·대각선 보간·후방 랩 경계·발소리·잠금 해제·프로필 누락·대검 복귀·자동 수납을 포함하여 독립 사본, 2D 프로필을 제외한 새 프로세스, 원본 설치 DLL 각각 Animation 12/12 오류·경고 0 및 WeaponLoadout 5/5 성공(기존 모형 경고 7)을 통과했다. 원본에 17개 검증 파일을 해시 일치로 설치했고 나머지 입력 730개의 해시는 불변이었다. GPU 화면 품질, 실제 조준 포즈/스킬, 다인 플레이 및 패키지 쿠킹은 별도 후속이다. 근거: `Saved/BuildChecks/BowDirectional03/Completion.json`.

## 12. 궁수 구현 4단계: 기본 사격과 게임 내 화살 투사체

개발용 활 장비 `BP_PlayerBow`에 무기 로드아웃 소유의 `URPGBowBasicShotAbility` 하나와 `IMC_Bow`를 연결한다. 기존 `IA_LightAttack_Weapon`의 키 매핑과 입력 구성에서 사용 중인 역사적 입력 태그 `InputTag.LightAttack.GreatSword`는 공통 입력 전달 식별자로 재사용한다. 실제 발동은 Bow 전용 `Player.Ability.Attack.Light.Bow`이며 대검 Ability·콤보·폭주·장비 데이터는 참조하지 않는다. 개인 장비의 활성 스냅샷과 해당 무기에서 부여된 Spec의 SourceObject가 일치할 때만 허용한다. 비활성 장비 세트, 사망, 행동 제어, 권한 회수 및 필수 모션 누락 상태에서는 발동/발사를 거절한다.

| 모션 | 팩 원본 | 로컬 파생 경로 | 재생 계약 |
|---|---|---|---|
| 기본 단발 사격 | `Bow/Attack_A/AS_Bow_Attack_A_1_All` | `LocalRPGAnimations/Bow/Attack/A_BowBasicShot`, `AM_BowBasicShot` | 기존 Manny 스켈레톤, Root Motion 없음, FullBodySlot, 2.333초 |
| 발사 표현 이벤트 | 위 시퀀스에서 후속 동작으로 전환되는 구간 | 몽타주의 `BowShotRelease` Montage Notify | 1.22초, 실제 재생 속도는 공통 공격 속도 계산을 사용 |

GAS의 LocalPredicted 몽타주 재생으로 입력한 플레이어의 연출을 시작하고, 서버에서만 활성화별 몽타주 인스턴스·메시·이벤트를 확인한 다음 단 한 번의 게임 투사체를 생성한다. 클라이언트의 이벤트/적중 보고로 피해를 생성하지 않는다. 시전 취소 시 다음 발사 이벤트를 차단하고, 기존 공격 발도·10초 자동 수납 로드아웃 정책을 유지한다. 기본 사격은 스킬 슬롯·마나·고유 게이지를 소비하지 않는다.

`ARPGBowArrowProjectile`는 기존 `ARPGProjectileBase`의 충돌·적대 판정·가드·피해 경로를 활용하는 독립 서버 권위 게임 액터다. 표시용 임시 추상 트레이서 메시, 직선형 게임 이동, 수명 제한, 서버 위치 복제를 사용하며 실제 활/화살의 물리 모델은 아니다. 서버가 승인한 캐릭터 전방을 사용한다. 장애물/아군 충돌은 적중 없이 종료한다. 적대 Pawn의 서버 충돌만 공통 피해 GE를 통해 반영하고, 발사 당시의 캐릭터 수명·출처 무기 Spec·컨트롤러·보스 인카운터를 재확인한다. 발사 이후 정상적인 몽타주 종료는 비행을 유지하지만 장비 회수/사망·인카운터 리셋은 이후 피해를 승인하지 않는다. 개발용 장비의 기본 피해 스칼라는 20으로 잠정 설정했다(공통 공격력·방어력·치명타 계산 적용).

`Scripts/Editor/ConfigureBowBasicShot.py`는 독립 물리 프로젝트에서 `clips`, `montage`, `animation`, `equipment` 단계로 저작하고 기본 `verify`에서 저장본을 검사한다. `ConfigureBowEquipment.py`는 이전 순서의 빈 장식용 장비와 신규 기본 사격이 연결된 구성을 모두 검증한다. 공개 BP/입력 및 네이티브 코드에는 로컬 원본·파생 모션 패키지 참조를 만들지 않고, 설치된 로컬 몽타주를 런타임에서 찾는다. 원본 팩/파생 모션은 기존 추적 제외 규칙을 적용한다. 공통 ABP·기존 대검 에셋은 변경하지 않는다.

범위 밖: 실제 플레이어 직업 선택·서버 카탈로그/품목 지급, 별도 조준 자세/연속 사격·스킬, 최종 활·화살 아트/손 접촉 및 이동 사격 블렌딩, 패키지 쿠킹과 배포 권한 확인.

검증: UE 5.8 Editor 정상 UHT/CPP/link 8작업 성공. 로컬 모션/몽타주와 Bow BP/IMC 저작 후 별도 저장본 검증에서 기존 왼손·자동 수납·Linked AnimLayer·장비 정의(DataValidation Valid 1)를 재확인했다. 원본에 설치된 실제 DLL과 원본 게임 콘텐츠를 새 에디터에서 실행한 결과 기본 사격 1/1 및 Animation 12/12 성공(검사 오류·경고 0), WeaponLoadout 5/5 성공(기존 fixture 경고 7건). 실제 BP/ABP와 장비 스냅샷 fixture에서 기존 입력 경로, 발사 전 취소, 단일 릴리즈, 서버 충돌 HP 감소, 중복 입력, 월드 장애물/아군 피해 차단, 장비 회수 및 몽타주 종료를 확인했다. 초기 독립 사본 입력 누락 및 BP의 레이어 참조 누락을 확인해 원래 BP를 기준으로 재저작했으며 최종 원본 설치본에서 Bow와 GreatSword 회귀가 통과했다. 공통 ABP·대검 BP/Layer·공용 InputConfig/대검 IMC·팩 원본의 SHA-256은 작업 전과 동일하다. 실제 GPU 화면 및 전용서버/원격 두 클라이언트의 자연 사격은 이번 검사의 범위가 아니다. 동일한 최종 DLL/장비를 사용하고 로컬 사격 모션만 제외한 독립 프로젝트에서 발동 거절·투사체 미생성 1/1 성공(오류·경고 0). 독립 Temp 3,738,998,461바이트 및 정션 67개를 정리했다(잔류 0). 결과 기록: `Saved/BuildChecks/BowBasicShot04/Completion.json`.

## 13. 궁수 구현 5단계: 이동 중 기본 사격

기존 기본 사격 시퀀스를 다시 저작하지 않고, 로컬 `AM_BowBasicShot`의 슬롯만 `FullBodySlot`에서 **`UpperBodySlot`**으로 변경한다. 공유 `ABP_Player`에는 이미 `Cached Locomotion`을 기반 포즈로, `Cached UpperBody`를 오버레이로 사용하는 본별 블렌드가 있다. 가속 중 이 블렌드를 선택하므로 Bow의 일반/타깃 고정 이동 프로필을 하체에 유지하면서 상체의 조준·사격 동작을 재생한다. 가속이 없는 상태에서는 기존 공유 그래프의 정지 사격 포즈를 사용한다. 별도 공통 ABP 수정, 새로운 직업 분기, 대검 그래프/슬롯 변경 및 추가 이동 제약은 없다.

기존 사격의 시퀀스, 2.333초 길이, 1.22초 `BowShotRelease` 노티파이, 공격 속도 적용, GAS 서버 발사/피해 계약을 그대로 보존한다. 별도의 지속 조준 입력이나 차지·연속 사격 스킬은 이 단계에 포함하지 않는다. 새 로컬 설치는 `ConfigureBowBasicShot.py`의 기존 저작 단계에서 같은 상체 슬롯을 사용하며, 이전 FullBodySlot 설치는 `ConfigureBowMovingShot.py`의 독립 물리 프로젝트 `montage` 또는 `author` 단계로 전환할 수 있다.

게임 내 화살의 기존 비충돌 임시 추상 트레이서 메시에 궁수 전용 unlit 발광 머티리얼 `/Game/Effects/Bow/M_BowShotGlow`를 적용한다. 다른 무기·스킬의 머티리얼을 변경하지 않고 색과 가시성만 개선한다. 투사체의 게임플레이 충돌, 피해·수명 및 서버 권위 경계는 불변이다. 기존 임시 활 외형과 왼손 부착/등 수납도 유지한다.

`ConfigureBowMovingShot.py`는 공통 슬롯 및 기존 캐시/가속 블렌드 연결을 읽기 검증하고, 모션 및 릴리즈의 서명을 전후 비교한다. 로컬 몽타주는 기존 팩 파생 에셋 추적 제외 정책을 유지하고, 신규 독립 발광 머티리얼과 재현 스크립트는 게시한다.

검증: 독립 UE 5.8 런타임의 두 제품 CPP 컴파일·모듈 링크 성공, 새 프로세스 저장본 서명/공통 그래프 일치. 실제 BP/ABP/무기 부여 fixture에서 타깃 고정 우측 이동 중 UpperBodySlot 가중치·FullBodySlot 미사용·하체 발 위치 변화 및 Linked BlendSpace의 평가 시간 진행, 이동 거리와 단일 릴리즈·미적중 수명·독립 발광 머티리얼의 비충돌을 확인했다. Animation12/12·Bow 사격1/1 오류/경고0, WeaponLoadout5/5 성공(기존 fixture 경고7).

별도 Iris 전용 서버와 두 실제 BP_Player의 원격 소유/관찰 클라이언트(지연 35~65ms, 손실 0%)에서 소유자의 기존 Enhanced Input 이동·기본 공격을 자연 실행했다. 서버 HP 1000→975, 단일 게임 투사체; 서버/소유/관찰의 이동 중 상체 슬롯 평가와 하체 발 위치 변화 폭 각각 50.08/50.13/49.59 게임 cm, 양 원격 클라이언트 투사체 위치 복제·충돌 비활성·독립 발광 머티리얼 확인. 테스트용 장비 스냅샷과 적대 Pawn fixture이며 실제 서버 아이템 지급/직업 선택 또는 GPU 렌더 품질 검증은 아니다. 결과: `Saved/BuildChecks/BowMovingShot05/NativePrivate.result.json`, `NetworkRetry.result.json`.


인계 재개 후 기존 검증 후보 두 CPP의 SHA 및 원본 설치 에셋 두 개의 SHA가 일치함을 확인했다. 정상 UE5.8.4 Editor UBT 1054작업 성공 및 실제 설치 DLL 12E65C8B…F97F에서 Bow1/1·Animation12/12·WeaponLoadout5/5 성공(기존 경고7, 실패0). 공통 ABP·대검/궁수 무기/레이어·입력·기본 모션 및 팩의 보호 해시 8개 불변. 정상 검증 임시 923,566바이트 정리(잔류0). 근거: Saved/BuildChecks/BowMovingShot05/NormalVerification.json.

## 14. 궁수 구현 6단계: 첫 장착 스킬 후퇴 사격

후퇴 사격(`Player.Ability.Skill.Bow.RetreatShot`)은 기본 이동 사격과 별개인 첫 직업 소유 장착 스킬이다. `URPGBowRetreatShotAbility`는 기존 `URPGGameplayAbility_SkillContainer`와 Instant 실행·카메라/타깃 고정 방향 정책을 사용한다. 무기 BP에 추가 Ability를 부여하지 않으며 클래스 소속·습득·현재 슬롯·활 장비 조건을 공통 서버 승인 경로로 검사한다. 기존 8개 퀵스킬 입력/쿨다운을 사용하고 `IMC_Bow`, 공통 ABP, 대검 Ability 및 에셋은 수정하지 않는다.

| 항목 | 개발용 초기 계약 |
|---|---|
| 애니메이션 | `Bow/Attack_Jump/AS_Bow_Attack_Jump_B`를 Manny에 리타게팅한 `A_BowRetreatShot` |
| 몽타주 | `AM_BowRetreatShot`, FullBodySlot, 1.667초(기존 공격 속도 적용), 0.75초 `BowRetreatShotRelease` |
| 이동 | 원본 리타게팅 Root의 수평 후방 이동 약 649 게임 cm를 320 게임 cm로 스케일. 기존 CharacterMovement의 Root Motion 및 캡슐 충돌로 이동, 벽을 통과하는 위치 강제 변경 없음 |
| 피해/대기시간 | 잠정 게임 피해 스칼라 30, 기본 재사용 대기시간 6초, 초기 개발용 마나 소비 0·고유 자원 획득 0. 무적/회피 판정은 부여하지 않음 |

발동에는 살아 있고 지면에 있는 캐릭터, 활성 스냅샷의 본인 활, 유효한 FullBodySlot Root Motion 몽타주, 현재 직업 소속·습득·편성, 기존 GAS 행동/쿨다운 승인이 필요하다. 기존 제어 상태, 이동 불가/다른 Root Motion, 사망, 무기 장비 해제에서는 후퇴 동작을 거절한다. 클래스로부터 부여받은 Spec의 SourceObject는 Pawn이며, 시전마다 실제 활성 활과 몽타주 인스턴스를 기록한다. 서버 자신의 몽타주 이벤트와 스켈레탈 메시, 인스턴스 ID가 모두 일치할 때만 단일 게임 투사체를 생성한다. 클라이언트 적중 보고를 받지 않는다. 기본 사격의 궁수 전용 발광 외형·복제·비충돌 클라이언트 표현을 재사용하고, 충돌/가드/적대 판정 및 공통 SkillContainer의 활성화 봉인 피해·보스 인카운터 승인 경로를 사용한다. 취소·사망·활 회수·직업 권한 상실 후 다음 피해를 승인하지 않으며 몽타주 종료 때 남은 스킬 투사체를 제거한다.

`Scripts/Editor/ConfigureBowRetreatShot.py`의 `animation` → `skill` → `verify` 단계는 명시적으로 선택한 독립 물리 프로젝트에서만 신규 로컬 7개 패키지를 작성·검사한다. 공유 스킬 테이블은 읽기만 하고 별도 `DT_BowRetreatShot`의 단일 행, 스킬 정의, Ability BP, 클래스 정의 `BowArcher`, 개발 프로필을 작성한다. 유료 애니메이션 파생 에셋의 공개 하드 참조를 남기지 않기 위해 이 프로필 그래프 전체는 `/Game/LocalRPGAnimations/Bow/Skills/RetreatShot` 아래에 두고 기존 Git 제외 정책을 유지한다. 네이티브 구현·재현 저작 스크립트는 게시한다.

개발 확인 경로는 기존 미인증 개발 클래스 프로필 옵션 `-RPGDevelopmentClassProfile=/Game/LocalRPGAnimations/Bow/Skills/RetreatShot/DA_Bow_Development.DA_Bow_Development`와 개발용 활 장비를 함께 사용하는 것이다. 프로필이 명시적으로 후퇴 사격 레벨1을 습득시켜 첫 퀵스킬 슬롯에 장착한다. 프로덕션 생성 기본 슬롯은 비어 있으며, 프로덕션 캐릭터 선택/백엔드 카탈로그·습득/등록·쿠킹은 이번 초기 구현에 포함하지 않는다.

독립 검증: UE5.8.4 UHT/CPP/link, 새 프로세스 애니메이션/스킬·직업·프로필 데이터 Valid3. 실제 공유 ABP 및 BP_Player의 메시 변환, Bow 장비 스냅샷, 기존 직업 및 퀵슬롯 복원 fixture에서 실제 캡슐 이동 X0→-308.53, 발사 시점 X-131.97, 적 HP1000→970, 단일 발사, 중복 입력·잘못된 활성 장비/미편성 거절, 클래스 쿨다운, 발사 전 취소 및 벽 충돌 차단을 확인했다. Bow2/2·Animation12/12·WeaponLoadout5/5 성공(Loadout 기존 fixture 경고7). 결과: `Saved/BuildChecks/BowRetreatShot06/NativeRetry.result.json`, `Reload.json`.

별도 Iris 전용 서버 및 원격 소유/관찰 2클라이언트(35~65ms 지연, 손실 0%)에서 기존 퀵스킬 슬롯 입력 경로로 시전했다. 서버 HP1000→970, 실제 후퇴 캡슐 307.89 게임 cm, 서버·원격 각 단일 투사체 및 원격 위치 복제/충돌 비활성 확인. 최초 준비 시간 초과와 다음 fixture의 활 액터 복제 누락은 제품 코드가 아니라 검사 생성 경로에서 수정했다. 근거: Saved/BuildChecks/BowRetreatShot06/NetworkFinal.result.json. 기존 서버 영속 아이템 지급이나 GPU 화면 품질 검증은 아니다.

원본 설치 후 정상 UE5.8.4 Editor UHT/10작업 빌드 성공, 실제 설치 DLL B638806A…1A2E의 새 프로세스에서 Bow2/2·Animation12/12·WeaponLoadout5/5 통과(기존 fixture 경고7, 오류0). 후퇴 사격 단독 검사 경고/오류0, 실제 캡슐/발사/HP 결과가 독립 검사와 동일했다. 원본 소스 6개/로컬 에셋 7개 해시 일치 및 보호 입력 8개 불변을 확인했다. 독립 Temp3,664,671,419바이트·정션52와 정상 Temp443,298바이트를 정리했다(잔류0). 근거: Saved/BuildChecks/BowRetreatShot06/NormalVerification.json.


## 15. 궁수 구현 7단계: 두 번째 장착 스킬 연속 사격

연속 사격(`Player.Ability.Skill.Bow.RapidShot`)은 한 번의 장착 스킬 입력으로 세 발을 발사하는 이동형 Instant 스킬이다. `URPGBowRapidShotAbility`는 기존 직업 소속·습득·편성·활 장비 승인, 시전 시 확정된 카메라/타깃 방향, GAS 비용·쿨다운 및 스킬 실행 정책을 사용한다. 개발용 수치는 한 발의 기본 피해 15, 세 발 합계 45, 쿨다운 5초, 마나 비용 0으로 잠정 설정한다. 사격마다 별도의 비용·쿨다운을 적용하거나 무기에 별도 스킬을 부여하지 않는다.

소유한 로컬 팩의 Bow Skill 1~11 InPlace 포즈를 샘플링해 세 차례 반복 동작이 있는 `Bow/Skill/InPlace/AS_Bow_Skill_7_InPlace`를 선택했다. 기존 Manny 스켈레톤으로 리타게팅한 `A_BowRapidShot` 및 `AM_BowRapidShot`은 1.667초·Root Motion 해제/Root Lock·공유 `UpperBodySlot`이며, 0.50/0.70/0.92초의 독립 `BowRapidShotRelease1/2/3` 큐에서만 발사한다. 기존 공격 속도 재생률과 공유 상체/이동 하체 블렌딩을 사용하므로 기본 이동 사격 및 타깃 고정 방향 이동을 그대로 유지한다. 공통 ABP·ALI·대검·기본 사격 및 후퇴 사격의 런타임 코드는 변경하지 않는다.

서버의 같은 몽타주 인스턴스·메시·시전 세대와 일치하는 세 큐를 각각 한 번만 소비한다. `ARPGBowRapidArrowProjectile`은 이전 Bow 투사체의 게임 이동/표시/복제·적대/가드/충돌 계약을 재사용하며, 스킬에 등록된 발사체마다 한 번의 서버 승인 피해를 적용한다. 동일 적에게도 세 번 적중할 수 있지만 한 시전의 승인 피해는 최대 3회(정의가 더 작으면 그 상한)다. 시전 종료/취소 및 캐릭터 수명·권한 회수 이후의 릴리즈/피해를 거절하고, 각 큐 및 적중에서 현재 행동 가능 상태·활 장비·직업 편성 조건을 다시 확인한다. 종료 시 아직 비행 중인 시전 소유 투사체를 정리하는 기존 후퇴 사격 수명 계약을 유지한다.

`ConfigureBowRapidShot.py`는 기존 독립 물리 프로젝트의 신규 RapidShot 경로에 모션·몽타주·독립 스킬 테이블/정의/BP를 작성하고, 기존 RetreatShot 경로의 `DA_Class_BowArcher`와 `DA_Bow_Development`의 두 번째 항목만 추가한다. 첫 스킬과 슬롯은 보존하고 생성 기본 편성은 비어 있다. 기본 실행은 저장본 검증이며 `RPG_BOW_RAPID_STAGE=animation` → `skill`에서만 작성한다. 로컬 팩/파생 에셋은 이전 추적 제외 규칙을 적용하고, 네이티브 구현·재현 스크립트는 게시한다.

개발 확인에는 기존 `-RPGDevelopmentClassProfile=/Game/LocalRPGAnimations/Bow/Skills/RetreatShot/DA_Bow_Development.DA_Bow_Development`를 그대로 사용한다. 같은 프로필에서 후퇴 사격은 첫 번째, 연속 사격은 두 번째 퀵스킬 슬롯에 레벨 1로 편성된다. 기존 단계와 마찬가지로 실제 영속 직업 선택·백엔드 습득/품목 지급·쿠킹 및 최종 아트는 범위 밖이다.

독립 검증: UE5.8.4 UHT/CPP/link 성공, 새 프로세스 재로드에서 후퇴/연속 정의·공통 Bow 직업·개발 프로필 Valid4. 실제 BP_Player 메시/공유 ABP·Bow 장비 인스턴스와 기존 직업/퀵슬롯 복원 fixture에서 Bow3/3·Animation12/12·WeaponLoadout5/5(총20/20, 실패0)를 통과했다. 연속 사격 HP1000→955·세 발, 중복 입력/미편성/잘못된 무장·발사 전/첫 발 이후 취소·활 장비 회수·쿨다운 재사용을 확인했다. 이동 중 캡슐 677.46 게임 cm 진행, 상체 슬롯 평가·FullBodySlot 미사용·하체 발 변화 13.73 게임 cm, 세 릴리즈 유지. Rapid의 기존 태그 로그 경고5와 WeaponLoadout 기존 모형 경고7, 엔진 기동 시 AutomationTest Condition failed 로그15는 별도이며 20개 선택 검사 오류0. 첫 테스트 CPP 컴파일의 누락 include는 검사에서만 보완했다.

Iris 전용 서버/소유/관찰 2클라이언트(지연35~65ms, 손실0)에서 실제 BP_PlayerController의 Enhanced Input 이동과 두 번째 퀵스킬 슬롯 입력으로 시전했다. 서버 HP1000→955, 서버/소유/관찰 모두 3발, 이동량 651.07/651.07/671.60 게임 cm, 원격 투사체의 이동 복제·충돌 비활성을 확인했다. 세 프로세스의 오류0 및 정상 종료. 최초 검사의 native controller에 이동 입력 구성 누락을 확인해 검사 fixture만 실제 authored controller로 교체했다. 검증 모듈 DA780634…1740(native), 920E8C3E…DA63(Iris, 검사 전용 probe만 변경), 보호15입력 SHA 불변. 영속 지급/실제 운영 서버 및 GPU 렌더 품질 검증은 아니다. 근거: Saved/BuildChecks/BowRapidShot07의 verify.json, NativePrivate.result.json, NetworkRetry.result.json. 독립 임시 3,627,180,574바이트 및 정션46 정리(잔류0).

원본 반영: 선행 raid-grab 정상 Editor 1016작업에서 신규 두 제품 CPP 컴파일 성공, 인계 후 두 차례 4작업 증분 빌드 성공. 첫 원본 native 19/20은 사본 CPP의 이전 수정시각을 보존해 기존 후퇴 검사 OBJ가 재사용된 결과였다. 원본 테스트 수정시각만 갱신(내용 SHA 불변)하고 정상 재컴파일해 최종 설치 DLL 4FABF1F4…E86E의 새 프로세스에서 20/20 통과(실패·미실행0, 기존 태그/Loadout 경고12, 기동 로그15 별도). 연속 사격 HP1000→955/세 발/이동677.46/하체13.73, 후퇴 사격 HP1000→970/후퇴308.53 재확인. 원본 6소스·7로컬 에셋·스크립트2 해시 일치, 보호15입력 불변. 정상 Temp 15,151,764바이트 포함 총 3,642,332,338바이트 및 정션46 정리. 실행/대형 사본/캐시 잔류0; 도구 삭제 정책 거절로 이미 설치한 후보의 작은 중복 사본 536,819바이트만 Git 제외 상태로 보존. 근거: Saved/BuildChecks/BowRapidShot07/NativeNormalRetry.summary.json, FinalHashCheck.json, Completion.json.

## 16. 궁수 구현 8단계: 세 번째 장착 스킬 관통 사격

관통 사격(`Player.Ability.Skill.Bow.PiercingShot`)은 한 번의 장착 스킬 입력으로 단일 판타지 투사체를 생성하고 경로상의 적 최대 3명에게 각각 한 번씩 피해를 승인하는 Instant 스킬이다. `URPGBowPiercingShotAbility`는 기존 직업 소속·습득·편성·활 장비·생존/행동 제한 승인, 카메라/고정 타깃 방향 스냅샷, GAS 비용·쿨다운·스킬 실행 경로를 그대로 사용한다. 개발용 게임 수치는 대상별 기본 피해 55, 쿨다운 8초, 마나/고유 자원 비용·획득 0으로 잠정 설정한다. 별도 약점 판정이나 보스 전용 추가 배율을 도입하지 않는다.

보유 팩의 실제 Bow Skill InPlace 포즈 샘플에서 단일 준비·릴리즈·복귀 형태를 확인하고 `Bow/Skill/InPlace/AS_Bow_Skill_4_InPlace`를 선택했다. Manny로 리타게팅한 `A_BowPiercingShot`과 `AM_BowPiercingShot`은 2.667초, Root Motion 해제/Root Lock, 기존 `UpperBodySlot` 및 공격 속도 재생률을 사용한다. 1.38초의 단일 `BowPiercingShotRelease` 큐에서 서버 몽타주 인스턴스/메시/시전 세대가 일치할 때만 발사한다. 공통 ABP·ALI와 대검 및 기존 궁수 3종 사격 런타임을 변경하지 않는다.

`ARPGBowPiercingArrowProjectile`은 기존 Bow 게임 투사체의 복제 이동·발광 표시를 사용한다. 공용 `ARPGProjectileBase::ProcessContinuingOverlap`의 선택적 연속 처리만 추가해 기존 투사체와 풀 재사용은 기본 단일 충돌 종료를 유지한다. 적대 Pawn 접촉마다 공통 가드·서버 피해·피격 반응 경로를 거치며 차단 지형, 비적대 Pawn 및 성공한 가드는 비행을 종료한다. 유효한 시전의 동일 적은 여러 충돌 컴포넌트/재진입이 있어도 한 번만 소비하고, 무적 등 피해 거절 접촉도 대상 예산을 소비한다. 피해는 현재 시전으로 등록된 발사체에서만, 최대 3회 및 정의의 대상/피해 상한 이내로 적용한다. 장비/직업 사용 자격 회수, 행동 차단, 취소·시전 종료 후 후속 피해를 승인하지 않는다. 클라이언트는 복제 표현만 수행하며 충돌/적중 승인 권한이 없다.

`Scripts/Editor/ConfigureBowPiercingShot.py`의 명시적 독립 프로젝트 `animation` → `skill` 단계에서 `LocalRPGAnimations/Bow/Skills/PiercingShot`의 신규 5개 에셋을 작성한다. 기존 RetreatShot 경로의 Bow 직업 정의와 개발 프로필에는 세 번째 장착 스킬만 추가한다. 기본 실행 `verify`는 새 프로세스에서 기존 후퇴·연속 사격과 세 번째 스킬, 공통 클래스/프로필을 검증한다. 기존 개발용 옵션 `-RPGDevelopmentClassProfile=/Game/LocalRPGAnimations/Bow/Skills/RetreatShot/DA_Bow_Development.DA_Bow_Development`에서 후퇴/연속/관통을 슬롯 1/2/3에 레벨 1로 편성하고, 프로덕션 생성 기본 슬롯은 비워 둔다. 라이선스 로컬 팩/파생 7개 설치 에셋은 기존 Git 제외를 유지하며 네이티브 구현·재현 스크립트·기능 회귀 검사는 게시한다.

검증: 정상 UE5.8.4 UHT/CPP/link 22작업 성공, 실제 저장본을 새 프로세스로 검증해 정의 3개·직업·개발 프로필 Valid5. 초기 독립 런타임 native21/21, 최종 정상 제품 DLL E6C41D60…DA15 native22/22(Bow4, Animation12, WeaponLoadout5, ProjectilePool1; 실패·미실행·선택 검사 오류0). 기존 태그/Loadout 경고20 및 기동 AutomationTest Condition failed 로그15는 별도다. 실제 공유 ABP/Bow 장비·직업/퀵슬롯 fixture에서 단일 투사체, 앞 3명 HP1000→945·넷째 및 비경로 HP1000 유지, 중복 입력/다중 충돌 컴포넌트·미편성/잘못된 무장·취소(발사 전/비행 중)·장비 회수·쿨다운·지형/아군 차단·무적 접촉 예산 및 이동 중 상하체 평가를 확인했다. 시연용 probe 제거 때 UBT의 이전 소스 목록 재사용으로 1회 실패했으나 재실행해 제품 링크 3작업 성공, probe 없는 설치 DLL로 최종 검사를 수행했다.

Iris 전용 서버/소유/관찰 클라이언트 2개(35~65ms, 손실 0%)의 독립 런타임에서 실제 BP_PlayerController의 세 번째 퀵슬롯과 Enhanced Input 이동을 실행했다. 서버 세 대상 HP1000→945/945/945·넷째1000, 각 역할에 단일 투사체, 서버/소유/관찰 이동 336.81/336.81/344.01 게임 cm, 원격 이동 복제 및 충돌 비활성, 세 프로세스 오류0/정상 종료. 이 검증의 DLL 82A39566…6025는 검사 전용 probe가 포함됐으며 최종 제품 DLL과 구분한다. 원본 12소스/스크립트와 7로컬 에셋 SHA 일치, 보호 입력 20개 불변. 자기 임시 93,884,840바이트 및 정션 46개 정리(잔류0). 근거: Saved/BuildChecks/BowPiercingShot08/{verify.json,NativeNormal.summary.json,Network.result.json,Cleanup.json}. 실제 운영 서버 지급·영속 직업 선택/저장, 쿠킹 및 최종 GPU 아트/약점 구현은 이 단계 범위 밖이다.
## 17. 궁수 올가미 덫

네 번째 개발 퀵슬롯은 `Player.Ability.Skill.Bow.SnareTrap`이다. 상체 설치 동작은 로컬 팩의 `AS_Item_Get_2`를 Manny에 리타기팅한 것으로, 손이 가장 낮아지는 0.34초의 설치 큐에서 서버가 지면을 확인한다. 설치 0.4초 뒤부터 6초의 수명 안에 접근한 적을 감지한다. 서버가 시야와 140 게임 cm 반경을 검사해 가장 가까운 적 한 명에게 피해 12와 속박 2초를 적용한다. 속박 면역이면 피해만 적용된다. 개발용 재사용 대기시간은 10초다. 시전이 정상 종료된 뒤에도 덫은 감시를 계속한다. 클라이언트는 서버가 생성한 룬과 그 소멸을 표시한다.

`Scripts/Editor/ConfigureBowSnareTrap.py`가 네 번째 스킬과 개발 퀵슬롯을 구성한다. 파생 애니메이션·스킬·개발 프로필은 기존 `Content/LocalRPGAnimations` 정책에 따라 로컬에서 재현한다.

## 18. 궁수 집중 조준과 관통 사격 연계

공통 고유 능력 입력 `InputTag.IdentitySkill`로 조준을 시작한다. 서버가 활 장착, 궁수 고유 능력 해금과 행동 가능 상태를 확인한다. 지상에서 시작 위치로부터 75 게임 cm 이내에 1초간 머무르면 준비 완료 상태가 6초간 유지된다. 이 시간에 확정된 다음 관통 사격 한 번은 피해 배율 1.5를 받는다. 개발용 기본 피해 55는 현재 정수 피해 처리에서 82가 된다. 크게 이동하거나 공중에 뜨거나 행동이 차단되거나 활 장착이 해제되면 조준이 풀린다. 상태는 GAS 효과로 복제하고 직업 정보에는 조준 상태와 관통 사격 보너스를 표시한다.

`ConfigureBowFocusAim.py`는 기존 네 장착 스킬 및 슬롯을 유지하며 궁수 클래스에 고유 능력을 연결한다. `ConfigureBowFocusPose.py`는 보유 팩의 `AS_Bow_Attack_A_1_Start`와 `AS_Bow_Attack_A_1_Aim`를 Manny에 리타기팅해 `UpperBodySlot`의 `AM_BowFocusAim`을 저작한다. 준비 구간은 1초, 다음 구간은 시위를 당긴 유지 자세를 반복한다. 능력 종료 시 블렌드 아웃하거나 사격 몽타주로 전환한다. 준비→유지와 유지 반복 경계에서 측정한 양손·머리의 최대 위치 차이는 각각 0.018, 0.003 게임 cm 이내다. 유지 클립의 42개 시점에서 양손과 양쪽 중지 첫 마디가 시작 자세에서 벗어난 최대 거리는 1.16 게임 cm였다.

활을 장착한 상태에서 기본 **X**는 공용 `IA_IdentitySkill`을 통해 집중 조준을 시작한다. 궁수 고유 능력의 부여 명세가 컨트롤러의 `InputTag.MustBeHeld.Charge.IdentitySkill`과 직업의 `InputTag.IdentitySkill`을 함께 받는다. 키를 놓아도 서버 조준 시간이 진행된다. **왼쪽 Ctrl**은 활이 장착 중 지급하는 공용 타깃 고정 능력을 사용한다. 개발 프로필의 **F**는 공용 세 번째 스킬 슬롯에 배치된 관통 사격이다.

## 19. 궁수 구르기·점프·발도·수납

`Scripts/Editor/ConfigureBowActionMotions.py`는 사본 프로젝트에서 `clips` → `profile` → `bind` 순으로 실행한다. 새 에디터 프로세스에서 `verify`로 바인딩과 실제 에셋을 다시 읽는다. 궁수 장비는 로컬 프로필 `/Game/LocalRPGAnimations/Bow/Actions/DA_BowActions`를 조회한다. 프로필을 사용할 수 없는 환경에서는 기존 동작으로 폴백한다.

- 구르기는 팩의 `AS_Bow_Roll_F_InPlace`에서 자세를 가져오고, 기존 구르기 몽타주의 루트 트랙, 세 Notify 및 0.833초의 재생 시간을 보존한다. 기존 서버 이동 승인·거리 제한과 Motion Warping을 사용한다.
- 발도·수납은 실제 `AS_Bow_Change_To_Bow_1`의 두 구간을 분리했다. 유효한 타깃 고정 성공 시 휴대 중인 활에 발도를 요청한다. 서버가 장비·지상·행동·몽타주 상태를 검사해 승인하면 왼손에 부착하고 0.5초 뒤 발도를 마친다. 직접 공격 입력은 발도가 끝날 때까지 기다리지 않는다. 자동 수납은 0.5초 수납 동작 뒤 등 소켓으로 복귀한다.
- 활 장비의 **왼쪽 Alt** 또는 **게임패드 아래쪽 버튼**은 `IA_BowJump`를 통해 캐릭터 점프를 시작한다. 키를 놓으면 점프 입력을 해제한다. 방향키(W/A/S/D)나 이동 스틱으로 이동하면서 **Space**를 누르면 공용 구르기가 발동한다. 기존 `IA_Roll`은 `IA_Move`가 활성인 동안 입력을 받는다. `ConfigureBowBasicShot.py`의 `jump_input` 단계에서 궁수 입력 컨텍스트를 갱신한다.
- 발도 상태에서 정지/이동 도약, 공중 반복, 정지/걷기/달리기 착지의 여섯 모션을 사용한다. 궁수 Linked AnimLayer가 `CharacterMovement`의 지상·낙하·속도를 읽어 단계를 고른다. 공중 이동과 착지 판정은 기존 캐릭터 이동 컴포넌트가 담당한다.

## 궁수 장비 외형과 손 접촉

`BP_PlayerBow`는 프로젝트 자체 제작 메시 `SM_AstralCrescent`와 머티리얼 `M_AstralCrescent`를 사용한다. 왼손 `hand_l`에 부착하고 손 좌표계에서 왼손 중지의 첫째·셋째 뼈 중점을 그립 중심으로 삼는다. 수납은 기존 `WeaponBackSocket`을 사용한다. 기본·후퇴·연속·관통 사격의 화살은 공통 투사체가 장착한 `SM_AstralBolt`와 기존 발광 머티리얼을 사용한다. 적중·이동·복제는 기존 서버 투사체가 담당한다.

`Scripts/Editor/ConfigureBowVisuals.py`의 `meshes`와 `bind` 단계는 명시한 물리 프로젝트 사본에서 프로젝트 소유 외형을 작성하거나 장비에 연결한다. 기본 `verify`는 실제 저장된 메시 축, 머티리얼, 부착 위치와 다섯 동작의 손 위치를 검사한다. 대기·조준 유지·기본 사격·연속 사격·관통 사격에서 각 21시점을 샘플링했으며, 그립 중심과 지정한 손 기준점 사이 최대 편차는 0.000001 게임 cm 미만이었다. 이 측정은 손가락 기준점의 위치를 검사한다. 외형 변경 빌드에서 궁수·애니메이션·장비·투사체 풀 자동화 23개가 통과했다.

## 20. 창방패 기사 일반 무장 이동

창방패 기사의 일반 무장 이동은 `MasterAnimLayer_SpearShield`와 데이터 전용 자식 `AnimLayer_SpearShield`가 담당한다. 장비에서 사용할 레이어는 자식 클래스다. 공통 `ABP_Player`의 `ALI_Player.ArmedLocomotionState`와 기존 네이티브 `URPGPlayerLinkedAnimLayer`를 사용한다. 장비의 `WeaponAnimLayerToLink`가 이후 두 손 장비를 이 레이어에 연결하는 지점이다.

자식이 조회하는 선택 프로필은 `/Game/LocalRPGAnimations/SpearShield/BS_SpearShieldNormalPack`이다. 속도 축은 캐릭터 이동 속도(게임 cm/s)를 사용한다. 프로필을 설치하지 않은 환경은 기존 공용 이동 BlendSpace로 폴백한다. 팩 원본과 리타기팅 시퀀스·BlendSpace는 로컬에서 재현하고, 저장소에는 전용 레이어와 저작 스크립트를 포함한다.

창방패 가드의 양손 자세와 대기 7개·전방 이동 12개를 비교해 대기는 B_1, 움직임은 A 계열을 골랐다. Manny용 이동 시퀀스는 제자리 재생을 사용하며 각 클립에 왼발과 오른발 발소리가 한 번씩 있다.

| 게임 동작 | 팩 모션 | 속도(cm/s) | 재생률 |
|---|---|---:|---:|
| 대기 | Stand_Idle_B_1 | 0 | 1 |
| 걷기 | Walk_A_F_InPlace | 127.32 | 1 |
| 달리기 | Jogging_A_F_InPlace | 400 | 1.5392 |
| 질주 | Run_A_F_InPlace | 560 | 1.1364 |

UE 5.9 물리 프로젝트 사본에서 `RPG_PACK_PRIVATE_ROOT`를 지정하고 `ConfigureSpearShieldLocomotion.py`를 `RPG_PACK_STAGE=author`로 실행한다. 새 에디터에서 기본 단계인 `verify`로 저장본의 샘플·발소리·보간을 검사한다. 공개 레이어는 `BindSpearShieldLocomotion.py`가 작성하며 신규 저작은 `RPG_PACK_BIND=1`, 저장본 검사는 기본 모드를 사용한다.

UE 5.9 자동화는 실제 Manny와 공통 ABP에 장비 로드아웃으로 기사 레이어를 연결해 지면 이동 속도와 재생 시간 변화를 확인했다. 프로필 미설치 프로세스에서 공개 `BS_Unarmed` 폴백 검사 1개, 설치 프로세스에서 기사 검사와 기존 궁수·대검·장비 회귀 24개가 통과했다. 당시 검사는 게임 모듈 `12b7e293`과 별도로 링크한 기사 자동화 모듈을 사용했다.

## 21. 창방패 기사 훈련 장비

`DA_Item_TrainingSpearShield`는 창과 방패를 한 양손 장비로 취급한다. 기본·보조 무기 세트의 오른쪽 슬롯에 장착할 수 있다. 장비 정의에서 생성되는 `BP_PlayerSpearShield`는 무기를 꺼내면 창을 `hand_r`, 방패를 `hand_l`에 붙이고 `AnimLayer_SpearShield`를 연결한다. 수납할 때에는 창과 방패 각각의 오프셋으로 `WeaponBackSocket`에 붙인다. 장비 메시의 충돌은 꺼져 있다.

`ConfigureSpearShieldEquipment.py`는 프로젝트 소유 훈련용 창·방패 메시와 머티리얼을 작성하고 공개 장비에 연결한다. 보유 팩으로 재현하는 이동 모션에서 손의 기준점을 구해 장비의 부착 변환에 저장한다.

UE 5.9 장비 자동화에서 실제 아이템 정의로 장착 요청을 처리하고 양손 부착·자동 수납·궁수 및 대검 교체를 확인했다. 네 이동 동작에서 각각 21개 자세를 읽어 메시 피벗과 손 기준점을 비교한 최대 편차는 0.000004cm 미만이었다.

## 22. 창방패 기사 기본 찌르기

훈련 장비를 장착하고 왼쪽 마우스 버튼을 누르면 기존 경공격 입력을 통해 `URPGSpearThrustAbility`가 발동한다. `IMC_SpearShield`와 공격 능력은 장비 로드아웃이 부여·회수한다.

방패 공격 후보 6개 중 `AS_Spear_Shield_Attack_B_1_InPlace`를 골랐다. 제자리 동작은 1.167초이고, 오른손이 가장 앞으로 나온 0.367초에 `SpearShieldThrustHit` 노티파이를 둔다. 권위 인스턴스는 해당 몽타주와 장비가 여전히 유효한지 확인한 뒤 캐릭터 전방 190cm, 반경 30cm의 게임 공간에서 가시선이 확보된 적 한 명에게 기존 전투 피해 처리를 적용한다. 훈련 장비의 기본 피해 설정은 20이다.

`ConfigureSpearShieldThrust.py`는 로컬 시퀀스와 `UpperBodySlot` 몽타주를 만들고 `ConfigureSpearThrustInput.py`는 공개 장비에 입력과 능력을 연결한다. 몽타주를 설치하지 않은 환경에서는 찌르기 입력이 발동하지 않는다.

UE 5.9 정상 에디터 빌드에서 설치본 자동화 26개가 통과했다. 기사 검사에서는 경공격 입력 태그로 몽타주가 재생되고 앞쪽 적의 HP가 한 번 감소했다. 뒤쪽 적, 시야 차단, 사거리 밖, 적중 전 취소 및 무기 교체도 검사했다. 궁수·대검 애니메이션과 장비 로드아웃 회귀를 같은 실행에 포함했다.


## 23. 창방패 기사 방패 자세와 전투 동작

훈련 장비를 착용하면 장비 로드아웃이 GAS 능력과 `IMC_SpearShield`를 부여한다. 공통 `DA_InputConfig`의 능력 입력은 누름과 해제·취소를 ASC에 전달한다. 장비를 교체하면 해당 입력과 능력이 회수된다. C의 공용 저스트 가드와 Q·E·F·R 및 숫자 퀵슬롯을 그대로 사용한다. 아래는 훈련 장비의 기본 수치다. 캐릭터 생성, 영구 습득·편성 및 연마는 별도의 직업 정의 작업이다.

| 입력 | 동작 | 서버 판정 | 재사용 기본값 | 팩 원본과 타격 프레임(30Hz) |
|---|---|---|---|---|
| 우클릭 유지 | 방패 자세 | 정면 120°에서 막을 때마다 스태미나 25 소비. 다음 타격을 막을 여력이 없으면 해제 | 1초 | Shield/Idle의 Block_Idle, 2초 반복 |
| X | 받아치기 | 처음 0.25초에 정면 공격 1회 차단 시 피해 30 → 60 | 4초 | Shield/Parry의 Parry_2_InPlace, 17 |
| 왼쪽 Shift | 진격 찌르기 | 지상에서 전진하며 피해 40. 공중과 이동 불가 상태에서는 시작하지 않음 | 5초 | Shield/Attack_C의 Attack_C_2, 16 |
| 휠 클릭 | 관통 연격 | 전방 두 번, 한 번에 최대 4명에게 각각 피해 20 | 6초 | Shield/Attack_B의 Attack_B_Combo_InPlace, 11·28 |
| Z | 방벽 전개 | 2초간 자신과 근처 아군을 정면 공격에서 보호 | 10초 | Block_Start_InPlace 0.3초 후 Block_Idle 1.7초 |

- 기본 찌르기를 포함한 타격마다 서버가 현재 장비, 활성 몽타주 인스턴스, 실행 수명과 가시선을 확인한다. 적중한 타격당 스태미나를 최대 15 회복한다. 관통으로 여러 명에게 맞아도 한 번만 회복한다.
- 방어는 NPC 근접 접촉과 방어 예고 조건을 만족하는 투사체에 적용한다. 방어 불가 공격·장판·잡기에는 적용하지 않는다. 방벽은 충돌 순간 시전자 기준 전방 40cm부터 후방 240cm, 좌우 150cm 이내, 높이 차 120cm 이내이고 시야가 열린 아군을 보호한다.
- 보유한 `/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Spear`에서 34개 동작 1,657개 자세와 25개 루트 궤적을 비교했다. `/Game/LocalRPGAnimations/SpearShield/Combat`의 `AM_SpearShield{Guard,Counter,Advance,Flurry,Barrier}` 중 진격만 `FullBodySlot`과 루트 모션을 쓴다. 타격 시점의 전진량은 154cm, 전체 205cm다. 실제 변위는 캐릭터 이동과 충돌이 결정한다. 나머지는 제자리 `UpperBodySlot`을 사용한다. 타격 큐는 `SpearShieldThrustHit`이다.

## 24. 창방패 기사 방향 이동과 동작 전환

왼쪽 Ctrl로 타깃 고정에 성공하면 공통 발도 요청과 기사 Linked AnimLayer의 8방향 이동을 쓴다. 이동 속도 0·160·400·560cm/s와 방향 -180°부터 180°까지 45° 간격으로 36개 샘플을 둔다. 측후방은 Walk·Jogging A의 실제 루트 속도를 기준으로 재생률을 맞춘다. 고정을 풀면 일반 이동으로 돌아간다.

- **왼쪽 Alt 또는 게임패드 아래 버튼**으로 점프한다. 장비 컨텍스트가 기존 `IA_BowJump`를 매핑한 경우에만 입력을 허용한다. 발도 상태에서 Jump A의 정지·이동 도약, 공중 반복, 정지·걷기·달리기 착지 6개를 쓴다.
- **이동 중 Space**로 구른다. Roll Base A의 자세를 쓰고 공통 구르기의 루트 트랙, 0.833초 길이와 노티파이를 보존한다.
- Fight_Ready_1과 Fight_End_1이 대기 B_1의 손 위치에 연결된다. 발도·수납은 각각 1.067초이며 직접 공격 시에는 즉시 꺼낸다. 구르기·점프 4계열과 전환 4쌍의 양손 위치를 비교했다. 선택한 자세의 리타기팅 후 대기 연결부 오차는 최대 1.36cm다.

### 로컬 재현

공개 입력·장비·레이어는 저장소에 포함한다. 팩과 파생 모션은 Git에서 제외한다. 20~22절의 로컬 이동과 기본 찌르기가 설치된 **물리 사본**에서 `RPG_PACK_PRIVATE_ROOT`와 `RPG_KNIGHT_PRIVATE_ROOT`를 사본 프로젝트 루트로 지정한다. 각 단계 후 환경 변수를 해제하고 새 에디터에서 기본 검증 모드를 실행한다.

1. `Scripts/Editor/ConfigureSpearShieldCombat.py`와 `ConfigureSpearShieldDirectional.py`를 각각 `RPG_PACK_STAGE=author`로 실행한다.
2. `ConfigureSpearShieldActions.py`를 `RPG_KNIGHT_STAGE=author`로 실행한다. 저장 경로는 기사 폴더의 `Directional/BS_SpearShieldDirectionalPack`, `Actions/DA_SpearShieldActions`다.
3. 공개 자산을 22절 상태에서 새로 만들 때만 `ConfigureSpearThrustInput.py`의 `RPG_KNIGHT_STAGE=bind_combat`, `BindSpearShieldLocomotion.py`의 `RPG_PACK_STAGE=bind_directional`, `ConfigureSpearShieldActions.py`의 `RPG_KNIGHT_STAGE=bind` 순으로 적용한다. 이미 연결된 자산은 기본 검증만 사용한다.

### 2026-12-13 검증 범위

UE 5.9 Editor의 게임 모듈 `504cd5c5`에서 기사·궁수·대검·공용 애니메이션·장비·저스트 가드 등 설치 40/40, 원본 팩과 기사 로컬 폴더를 제외한 별도 프로세스 10/10이 통과했다. 검사 시작 전 두 프로세스에 각각 `Condition failed` 14건이 있었고, 실행 결과 중 설치 10건과 미설치 1건은 경고를 포함했다. 진격 검사에는 실제 `BP_Player`의 메시 상대 회전을 적용했다. 미설치 검사는 공용 BlendSpace를 참조하는 두 노드 중 재생 시간이 진행하는 노드를 확인한다.

`Scripts/Tests/RunSpearShieldNetwork.py`는 Entry 테스트 맵에서 Iris 전용 서버와 클라이언트 2개를 구동한다. 장비의 비동기 로드와 입력 복제를 기다린 뒤 양쪽 컨트롤러의 `InputKey`로 누름·뗌을 전달했다. 가드·기본 찌르기·받아치기·관통 연격·방벽·진격·점프·이동 구르기·자동 수납 9단계에서 양쪽이 자신과 상대를 관찰했다. 서버의 공격별 피해는 각각 20·60·40·40, 진격 이동은 두 플레이어 모두 197.5cm였다. 세 프로세스 오류 0건, 종료 코드 0. NPC 접촉은 테스트에서 기존 충돌 처리로 전달했다. 실제 던전 AI 전투, 렌더링과 패키지 쿠킹은 별도 검증 대상이다.

## 25. 원소술사 지팡이와 화염탄

`DA_Item_TrainingStaff`를 오른쪽 주·보조 무기 슬롯 중 하나에 양손 장비로 등록하면 `BP_PlayerStaff`가 전용 `AnimLayer_Elementalist`와 `IMC_Staff`를 연결한다. 공통 `ABP_Player`와 `ALI_Player`를 유지한다. 지팡이는 공격 시 오른손에 들고 전투 대기가 끝나면 등으로 돌아간다. 공개 메시와 머티리얼은 프로젝트에서 직접 만든다.

### 동작 선택

보유 팩의 Magic 15종, Spear 19종, Base_Move 15종에서 총 2,973개 자세를 비교했다. 오른손이 골반보다 높고 이동 중 흔들림이 적은 Spear 대기 B_5와 전진 D 계열을 택했다. `BS_ElementalistNormalPack`의 속도 축은 0·127.32·400·560cm/s다. 원본의 이동 거리에 맞춰 걷기·달리기·질주의 재생률을 1·1.5392·1.1364로 조절했다.

시전에는 `AS_Magic_Attack_7_InPlace`를 쓴다. 오른팔과 손가락에 대기 자세를 적용하고 쇄골 회전을 보정해 지팡이를 유지한다. 왼손의 전방 도달 거리가 최대인 9프레임(30fps, 0.30초)에 `UpperBodySlot` 몽타주의 `FireBoltRelease`를 둔다. 이동과 시전 5종을 각각 51시점에서 확인한 결과 지팡이 하단과 바닥 사이의 최소 간격은 14.07cm였다. 이 수치는 개별 클립의 정면 평지 기준이다.

### 입력과 판정

- 좌클릭은 공통 `IA_LightAttack_Weapon`과 기존 입력 태그를 사용한다. 지팡이가 부여하는 능력은 `URPGFireBoltAbility`와 공통 타깃 고정이다.
- 소유 클라이언트는 시전 몽타주를 예측한다. 서버는 활성 능력과 몽타주 인스턴스, 장비를 확인하고 해당 시전에서 한 번만 화염탄을 생성한다. 캐릭터 정면으로 진행하며 첫 충돌에서 비행을 끝낸다. 개발 기준 속도는 1,800cm/s, 수명은 1.2초, 기본 피해는 25다.
- 충돌은 서버의 캐릭터 중심 부근에서 시작한다. 표시용 화염은 왼손에서 출발해 0.075초 동안 복제 경로에 합류한다. 적중 시 서버가 장비와 시전자, 보스의 전투 회차를 재확인하고 공통 GAS 피해 처리를 호출한다.
- 선택 이동 프로필이 없으면 공용 `BS_Unarmed`로 돌아간다. 화염탄 몽타주가 없으면 시전과 피해를 허용하지 않는다.

### 로컬 재현

1. UE 5.9 에디터 모듈을 빌드하고 보유 팩이 있는 물리 사본의 루트를 `RPG_PACK_PRIVATE_ROOT`로 지정한다. 출력 경로는 비어 있어야 한다.
2. `Scripts/Editor/ConfigureElementalistMotions.py`를 `RPG_PACK_STAGE=author`로 실행한다. 단계별로 만들 때는 `clips` 다음 `profile`을 사용한다. 새 에디터에서 `verify`로 다시 읽은 다음 `Content/LocalRPGAnimations/Elementalist`의 시퀀스 5개, 몽타주 1개와 BlendSpace 1개를 로컬에 설치한다. 팩 원본과 이 7개는 Git 추적에서 제외한다.
3. 공개 에셋은 저장소에서 제공한다. 빈 출력 경로에 재저작할 때만 `BindElementalistLocomotion.py`의 `author`, `ConfigureElementalistEquipment.py`의 `meshes`와 `equipment`를 차례로 실행한다. 두 스크립트 모두 기본 동작은 검증이다.
4. 자동화 필터는 `ProjectRPG.Combat.Elementalist`다. 실제 컨트롤러 입력과 양방향 관찰에는 `Scripts/Tests/RunElementalistNetwork.py`를 사용한다.

### 2026-12-13 검증 범위

UE 5.9 게임 모듈 `dcbb5532`로 설치 환경에서 원소술사·창방패 기사·궁수·대검·공통 이동과 장비 등을 43/43 통과했다. 원본 팩과 원소술사 로컬 폴더를 제외한 새 프로세스에서도 2/2 통과했다. 검사 시작 전 두 프로세스에서 각각 기존 `Condition failed` 14건을 확인했다. 설치 검사 11개와 미설치 검사 1개는 데모 에셋 로드 등 경고를 포함했다.

첫 Iris 실행에서 두 클라이언트 모두 투사체를 받았으나 비행 중 변위를 관찰하지 못했다. 렌더링 피어는 Niagara를 비동기로 읽고, 전용 서버와 NullRHI는 이 로드를 생략하도록 했다. 재검사에서는 양쪽 장비가 표시되고 20프레임 동안 프레임 간격이 각각 100ms 이내인 시점에 입력을 준비했다. 거리와 피해 통과 기준은 유지했다.

Entry 검사 맵에서 두 플레이어가 화염탄을 한 발씩 발사했다. 두 컨트롤러 모두 `InputKey`로 좌클릭을 누르고 뗐다. 각 클라이언트는 자신과 상대의 시전 몽타주를 확인하고 각 화염탄의 위치를 17번 기록했다. 첫 관찰 이후 변위는 971~972cm였고, 서버는 표적마다 25 피해를 한 번씩 적용했다. 세 프로세스 모두 오류 없이 종료했다. NullRHI 검사로 실제 렌더링 품질과 패키지 쿠킹은 확인하지 않았다.

## 26. 원소술사 주문과 지팡이 동작

### 모션 비교와 저작

보유 팩의 39개 동작에서 2,101개 자세를 비교했다. 시전에는 오른손으로 지팡이를 유지하면서 왼손이 가장 멀리 뻗는 순간을 사용한다. 공통 `UpperBodySlot`에서 각 주문의 방출 노티파이를 한 번만 보낸다.

| 주문 | Magic 원본 | 방출 프레임 (30fps) | 선택 근거 |
|---|---|---|---|
| 서리 파동 | Attack 9 InPlace | 25 (0.833초) | 머리 위에서 왼쪽으로 62.63cm까지 펼치는 순간 |
| 화염 지대 | Attack 2 InPlace | 31 (1.033초) | 아래로 내리면서 전방 80.59cm 도달 |
| 얼음창 | Attack 14 InPlace | 17 (0.567초) | 전방 79.87cm 도달. 다음 공격에 들어가기 전 38프레임에서 종료 |

타깃 고정 시 전진 3종에 Spear D 계열 측후방 21종을 더한다. 속도 0·160·400·560cm/s와 45° 간격 방향 9개로 36점을 구성하고 원본 이동 속도에 맞춰 재생률을 조정했다. `MasterAnimLayer_Elementalist`에 공통 방향 이동과 점프 분기를 추가했다. 기존 `ABP_Player`와 `ALI_Player`를 그대로 사용한다.

점프는 D 계열 출발 2종·공중 루프·착지 3종, 발도와 수납은 Fight Ready/End 4를 사용한다. 구르기는 공통 루트 이동과 노티파이를 보존하고 D 계열 동작을 입혔다. 상체를 숙일 때의 손목과 구르기 중 오른팔을 보정했다. 평지 개별 클립 표본에서 지팡이 양 끝의 최소 높이는 주문 8.41cm, 구르기 12.01cm, 점프와 착지 5.12cm였다. 지형과 자세 혼합에 따라 실제 간격은 달라질 수 있다.

### 보유자 로컬 재현

1. UE 5.9 에디터를 빌드하고 25절의 기본 이동·화염탄 7개가 있는 물리 사본을 `RPG_PACK_PRIVATE_ROOT`로 지정한다. 새 출력 경로는 비워 둔다.
2. `Scripts/Editor/ConfigureElementalistSpells.py`, `ConfigureElementalistDirectional.py`, `ConfigureElementalistActions.py`를 각각 `RPG_PACK_STAGE=author`로 실행하고 새 프로세스에서 `verify`로 확인한다. 방향 프로필은 `clips` 다음 `profile`로 분리할 수 있다.
3. 생성한 주문 6개·방향 22개·동작 14개를 기존 로컬 폴더에 추가한다. `Content/LocalRPGAnimations/Elementalist` 합계 49개와 원본 팩은 Git에서 제외한다.
4. 공개 레이어와 장비는 저장소에서 제공된다. 1단계 공개 에셋을 갱신할 때만 별도 물리 사본에서 `BindElementalistLocomotion.py`와 `ConfigureElementalistEquipment.py`를 순서대로 `upgrade`하고 재시작 후 `verify`한다. 빈 출력에서 새로 만들 때는 25절의 절차를 사용한다.

### 입력과 서버 판정

훈련 지팡이의 `IMC_Staff`에서 키를 매핑하고 무기 장착 시 공통 GAS 경로로 능력을 부여한다. 아래 수치와 키는 개발 기본값이다.

| 입력 | 동작 | 서버 기준 |
|---|---|---|
| 좌클릭 | 화염탄 | 첫 유효 충돌에 25 피해 |
| 우클릭 | 서리 파동 | 반경 450cm, 15 피해, 3초간 이동 속도 40% 감소, 재사용 4초 |
| X | 화염 지대 | 반경 250cm, 설치 직후부터 1초마다 10 피해씩 총 4회, 재사용 6초 |
| 왼쪽 Shift | 얼음창 | 길이 1,500cm·반경 45cm 직선 관통, 50 피해, 재사용 3초 |
| 왼쪽 Ctrl | 타깃 고정 | 발도와 방향 이동. 해제하면 일반 이동으로 복귀 |
| 왼쪽 Alt 또는 게임패드 아래 버튼 | 점프 | 공통 `IA_BowJump`를 장비 컨텍스트에서 재사용 |
| Space | 구르기 | 공통 회피 판정과 원소술사 전용 몽타주 |

- 화염 지대는 고정한 적이 정면 약 45° 이내·거리 1,200cm 이내이고 적대 관계와 시야가 유효하면 해당 위치의 지면에 설치한다. 고정 대상이 없으면 수평 조준 시 600cm, 위아래 각도 1°당 10cm씩 거리를 조절해 100~1,200cm로 제한한다. 서버가 지면과 가림을 검사한다.
- 원소 융합은 별도 키 없이 발동한다. 같은 지팡이로 화염과 냉기를 8초 안에 순서와 무관하게 방출하고 다시 8초 안에 주문을 방출하면 1회 소모한다. 감속 면역인 보스와 싸울 때도 연계할 수 있다. 추가 폭발은 반경 240cm에 기본 피해 20이다. 화염탄은 승인된 적중점, 파동은 시전자 중심, 지대는 첫 판정, 얼음창은 첫 대상 또는 경로 끝에서 발생한다.
- 소유 클라이언트가 몽타주를 예측하고 서버는 시전 인스턴스와 노티파이, 장비·부여 수명을 다시 검사한다. 각 판정은 최대 12명을 처리한다. 교체로 기존 부여가 만료되면 잔여 지대 피해가 중단된다. 시전 몽타주가 없으면 해당 주문은 발동하지 않는다. 이동 프로필이 없으면 공통 폴백을 사용한다.

### 공통 타깃 고정과 검증

공통 `GA_Player_TargetLock`은 로컬 컨트롤러와 화면 위젯을 필요로 한다. 기존 `LocalPredicted`에서는 로컬 플레이어가 없는 전용 서버에서도 활성화를 시도하고 취소를 요청했다. `LocalOnly`로 전환하고, 최초 고정과 전환에 사용하는 후보 목록에서 플레이어·팀을 확인할 수 있는 아군·사망 대상을 제외했다. AI 컨트롤러가 클라이언트에 없을 때도 조준은 가능하며, 클라이언트가 제안한 화염 지대 대상은 서버가 독립적으로 검증한다. 발도는 기존 서버 RPC가 장비와 몽타주를 결정한다.

- UE 5.9 모듈 `f9b3c3aa`에서 설치 48/48, 원본 팩과 원소술사 로컬 폴더를 제외한 새 프로세스에서 7/7 통과했다. 첫 설치 실행은 발도 없이 고정 태그만 켜서 방향 검사 1건이 실패했다. 실제 고정과 같은 발도 요청을 거친 뒤 8방향 모두 확인했다. 두 검사 시작 전 각각 기존 `Condition failed` 14건이 있었고, 설치 12건·미설치 1건이 경고를 포함했다.
- 첫 Iris 실행에서 측면 이동은 관찰했으나 방향 프로필 선택을 확인하지 못했다. 렌더링을 끈 클라이언트에서도 포즈를 갱신하고 실제 고정 대상을 기록하니 두 번째 실행에서는 다른 플레이어가 선택됐다. 아군 필터를 추가하고 팀이 복제되는 NPC로 검사했다. 세 번째 실행은 입력과 관찰이 모두 맞았으나 검사 NPC에 AI가 자동 빙의해 초기화 데이터 누락 오류를 냈다.
- 고정된 검사 NPC의 자동 빙의만 끈 `8d65224a`로 `Scripts/Tests/RunElementalistNetwork.py`를 실행했다. Iris 전용 서버와 두 클라이언트에서 9단계 통과, 오류 0건, 종료 코드 모두 0이었다. 두 컨트롤러가 각각 `InputKey`로 실제 키를 누르고 떼고 본인과 상대의 동작을 확인했다. 서버 피해는 각 25·15·60(지대 40과 융합 20)·50, 융합은 각 한 번이었다. 점프 정점 90cm, 구르기 464.0·465.8cm, 자동 수납과 발도, 적 NPC 고정 중 측면 이동 357.6·357.3cm를 확인했다. 두 클라이언트에서 처음 조건을 만족한 방향은 73.7°였다.
- 공통 타깃 고정 수정 후 같은 `8d65224a`에서 창방패 기사도 Iris 전용 서버와 두 클라이언트의 9단계 입력·상호 관찰을 통과했다. 최종 작업 공간의 UE 5.9 빌드 `692aaa11`에서 대검 전사·궁수·창방패 기사 회귀를 포함한 설치 검사 48/48과 미설치 검사 7/7이 통과했다. 경고를 포함한 검사는 각각 11건과 1건이었으며 두 실행 모두 검사 시작 전 기존 `Condition failed` 14건이 있었다.
- Entry 검사 맵과 NullRHI를 사용했다. 실제 던전 AI 전투, 렌더링 품질과 패키지 쿠킹은 검증하지 않았다.

### 2026-12-13 창방패와 지팡이의 장착 시점 로딩

- 장비에서 부여한 능력은 `IRPGWeaponMontageSource`로 판정 몽타주 경로를 제공한다. 서버와 입력 소유자는 활성 장비의 기본·특수 능력에서 설치된 경로만 골라 `URPGPlayerClassLoader`에 높은 우선순위로 요청한다. 장비 변경과 등록 해제 시 참조를 놓고 마지막 소비자가 사라지면 요청을 해제한다. 관찰자는 다른 캐릭터의 능력 목록을 순회하지 않는다.
- 입력 시 이미 완료된 몽타주만 사용한다. 미설치·로딩 중에는 타이밍이 필요한 시전을 거절한다. 늦은 입력을 자동 실행하거나 판정 시점과 타격 조건을 바꾸지 않는다. 전용 서버도 해당 로컬 애니메이션이 필요하다.
- Entry·Iris·NullRHI에서 창방패와 지팡이를 한 명씩 장착한 두 클라이언트의 첫 공격과 수납을 확인했다. 일반 우선순위로는 첫 입력을 놓친 실행이 있었다. 우선순위 조정 후 첫 공격 준비는 각각 0.523초와 0.556초, 입력은 2.615초와 2.740초였다. 서버 피해는 20과 25였다. 창방패·지팡이 관련 패키지는 각 소유자에게 전투 전 12개·8개 늘고 상대 첫 공격 때 상대 계열 2개씩만 추가됐다. 프로세스 전체 메모리나 프레임 개선을 보장하는 수치는 아니다. 장비 혼합 측정에는 서버 직업 생성과 성장 복원을 사용하지 않았다.

### 2026-12-13 궁수의 기본 사격과 집중 조준

- 활 장착 시 서버와 입력 소유자가 기본 사격 몽타주를 준비한다. 기존 발사 알림이 서버에서 한 번만 투사체를 만들며 판정 몽타주가 없으면 사격은 시작되지 않는다.
- 집중 조준은 직업 고유 능력에 속한다. 아바타 연결 시 서버와 능력 소유자가 선택적 조준 자세를 요청한다. 아바타 교체와 능력 회수 시 이전 참조를 놓는다. 자세가 늦어져도 조준 시간과 정밀 사격 보너스의 판정은 유지한다.
- 설치 환경에서 기본 사격과 집중 조준의 요청·참조 해제, 취소·피해·이동 및 보너스 소모를 검사했다. 별도 Entry·Iris·NullRHI 혼합 장비 시험에서 활과 지팡이 사용자의 첫 공격과 자동 수납을 서로 관찰했고 서버 피해는 각각 20과 25였다. 궁수 직업 생성과 성장 저장, 집중 조준의 네트워크 검증은 남아 있다.

## 27. 직업별 스킬 이펙트 (2026-12-17)

| 직업 | 화면에서 구분할 기준 |
|---|---|
| 대검 전사 | 일반 공격·돌진·횡베기·반격 후속타·후퇴는 가는 적색 검선 `NS_TemperedBlade`를 쓴다. 차지 슬래시·회전 베기와 분노 기본 공격 몽타주는 불줄기가 갈라지는 `NS_FurySlash`를 쓴다. 도약은 착지점에서 균열과 파편이 퍼지고, 폭주 진입은 가운데가 빈 충격파와 불씨로 구별한다. |
| 궁수 | 올가미 덫은 반경 140cm의 청록 매듭이 0.4초간 밝아진다. 집중 조준의 준비 완료 태그가 유지될 때 왼손에 빛이 나며, 관통 사격에는 금색 꼬리가 붙는다. |
| 창방패 기사 | 찌르기 알림마다 창끝이 빛난다. 방패 자세와 받아치기 방어 구간에는 방패 상단에 푸른 빛이 난다. 방벽 전개 중에는 기사 전방 40cm에서 후방 240cm까지 좌우 150cm씩 윤곽을 표시한다. |
| 원소술사 | 서리 파동은 반경 450cm까지 퍼지고, 화염 지대는 250cm 경계를 표시한다. 융합은 주황 섬광과 뒤따르는 냉기로 구분한다. 얼음창은 몸 앞에서 시작해 서버가 정한 차폐 지점까지 이어진다. 화염탄은 25절 초기 버전의 별도 이동 불꽃을 제거하고 발광 중심과 불꼬리를 같은 표시 위치에 붙인다. |

`/Game/Effects/SkillSignals`의 범위 표시는 중앙을 비워 바닥이 보이게 한다. 이 표시는 판정을 만들지 않는다. 덫은 지면 위 45cm를 중심으로 한 구형 탐색, 방벽은 방향·높이·시야 조건, 원소 주문은 26절의 서버 판정을 그대로 적용한다. 경계는 한 지점의 지면 기울기를 따르므로 계단이나 굴곡마다 밀착하지는 않는다.

대검 전사의 `/Game/Effects/GreatSword` 연출은 기존 몽타주의 소켓과 알림 구간을 따른다. `NS_BladeContact`는 적중 승인 시에만 짧게 빛난다. 폭주 상태 태그에 연동된 `NS_BerserkBladeHeat`는 무기 표면을 따라 붉은 열기를 남긴다. 검풍은 `BP_SwordWaveProjectile`의 이동과 회전에 맞춰 초승달을 표시한다. 피해와 충돌은 투사체가 처리한다.

## 28. 창방패 기사와 원소술사의 온라인 성장 (2026-12-20)

[캐릭터 생성과 저장 계약](../Backend/CHARACTER_PROGRESSION_API.md)에 따라 두 직업을 별도로 활성화한다. 서버는 Development·Memory 조합에서만 허용한다. 클라이언트와 던전 서버에는 동일한 직업 패키지와 각 직업의 시작 옵션이 필요하다. 기존 궁수 옵션으로 두 직업을 활성화할 수 없다.

| 직업 | 서버 환경 변수 | UE 실행 옵션 | 로컬 직업 정의 |
|---|---|---|---|
| 창방패 기사 | `CharacterCreation__EnableLocalSpearShieldKnight=true` | `-RPGEnableLocalSpearShieldKnight` | `SpearShield/Skills/DA_Class_SpearShieldKnight` |
| 원소술사 | `CharacterCreation__EnableLocalElementalist=true` | `-RPGEnableLocalElementalist` | `Elementalist/Skills/DA_Class_Elementalist` |

위 경로는 `Content/LocalRPGAnimations/` 기준이다. 직업 정의, 기술 정의, 수치 표와 능력 블루프린트는 로컬 라이선스 자산으로 유지한다. UE는 비쿠킹 Development 실행에서 로컬 설치를 확인한 직업만 생성 목록에 표시한다. 클라이언트가 임의로 지정한 패키지를 불러오지 않는다.

| 진행 | 창방패 기사 | 원소술사 |
|---|---|---|
| 시작 장비와 기본 공격 | 훈련 창방패로 찌르기 | 훈련 지팡이로 화염탄 발사 |
| 훈련 기술 | 진격 찌르기, 받아치기 | 서리 파동, 화염 지대 |
| 훈련 완료 | 관통 연격과 방패 자세 해금 | 얼음창과 자동 원소 융합 해금 |
| 입문 1의 02 접근 과제 | 밖에서 진격 찌르기를 시작해 1m 이상 이동하고 안에서 종료 | 밖에서 회피해 1m 이상 이동하고 안에 착지한 뒤 안에서 서리 파동 시전 |
| 입문 1의 03 과제 및 입문 3 무력화 | 관통 연격 | 얼음창 |
| 입문 1 완료 | 방벽 전개 해금 | 기존 주문의 성장과 편성 유지 |

온라인에서는 이전 절의 무기 시험용 기술 키 대신 로비에서 저장한 여덟 칸에 따라 기술을 시전한다. 기본 공격은 장비에 귀속하며 고유 능력은 편성 칸을 차지하지 않는다. 같은 기술을 무기와 직업에서 중복 부여하지 않는다. 방패 자세는 기존 홀드 입력을 사용한다. 원소 융합은 해금된 고유 능력과 현재 지팡이의 소유를 확인한다.

전투 서버가 시전 주체와 장비를 확인하고 실제 타격을 판정한다. 입문 3에서는 현재 시도의 연습 표적에 실제 적중한 관통 연격과 얼음창이 시전당 최대 한 번씩 무력화 20을 더한다. 관통 연격의 두 타격이 한 번의 시전으로 계산된다. 일반 보스의 기믹과 보상 규칙은 유지한다.
