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

출발/정지와 이동 중 방향 전환, 점프/착지는 아래의 별도 선택형 프로필로 확장한다.
전력 질주, 웅크리기, 제자리 회전 및 무기별 이동은 이후 별도 기능으로 취급한다.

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

## 출발·정지·이동 중 방향 전환 (2단계)

공통 `ABP_Player`의 기존 비무장 상태 머신을 그대로 두면서 그 출력 위에 짧은
시퀀스 평가 브랜치를 연결한다. 무장/비무장 선택기보다 앞의 비무장 경로에만
설치하며, 스킬 Montage Slot이나 무기별 Linked AnimLayer에는 손대지 않는다.

`FRPGUnarmedTransitionState`는 시각 표현만 결정한다. 속도 35cm/s로 이동 진입,
15cm/s 미만으로 정지 진입하며, 이동 중 120cm/s 이상이고 약 0.24초 이내의
이동 방향 변화가 60도 이상이면 좌/우 회전, 135도 이상이면 반전을 선택한다.
최초 상태 수집이나 공중·전투 상태에서 돌아왔을 때 이미 이동 중이면 출발을
다시 발동하지 않는다. 정지와 재출발은 이전 연출을 중단할 수 있다. 큰 프레임
단절·공격/피격 몽타주·무장·타깃 고정·승차·웅크리기·비지상 이동·사망은
전환을 비활성화한다. 이 값은 이동 입력이나 CharacterMovement를 변경하지 않는다.

| 로컬 시퀀스 | 선택 조건 |
|---|---|
| `A_CommonStart` | 정지에서 지상 이동으로 진입 |
| `A_CommonStop` | 이동에서 정지로 진입 |
| `A_CommonTurnLeft` | 이동 중 좌측 급선회 |
| `A_CommonTurnRight` | 이동 중 우측 급선회 |
| `A_CommonTurnAround` | 이동 중 급반전 |

`Content/LocalRPGAnimations/Common/Transitions/`의 다섯 시퀀스는 같은 플레이어
스켈레톤으로 리타게팅하고 InPlace/Root Lock으로 작성한다. 모두 유효한 경우에만
선택형 전환을 활성화하고, 하나라도 없거나 부적합하면 원래 비무장 그래프를 사용한다.
애니메이션 시간은 최대 0.65초의 연출 구간에 맞추어 순수하게 평가한다. 완료 시
마지막 포즈를 잠깐 유지해 블렌드 아웃한다. Explicit Time Sequence Evaluator는
게임플레이 Notify 및 Root Motion을 발생시키지 않는다. 기존 반복 이동의 표면
발소리는 그대로이며 전환 구간의 별도 발소리 및 시각적 타이밍 튜닝은 후속이다.

`Scripts/Editor/ConfigureCommonLocomotionTransitions.py`는 첫 프로필 리타게팅
저작 경로를 재사용하여 로컬 파생 파일만 작성/검사한다. `BindCommonLocomotionTransitions.py`는
독립 프로젝트에서 전환 브랜치와 세 native snapshot 입력만 연결하고, 기존 그래프
연결 및 공개 ABP의 로컬 팩 의존성 부재를 검사한다.

2026-12-05: 기존 공개 소스 `aa989a7f`에 이번 기능만 적용한 고정 입력에서 UHT,
게임/에디터 집중 C++ 컴파일 및 두 모듈 링크에 성공했다. 새 ABP를 저장·새 UE
프로세스에서 재로드했고 이전 Jog 브랜치와 새 전환 브랜치, 다섯 시퀀스를 확인했다.
실제 작성된 ABP 클래스의 native 업데이트는 출발/회전/정지 클립 및 시간 진행을
선택했고, 공중 진입 시 비활성화되었다. 전환 폴더가 있을 때와 제외한 새 프로세스
각각 Animation 회귀 4/4 성공(오류·경고 0). 이 범위는 그래프/선택 로직 검증이며
GPU 플레이 감각·네트워크 실제 움직임·쿠킹은 별도 검증이다.
로컬 근거: `Saved/BuildChecks/CommonLocomotionTransitions02/Completion.json`.

공유 Content 읽기 작업이 종료된 후 검증한 `ABP_Player`와 로컬 전환 시퀀스 다섯 개를
원본 프로젝트에 SHA256 일치로 반영했다. 그 사이 게시된 상태 이상 기능을 보존하기
위해 구 격리 DLL을 설치하지 않고 최신 전체 `Project_RPGEditor`를 정상 빌드했다
(UE 5.8.4, 529작업 성공). 원본 DLL을 실제 로드한 새 프로세스에서 Animation 회귀
4/4 성공(검사 실패·경고 0)을 확인했다. 로컬 팩 및 파생 모션은 Git 추적 제외를 유지한다.

## 점프·공중·착지 (3단계)

