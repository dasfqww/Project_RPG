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

- 원본 `Content/Characters/Animations/Packs/RPG_Animations_Pack`과 생성된 `Content/LocalRPGAnimations`는 소유한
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

출발/정지와 이동 중 방향 전환, 점프/착지, 전력 질주 표현은 아래의 별도 선택형
프로필로 확장한다. 제자리 회전은 5단계에서 별도 기능으로 연결한다. 웅크리기는 보류하고 무기별 이동은 6단계 대검 일반 무장 프로필부터 연결한다.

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

## 전력 질주 표현 및 1D 보간 데이터 (4단계)

현재 `ARPGPlayer`의 기본 이동 속도는 400cm/s이고 `RPGPlayerSpeed::MaxScale`은 1.4다.
따라서 고속 이동 시 기존 `Jog` 속도 입력을 그대로 이용해 400~560cm/s 구간에서
달리기와 전력 질주 모션을 보간한다. 별도 질주 입력, 스태미나, 속도 증가, 이동/복제
규칙은 만들지 않는다. 비무장 이외의 그래프와 출발/정지/방향 전환/점프 오버레이,
공용 `ABP_Player` 패키지도 그대로 유지한다.

`/Game/LocalRPGAnimations/Common/Sprint/BS_UnarmedPackSprint`는 기존 `BS_UnarmedPack`의
세 샘플과 속도·재생률·포즈 설정을 그대로 포함하고 네 번째 샘플을 추가한다.

| 시퀀스 | 속도(cm/s) | 재생률 |
|---|---:|---:|
| `A_CommonIdle` | 0 | 1.0 |
| `A_CommonWalk` | 185.52 | 1.0 |
| `A_CommonRun` | 400 | 0.86308 |
| `A_CommonSprint` | 560 | 0.75016 |

`A_CommonSprint`는 팩의 `AS_Sprint_A_F_InPlace`를 같은 플레이어 스켈레톤으로
리타게팅한다. 원본 이동량 기준 속도 746.50cm/s를 560cm/s에 맞춰 재생률을 조절하고,
Root Motion을 해제한 뒤 Root Lock과 양발 표면 발소리 노티파이를 적용한다.
초기화 시 기존 선택형 3샘플 프로필이 먼저 유효하게 결정된 경우에만 확장 에셋을
읽는다. 기존 세 샘플/스켈레톤/클래스가 바뀌거나 추가 샘플이 누락·부적합하면
3샘플 프로필을 사용한다. 기본 로컬 팩도 없으면 이전 공용 `BS_Unarmed` 폴백이다.
매 프레임 로드하거나 프로필을 교체하지 않는다.

### UE5 런타임 보간 캐시 재생성

기존 스크립트가 `sample_data`/속도 축을 직접 작성한 뒤 저장만 하면 UE의 직렬화된
런타임 1D segment 데이터가 이전 샘플 배치를 유지할 수 있었다. 이 문제는 실제
`GetSamplesFromBlendInput` 검사에서 발견했다. 에디터 유틸리티는 두 로컬 프로필만
대상으로 `ResampleData()`를 호출하고 각 샘플 위치의 엔진 가중치 1.0을 확인한다.
작성 스크립트는 샘플 위치 및 재생률을 보존한 채 이 재계산을 수행하고 저장한다.
기존 3샘플 로컬 프로필의 보간 데이터도 같은 방식으로 수정했다.

`ConfigureCommonLocomotionPack.py`와 `ConfigureCommonLocomotionSprint.py`의
`RPG_PACK_STAGE=repair`는 `RPG_PACK_PRIVATE_ROOT`로 지정한 물리적 독립 프로젝트에서만
기존 로컬 프로필의 보간 계산을 복구한다. `author`는 새 에셋만 생성하고 `verify`는
저장본의 샘플 메타데이터 및 실제 엔진 가중치를 읽기 전용으로 검사한다. 팩 원본과
파생 에셋은 Git 추적 제외를 유지한다.

