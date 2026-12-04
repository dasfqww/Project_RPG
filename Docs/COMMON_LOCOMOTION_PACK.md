# 공통 비무장 이동 애니메이션 프로필

## 계약

기존 `ABP_Player`, `ALI_Player`, 무기별 Linked AnimLayer 구조를 유지한다. 첫 단계는
`UnarmedLocomotion`의 `Jog` 상태에 한정한다. 기존 Idle/Relax 상태, 무장 이동,
대검 폭주, FullBody/UpperBody 슬롯, GAS, 이동 속도 및 네트워크 판정은 변경하지 않는다.

`URPGPlayerAnimInstance`는 초기화 시 `DefaultUnarmedLocomotion`을 기본값으로 사용하며,
선택적인 `OptionalUnarmedLocomotionPath`에 로컬 프로필이 존재하고 동일 클래스·스켈레톤·
세 개 이상의 유효한 InPlace 샘플을 갖춘 경우에만 교체한다. 결과는 게임 스레드에서
`UnarmedLocomotionBlendSpace`에 저장하고, 애니메이션 그래프는 이 값을 읽는다.
매 프레임 에셋을 검색하거나 불러오지 않는다. 초기화 해제 시 결과를 비운다.

기존 `BS_Unarmed`는 ABP의 기본값으로 남는다. 원본 팩과 로컬 프로필을 설치하지 않은
환경에서도 기존 이동을 사용한다. 선택 경로는 문자열이며 원본 팩을 공용 ABP의
하드/소프트 패키지 의존성으로 만들지 않는다. 로컬 프로젝트에서 생성한 프로필을
패키징할 때는 그 디렉터리를 명시적인 쿠킹 입력에 포함하는 별도의 검증이 필요하다.

## 로컬 프로필

`/Game/LocalRPGAnimations/Common/BS_UnarmedPack`은 기존 1D 속도 축을 유지하며
아래 세 가지 샘플을 사용한다. 캐릭터 이동 자체는 기존 CharacterMovement가 담당한다.

| 시퀀스 | 기준 속도(cm/s) | 재생률 | 역할 |
|---|---:|---:|---|
| `A_CommonIdle` | 0 | 1.0 | 저속 이동 블렌딩의 대기 샘플 |
| `A_CommonWalk` | 185.52 | 1.0 | 걷기 |
| `A_CommonRun` | 400 | 0.86308 | 기존 달리기 속도에서 원본 보폭 보정 |

팩과 플레이어의 Manny 스켈레톤은 본 이름 161개 및 로컬/컴포넌트 기준 포즈가
일치하지만 본 배열 순서는 다르다. 따라서 UE IKRig/IKRetargeter의 Manny 체인 이름
기반 리타게팅 경로를 이용한다. 이동 시퀀스는 Root Motion 해제, Root Lock 설정 및
기존 표면 발소리 노티파이(`RPGAnimNotify_Footstep`)를 양발 접촉 시점에 연결한다.

## 재생성 및 유지

- 원본 `Content/RPG_Animations_Pack`과 생성된 `Content/LocalRPGAnimations`는 소유한
  로컬 에셋으로 보존한다. 공개 저장소에 원본이나 파생 모션을 게시하지 않는다.
- `Scripts/Editor/ConfigureCommonLocomotionPack.py`는 기본적으로 스켈레톤과 선택된
  시퀀스를 읽기 전용으로 확인한다. 독립 물리 프로젝트를 지정한
  `RPG_PACK_STAGE=author`, `RPG_PACK_PRIVATE_ROOT=<독립 프로젝트>`로 실행하면
  로컬 프로필 네 개를 작성한다. 기존 파일은 덮어쓰지 않는다.
  `RPG_PACK_STAGE=verify`는 저장본을 읽기 전용으로 확인한다.
- `Scripts/Editor/BindCommonLocomotionProfile.py`는 ABP 그래프를 검사한다.
  `RPG_PACK_BIND=1` 및 독립 프로젝트 지정 시 `Jog`의 BlendSpace 입력만 연결하며
  공통 그래프의 다른 노드·핀 연결과 기본 폴백을 검사한다. 이 경로에서 UE의
  `SetPinVisibility`를 사용하는 에디터 유틸리티가 숨겨진 입력을 노출한다.

다음 단계인 출발/정지, 방향 전환, 점프/착지, 전력 질주, 웅크리기, 무기별 이동
확장은 이 첫 이동 프로필과 별도 기능으로 취급한다.

## 2026-12-05 검증

- UE 5.8.4 정상 Runtime 모듈 8작업 및 Editor 모듈 18작업 빌드 성공.
- 재로드한 `ABP_Player`의 `Jog` 입력 연결과 CDO 폴백을 확인했다. 다른 그래프
  연결은 동일하며, 공용 ABP에 로컬 팩 하드/소프트 패키지 참조는 없다.
- 격리 프로젝트에서 실제 `BP_Player_C`를 생성하고 `ABP_Player_C` 인스턴스가
  설치된 프로필을 선택하는 것을 확인했다. 로컬 프로필 디렉터리를 제외한 새
  프로세스에서도 실제 캐릭터가 기존 `BS_Unarmed`를 선택했다.
- `ProjectRPG.Animation.CapturedStateAndLifecycle`,
  `ProjectRPG.Animation.WeaponOwnershipAndCarrySnapshot` 2/2 성공, 검사 오류와
  경고 0. 검증한 ABP 및 로컬 프로필 네 개를 원본 프로젝트에 해시 일치로 설치했다.
- 이 검증은 초기화·그래프·에셋 및 상태 회귀 범위다. 실제 GPU 화면의 발 미끄러짐,
  이동 속도 전 범위의 블렌딩 감각·발소리, 다인 플레이 및 패키지 쿠킹은 후속 확인이다.
- 로컬 최소 기록: `Saved/BuildChecks/CommonLocomotionPack01/Completion.json`.