`FRPGUnarmedJumpState`는 기존 CharacterMovement의 실제 지상/낙하 모드와 속도만
읽어 비무장 점프 포즈를 결정한다. 지상에서 위쪽 속도 80cm/s 이상으로 공중에
진입할 때 이륙을 선택하고, 수평 속도 80cm/s를 기준으로 정지/이동 이륙을 구분한다.
낭떠러지에서 떨어지거나 공중에서 애니메이션 인스턴스가 초기화되면 이륙을
발명하지 않고 공중 포즈부터 시작한다. 이륙 시간이 끝나거나 수직 속도가 0 이하가
되면 공중 반복 포즈를 사용한다. 착지는 바닥에 실제로 돌아왔을 때만 시작하며,
이륙을 관측하지 않은 0.1초 미만의 짧은 공중 보정은 착지로 처리하지 않는다.

| 로컬 시퀀스 | 선택 조건 |
|---|---|
| `A_CommonJumpStart` | 정지 이륙 |
| `A_CommonJumpStartMoving` | 이동 이륙 |
| `A_CommonJumpAir` | 이륙 종료, 낙하 또는 공중 초기화 |
| `A_CommonLandIdle` | 실제 착지, 수평 속도 80cm/s 미만 |
| `A_CommonLandWalk` | 실제 착지, 80 이상 280cm/s 미만 |
| `A_CommonLandRun` | 실제 착지, 280cm/s 이상 |

상태는 기존 `ABP_Player` 비무장 경로의 세 snapshot 입력을 재사용한다. 이륙은
최대 0.28초에 맞춰 평가하며 공중 시퀀스는 원래 재생 시간으로 반복한다. 착지는
원래 재생률로 정지 최대 0.65초, 이동 최대 0.45초의 회복 초반을 평가하고 기존
지상 이동으로 블렌드 아웃한다. 새 이륙이 착지 연출을 중단할 수 있다. 공중 및 착지
연출 중 출발/정지/급회전 상태를 계속 초기화하여 서로 연출을 덮어쓰지 않게 하고,
착지 후 이미 움직이는 캐릭터에 가짜 출발을 재생하지 않는다.

무장, 승차, 웅크리기, 타깃 고정, 스킬/피격 몽타주, 사망, 스턴·경직·넉백·전투
에어본 등의 공용 행동 차단, 수영/커스텀 이동과 큰 시간 단절은 선택형 점프 표현을
비활성화한다. 중력, 점프 높이, 입력, 캡슐 충돌, GAS/이동 복제는 변경하지 않는다.
블루프린트에서 참조하는 기존 변수 이름 및 공용 ABP 패키지도 유지한다.

`Scripts/Editor/ConfigureCommonLocomotionJump.py`는 기존 이름 기반 리타게팅으로
`Content/LocalRPGAnimations/Common/Jump/`에 위 여섯 시퀀스를 작성한다. InPlace 또는
Root Lock을 적용하고 Root Motion은 비활성화하며 원본 Notify를 제거한다. 기본 실행은 읽기 전용이며
`RPG_PACK_STAGE=author`와 물리적으로 분리된 `RPG_PACK_PRIVATE_ROOT`에서만 새 파일을
생성한다. 동일 플레이어 스켈레톤의 완전한 프로필만 초기화 시 읽어 캐시하며, 기본
로컬 이동 프로필이 선택되지 않았거나 여섯 클립 중 하나라도 누락/부적합하면 별도 점프
오버레이 없이 기존 비무장 그래프를 사용한다. 지상 선택형 전환 프로필은 독립적으로 유지한다.
원본 팩 및 파생 에셋은 계속 로컬 Git 추적 제외 대상이다.

2026-12-05: 6개 모션 리타게팅 및 새 프로세스에서 저장본 재로드를 확인했다.
격리 UHT, 집중 C++ 및 게임/에디터 링크와 Animation native 7/7(검사 실패·경고 0)
성공. 실제 플레이어 MovementComponent·플레이어 스켈레탈 메시·작성된 AnimBP로
물리 점프와 바닥 복귀, 이륙/공중/착지 선택을 확인했다. 한 착지 파일을 제외한 새
프로세스에서도 동일 7/7로 점프 폴백과 지상 전환의 보존을 확인했다. 시퀀스 6개는
원본 프로젝트에 해시 일치로 설치했다. 원본 UE 5.8.4 Editor UHT 및 12작업 정상
빌드에 성공했고, 실제 원본 DLL을 로드한 새 프로세스에서도 Animation 7/7
(실제 물리 점프 포함, 검사 실패·경고 0)을 통과했다. GPU 화면에서의 모션 간 자연스러운 연결,
네트워크 실제 점프, 패키지 쿠킹은 이 검증 범위가 아니다. 로컬 근거:
`Saved/BuildChecks/CommonLocomotionJump03/Completion.json`.