2026-12-05: 초기 저장본의 실제 보간 검사 1건 실패를 확인한 뒤 정상 API로 기존 및
확장 프로필의 segment를 재생성했다. 저장·재로드한 원본 프로필에서 정지/걷기/달리기
기준점의 가중치 1.0, 0~400cm/s 구간의 동일 가중치, 480cm/s의 달리기/질주 각각
0.5, 560cm/s의 질주 1.0을 검사했다. 양발 노티파이와 실제 AnimBP의 속도 입력,
기존 이동 한도·속도를 수정하지 않음도 확인했다. UE 5.8.4 정상 UHT/Editor 15작업
빌드 성공, 실제 원본 DLL Animation 8/8 및 Sprint 폴더를 제외한 별도 프로세스에서
같은 DLL로 8/8 성공(검사 실패·경고 0). 원본 ABP와 기존 이동 시퀀스는 불변이다.
GPU 화면에서의 보폭 감각, 다인 실제 이동과 쿠킹은 별도 검증이며 로컬 근거는
`Saved/BuildChecks/CommonLocomotionSprint04/Completion.json`이다.

## 제자리 방향 전환 (5단계, 웅크리기 보류)

기존 지상 이동 중 방향 전환과 별개의 정지 전용 표현이다. 비무장 상태에서 실제
Pawn의 수평 속도가 15cm/s 미만이고 이동 가속 입력이 없을 때 Actor Yaw의 변화를
관측한다. 카메라/ControlRotation만 따로 도는 것은 방향 전환이 아니다. 현재
플레이어는 자유 카메라 회전으로 캡슐 방향을 바꾸지 않으므로 기존 타깃 고정의
실제 캐릭터 방향 변경 등에서 발동한다. 무장 타깃 고정용 레이어와 게임플레이
방향 정책은 변경하지 않는다.

`FRPGUnarmedTurnInPlaceState`는 정규화된 프레임 간 Yaw 차이를 누적한다.
30도 미만의 작은 보정은 발동하지 않으며, 0.18초 관측 또는 0.05초 방향 안정 후
각도에 가장 가까운 좌/우 45·90·135도 모션을 선택한다. 157.5도 이상의 반전은
공용 180도 모션을 즉시 선택한다. 각 모션은 완료까지 진행하며 그 동안 관측한
방향을 소비해 오래된 방향 변경을 다시 재생하지 않는다. 종료 후 새 실제 방향
변화에만 다시 반응한다. 30도에 미달한 작은 보정은 0.15초 안정 시 폐기, 50cm 초과 위치
단절이나 0.25초 초과 시간 단절은 새 관측 기준으로 초기화한다.

| 각도 | 시퀀스 |
|---|---|
| 좌 45 / 90 / 135 | `A_CommonIdleTurnLeft45`, `A_CommonIdleTurnLeft90`, `A_CommonIdleTurnLeft135` |
| 우 45 / 90 / 135 | `A_CommonIdleTurnRight45`, `A_CommonIdleTurnRight90`, `A_CommonIdleTurnRight135` |
| 180 | `A_CommonIdleTurnAround` |

모두 `Stand_Idle/Idle_Turn_A/InPlace`를 기존 이름 기반 Manny 리타게팅으로
`/Game/LocalRPGAnimations/Common/TurnInPlace/`에 생성한다. Root Motion은
해제하고 Root Lock을 적용하며 원본 Notify를 제거한다. 기본 로컬 이동 프로필과
일곱 유효 클립이 초기화 시 모두 결정된 경우에만 활성화된다. 누락 시 이전
이동/점프 그래프는 그대로 유지된다. 공용 ABP의 기존 Sequence Evaluator 입력을
재사용하고, 원래 재생 시간(최대 1초) 후 마지막 포즈로 기존 블렌드 아웃을 사용한다.
이 기능은 실제 Actor Yaw를 따라 발의 스텝을 표현하며 별도 캡슐/메시 회전 보정,
발 IK 고정, 이동 입력, GAS 및 서버 권위/복제 변경은 하지 않는다.

이륙/공중/착지, 이동 출발/정지/이동 중 회전이 우선한다. 이동 재개·무장·승차·
웅크리기·몽타주·사망·전투 행동 차단 시 제자리 모션은 취소하고 방향 이력을
초기화한다. 비무장 상태의 기존 타깃 고정은 실제 정지 방향 변경의 소비자로
허용한다. 카메라 회전만으로는 재생하지 않는다.

`Scripts/Editor/ConfigureCommonLocomotionTurnInPlace.py`는 기본 읽기 전용
`verify`이며, `RPG_PACK_STAGE=author`와 물리적 독립 프로젝트
`RPG_PACK_PRIVATE_ROOT`에서만 신규 클립을 작성한다. 팩 원본과 파생 모션은
기존 Git 추적 제외를 유지한다. 원본 공개 그래프·이전 프로필/클립은 변경하지 않는다.

2026-12-05: 실제 팩의 일곱 시퀀스(45도 각각 0.667초, 나머지 1초)를 별도
물리 프로젝트에 작성하고 새 프로세스에서 동일 검증 결과를 재로드했다. 이 일곱
회전 원본에는 리타게팅할 애니메이션 커브가 없으므로 추가 커브에 의존하지 않는다.
격리 UHT 및 C++ 10작업과 게임 DLL 링크 성공, Animation native 10/10 통과
(검사 오류·경고 0). 실제 CMC 바닥 충돌, 작성된 ABP 및 플레이어 메시로
회전 클립 선택·평가 시간·컴포넌트 공간 발 움직임·캡슐 위치/권위 Yaw 유지·
이동/스턴/실제 점프에 의한 중단을 검증했다. 클립 한 개를 제외한 새 프로세스도
10개 검사 모두 성공했다(실패 0, 기존 물리 점프 검사 중 엔진 HTTP 연결 확인
타임아웃 경고 1; 제자리 회전 검사 경고 0). 모션 일곱 개와 소스/스크립트를
검증한 사본과 SHA256 일치로 원본 프로젝트에 설치했다. 기존 공통 프로필 및
ABP와 팩 회전 원본 25개 파일은 해시 불변이다.
원본 설치 후 첫 증분 빌드는 사본의 이전 수정 시간으로 기존 UHT 헤더를 사용해
실패했다. 소스 바이트를 변경하지 않고 UHT 강제 재생성 후 UE 5.8.4 정상
Project_RPGEditor 13작업 빌드가 성공했고 1,591개 Source/Config/project 입력이
불변임을 확인했다.
2026-12-06 중단 재개 시 위 1,591개 입력·설치 DLL·모션과 ABP 해시 불변을 확인한
뒤 원본 설치 DLL을 실제 로드한 새 UE 프로세스에서 Animation native 10/10
(검사 실패·경고 0)으로 최종 통과했다. 실제 다인 플레이·GPU 시각 튜닝 및
패키지 쿠킹은 이번 검증 범위가 아니다. 별도 담당의 기존 Jump 경로 공용
ActorInfo 미초기화 방어 결함은 공용 전투 API 담당에게 인계하며, 이 기능에서
공용 전투 API나 그 예약 파일을 수정하지 않는다. 로컬 증거:
`Saved/BuildChecks/CommonLocomotionTurnInPlace05/Completion.json`.

## 무기별 이동: 대검 일반 무장 프로필 (6단계)

현재 실제 장착되는 대검의 `AnimLayer_GreatSword` 및 전용 부모
`MasterAnimLayer_GreatSword`를 유지한다. 기존 `ArmedLocomotionState`의 일반
`BS_DefaultLocomotion` 입력에만 native 선택 함수를 연결한다. 타깃 고정은 기존
`BS_DirectionalLocomotion_GreatSword`, 그 외 폭주 중에는 기존
`BS_RageLocomotion`을 사용한다. 두 태그가 함께 있으면 타깃 고정 우선, 기존
0.1초 레이어 블렌딩·무장/수납 전환·무기 부착 소켓·스킬 몽타주를 유지한다.
공용 부모, ABP_Player, ALI_Player, 무기 BP 및 다른 무기 가족은 변경하지 않는다.

`URPGPlayerLinkedAnimLayer`의 `OptionalArmedNormalLocomotionPath`는 기본 빈 문자열이며
대검 자식 레이어에서만 로컬 경로를 지정한다. 초기화 시 유효한 4샘플 1D 프로필을
게임 스레드에서 한 번 읽어 캐시하고, 기존 노드가 제공하는 폴백의 클래스/스켈레톤과
일치할 때만 교체한다. 불완전하거나 누락된 프로필은 기존 에셋을 반환한다.
BlueprintThreadSafe 순수 함수는 캐시된 포인터와 폴백만 읽고, 매 프레임 에셋 로드·
복제 상태 및 무기 소유권 변경은 하지 않는다. 초기화 종료 시 캐시를 비운다.

대검의 기존 손 자세와 팩의 TwoHand_Base/TwoHand_Up 후보를 본 이름 기반으로
비교했다. 기존 대검 Idle의 오른손 기준 왼손 평균 위치에 대해 TwoHand_Base
리타게팅 4개 클립의 네 시점 최대 오차 3.56cm 이하로 확인하여 해당 계열을 선택했다.
이는 기존 그립 위치에 대한 기하학적 비교이며, 실제 무기 메시와 손의 화면 접촉
및 보폭 감각은 후속 시각 검증 범위다.

| 대검 로컬 시퀀스 | 기준 속도(cm/s) | 재생률 |
|---|---:|---:|
| `A_GreatSwordIdle` | 0 | 1.0 |
| `A_GreatSwordWalk` | 164.45 | 1.0 |
| `A_GreatSwordRun` | 400 | 0.81174 |
| `A_GreatSwordSprint` | 560 | 0.83039 |

`/Game/LocalRPGAnimations/GreatSword/BS_GreatSwordNormalPack`은 기존 1D GroundSpeed
축을 확장한다. 원본 이동량으로 측정한 걷기/달리기/질주 속도는 164.45/492.77/674.38cm/s이며,
기존 이동 속도 한도 400~560cm/s에 재생률을 맞춘다. 실제 이동 규칙은 불변이다.
네 시퀀스는 InPlace/Root Lock, 이동 시퀀스 3개는 양발 기존 표면 발소리 노티파이를 적용한다.
UE의 런타임 1D 보간 캐시를 재계산하여 400~560 구간에서 달리기/질주를 연속 보간한다.

`ConfigureGreatSwordLocomotionPack.py`는 기존 이름 기반 리타게팅과 샘플 재계산
유틸리티를 재사용한다. 기본 `verify`는 읽기 전용, 명시적인 물리 독립 프로젝트와
`RPG_PACK_STAGE=author`에서만 신규 파일을 생성한다(`clips`, `profile` 분할 저작도 지원).
`BindGreatSwordLocomotionProfile.py`는 기본 읽기 전용이며 `RPG_PACK_BIND=1`의
물리 사본에서만 대검 전용 레이어 2개를 변경한다. 기존 구조 회귀 검사는 이 새 resolver
하나만 정규화하여 이전 레이어 분리 계약과 타깃 고정/폭주 우선순위를 계속 확인한다.
공용 레이어에는 로컬 팩 하드/소프트 참조를 만들지 않으며, 팩 원본과 파생 모션은
이전과 동일하게 로컬 Git 추적 제외한다.
2026-12-06: 독립 사본에서 4개 모션/1D 프로필과 전용 레이어 2개를 저작한 뒤
새 UE 프로세스에서 프로필 JSON 동일, 기존 5개 Blueprint 정상 컴파일 및
일반 resolver 외 그래프 정규화 일치·공용 의존성 없음 확인. 정상 UE5.8.4
Project_RPGEditor UHT 및 12작업 빌드 성공, 1,593개 소스/설정 입력 불변.
실제 바닥·플레이어 메시·대검 BP/연결 AnimBP를 사용하는 native 검사는 일반
가이트 노드의 재생 시간 진행, 타깃 고정/폭주 우선순위, 발도/수납 소켓,
400/480/560cm/s 보간 및 양발 노티파이를 확인했다. 독립 후보, 프로필 하나
제외한 폴백, 원본 설치 DLL에서 각각 Animation 11/11(검사 실패·경고 0) 통과.
원본 전용 BP 2개·로컬 에셋 5개 SHA 설치 일치 및 기존 공통·팩·ABP 관련
32개 파일 SHA 불변. 실제 GPU 화면/다인 이동/패키지 쿠킹은 별도 검증이다.
로컬 증거: `Saved/BuildChecks/GreatSwordLocomotionPack06/Completion.json`.
