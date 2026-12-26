# Project_RPG 온라인 전환 및 출시 로드맵

[현재 현황과 체크리스트](#12-현재-현황과-다음-작업-체크리스트-2026-10-20) · [에이전트 작업 조율](#에이전트-작업-조율-2026-10-28-사용자-지시) · [작업 지침](../AGENTS.md)

## 1. 문서 목적

Windows PC에서 2~4명이 협력하는 액션 RPG의 목표와 완료 조건을 관리한다. 2~11절은 초기 계획의 기준이며, 진행 상태는 12절과 해당 기능 계약에서 확인한다.

## 2. 결론

캐릭터 선택과 로비 → 파티 모집·입장 → 전용 서버 전투 → 개인별 정산 → 가방·우편 갱신 → 로비 복귀가 첫 출시의 핵심 흐름이다. [공용 지역과 협동 던전](COOP_ARPG_DESIGN.md)에서 개발 환경에 적용한 범위와 기획안을 구분한다.

## 3. 현재 프로젝트 현황

기반은 UE의 GAS·Iris, Game Features와 CommonUI, ASP.NET Core 백엔드와 PostgreSQL이다. 엔진 버전은 [프로젝트 설정](../Project_RPG.uproject)을 따른다.

## 4. 목표 네트워크 구조

[Steam과 서버 역할](Online_RPG_Steam_Architecture.md)에 따라 Steam은 플랫폼 인증·친구·초대, 백엔드는 계정·소유권·입장권·영속 상태, UE 전용 서버는 전투와 인스턴스 진행을 맡는다. Iris로 상태를 복제하고 GAS로 능력·비용·효과와 예측을 처리한다.

## 5. 서버 권위 원칙

클라이언트는 입력·예측·표시를 맡는다. 서버는 RPC의 소유자·거리·수량·쿨타임·현재 상태를 검증하고 적중과 피해, 사망·부활, AI·웨이브, 퀘스트·스테이지 완료와 드롭을 결정한다. 아이템 이동·분할·소비·장착과 장비 효과, 보상은 권한 있는 기록을 기준으로 처리한다.

## 6. 알려진 기술 부채

초기 조사에서 발견한 Game Feature·Asset Manager 충돌, 구형 D1 참조, BP·태그·패키지 의존성 오류는 현재 빌드·로드 결과와 [이관 현황](D1_PVE_MIGRATION_STATUS_AND_ROADMAP.md)으로 판정한다.

## 7. 단계별 개발 계획

| 단계 | 완료 조건 |
|---|---|
| 0 기준선 | Editor 빌드 성공, 프로젝트 소유 시작 Error·Ensure 0건, 이동·공격·피격·사망 확인 |
| 1 전용 서버 | 서버 빌드·기동, 클라이언트 2개가 직접 IP로 접속해 서로의 이동·회전 확인 |
| 2 전투 | 체력·사망 일치, 중복 적중·보상 및 RPC를 통한 피해·비용 조작 차단 |
| 3 아이템 | 동일 아이템의 동시 획득 방지, 서버와 소유자 가방 일치, 장비 외형·속성·능력 동기화 |
| 4 AI·협동 | 2인 보스전 완주, 중도 퇴장 후에도 진행 가능, 승패와 보상 일치 |
| 5 로비 | 다른 PC에서 직접 IP 없이 세션 생성·참가, 전투 맵 이동과 안전한 복귀 |
| 6 출시 | 별도 PC에서 설치부터 종료까지 최소 30분 세션 반복, 치명적 크래시·진행 불가 0건 |

## 8. 첫 번째 마일스톤

전용 서버 하나와 클라이언트 둘의 이동 복제를 먼저 확인한다. 로컬 직접 IP 검사는 `testmap`에서 수행했다. 초기 계획의 별도 `NetTestMap` 제작과 구분한다.

## 9. 테스트 원칙

별도 서버·클라이언트 프로세스에서 서버 값과 표시를 대조하고 정상·중도 퇴장·중복·잘못된 요청을 검사한다. `Net PktLag`와 `Net PktLoss`로 지연·손실을 재현하고 역할별 필수 로그를 남긴다. 출시 전 실제 외부망·다중 PC에서 검증한다.

## 10. 범위 통제 원칙

첫 출시 전 오픈월드·대규모 동시 접속·PvP·랭킹·복잡한 제작 경제·대규모 절차 생성은 보류한다. 직업·무기 확장은 확정된 범위에서 진행한다. Iris 최적화와 Replication Graph 도입은 측정된 병목에 한정한다.

## 11. 의사결정 기록

2026-07-14 싱글플레이 전용에서 2~4인 협동으로 전환했다. 직접 IP로 전용 서버와 Iris 복제를 먼저 확인하고 플랫폼 세션·초대를 연결하는 순서다. 중요한 결정과 완료 조건이 바뀔 때 해당 계약과 체크리스트를 함께 갱신한다.

## 12. 현재 현황과 다음 작업 체크리스트 (2026-10-20)

**공통 공지** · [작업 지침](../AGENTS.md)의 검색 예시로 담당·기능·공유 자원에 해당하는 변경과 예약을 확인한다. 계약은 [분야별 링크](#확인된-기반)에서 찾는다. [우선순위](#다음-우선순위)는 계획 시, 부록은 과거 담당·검사 ID 확인 시에만 읽는다.

### 최근 변경

- [x] 2026-12-26 [광촌 수레](GWANGCHON_ADVENTURE_SLICE.md) · [지역 입장](REGION_TRAVEL.md) · `gc7-1226` · 서버가 접속과 자리 인수 시 미사용 90초를 확인하며, 거절되면 로비 재입장을 안내한다. 첫 외형 저장 후 강제 종료에 대비하고 로그인 때 만료 세션을 나누어 정리한다. 풀린 포대와 남은 짐을 알리고 수첩을 열면 장부를 잠시 숨긴다. 분리 UE 5.9·Iris·PostgreSQL 16.6에서 중간본 20왕복·10재접속, V21 통합본 1장 이력·수레 단독 구조·D3D11/12 왕복을 확인했다.
- [x] 2026-12-26 [PlayerBaseB V21](ITEM_INVENTORY_PROJECTION.md#playerbaseb-직업별-체형과-얼굴-선택) · `pb21-1226` · 네 얼굴형의 눈썹과 옆머리를 피부에 맞추고 뒷머리·턱선·피부색과 기본 의상의 주름을 다듬었다. 대검 차지 때 전완과 뒤통수가 겹치는 부분을 보정했다. 전사 고정 자세 298개에서 검사한 신체와 기본 의상 간 교차는 0건이었다. 분리 UE 5.9에서 얼굴형·색상·방어구·연격 등 43개 장면을 확인했다.
- [x] 2026-12-26 [로비와 채팅](ONLINE_LOBBY_UI.md#준비-로비-화면과-뒤로가기) · [HUD](PLAYER_HUD_MODULARIZATION.md#오른쪽-위-바로가기) · [가방](ITEM_INVENTORY_PROJECTION.md) · `ux-1226` · 빈 캐릭터 목록과 로비 메뉴를 정리하고 상세 화면의 뒤로가기를 통일했다. 아이템 사전·지역 메뉴의 잘림을 수정하고 가방의 중복 상태 표시를 줄였다. 독립 UE 5.9에서 자동 검사 40건(에셋 경고 포함 1건)과 화면 배치·상태 검사 20건을 통과했다. 로컬 지역 서버와 개발 계정을 사용했고 실 Steam·패키징은 검증하지 않았다.
- [x] 2026-12-26 [1장 의뢰 수첩과 현장 안내](NARRATIVE_RUNTIME.md#개인-의뢰-추적과-hud) · `quest-next22` · 저장 결과 재확인, 수락처 지도, 추적 해제 후 NPC 표식과 실습장 시야·구조 안내를 개선했다. 로컬 Iris에서 M01·M02와 선행 진도를 준비한 M05~M08, 광촌·필드 공용 사건과 개인 목표의 동시 표시를 확인했다. 자동 이동으로 확인한 경로이며 초행자 평가는 남는다.
- [x] 2026-12-26 [보스 체력 줄과 페이즈 전환](BOSS_ENCOUNTER_PROFILES.md#보스-체력-줄과-페이즈-전환) · `boss-hp-1226` · 보스별로 체력을 1~999줄로 표시하고 남은 줄 수로 페이즈 진입 기준을 정할 수 있다. 기본값은 30줄이며 기존 체력과 비율 조건을 유지한다. 로컬과 원격 화면에서 실제 HP, 현재 줄, 전체 체력, 다음 자동 전환 지점과 남은 시간을 확인할 수 있다.
- [x] 2026-12-26 [레벨 전환 페이드](EXPERIENCE_LOADING_AND_FAILURE_UI.md#레벨-전환-페이드) · `fade-1222` · 맵을 떠날 때 마지막 화면이 어두워지고 로딩 게이지가 찬 뒤 목적지가 밝아진다. 같은 월드의 지역 이동은 이동한 플레이어에게만 적용한다. 분리 UE 5.9에서 마을·필드 왕복, 서버 접속과 로컬 Iris 2인 왕복을 확인했다.
- [x] 2026-12-26 [캐릭터 커스터마이징](ONLINE_LOBBY_UI.md#캐릭터-커스터마이징) · `studio-1222` · 캐릭터 선택에서 전용 레벨을 열어 얼굴과 전신을 돌려 보며 외형을 편집할 수 있다. 이 PC에 캐릭터별로 저장한 외형이 선택 화면과 플레이에 반영된다. 저장·취소, 캐릭터별 분리와 비로그인 미리보기를 확인했다.
- [x] 2026-12-22 [SwordManCombo 전방 3연격](BOSS_ENCOUNTER_PROFILES.md#swordmancombo-설정) · `raidA-1222` · 공용 BT와 서버 가중치 선택을 적용했다. 첫 방향을 고정해 네 번 판정하고 한 번 회복한다. 잡기·강공격·돌진·장판은 독립 패턴이다. [분리 UE 5.9 검증](RAID_MONSTER_AI_ARCHITECTURE.md#swordmancombo-검증-2026-12-22)에서 자동화 35건과 Iris 전용·리슨 서버의 예고·피해 복제, 수호자 전환, 재시도를 확인했다.
- [x] 2026-12-22 [장비창 외형 편집](ITEM_INVENTORY_PROJECTION.md#playerbaseb-직업별-체형과-얼굴-선택)에서 얼굴 4종과 피부·머리·기본 의상 각 6색을 고르고 회전과 장비 표시로 비교할 수 있다. 적용한 외형은 이 PC에 캐릭터별로 저장한다. 분리 UE 5.9 자동화 3건과 D3D11 장비창 조작, 로컬 Iris 2인의 후발 접속 및 기본값 복귀를 확인했다.
- [x] 2026-12-22 [순례 성직자](PLAYABLE_CLASS_DESIGN_DIRECTION.md#45-순례-성직자) · `staff-grip-1222` · 훈련 지팡이를 가슴 아래에서 감싸 쥐고 구를 때는 몸 옆으로 눕히도록 고쳤다. 분리 UE 5.9에서 자동화 4건을 통과했다. 고정 표적 전투 751프레임의 적중 시점과 체력 변화가 일치했다. 보호막 만료는 기존 시간 반올림으로 한 프레임 차이가 났다. 로컬 Iris에서 소유자와 동료의 직업별 자세를 확인했다.
- [x] 2026-12-22 [광촌 수레와 통로](GWANGCHON_ADVENTURE_SLICE.md) · `gc6-1222` · 다른 채널의 구조가 도착하면 화물 작업을 마무리하고 부들 작업은 이어간다. 근접 카메라의 등불 가림과 [지역 서버 첫 입장](REGION_TRAVEL.md)을 개선했다. 분리 UE 5.9·Iris·PostgreSQL에서 비대칭 복구, 5직업 협력, 동행·파티 UI와 지연 중 첫 의뢰 완료를 확인했다. GC6 화면과 계측은 로컬에 보존한다.
- [x] 2026-12-22 [바닥 드롭 획득](ITEM_LOOT_SOURCES.md#바닥-드롭-획득) 시 줍기 동작을 제거했다. 폐광 보급 상자를 여는 중에 물약을 주워도 개봉 동작이 이어진다. 분리 UE 5.9에서 기존 자동화 20건을 통과했다. 별도 검사에서 획득 성공을 모의해 대기 중에는 몽타주가 시작되지 않고 개봉 중에는 재생 위치가 1.25초로 유지됨을 확인했다.
- [x] 2026-12-22 [1장 개인 의뢰 안내](NARRATIVE_RUNTIME.md#개인-의뢰-추적과-hud) · `quest-1222` · J 수첩과 현장·지도 안내, 직접 해제 유지, 승인된 진행·정산 표시를 연결했다. 분리 UE 5.9 자동화 66건과 1장 백엔드 통합 검사가 통과했다. 로컬 Iris 자동 입력으로 입문 1에서 단서 조사·재접속, 두 서브 보고, 돌진·회전 베기와 보상 수령을 확인했다. 2인 정원 검증 사본에서 서로 다른 추적·진도를 대조했다. 후반부 현장·광촌 공용 사건 동시 화면과 초행자 길 찾기는 별도 검증이 필요하다.
- [x] 2026-12-22 [순례 성직자](PLAYABLE_CLASS_DESIGN_DIRECTION.md#45-순례-성직자)의 두 광선이 지팡이 수정을 따라가도록 고쳤다. 회복 십자가와 동행 마름모의 빛 번짐을 줄이고 수호의 종은 공격 범위를 표시하는 고리 안에서 파문이 퍼지도록 바꿨다. 분리 UE 5.9에서 자동화 11건을 통과했고 고정 표적 전투에서 수정 전후 세 스킬의 적중 시점과 체력 변화가 같았다.
- [x] 2026-12-22 [첫 보스의 동료 구출](COOP_ARPG_DESIGN.md#첫-보스의-동료-구출)에서 잡기 예고가 취소되던 문제를 고쳤다. 3인 일반에서 얼음창·관통 연격·관통 사격으로 각각 잡힌 동료를 구출했다. 서버가 실제 적중으로 무력화 20을 확인했고 세 번 모두 내려찍기 피해 없이 풀려났다. 기사·원소술사·성직자 3인은 일반·고난도에서 각각 아군 회복 3회와 전원 개인 정산을 확인했다.
- [x] 2026-12-22 [광촌 모험 4단계](GWANGCHON_ADVENTURE_SLICE.md) · `gc5-1221` · 월드별 밀가루 운송로를 PostgreSQL 19번 마이그레이션과 Memory에 연결했다. 제빵소·창고와 저울 옆 장부에 입고와 첫 심지 회신이 남는다. 로컬 UE 5.9 Iris 자동 입력으로 구조자 퇴장, 새 모험가의 회신, 재접속, 서버 재기동, 두 필드의 동시 성공과 두 마을의 같은 기록을 확인했다. 사람 초행은 미실시다.
- [x] 2026-12-22 [순례 성직자의 파티 버프](PLAYABLE_CLASS_DESIGN_DIRECTION.md#45-순례-성직자)를 적중 시 부여한다. 신속은 공격·이동속도, 수호는 방어력, 용기는 공격력과 치명타 확률을 높인다. 용기는 대상별 최대 2중첩이다. 분리 UE 5.9 자동화 33건이 성공했다. NullRHI에서 기존 연출 검사는 그리기를 건너뛰었다. 별도 로컬 Iris 전용 서버와 클라이언트 2개에서 서버 직접 부여·선택 해제·만료에 따른 능력치와 양쪽 개인 HUD의 3→2→0개 갱신을 확인했다.
- [x] 2026-12-22 [장비 제작](COOP_ARPG_DESIGN.md#5-드롭이-없을-때도-다음-판의-목표가-보이게-한다)에서 선택한 목표에 쓸 수 있는 가방 증표와 첫 보스 일반·고난도별 남은 횟수를 표시한다. 미수령 우편·잠금·만료분을 제외하고 현재 확정 보상량으로 계산한다.
- [x] 2026-12-22 전용 서버에서 보호막 연출 에셋 로드를 생략하고 보호막이 없는 피격의 갱신 비용을 줄였다. 기사·원소술사·순례 성직자 3인 첫 보스전에서 아군 회복과 소유자별 보호막 복제, 일반·고난도 개인 정산을 확인했다.
- [x] 2026-12-22 현장 파티에서 합류한 동료를 초대 목록에서 제외하고 파티장에게 명단 변경을 알린다. 출발 직전 합류로 구버전 요청이 거절되면 본인 소속을 다시 확인한 뒤 출발할 수 있다. 3인 일반·고난도 모집과 명단 충돌 복구를 확인했다.
- [x] 2026-12-22 마을 입장 시 서버가 등록한 캐릭터는 직업 복원 전에 무기에서 방어·주문 기술을 중복으로 받지 않는다. 창 기본 공격은 유지한다. 기사·원소술사·순례 성직자 세 명의 경험치와 장비 복원을 마을 서버와 각 소유자에서 확인했다.
- [x] 2026-12-21 [지역 가방](REGION_TRAVEL.md#지역에서-장비와-가방-관리)에서 생성 시드와 출처가 다른 같은 재료를 합칠 수 있다. 보상 지급과 지역 거래가 같은 호환 조건을 사용한다. .NET 9 Release에서 부분·전량 합치기, 분할, 수량과 원본 정보 변조 거부 등 23건을 확인했다.
- [x] 2026-12-22 [PlayerBaseB 방어구 5종](ITEM_ASYNC_COMMANDS_AND_EQUIPMENT.md)을 V19에서 일반·전사 체형에 맞췄다. 장착 부위에 따라 기본 옷과 피부를 가리고 포즈와 체형을 장비창에도 반영한다. UE 5.9에서 5종을 모두 입은 전투 734프레임의 표시 신체와 방어구 간 교차는 0프레임이었다. 단품과 장비 경계에는 일부 교차가 남는다. 메시 준비와 교체 처리를 보완한 뒤 Iris에서 관찰자 재접속을 두 차례 확인했다.
- [x] 2026-12-22 [대검 전사 전투 자세와 의상](ITEM_INVENTORY_PROJECTION.md#playerbaseb-직업별-체형과-얼굴-선택)을 V18에서 보정했다. UE 5.9 전투 734프레임에서 의상 교차는 41→0프레임, 고정 대검 247시점에서 의상은 20→0시점, 신체는 3→0시점이었다. 보정 전 대비 소켓 최대 변위는 37.56→35.13cm, 같은 조건에서 다시 측정한 95백분위는 8.71→14.84cm였다. 시작 무기 교체 시 같은 애니메이션 레이어를 다시 연결한다. Iris 전용 서버의 가디언 대전에서 소유자와 적 체력 변화가 일치했으나 검기 직후 기본 공격의 명중과 반격 전환 때 무기 위치에 편차가 있었다.
- [x] 2026-12-21 [대검 전사 양손 그립](ITEM_INVENTORY_PROJECTION.md#playerbaseb-직업별-체형과-얼굴-선택)을 V17에서 보정했다. V16 체형과 얼굴을 유지하고 전투 자세를 합성한 뒤 손가락과 상체를 조절한다. UE 5.9 단독 실행에서 기본 연격과 8개 스킬을 비교했다. 전투 734프레임에서 손·전완·머리·몸통 사이 7가지 조합의 표면 교차는 159→0프레임, 기본 의상 교차는 122→41프레임이었다. 별도 대검 247시점에서는 신체 3시점과 의상 20시점에 교차가 남았다.
- [x] 2026-12-21 [광촌 수레 동행자 초대](REGION_TRAVEL.md#광촌-수레-동행자-초대)에서 상호 동의한 동료를 현장 파티 목록에 표시한다. UE 5.9 Development·Memory·Iris 2인이 마을에서 필드로 이동해 수호자 두 명을 처치하고 양쪽 짐을 고정했다. 사건의 첫 대기 300초만 개발 옵션으로 생략했다. 한쪽 제안만으로는 표시되지 않았고 상호 동행 뒤 별도 초대·수락·가입으로 2인 대기 명단을 확인했다. 자동 가입과 자동 출발은 없었다.
- [x] 2026-12-21 [광촌 밀가루 수레](GWANGCHON_ADVENTURE_SLICE.md) · `8147a5b4` 동시 고정·전투 역할·시야와 60초 상호 동행, `bfcba7e0` 자비의 빛. 분리 UE 5.9 모듈·로컬 Iris 전용 서버 자동 입력으로 중도 교대, 회복·속박, 비전투 심지 전달, 사망 복귀, 10분 정상화와 15분 만료를 확인했다. 사람의 초행 평가는 미실시다. 사건은 해당 필드에만 남는다.
- [x] 2026-12-21 [현장 파티](REGION_TRAVEL.md#지역에서-현장-파티-구성)의 초대 수신함 조회를 채널 전체 명단 조회와 분리했다. 빈 수신함은 본인의 활성 자리만 검증하고 클라이언트는 같은 빈 목록을 다시 그리지 않는다. 같은 채널의 다른 캐릭터 4명, 초대 0·1·2건에서 HTTP 본문이 각각 288→25, 410→147, 533→270바이트로 줄었다. 궁수와 대검 전사가 새 수신함으로 재합류한 뒤 첫 보스 일반과 개인 정산을 마쳤다.
- [x] 2026-12-21 [입문 3 구조 임무](COOP_ARPG_DESIGN.md#입문-3-구조-임무-2인-개발-구성)에 2인 개발 설정 Intro3Duo를 연결했다. UE 5.9 Development·Memory·Iris 마을에서 궁수와 대검 전사가 합류했다. 한 시도에서 공동 무력화 100을 채우고 두 차례의 공세에 나온 적을 각자 두 명씩 처치했다. 생존자 체력 91로 전원이 탈출해 공동 완료 1건을 기록했다. 재인증 후 각자 경험치 300→400, 총 SP 9→12와 기존 장비를 확인했다.
- [x] 2026-12-21 [일반 NPC의 에어본 사망](COMBAT_REACTION_AND_STATUS_EFFECT_PLAN.md#51-일반-npc의-에어본-사망과-chaos-래그돌)에 Chaos 래그돌을 적용했다. 공중에서 맞기 직전의 상승·하강을 이어가며 단순 낙하와 착지 후 사망은 제외한다. 가디언과 글레이서용 Physics Asset을 추가했다. UE 5.9 자동검사 11건을 통과했고, 로컬 Iris 전용서버와 두 클라이언트에서 가디언의 사망·착지·시신 제거와 교체 NPC의 피해 처리를 확인했다.
- [x] 2026-12-21 [현장 파티](REGION_TRAVEL.md#지역에서-현장-파티-구성)를 지역 메뉴에 연결했다. UE 5.9 Development·Memory·Iris에서 궁수와 대검 전사가 마을에서 생성·초대·수락·탈퇴·재합류·출발 후 개별 입장권으로 첫 보스 일반에 입장했다. 첫 도전은 전멸했다. 재도전에서 실제 이동·공격으로 보스에 각각 10·17회 적중해 34.16초에 승리했다. 각자 경험치 400→500, 총 SP 12→14와 기존 장비 보존을 재조회했다.
- [x] 2026-12-21 [지역 장비와 가방](REGION_TRAVEL.md#지역에서-장비와-가방-관리)을 활성 캐릭터의 서버 거래에 연결했다. UE 5.9 Development·Memory·Iris 마을 2인에서 궁수의 +1 활 탈착에 따라 공격력 5.5→2.5→5.5와 기본 사격·대상 고정, 동료가 받는 무기 외형 변화를 확인했다. 가방 이동·교환·정렬, 타인 물품·이전 버전 거부, 필드에서 변경 후 왕복과 새 프로세스 재접속에서도 물품 ID·수량·슬롯·버전이 일치했다. 던전 로딩·진행 중에는 지역 신규 거래와 재입장을 막는다.
- [x] 2026-12-21 [순례 성직자](PLAYABLE_CLASS_DESIGN_DIRECTION.md#45-순례-성직자)의 세 스킬에 적중 연출을 추가했다. 자비의 빛으로 회복한 대상에게는 민트색 십자가가, 동행으로 회복한 시전자에게는 금빛 마름모가 뜬다. NPC 체력바가 동료 간 시야 판정을 막던 문제를 고쳤다. UE 5.9 자동화 9건을 통과했고, 로컬 Iris 2인 고정 표적 전투에서 양쪽 화면을 확인했다.
- [x] 2026-12-20 [순례 성직자](PLAYABLE_CLASS_DESIGN_DIRECTION.md#45-순례-성직자)의 [생성·장비·성장](../Backend/CHARACTER_PROGRESSION_API.md)과 적중 시 회복·보호막을 연결했다. Development·Memory에서 직업 옵션과 로컬 지팡이 동작·직업 패키지가 필요하다. UE 5.9 자동화 12건과 Iris 2인 고정 표적 전투에서 동료 회복·동행·보호막 복제를 확인했다.

- [x] 2026-12-20 [지역 입장](REGION_TRAVEL.md) 시 강화 기록이 없는 시작·목표 장비도 착용한 상태라면 정의 버전을 확인한다. 입장 후 복원할 수 없는 버전은 입장권 발급과 지역 서버 양쪽에서 거절한다.

- [x] 2026-12-20 [NPC 상점](NPC_SHOP.md)을 다시 찾으면 거래 목록을 새로 읽는다. 떠나기 전 가격과 판매 확인은 폐기하고, 제출한 거래는 같은 캐릭터로 결과를 확인할 수 있게 유지한다.

- [x] 2026-12-20 [원정대 업적](ROSTER_ACHIEVEMENTS.md) 자동 조회를 캐릭터 선택에서 준비 로비 진입 뒤로 미뤘다. 두 클라이언트에서 선택 중 조회 보류와 로비 진입 후 목록 표시를 확인했다.

- [x] 2026-12-20 [준비 로비 복귀](REGION_TRAVEL.md)를 지역 메뉴에 연결했다. 마을 서버에서 궁수만 떠나 같은 계정과 캐릭터로 로비에 복귀하고, 대검 동료가 같은 캐릭터로 남는 것을 확인했다. 포털 이동과 미확정 거래 중에는 복귀를 막는다.

- [x] 2026-12-20 [지역 입장권](REGION_TRAVEL.md) 재요청 때 저장된 편성과 장비가 바뀌면 미사용 입장권을 교체한다. 동일 요청과 사용 중인 자리·포털 예약을 보호한다. 실제 두 클라이언트와 전용 서버에서 새 편성 복원 및 이전 입장권 거부를 확인했다.

- [x] 2026-12-20 《무릎 위의 왕좌》 뒤집힌 숲 편 [사과밭 한 마리](THRONE_INVERTED_FOREST.md)에 볕굴의 첫 수확, 날아가는 밭을 되찾는 원정과 열매지기 소야와 뿔장이 핀의 춤을 썼다. 세계관 집필안이며 게임에는 연결하지 않았다.
- [x] 2026-12-20 《무릎 위의 왕좌》 서쪽 장례 도시 편 [두 분은 앉아서 가세요](THRONE_SKY_WEDDING.md)에 나래인이 이름을 새기는 법, 하늘고래 새끼를 구하는 원정과 장례꾼의 두 번의 잔치를 썼다. 세계관 집필안이며 게임에는 연결하지 않았다.
- [x] 2026-12-20 《무릎 위의 왕좌》 카르덴 하성 편 [아버지가 머리를 찧은 날](THRONE_KARDEN.md)에 뼘골의 집세와 문지기 결투, 그림자극과 메라 부녀의 첫겨울을 썼다. 세계관 집필안이며 게임에는 연결하지 않았다.

- [x] 2026-12-20 [첫 보스 협동 일반·고난도](COOP_ARPG_DESIGN.md)에 2~4인 개발 설정 FirstBossCoop을 추가했다. 4직업이 같은 Memory 서버에서 일반과 고난도를 차례로 클리어했다. 재로그인한 각 캐릭터의 XP 400→500→600, 12→14→15 SP, 장비와 개인 보상 재조회를 확인했다.

- [x] 2026-12-20 [광촌 수레 3단계](GWANGCHON_ADVENTURE_SLICE.md) · `gc-cart-1220` · 필드 공용 습격과 화물 고정 `b2c58f6b`, 심지 `3ff9efb4`, 차체와 등불 `2bca8018`. 분리 UE 5.9 자동 입력 솔로 5/5, Iris 2인 동시 고정 1건만 인정, 한 명 귀환 후 다른 한 명이 완료했다. 심지·연출은 솔로에서 확인했다. 사람 초행 평가는 미실시. 채널 종료 시 초기화하며 마을에는 전파하지 않는다. 로컬 `Saved/BuildChecks/GC3/Play/` 시연은 창 종료 시 정리한다.
- [x] 2026-12-20 [광촌의 얼굴 2단계](GWANGCHON_ADVENTURE_SLICE.md)에서 제빵소·운송 창고·광차 수리대와 물가 굽이를 다듬었다. 낮과 밤, 두 길 왕복, 로컬 Iris 2인 재합류를 확인했다. 수레와 창고·빵 매대는 개발용으로 지연과 복구를 전환한다.

- [x] 2026-12-20 [직업별 설치 확인](../Source/Project_RPG/Private/PlayerClass/RPGPlayerClassLoader.cpp)을 첫 요청까지 미룬다. 전체 설치 환경에서 대검 첫 조회의 선택 직업 패키지 검사는 150회에서 0회로 줄었다. 창방패 62회·궁수 26회·원소술사 62회는 해당 직업 최초 조회에만 수행한다. 비활성 직업 차단을 유지하고 UE 5.9 자동화 88건을 통과했다.

- [x] 2026-12-20 《무릎 위의 왕좌》 동부 초원 편 [반란군 구함](THRONE_EASTERN_STEPPE.md)에 사흘벌의 말 거래와 군량의 출처, 가위새 추격전과 마부의 후일담을 썼다. 세계관 집필안이며 게임에는 연결하지 않았다.
- [x] 2026-12-21 [대검 전사 스키닝](ITEM_INVENTORY_PROJECTION.md)을 보정했다. 연격에서 오른쪽 어깨의 같은 두 정점 사이가 7.07→2.77cm로 줄었다. UE 5.9에서 보행과 무기 소켓을 확인했다. 기본 의상 교차는 일반 0/51, 대검 30/247시점으로 유지됐다. 원본 시퀀스 단독 재생 시 손가락이 펴지거나 손이 무릎을 통과하는 자세가 있다.
- [x] 2026-12-20 [대검 전사 체형](ITEM_INVENTORY_PROJECTION.md)의 위팔과 손목, 몸통·하체·기본 의상을 조정했다. 어깨 높이의 폭은 63.57cm다. UE 5.9 장비창과 Manny 89본·보행 9시점을 확인했다. 기본 의상 교차는 일반 0/51시점, 대검 32→30/247시점으로 새 교차 시점은 없다. 로컬 Iris 2인 동기화는 최초 체형 적용 때 확인했다.
- [x] 2026-12-20 《무릎 위의 왕좌》 본편 뒤 [일곱 배의 빨랫날](THRONE_WESTERN_SEA.md)에 로센의 항로와 귀항 풍습, 등대의 불을 아래층으로 옮기는 협동 장면과 선원들의 후일담을 썼다. 세계관 집필안이며 게임에는 연결하지 않았다.
- [x] 2026-12-20 [작업 지침](../AGENTS.md)과 [스킬](../Skills/project-rpg-skill-system/SKILL.md)을 줄이고 [레이드 AI](RAID_MONSTER_AI_ARCHITECTURE.md)·[연마](SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md) 설계에서 실행 이력을 분리했다.
- [x] 2026-12-20 [창방패 기사·원소술사](RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md)의 선택·훈련·장비·전투와 [서버 성장](../Backend/CHARACTER_PROGRESSION_API.md)을 연결하고 훈련 창방패의 무기 종류를 바로잡았다. Development·Memory의 직업별 옵션과 로컬 라이선스 패키지가 필요하다. Iris 첫 보스 2인, 3인 전멸 후 재도전, 4직업 4인 피해·개인 정산을 확인했다.
- [x] 2026-12-20 [궁수 생성·훈련·입문 1~3 및 첫 보스](PLAYER_PROGRESSION_FIRST_SLICE_V01.md)를 연결했다. 경기장 낙하와 [소환수 초기화 중 화살 피해](RAID_MONSTER_AI_ARCHITECTURE.md)를 막았다. 2인 [재접속](DUNGEON_CONNECTION_RECOVERY.md)에서 같은 시도의 체력·전투 불능을 유지했다. [입문 3 복귀](DUNGEON_CLIENT_RETURN_FLOW.md)는 정산 1회와 인증 유지를 확인했다.
- [x] 2026-12-20 [광촌·숲](GWANGCHON_ADVENTURE_SLICE.md)의 두 길 왕복과 로컬 2인 재합류를 확인했다. [배치도](GWANGCHON_ROUTES.svg)의 후속 의뢰는 제안이다. [지역 이동](REGION_TRAVEL.md) 시 장비를 복원하고 가방·우편은 소유자에게만 읽기 전용으로 표시한다.
- [x] 2026-12-20 [PlayerBaseB 외형·장비창](ITEM_INVENTORY_PROJECTION.md)의 얼굴 4종·재질·미리보기를 개선했다. V12 저장·복원, Manny 89본 보행과 로컬 Iris 2인을 확인했다. 앞선 의상 검사에서 대검은 247시점 중 38시점에 교차가 있었다.
- [x] 2026-12-17~18 [4직업 기술 27종](RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md)의 이펙트를 점검하고 대검 검선·분노, 투사체·방어·범위 표시를 조정했다. 17일 [무릎 위의 왕좌](THRONE_CAMPAIGN.md) 본편 7장과 후일담을 작성했다.
- [x] 2026-12-12~13 [첫 보스 일반](COOP_ARPG_DESIGN.md)의 체력은 최초 2·3·4인 기준 333·499.5·666이다. 격리 Development·Memory·Iris에서 처치·개인 정산을 확인했다. 1인 ChapterOne은 유지한다. 직업 복원·지역 이동, 세션 틱·연출 로딩과 [무기 수납](WEAPON_AUTO_STOW.md)을 정리했다.

### 에이전트 작업 조율 (2026-10-28 사용자 지시)

쓰기 전 수정 경로·고정 입력·공유 자원을 예약하고 표와 실제 변경을 재확인한다. 진행·인계 조건만 갱신한다. 완료 행은 활성 예약에서 제외한다. 실행 로그는 계약에 두고, 종료된 담당명은 [부록](#검사-스크립트와-계약-문서의-참조)에 보존한다.

| 담당 식별명 | 목표 | 수정 경로 | 공유 빌드/검증 자원 | 상태 |
|---|---|---|---|---|
| idle-fit-1226 | 버서커 전투 대기 자세의 목·어깨·양손과 대검 위치 보정 | Content/Blueprints/Character/Player/Manny/Animations/A_Berserker_CombatIdle.uasset 및 12절 본인 행 | 분리 UE 5.9 재로드·전사 체형 비교, 4초 121키. Blender에서 양손 보정 3단계 363자세의 신체·의상·대검 교차 0건. Saved/BuildChecks/IdleFit59/Temp/ 4,286,596,833 B 정리 | 구현·검증 완료, 실행·입력 해제. main index/ref·본인분 커밋·origin/main 푸시 순차 예약, 원격 일치 시 해제 |
| gc7-1226 | 광촌 4단계 입장·운송·생활 안정화 | PostgresGameRepository, Town, OnlineLobbySubsystem, PlayerLook·GameUserSettings, Gwangchon, 관련 문서 | Saved/BuildChecks/GC7/ 검증 사본 정리. 로컬 사용자 Play는 독립 25080~25089, 창 종료 후 실행기 정리 | 본인 게시 후 소스·main index/ref·origin/main 예약 해제. 사용자 창만 유지. 부분 빌드의 UObjectArray 단언 원인·일부 경쟁 조건·사람 체감은 미확정 |
| pb21-1226 | 남성 PlayerBaseB V21 얼굴·헤어·팔과 기본 의상 개선 | Content/Characters/PlayerBaseB/SKM_PlayerBaseB.uasset(LFS), Docs/ITEM_INVENTORY_PROJECTION.md와 12절 본인분 | 분리 UE 5.9 D3D11 43장면, 표정 110조합, 전사 고정 자세 298개 확인. 임시물 661,829,108바이트 정리 | 적용·검증 완료, 입력·실행 해제. main index/ref·본인 3경로 커밋·origin/main 푸시 순차 예약. 원격 해시 일치 시 수정·Git 해제 |
| ux-1226 | 로그인·캐릭터·준비 로비, HUD와 가방 UI | Source/Project_RPG/Private의 UI/Lobby 5파일, Chat/RPGPlayerChatWidget, UI/HUD/RPGHUD, UI/Inventory/Projection 2파일, UI/MVVM/RPGInventoryProjectionViewModel 및 관련 Tests 6파일, Docs/{ONLINE_LOBBY_UI,ITEM_INVENTORY_PROJECTION,PLAYER_HUD_MODULARIZATION}.md와 12절 본인분 | 999ff865 독립 UE 5.9 D3D11·Memory 검증, Saved/UX26 요약만 유지. 검증 사본·캐시·캡처 17,715,874,425바이트 중복 제외 정리, 예외 없음 | 구현·검증 완료. main index/ref·본인 파일·커밋·origin/main 푸시 순차 예약. 이 행을 포함하는 커밋의 원격 해시 일치 시 본인 예약 해제 |
| quest-next22 | 의뢰 수첩·추적 HUD·실습장 안내와 저장 복구 | Source/Project_RPG 의뢰·Controller·IntroRescue·회귀 검사 15파일, Docs/NARRATIVE_RUNTIME.md 및 12절 본인분 | 7b5abc1f 분리 UE 5.9·Memory·Iris·D3D11. 자동화 69건, 마지막 표식 수정 후 관련 8건 통과. Q23/T 사본·캐시·캡처 26,522,560,525 bytes와 자기 프로세스 정리, 예외 0 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| boss-hp-1226 | 보스 공통 체력 줄 표시·프로필별 최대 줄·페이즈 입력 | AI/RPGBossAIComponent·RPGBossDefinition, UI/Content/RPGBossHealthBar·RPGBossBattleInfoWidget, NPCUIComponent, BossHealthBar·PlayerDebuffHUD 검사, BOSS_ENCOUNTER_PROFILES.md와 12절 본인분 | 50bc5148 기준 독립 UE5.9 UHT·MSVC·D3D11 자동화 18건 통과. 보스맵 단독·Iris 리슨 30줄, 전용 300줄, 중도 합류·재도전 확인. Saved/BHP26/Temp 17,725,450,645 B 정리 | 구현·검증 완료, 입력·실행 해제. 선행 fade-1222 원격 일치 후 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| fade-1222 | 레벨 전환 페이드아웃·페이드인과 로딩 화면 연결 | UI/Loading, RPGGameInstance, RPGRegionTravelComponent, EXPERIENCE_LOADING_AND_FAILURE_UI.md·REGION_TRAVEL.md와 12절 본인분 | 50bc5148 기준 분리 UE 5.9 UHT·모듈 링크·D3D11·Iris 2인 검증. 자동화 13/14, 로비 뒤로 가기 입력 오류는 변경 전에도 재현. Saved/Fade22/T/ 18,808,670,450 B 정리 | 구현·검증 완료, 읽기·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| studio-1222 | 캐릭터 선택에서 전용 커스터마이징 레벨 진입·편집·저장·복귀 | CharacterCustomization.umap, DefaultGame.ini, 로비·외형·장비창 공용 설정, 업적 조회, 맵 회귀 검사, ONLINE_LOBBY_UI.md 및 12절 본인분 | 50bc5148 기준 UE 5.8 저장·재로드, 분리 UE 5.9 자동화 8건·D3D11 Memory 2캐릭터와 비로그인 직접 진입. Saved/CC22/T/ 임시물 23,886,314,143 B 정리 완료 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| look-1222 | P 장비창 플레이어 외형 편집 | RPGPlayer·RPGPlayerPalette·RPGEquipmentLook·장비창·RPGPlayerPaletteTests·PlayerBaseB 재질 3개·ITEM_INVENTORY_PROJECTION.md 및 12절 본인분 | 분리 UE 5.9 자동화 3건·D3D11·로컬 Iris 2인. Saved/Look22/Temp/ 임시물 25,720,831,751 B 정리 완료 | 구현·검증 완료, 입력·실행 해제. gc6-1222 원격 3088d7d9 일치·해제 확인. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| staff-grip-1222 | 순례 성직자 훈련 지팡이 파지·전투 자세 보정 | RPGStaffPose.*·RPGPlayerAppearance.*·RPGPlayerAnimInstance.cpp·RPGPlayerWeapon.cpp 및 직업 설계 §4.5·12절 본인분 | 2e125b81·V19 분리 UE 5.9, D3D11 전투·이동·수납·발도·구르기 811프레임, Iris 소유자·동료, 자동화 4건. Saved/Staff22/Temp/ 25,973,132,201 B 정리 | 구현·검증 완료, 입력·실행 해제. 선행 3088d7d9·8f7f60fa 원격 일치·해제 확인. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| loot-motion-1222 | 상자 개봉 동작 유지·드롭 줍기 모션 제거 | RPGPickUpBase·RPGPickupGrantComponent, ConfigureSupplyChestOpening.py, BP_SupplyChestPotion, ITEM_LOOT_SOURCES·RPG_ANIMATIONS_PACK_CLASS_EXPANSION 및 12절 본인분 | 3a43b63f 분리 UE 5.9 D3D11·로컬 소모품 슬롯 검사 적용, 자동화 20건과 개봉 중 획득 검사 통과. Saved/Loot22/Temp/ 17,773,824,600 B 정리 | 구현·검증 완료, 입력·실행 해제. quest-1222 원격 4a0aa0bf 일치·해제 확인. 본인분 main index/ref·커밋·origin/main 순차 예약, 원격 일치 시 수정·Git 해제 |
| pilgrim-polish-1222 | 순례 성직자 광선·적중·회복·동행·수호의 종 연출 개선 | RPGPilgrimVisuals.{h,cpp}, RPGPlayerSkillComponent.cpp, M_PilgrimLight.uasset, 직업 설계 §4.5와 12절 본인분 | a22f673b 분리 UE 5.9 D3D11 고정 표적 두 시점·자동화 11건. Saved/PFX22/Temp 26,833,320,768 B 정리 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| gc5-1221 | 광촌 운송로 영속화·채널 동기화·제빵소·장부·회신 | Backend 0019·Freight 및 등록, Private/Gwangchon, GWANGCHON_ADVENTURE_SLICE.md 및 12절 본인분 | e91404f0 분리 UE 5.9·Iris·PG, GC5/Temp 12,314,108,186 B 정리. GC5/Play는 분리 Memory 23955~23960 시연 종료 시 자동 정리. SKM_PlayerBaseB 31591F17·M_PilgrimLight 9857880D 사본 | 구현·검증 완료, 입력·수정 해제. 백엔드 488538ae 게시. main index/ref·UE 및 문서 커밋·푸시 후 origin/main 일치 시 Git 해제 |
| pb19-fit | PlayerBaseB V19 방어구 5종 체형별 맞춤 및 교체·미리보기 동기화 | .gitattributes의 Fitted 메시 LFS, Config/DefaultGame.ini의 PlayerBaseB cook, Content/Characters/PlayerBaseB/SKM_PlayerBaseB 가림 구획 및 Fitted/* 신규, Source/Project_RPG/{Public,Private}/{Item/Equipment/RPGWearableArmor,Character/RPGPlayerAppearance,UI/Inventory/Projection/RPGEquipmentPortrait}.*, Docs/ITEM_ASYNC_COMMANDS_AND_EQUIPMENT.md와 12절 본인분 | d55df6e7 분리본, UE 5.9 D3D11 전투·단품·장비창·Iris 재접속 2회·자동화 9건. Saved/Art/PlayerBaseB_1217/V19/ 임시물 12,611,833,728 B 정리 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 수정·Git 해제 |
| pb18-motion | PlayerBaseB V18 대검 전사 의상·전투 자세와 장비 교체 동기화 | SKM_PlayerBaseB, RPGGreatSwordPose.cpp, RPGPlayerAppearance.cpp, RPGPlayerWeaponLoadoutComponent.cpp, ITEM_INVENTORY_PROJECTION.md 및 12절 본인분 | UE 5.9 전투 734프레임·고정 298시점·Iris 실제 적·자동화 8건. V18/Temp/Game/ 등 11,217,865,502 B 정리 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 Git 해제 |
| pb17-grip | PlayerBaseB V17 대검 양손 그립·관절·신체와 기본 의상 교차 보정 | RPGPlayerAnimInstance, RPGPlayerAppearance, RPGGreatSwordPose 각 .h·.cpp, ITEM_INVENTORY_PROJECTION.md 및 12절 본인분 | UE 5.9 분리 D3D11 전투 734프레임 및 고정 자세 298시점 비교. V17/Temp/ 등 8,654,352,074 B 정리 완료 | 구현·검증 완료, 입력·실행 해제. main index/ref·커밋·origin/main 푸시 본인분 순차 예약, 원격 일치 시 Git 해제 |
| gc4-1221 | 광촌 수레 협력·상호 동행과 플레이 개선 | Private/Gwangchon/*, RPGPilgrimClassSkillAbility.cpp, GWANGCHON_ADVENTURE_SLICE.md 및 12절 본인분 | 분리 UE 5.9·Memory·Iris. GC4/Temp 12,111,785,179 B 정리. GC4/Play 사용자 창 종료 후 정리. seat에 서버 FindWalkingPeer와 입력 순서 인계 | 구현·검증 및 소스 게시 완료. 미니맵 기존 변경 보존. 입력·수정 해제, main index/ref·문서 커밋·푸시 후 origin/main 일치 시 Git 해제 |
| airdeath-1221 | 일반 NPC 에어본 사망과 Chaos 래그돌 | RPGAttributeSet, RPGCombatControlComponent, RPGAirborneDeath, 회귀 검사, 가디언·글레이서 Physics Asset, 피격·상태이상 계약과 12절 본인분 | UE 5.9 자동검사 11/11, 로컬 Iris 전용서버·2클라이언트 통과. Saved/AirD21/ 임시 27,191,216,746 B 정리 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 Git 해제 |
| pb16-rig | 대검 전사 어깨·팔꿈치·손목 스키닝 보정 | Content/Characters/PlayerBaseB/SKM_PlayerBaseB.uasset, Docs/ITEM_INVENTORY_PROJECTION.md와 12절 본인분 | UE 5.9 보행 및 D3D11 비교 12구도, 두 체형 298시점 확인. V16/Temp/ 등 388,404,450 B 정리 완료 | 구현·검증 완료, 입력·실행 해제. main index/ref·커밋·origin/main 푸시 순차 예약, 원격 일치 시 Git 해제 |
| pilgrim-fx-1220 | 순례 성직자 세 스킬의 적중·회복·동행 표시와 NPC 체력바의 시야 판정 수정 | RPGPilgrimClassSkillAbility.cpp, RPGCombatReactionComponent.h, RPGPilgrimVisuals.cpp, RPGNonPlayerCharacter.cpp, RPGPilgrimClericTests.cpp, RPGNPCDebuffHUDTests.cpp, M_PilgrimLight.uasset, 직업 설계와 12절 본인분 | UE 5.9 자동화 9건과 로컬 Iris 2인 양쪽 화면 확인. 임시 24,320,338,401 B 정리 | 구현·검증 완료, 입력·실행 해제. 본인분 main index/ref·커밋·origin/main 푸시 순차 예약. 원격 일치 시 수정·Git 해제 및 gc4-1221에 능력 cpp 게시본 인계 |
| throne-forest-1220 | 《무릎 위의 왕좌》 뒤집힌 숲의 열매지기와 뿔장이 이야기 | Docs/THRONE_INVERTED_FOREST.md·THRONE_WORLD_SETTING.md와 12절 본인분 | 설정·원고·현황 링크 112개와 원고 표 23개, 본편과 앞선 네 편 보존 확인. 문서 전용, 임시물 없음 | 집필·검증 완료. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| throne-wedding-1220 | 《무릎 위의 왕좌》 서쪽 장례 도시와 관장이네 두 번의 잔치 | Docs/THRONE_SKY_WEDDING.md·THRONE_WORLD_SETTING.md와 12절 본인분 | 설정·원고·현황 링크 95개와 원고 표 21개, 본편과 앞선 세 편 보존 확인. 문서 전용, 임시물 없음 | 집필·검증 완료. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| throne-karden-1220 | 《무릎 위의 왕좌》 카르덴 하성의 집세와 문지기 부녀 이야기 | Docs/THRONE_KARDEN.md·THRONE_WORLD_SETTING.md와 12절 본인분 | 설정·원고·현황 링크 70개와 원고 표 19개, 본편·서쪽 바다·동부 초원 보존 확인. 문서 전용, 임시물 없음 | 집필·검증 완료. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| gc-face-1220 | 광촌의 얼굴 2단계 | Content/Maps/RegionTravel/{L_Town,L_PortalTown,L_Field}.umap 및 Gwangchon/Autumn/ 86개, Docs/GWANGCHON_ADVENTURE_SLICE.md와 12절 본인분 | 분리 5.8 저작·5.9 D3D11·Iris 2인. GC2/Temp 549,268,164 B 정리. GC2/Play 사용자 창 22747은 종료 후 자동 정리 | 제작·검증 완료. 미니맵은 기존 변경 보존, 시연 사본에만 적용. 파일·입력 해제. main index/ref·커밋·origin/main 본인분 순차 게시 중, 원격 일치 시 Git 해제 |
| pb15-sculpt | 대검 전사 팔·몸통·하체 및 기본 의상 재조형 | Content/Characters/PlayerBaseB/SKM_PlayerBaseB.uasset, Docs/ITEM_INVENTORY_PROJECTION.md와 12절 본인분 | V15/ 조형·UE 5.9 장비창·보행·의상 298시점 검증 완료. 임시 6,931,632,650 B 정리 | 입력·검증 해제. main index/ref·커밋·origin/main 본인분 순차 게시 중. 원격 일치 시 Git 해제 |
| pb14-shoulder | 대검 전사 어깨·기본 상의 조정 | Content/Characters/PlayerBaseB/SKM_PlayerBaseB.uasset, Docs/ITEM_INVENTORY_PROJECTION.md와 12절 본인분 | UE 5.9 장비창·보행 및 의상 298시점 확인. V14/Temp/ 6,930,529,007 B 정리 완료 | 입력·검증 해제. main index/ref·커밋·origin/main 본인분 순차 게시 중, 원격 일치 시 Git 해제 |
| throne-east-1220 | 《무릎 위의 왕좌》 동부 초원과 군량 수레, 마부의 후일담 | Docs/THRONE_EASTERN_STEPPE.md·THRONE_WORLD_SETTING.md와 12절 본인분 | 설정·원고·현황 링크 39개, 표 12개 및 본편·서쪽 바다 보존 확인. 문서 전용, 임시물 없음 | 집필·검증 완료. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| pb13-warrior | 대검 전사 체형 | Content/Characters/PlayerBaseB/SKM_PlayerBaseB.uasset, RPGPlayerAppearance.h·cpp, RPGPlayerAppearanceTests.cpp와 장비 계약·현황 본인분 | 격리 UE 5.9 장비창·로컬 Iris 2인 확인. 임시 7,429,414,193 B 정리 | 완료. 입력·검증 해제, main index/ref·커밋·origin/main 본인분 순차 게시 후 원격 일치 시 Git 해제 |
| raid-arc-1220 | 근접 공격을 보스 위치와 방향에 고정하고 모션·지면 예고·서버 판정 일치 | RPGBoss* 능력·AI·회귀 검사, SwordMan 및 연계 공격 GA 5개, Scripts/Editor 공격 설정 3종, Docs/BOSS_TELEGRAPH_SHAPES.md 및 12절 본인분 | 분리 UE 5.8 저장·재검사, UE 5.9 bossmap D3D11, Boss 자동화 32개, Iris 전용·리슨 2클라이언트, 중도 접속·연결 종료·사망·재도전 통과. Temp 48,728,979,607 B 정리 | 구현·검증 완료, 실행·입력 해제. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 Git 해제 |
| throne-west-1220 | 《무릎 위의 왕좌》 서쪽 바다와 첫 귀항 | Docs/THRONE_WESTERN_SEA.md·THRONE_WORLD_SETTING.md와 12절 본인분 | 설정·원고 링크 24개, 표 10개와 본편 보존 확인. 문서 전용, 임시 파일 없음 | 집필·검증 완료. 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| docs-slim-1220 | 재개 문서 단축 | AGENTS.md·로드맵·레이드 AI/스킬 연마 설계·이력·Skills/project-rpg-skill-system/ | 스킬 형식·링크·이력·조율 ID 대조 완료 | 본인분 main index/ref·커밋·푸시 순차 예약, origin/main 일치 시 해제 |
| gc-trail-1220 | 광촌·숲 왕복 환경 1단계 | Content/Maps/RegionTravel/{L_Town,L_PortalTown,L_Field}.umap과 Gwangchon/ 에셋 17개, Docs/GWANGCHON_ADVENTURE_SLICE.md와 12절 본인분 | UE 5.8 맵 저장·재로드, 5.9 D3D11 독립 왕복·지도와 로컬 Iris 2인 분리·재합류, 귀환 배경 보완 후 독립 왕복 확인 | 제작·검증 완료. 검증 사본 정리·입력 해제, main index/ref·커밋·origin/main 본인분 순차 게시 후 원격 일치 시 Git 해제. Saved/BuildChecks/GC1220/Play/ 시연 전용 사본은 창 종료 시 자동 정리 |
| item-rarity-tooltip-01 | 아이템 정의 등급과 가방·장비·우편 툴팁 색상 | RPGInventoryRuntime의 RPGInventoryTypes·RPGItemDefinition·RPGItemDefinitionCatalog, RPGInventoryProjectionViewModel·RPGInventoryProjectionItemSlotWidget·RPGRewardMailWidget·신규 RPGItemRarityTooltip 및 전용 회귀 검사, ITEM_INVENTORY_PROJECTION, 본인 로드맵 두 조각 | UE 5.8 관련 C++ 6개·격리 자동화 1건 통과. `Saved/BuildChecks/ItemRarityTooltip01`에 근거 보존, Temp 제거 | 소스·검증 예약 해제. 본인 경로와 로드맵 두 조각 `main` index/ref 및 `origin/main` 순차 게시 예약, 원격 일치 시 해제. 월드 드롭 연결은 loot-ground-contact-01의 픽업 경로 인계 대기 |
| greatsword-eight-26 | 대검 8종 확장 1차, 빠른 횡베기 | 횡베기 시퀀스·몽타주·DA·GA, 확장 피해표·대검 직업/개발 프로필, 입문3 성장·로비 편성, 본인 행 | UE 재로드로 6종·슬롯6·0.23초 타격 확인, 백엔드 Release/성장 검증·로비 C++ 성공 | 횡베기 본인 파일 main index/ref 및 origin/main 게시. 반격·후퇴 별도 구현 중 |
| city-channel-26 | 대도시 채널용 벨마켓 및 지역 맵 cook 규칙 | Config/DefaultGame.ini, 본인 행 | UE 월드 기본 에셋 ID를 전체 패키지 경로로 수정. Windows·WindowsServer CookList에서 로비·벨마켓·지역 맵 5개 및 벨마켓 아트 7개 확인. 벨마켓 PIE 전용 서버에서 2명 빙의·이동 복제 확인. Saved/BuildChecks/CityCook26/Result.json, 임시 27,383,833 bytes·정션 2개 정리 | 맵 준비 완료. 본인 설정·행만 main index/ref 및 origin/main 순차 게시 예약, 원격 일치 시 해제. 도시별 배정·17번째 실제 접속은 mo-region-handoff-26의 할당기·호스트 인계 대기 |
| 탈것 등록 화면용 정의 조회 / riding-registration-options-20261114 | M3b7a 등록 물품 정의→탈것 매핑의 현재 소유 Player 읽기 API | 신규 Backend/ProjectRpg.Backend/Api/RidingRegistrationOptionsApi.cs·Backend.RidingHttpTests/RegistrationOptionsCases.cs·Scripts/Tests/Run-RidingRegistrationOptionsTests.ps1; 기존 Backend.Api/RidingApiEndpoints.cs 등록1줄·Backend.RidingHttpTests/Program.cs 모드·Riding 문서2·로드맵2조각 총8경로만 | 원본 Source/Config/Plugins/uproject·정상 Binaries/Intermediate는 trading-window-layout-20261114 고정/빌드 중으로 본인 엔진 검증 입력/편집0·초기 호출 확인 읽기만. UI 인계 조건은 해당 원본 입력 고정 해제와 최신 호출 재확인. 게시d78dae34 불변 Backend+고정4입력/러너 실제 Memory HTTP22/405·Release0오류/경고·SHA/문법 동일. Docker 엔진 비가동으로 PG 미실행/컨테이너 생성0·전역 daemon 시작0. 자기 Saved/RQ/71338ecb 사본/SDK cache/bin/obj·PID60,623,728 bytes 폐기·Temp/PID/정리 예외0·작은 Saved/BuildChecks/RidingRegistrationOptions-20261114 근거만 유지. 본인 검증/임시 입력 예약 해제·타 담당/원본 보존. HEADd78dae34=origin/main·빈 index·선행 조건부 Git 예약 원격 반영/해제 확인 후 지금 main index/ref·본인8경로/로드맵2조각만 선택 스테이징/기능 커밋/origin/main 푸시 순차 예약 | API 구현·HTTP22/405·정리 완료 · Git 게시 중 · 이 행 포함 커밋 origin/main 일치 시 본인 API/문서/Git 예약 자동 해제 · UI Source 범위만 인계 대기·조회는 즉시 소비 허가가 아님 · 타 담당 보존 |
| 이야기 입장 검사 / narrative-admission-20261105 | 개인 이야기 해금과 실제 던전 입장 연결 게시 | Backend/ProjectRpg.Backend/{Configuration/DungeonContentOptions.cs,Application/DungeonContentCatalog.cs,Narrative/신규 DungeonStoryAdmission.cs·NarrativeCoordinator.cs,Program.cs,Api/JoinTicketApiEndpoints.cs,Api/DungeonAdmissionApiEndpoints.cs}, NarrativeTests/{Program.cs,신규 NarrativeStoryAdmissionTests.cs}, DungeonAbandonmentTests/{Program.cs,ConnectionExpirationTests.cs,JoinTicketConsumptionSealTests.cs,JoinTicketConsumptionEvidenceTests.cs,JoinTicketConsumptionTests.cs,UnrealConsumptionRecoveryTests.cs,JoinTicketIssuanceTests.cs,신규 StoryAdmissionTestServices.cs}, Scripts/Tests/Run-NarrativeAdmissionTests.ps1, Docs/NARRATIVE_RUNTIME.md·NARRATIVE_CONTENT_AUTHORING.md 본인 절/본인 조율·12절 조각 | Gitc960b47+본인17 닫힌 사본 두 빌드0경고/0오류·Memory/실제 PG·기존 이야기/입장권 관련5그룹·실제 호스트 파티2 HTTP 완료·SHA 불변. 자기4회 임시57,483,310 bytes/자식·DB 정리·Temp/예외0. UE/Plugins/Config·공유 DLL/UBT/기존 서비스·DB 쓰기0. HEADc960b47=origin/main·빈 index/타 활성 Git 예약 없음 확인 후 main index/ref·본인20경로와 본인 로드맵2조각만 순차 스테이징/커밋/푸시 예약 | 구현·검증·정리 완료 · Git 게시 중 · 이 행 포함 커밋의 origin/main 일치 시 본인 Backend/검사/문서/Git 예약 자동 해제 · NPC 원본은 rpc-ingress-hardening-20261105 Source 고정 해제 후 InteractionInterface/Controller·Narrative/UI 호출 확인·별도 예약 인계 대기 유지 |
| 대검 훈련 대화 / progression-intro1-entry-20261102 | Intro1 개발 로비 선택/연속 실습 입장·두 맵 개발 할당/회수 연결 | Scripts/Start-TrainingDevelopment.ps1·신규 Tests/TrainingDevelopmentContent.ps1·기존 Tests/TrainingDevelopmentSessions.ps1·Test-TrainingDevelopmentSessions.ps1·신규 Test-TrainingDevelopmentContent.ps1; Docs/PLAYER_PROGRESSION_INTRO1.md/TRAINING_DEVELOPMENT_LAUNCHER.md 본인 절/이 표·12절. 원본 Source10: Private/UI/Lobby/RPGOnlineLobbyDevelopmentProfile.h/cpp·RPGOnlineLobbyDungeonSelection.cpp·RPGOnlineLobbyMenu.cpp·RPGTutorialEntryPolicy.h/cpp·Public/UI/Lobby/RPGOnlineLobbyWidget.h·Private/UI/Lobby/RPGOnlineLobbyWidget.cpp·Private/Tests/RPGDungeonSelectionTests.cpp·기존 RPGMenuFrontendTests.cpp | Source10/PS5 원본 구현·PS36+28/독립813작업·B257 native5 Success/오류0·경고140·입력 불변. 정상111D 생산자1399/본인10 SHA 동일은 역사 증거; 이후 정상91E 사본은 Policy 실패·Widget0x8/UE3로 정상 검증 미완료. Source10·RPGOnlineLobbyWidget.h 소비 CPP/생성 코드 동일 정상 재컴파일→현재 모듈 native5 통과 필요. 공통 소스/Intermediate/원본DLL 수정0·정상 빌드 인계 대기. 본인 최소14,620,417,989 bytes/링크12 폐기·자기 임시/프로세스/정리 예외0. 모든 본인 입력/UBT/실행/Content 읽기 예약 해제·본인15 고정/타 정상 포함 허용. 280bf13=origin/main·기존 Git 해제/빈 index 재조회 후 지금 main index/ref·본인15/계약2/본인행·완료 항목만 선택 스테이징/커밋/origin/main 푸시 순차 예약·Saved검증 전용 산출물 제외 | 원본 구현·독립검증/정리 완료 · 본인 Git 쓰기 예약 중 · 이 행 포함 커밋의 origin/main 일치 확인 시 본인 문서/Git 쓰기 자동 해제 · 정상 모듈 재검증 인계 대기/타 담당 예약 유지 |
| 던전·파티 대화 / dungeon-party-temp-cleanup-20261030 | 새 공통 지침에 따른 본인 종료 검증의 임시 사본 폐기·통합 빌드 선행 정리 | `Saved/BuildChecks/{AdmissionAbandonmentHttp,PendingAdmissionNative,PendingAdmissionIris,TelemetryMembershipBarrier,TelemetryDeadLetterPreservation,LobbyInputNavigation,LobbyStaleFocus,LobbyFocusHandoff,LobbyPreparationBack,ResultInputNavigation}-20261029/` 안의 Inputs/Objects·RuntimeProject*/User*·backend-build/캐시·일반 PCH/OBJ/LIB/EXP/DLL/PDB/덤프만. 신규 `Saved/Maintenance/DungeonPartyTempCleanup-20261030/{Cleanup.ps1,Plan.json,Result.json,DeletionJournal.jsonl}`; `Docs/ONLINE_LOBBY_UI.md`/`DUNGEON_CLIENT_RETURN_FLOW.md`/`DUNGEON_ABANDONMENT.md`의 사본 폐기 주석·이 표 본인 행/완료 항목 | 파일 합계 25.363 GiB·3,258개 삭제, 링크 34개 대상 미추적 해제, 보존 233개/원본 보호 7개 SHA256 동일·잔여/실패 0·예외 없음. 활성 담당 입력/프로세스·사용 잠금·절대 경계 재확인. 원본 Source/Content/Config/Plugins/Binaries/Intermediate·공유 DDC·다른 담당 입력 유지. 게임 빌드/실행 없음. 과거 proof/해시는 당시 증거이며 폐기한 DLL/입력 재감사·재실행 불가, 다음 실행에는 재생성 필요 | 정리 완료 · 예약 해제 · 정상 통합 빌드는 공유 UBT/Intermediate 담당 종료·인계 대기 |

### 현재 작업 범위 원칙 (2026-10-27, 사용자 합의)

- 실제 플레이의 아이템·보상 손실, 중복 지급, 소유권 침해를 먼저 막는다. 퀵슬롯과 가방의 대기·복구 상태를 공유한다. 응답 유실 검사는 기존 프록시로 필요한 경로에 한정한다.
- 단절·포기·픽업은 현재 사용하는 경로의 무결성을 우선한다. 관련 변경 없이 완료 검사를 반복하거나 가상의 장애 조합과 새 검증 체계를 늘리지 않는다.
- 전투·효과 전체 복원, 호스트 이관·다중 서버 중복 실행 방지, 완성형 운영 도구는 요구 확정 시 진행한다. 기존 권한·잠금을 유지하며 장애 시 환불·원정 종료 정책은 별도 결정한다.
- 직접적인 안전 공백을 해소한 뒤 전투·성장 콘텐츠를 계속 개발한다. 실제 Steam·다중 PC, 패키징, 운영 DB 권한·배포는 외부 테스트·출시 조건이다.

### 확인된 기반

완료 표시는 해당 환경과 실행 범위에 한정한다. 개발 인증·직접 IP·합성 입력·강제 처치, 개별 컴파일·분리 DLL, 정상 빌드와 실서비스 검증을 구분한다.

| 분야 | 현재 구현과 상세 계약 |
|---|---|
| 로비·입장 | [로비 UI](ONLINE_LOBBY_UI.md)의 캐릭터 생성·편성·모집·출발, Steam 친구와 초대, [인증 시계](PLAYER_AUTHENTICATION_CLOCK.md), [던전 복귀](DUNGEON_CLIENT_RETURN_FLOW.md). 로컬 개발 인증으로 2인·4인 입장과 복귀 확인 |
| 단절·포기 | [단절 유예와 재접속](DUNGEON_CONNECTION_RECOVERY.md)은 세대·최초 관측과 영속 outbox를 사용한다. [명시적 포기](DUNGEON_ABANDONMENT.md)는 해당 멤버의 불변 영수증으로만 확정한다. 비상 로컬 복귀는 미완료 멤버십을 유지한다 |
| 보상·소유권 | [가방 우선, 초과분만 우편](DUNGEON_REWARD_INVENTORY_FIRST.md), [실시간 갱신](DUNGEON_REWARD_LIVE_REFRESH.md), [우편 수령](REWARD_MAIL.md). 로컬 파티 정산·중복 방지·재시작 복구 확인 |
| 가방·장비 | [소유자 투영](ITEM_INVENTORY_PROJECTION.md), [비동기 명령과 효과](ITEM_ASYNC_COMMANDS_AND_EQUIPMENT.md), [개인 드롭](DUNGEON_PERSONAL_LOOT.md). 이동·교환·완전 합치기·분할·장착·해제·수령은 동일 배정에서 원래 요청으로 복구 |
| 성장·경제 | [성장 API](../Backend/CHARACTER_PROGRESSION_API.md), [강화·이전](PLAYER_PROGRESSION_EQUIPMENT_TRANSACTIONS.md), [장비 GAS](PLAYER_PROGRESSION_EQUIPMENT_GAS.md), [상점](NPC_SHOP.md), [거래와 경매](PLAYER_TRADING_DESIGN.md), [원정대 업적](ROSTER_ACHIEVEMENTS.md) |
| 전투 | [스킬 연마](SKILL_AND_TRIPOD_MODULAR_ARCHITECTURE.md), [대검](GREATSWORD_PROTOTYPE_IMPLEMENTATION.md), [공통 방어](COMMON_JUST_GUARD.md), [피격·상태이상](COMBAT_REACTION_AND_STATUS_EFFECT_PLAN.md), [레이드 AI](RAID_MONSTER_AI_ARCHITECTURE.md), [보스 프로필](BOSS_ENCOUNTER_PROFILES.md) |
| 화면·입력 | [HUD 모듈](PLAYER_HUD_MODULARIZATION.md), [파티 HUD](DUNGEON_PARTY_COMBAT_HUD.md), [액션바](ACTION_BAR_CONTEXT.md), [옵션과 입력](OPTIONS_UI_INPUT_OWNERSHIP.md), [Game Features](GAME_FEATURE_EXPERIENCE_FOUNDATION.md) |
| 지역·콘텐츠 | [채널·포털](REGION_TRAVEL.md), [탈것](RIDING_SYSTEM_CODE_DESIGN.md), [훈련 완료](PLAYER_PROGRESSION_TRAINING_COMPLETION.md), [이야기 진행](NARRATIVE_RUNTIME.md), [첫 챕터](CHAPTER_ONE_PLAYABLE.md) |
| 운영·보안 | [DB 초기화·이관](../Backend/POSTGRES_SCHEMA_INITIALIZATION.md), [운영 기능](OPERATIONS_TOOL_RUNTIME.md), [거래·로그 추적](OPERATIONS_LOG_TRACING.md), [백업](OPERATIONS_BACKUP.md), [복구](OPERATIONS_RECOVERY.md), [악용 방지 검사](SECURITY_ABUSE_TESTING.md) |

### 다음 우선순위

체크되지 않은 항목은 프로젝트 단위의 잔여 조건이다. 착수 전에 해당 계약과 호출 코드에서 이미 해결한 부분과 담당을 확인한다.

#### P0

- [ ] 실제 Steam 2계정·서로 다른 PC에서 초대·참가·Join Ticket·재접속·보상 복구를 확인한다. 개발 AppID `480`, `-nosteam`과 구분한다.
- [ ] 운영 할당을 포함한 2~4인 로비 → 전용 서버 → 자연 협동 보스전 → 개인 정산 → 로비 복귀를 검증한다. 4인 AI 전투와 배포 환경도 포함한다.
- [ ] 소스 빌드 UE로 `Project_RPGServer` Cook/Stage와 클라이언트 패키징을 재현한다. Launcher 엔진의 Editor 서버 실행과 배포용 서버 빌드를 구분하고 설정·로그·실패 복귀를 점검한다.
- [ ] 예기치 않은 단절의 10분 유예 후 해당 캐릭터만 탈퇴·미정산 보상 제외·동일 인스턴스 재입장 차단을 검증한다. 실제 4인과 자연 만료 보완 러너 전체 성공, 관측·저장 전 장애와 증거 없는 건의 안전한 운영 재개 및 다중 프로세스 fencing이 남는다. 이전 사후 판독은 원본 러너 성공으로 세지 않는다. 계획 복귀·명시적 포기·서버 전체 장애와 구분하고 남은 파티를 보존한다.

#### P1

- [ ] 전투·이동·아이템의 지연·패킷 손실·중도 퇴장 회귀와 4인 서버 틱·CPU·대역폭 측정. 실패 원인과 재현 로그를 남긴다.
- [ ] 클린 빌드와 에디터 기동의 프로젝트 소유 Error·Ensure, 에셋 참조, Game Feature·Asset Manager 설정을 확인한다.
- [ ] 운영 DB 전환·DDL 권한 분리·역할 준비·비밀 주입·배포, 구·신 버전 호환과 테이블 잠금 경합을 확인한다. 별도 migration 명령·버전/해시와 운영 기동의 SELECT 전용 검증은 구현했다. 모든 적용 경로에서 같은 advisory lock을 쓴다.
- [ ] 전투 중 포기의 입장 전후·주기 조회 경합, 닫힌 연결의 대기 이동 처리, Threat·전멸·남은 파티 정산, 서버 재시작과 미확정 픽업 복구를 확인한다. 실제 2~4인 포기·응답 유실·재시작·재입장 거절까지 통합 검증한 뒤 운영 UI를 공개한다. 기본·Shipping 노출 차단과 로비 전용 POST 가드를 유지한다.
- [ ] 출발·취소의 커밋 전 유실과 재시작 후 원래 명령 재확인(`BeforeCommit`)은 사용자 요청으로 빌드·실행 보류였다. 커밋 후 읽기 복구와 구분한다. PG 2~4인, 카탈로그·맵 버전 고정과 다중 호스트 조정도 확인한다. 서버·클라이언트를 함께 배포하고 구형 Waiting의 방장·대기열은 추측하지 않는다.
- [ ] 로비·결과의 해상도·DPI·한글/긴 문구·번역·비활성 사유와 목록 전환 후 포커스, 로그아웃·계정 전환·절전 복귀·60분 경과를 확인한다. 키보드·마우스·패드 실물 입력은 합성 Slate와 구분한다.
- [ ] 일반 NPC 픽업의 4인·손실·DB 거절 시점, 미소비 요청의 권한 있는 재생, 드롭·처치 식별자 영속화와 부활, 기본 lease 내 기동을 확인한다. 예약 조회만으로 지급하거나 새 ID·칸으로 우회하지 않는다.
- [ ] 인증된 가방·장비·우편·퀵슬롯의 다인·실물 조작과 표시를 확인한다. 초기 미검증 목록의 아이콘·수량·툴팁·잠금·빈 칸·부위명·명령 및 수령 사유는 구현되어 있다. 창 재생성, 공유 ViewModel 갱신·복구 중 입력과 실제 표시를 구분한다.

#### 콘텐츠와 조건부 후속

- [ ] 대검의 회전 종료 타격·차지·도약 연마와 보스 반응·기여 HUD를 저장 구성별로 비교한다. 이미 작성한 선택은 재구현하지 않는다. 첫 성장 구간의 자연 전투·재접속과 전투 맵 직행 개발 프로필을 구분한다.
- [ ] 파티 HUD의 스킬·메뉴 조합과 서버 승인, 전멸·보상 회귀를 확인한다. 에어본 늦은 참가·급경사·이동 발판 복합 상황, 카메라·모션 블러·방향 연출, 중독·출혈 확장과 다중 PC 검증을 구분한다.
- [ ] 서버 재시작·EndPlay 이후 소비 효과 복구는 연속 플레이 요구 확정 시 진행한다. 전투 상태·세대·효과 적용 단계와 원래 Pawn 또는 증거 부재 시 처리 정책을 먼저 정한다. 소비를 가방 저널에서 자동 재생하지 않는다.
- [ ] P2 — 우편 제목·발신자·본문, 일괄 수령, 페이지네이션과 가방 확장은 실제 요구가 정해질 때 진행한다.

## 부록. 기존 조율 기록

예약 여부는 각 행의 상태와 최신 조율 표를 대조한다.

| 이전 담당 식별명 | 목표 | 수정 경로 | 공유 빌드/검증 자원 | 상태 |
| --- | --- | --- | --- | --- |
| sword-impale-09 | SwordManCombo 검 찌르기·포획·구출/투척 | RPGBossGrabAbility.cpp, RPGBossGrabHold.h/cpp, ConfigureRaidSwordManGrab.py, SwordManCombo/Presentation의 A·AM_RaidSwordImpale 및 A·AM_RaidImpaledPlayer, GA_RaidGrab, 본인 행 | 원본 제품 적용. UE5.8.4 독립 컴파일·링크, 최종 E2DFB532 Iris 전용 서버+2인 실제 bossmap. 구르기·한 명 검 부착·58.5cm 들림·저항 4.25초·무력화 20/20 무피해 구출·만료 투척 (0,520,210)·전투 중단 해제 통과. D3D11 실제 화면·요약 Saved/BuildChecks/SwordImpale09. 정션4·임시 85,504,750바이트 제거, 소형 작업 파일 593,106바이트 휴지통 | GPU·UDP19749 및 독립 검증 예약 해제. 정상 DLL 쓰기는 bow-action/focus 순차 조율. 본인 제품9+조율행만 main index/ref·origin/main 순차 게시 예약, 원격 일치 시 Git 예약 해제 |
| raid-grab-07 | SwordManCombo 전방 잡기·저항·무력화 구출 | Result.json의 제품16경로: 신규 RPGBossGrabAbility·RPGBossGrabHold, RPGPlayer.cpp·RPGPlayerController.h/.cpp·RPGCombatControlTypes.cpp, ConfigureRaidSwordManGrab.py, SwordManCombo BP/BT/정의/StartUp·GA_RaidGrab·A_RaidGrab·AM_RaidGrab; 본인 조율 행 | 원본 16개 SHA-256 일치·UE5.8.4 Editor 빌드 1016/1016 성공, 정상 DLL 397B3394…E65A. 새 Cmd에서 SWORDMAN_GRAB_READY ReachTime=2.5·오류0 경고3·재로드 후 16 SHA 일치. 독립 f6822fc0 bossmap Iris 전용서버·원격2인 전방1인/구르기/SpaceBar 3→4.25초/만료 HP2000→1969/JumpSmash 20/20 구출/전투 중단 해제 통과. Saved/BuildChecks/RaidGrab07/OriginalVerification.json·Result.json 및 로컬 검사 코드 | 정상 Source/UBT/DLL·에셋 재로드 예약 해제, bow-rapid-shot-07 순차 인계. 자기 사본 C:/UE5/Grab07 26,452,731,267바이트 및 NormalTemp 744927·ProductInput 1037931바이트 정리 명령 실행 정책 거절로 잔류(삭제0). CleanupResult.json 보존. 51be48ee 원격 일치 확인, 제품16+본인 행 main index/ref·origin/main 게시 예약. 이 기능 커밋 원격 일치 시 본인 Git 예약 해제 |
| bow-piercing-shot-08 | 궁수 세 번째 장착 스킬 관통 사격 | 신규 RPGBowPiercingShotAbility.h/cpp·RPGBowPiercingArrowProjectile.h/cpp·RPGBowPiercingShotTests.cpp·ConfigureBowPiercingShot.py; RPGProjectileBase.h/cpp 조건부 관통 계약, RPGBowRapidShotTests.cpp·RPGBowRetreatShotTests.cpp·ConfigureBowRapidShot.py·ConfigureBowRetreatShot.py 확장 호환, Git 제외 PiercingShot 5개·기존 Bow 직업/개발 프로필2, RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md·본인 행 | 정상 UE5.8.4 UHT/22작업 성공·새 프로세스 Valid5·독립21/21, probe 제거 후 정상 증분3 성공·설치 DLL E6C41D60…DA15 native22/22(선택 검사 오류/실패/미실행0, 기존 경고20·기동 로그15 별도). 단일 발사·HP1000→945/945/945/1000 및 비경로1000, 다중 컴포넌트·취소·장비·편성·지형/아군·무적 접촉 예산·쿨다운·이동 블렌딩·ProjectilePool 회귀. Iris 82A39566…6025 전용서버/소유/관찰 35~65ms/손실0 HP 동일·각1발·이동336.81/336.81/344.01·원격 충돌 비활성·오류0/정상종료. 설치12소스/스크립트·7에셋 SHA 일치·보호20 불변. Saved/BuildChecks/BowPiercingShot08/Completion.json | 구현·정상 검증·원본 설치·정리 완료. 자기 임시 93,884,840바이트·정션46·probe 제거, 잔류0. 정상 Source/UBT/DLL·에셋·UDP19738·검증 예약 해제. 5822279a main/origin/main 일치 확인, 본인 14경로만 main index/ref·origin/main 순차 게시 예약; 이 기능 커밋 원격 일치 시 본인 Git 예약 해제 |
| bow-retreat-shot-06 | 궁수 첫 장착 스킬 후퇴 사격 | RPGBowRetreatShotAbility.h/cpp, RPGBowRetreatArrowProjectile.h/cpp, RPGBowArrowProjectile.h 확장, RPGBowRetreatShotTests.cpp, ConfigureBowRetreatShot.py, Git 제외 신규 LocalRPGAnimations/Bow/Skills/RetreatShot 7개, RPG_ANIMATIONS_PACK_CLASS_EXPANSION.md 및 본인 행 | 독립 UHT/CPP/link·에셋 재로드 Valid3·native19/19, Iris A0541AA6…D46A 전용서버/소유/관찰 35~65ms 손실0: HP1000→970·후퇴307.89/307.89/311.52·각 단일 투사체·원격 충돌 비활성. 정상 UE5.8.4 UHT/10작업 성공·설치 DLL B638806A…1A2E native19/19(Loadout 기존 경고7, 오류0), 캡슐 X0→-308.53/릴리즈 -131.97·HP1000→970·벽/취소/쿨다운. 원본 6소스·7에셋 SHA 일치, 보호8입력 불변. 독립 Temp3,664,671,419+정상443,298바이트/정션52 제거(잔류0). Saved/BuildChecks/BowRetreatShot06 | 구현·정상 검증·정리 완료. 05 779d153e 확인. 본인 9경로 및 이전 05 예약 해제 행만 main index/ref·origin/main 순차 게시 예약; 본 커밋 원격 일치 시 본인 정상 Source/UBT/DLL·Git 예약 모두 해제 |
| party-debuff-compact-20261209 | 사용자 요청 로스트아크 파티 상태 표시 벤치마킹 보정(독자 아트 유지) | RPGPlayerDebuffBarWidget.h/cpp, RPGDungeonPartyCombatWidget.cpp, RPGDungeonPartyCombatTests.cpp, Docs/DUNGEON_PARTY_COMBAT_HUD.md 및 본인 행. GAS/복제/WBP/아트 수정0·임시 probe 제거 | 정상 UE5.8.4 UHT/16작업 시연 빌드 성공·probe 제거 stale makefile 실패 후 -NoUBTMakefiles 3작업 제품 빌드 성공(설치 DLL 41439BBA…9DBBE), native15/15 오류·경고0. D3D11 1600×900 실제 WBP 시연 6단계: 멤버별 12/4/6/0→11/3/5/0→0→4/4/4/0, 파티 초 숫자 위젯 부재·단일 줄/HP 아래·폭 214.08px/높이·아이콘폭17.08px·정화/만료 표시, 개인/NPC/보스 상세 타이머 유지. Saved/BuildChecks/PartyDebuffCompact09/Completion.json | 구현·정상 빌드/검증·원본 반영 완료. 자기 정션8 제거 및 Temp33790866바이트, 지난 DebuffArt08 Temp405734387바이트 휴지통 이동(원본 경로 잔류0, 영구삭제0). 정상 Source/UBT/DLL·GPU·검증 예약 해제. 본인 6경로만 main index/ref·origin/main 순차 게시 예약; 원격 일치 시 본인 Git 예약 해제 |
| debuff-art-20261208 | 디버프 12종 독자 아이콘·신규/만료 연출·파티 가독성 | UI/Debuffs/RPGDebuffIconWidget.h/cpp, RPGDebuffPresentation.cpp, RPGPlayerDebuffBarWidget.h/cpp, UI/Content/RPGDungeonPartyCombatWidget.cpp, RPGPlayerDebuffHUDTests.cpp·RPGDungeonPartyCombatTests.cpp, Content/Assets/Textures/UI/Debuffs/T_DebuffAtlas.uasset, Docs/DUNGEON_PARTY_COMBAT_HUD.md·본인 행. 로컬 원본 PNG Git 제외, 시연 임시 probe 원본 제거 | 정상 UHT 및 영향 15 CPP/생성 CPP 집중 컴파일·링크(전체 1060작업 재빌드 중단), 제품 DLL 13E21E42…A4BB/PDB/lib/exp 설치·동일 사본 native15/15 오류·경고0. 실제 D3D11 1600×900 6단계 통과(12/4/6/12→11/3/5/11→0→4/4/4/4), 파티 6+6/6+5/0/4+0 최저폭 26.66px(기존13.43), 플레이어 마나 위·NPC/보스 보존. 같은 제품 DLL Iris NPC 2역 80~160ms·손실5%·Minimal GE0, 중독2→1+출혈→0 양 종료0. Saved/BuildChecks/DebuffArt08/Completion.json | 구현·제품 설치·native/GPU/Iris 검증 완료. 자기 임시 정션4·probe 제거, 원본/타 담당 보존. Temp 399069903바이트는 삭제 도구 정책 거절로 잔류(재시도0). 정상 Source/UBT/DLL/GPU/UDP19733/검증 예약 모두 해제·raid-grab 순차 인계. 본인 11경로 및 행만 main index/ref·origin/main 순차 게시 예약; 본 커밋 원격 일치 시 Git 예약 해제 |
| debuff-visual-20261207 | 디버프 UI 실제 GPU 검증에서 확인된 NPC 최초 표시 Slate 크래시·플레이어 타이머/마나 겹침 수정 | RPGDebuffIconWidget.cpp 및 RPGPlayerDebuffBarWidget.cpp, 본인 행; 임시 probe 제거, 기존 WBP/에셋 불변 | D3D11·12 NPC 포함 4종 각각 4단계 통과, 최종 D3D11 5단계 통과(12→11→11→0→4, NPC4→3→0, 보스6→5→0, 파티 정화 소유 기한), 296px 슬롯/4종 36px·11px 간격. Iris Guardian 원래 무기 충돌/소유자 6단계 통과(80~160ms/5%); 최종 배치 변경 전 네트워크 증거. 정상 UBT 입력 MSVC 컴파일·링크 후 probe 제외 제품 DLL DA57859B…E2B4/정상 PDB 설치. Saved/BuildChecks/DebuffVisual07/Completion.json | 제품 수정·검증 완료, 본인 실행/Source/정상 DLL/GPU/UDP 예약 해제. Temp 1887462350 바이트 삭제 명령 정책 거절, 잔류(재시도0). 두 제품 파일과 본인 행만 main index/ref·origin/main 순차 게시 예약; 원격 일치 후 Git 예약 해제 |
| greatsword-locomotion-pack-06 | 무기별 이동 첫 단계: 대검 일반 무장 Idle/Walk/Run/Sprint, 폭주·타깃 고정·웅크리기 기존 유지 | RPGPlayerLinkedAnimLayer.h/cpp·RPGGreatSwordLocomotionTests.cpp, Project_RPGEditorUtilities.cpp, ConfigureCommonLocomotionPack.py·ConfigureGreatSwordLocomotionPack.py·BindGreatSwordLocomotionProfile.py·SeparateGreatSwordAnimLayer.py, MasterAnimLayer_GreatSword.uasset·AnimLayer_GreatSword.uasset, COMMON_LOCOMOTION_PACK.md, 본인 행. Git 제외 GreatSword 5에셋 | TwoHand_Base 리타게팅 손 오차3.56cm 이하, 0/164.45/400/560cm/s·재생률1/1/.81174/.83039·양발 노티파이. 정상 UE5.8.4 Editor UHT/12작업 성공·1593입력 불변. 독립 사본 저작/새 프로세스 재로드·기존 BP5 compile/정규화 그래프 일치·공용 로컬 의존0. 실제 연결 그래프 normal/rage/lock 재생·무기 소켓·보간 검사 후보/프로필 제외/원본 동일 DLL Animation11/11 각 실패·경고0·각 실행 PID 일치. 원본 BP2·로컬5 SHA 설치, 공통/팩32 불변. 자기 Temp 2,019,516,435 바이트·정션95 정리(잔류0), Saved/BuildChecks/GreatSwordLocomotionPack06/Completion.json | 구현·원본 설치·검증 완료. 공유 정상 Source/UBT/DLL/Animation·에셋 예약 해제. 정리 완료. 지금 본인 12경로(로드맵 본인 행만) main index/ref·origin/main 순차 Git 게시 예약; 해당 커밋 원격 일치 확인 시 본인 예약 모두 해제 |
| common-locomotion-turn-in-place-05 | 공통 비무장 제자리 방향 전환(웅크리기 보류) | RPGUnarmedTurnInPlaceState.h·RPGUnarmedTurnInPlaceTests.cpp·ConfigureCommonLocomotionTurnInPlace.py, RPGPlayerAnimInstance.h/cpp, Docs/COMMON_LOCOMOTION_PACK.md, 본인 행; Git 제외 LocalRPGAnimations/Common/TurnInPlace 7개. ABP·원본 팩·이동/전투 코드 불변 | 격리 UHT/CPP10/link·모션7 저작/재로드·Animation 10/10 실패·경고0, 하나 제외 10개 Success(실패0, 기존 물리 점프 HTTP 경고1). 원본 소스 및 7개 모션 SHA 일치 설치·기존 25에셋 불변; 이전 수정 시간 UHT 캐시 문제 강제 재생성 후 정상 UE5.8.4 Editor13작업·1591입력 불변·재개 원본 DLL Animation10/10 실패·경고0. 자기 Temp 5,680,369,820 바이트·정션74 정리(잔류0), Saved/BuildChecks/CommonLocomotionTurnInPlace05/Completion.json | 구현·원본 설치·검증 완료. 공유 정상 Source/UBT/DLL/Animation 예약 해제, 공용 ActorInfo 결함 담당에게 인계. 정리 완료. 지금 본인 7경로(로드맵 본인 행만) main index/ref·origin/main 순차 Git 게시 예약; 해당 커밋 원격 일치 확인 시 본인 예약 모두 해제 |
| cleanse-vfx-07 | 디버프·CC 9종 정화 공용 호출 및 성공 시 정화 VFX; ActorInfo 초기화 결함 별도 수정 | RPGCombatControlComponent.h/cpp, RPGCombatBurn.cpp·RPGCombatDefenseReduction.cpp·RPGCombatDamageTakenIncrease.cpp, RPGCombatStatusVFXComponent.h/cpp, RPGCleanseTests.cpp, RPGCombatControlTypes.cpp·RPGCombatActorInfoTests.cpp, M_CleanseBurst.uasset, Docs/COMBAT_STATUS_VFX.md, 본인 행; 기존 NS_Priest_Heal_Burst 읽기 | 독립 UHT·CPP12·link, 원본 후보 SHA 일치 설치. 정상 UE5.8.4 Editor 13작업 성공, 설치 DLL native 전투37+Animation10=47/47 통과. D3D11 3종 동시 디버프→정화 제거3 2회, 빈 정화0, 백금 파동·섬광+Niagara 소거 확인. BP_Player/BP_RaidSwordMan 전용 서버+owner/observer Iris 80-160ms·5% loss 5단계씩 통과: 대상 2회 정화, 양 클라만 섬광·해제·잔상0. 초기 ActorInfo 접속 오류 방어 수정 및 재접속 성공. Saved/BuildChecks/CleanseVFX07/FinalNativeVisualProof.json, FinalNetworkProof.json, Cleanse.png/GIF | 구현·검증 완료. 본인 Temp 4,679,859,858바이트/정션34 제거(잔류0), 공유 정상 Source/UBT/DLL/native·전용 검증 예약 해제. ActorInfo 별도 01b37724 main·origin/main 일치 확인. 본인 정화 기능 10경로+본인 행만 main index/ref·origin/main 순차 게시 예약; 이 커밋 원격 일치 시 본인 예약 모두 해제 |
| common-locomotion-sprint-04 | 공통 비무장 고속 이동 전력 질주 모션 및 기존 BlendSpace 보간 캐시 수정 | RPGPlayerAnimInstance.h/cpp·RPGUnarmedSprintTests.cpp, Project_RPGEditorUtilities.h/cpp, ConfigureCommonLocomotionPack.py·ConfigureCommonLocomotionSprint.py, Docs/COMMON_LOCOMOTION_PACK.md, 본인 행. Git 제외 BS_UnarmedPack 보간 데이터·Sprint 2개 | 속도0/185.52/400/560, Sprint 원본746.50·재생률0.75016·양발 표면 노티파이. 초기 native7/8 캐시 결함을 ResampleData로 보완, 독립 CPP/UHT/link·저장/재로드 및 원본 소스5·로컬3 SHA 설치, ABP·기존 시퀀스 불변. 정상 UE5.8.4 Editor15작업·원본 DLL native8/8 및 Sprint 제외 같은 DLL8/8 실패·경고0. 실제 480cm/s 반반·560 질주1 및 기존 가중치 보존. 본인 임시 3,453,463,785 바이트/정션101 제거(잔류0), Saved/BuildChecks/CommonLocomotionSprint04/Completion.json | 구현·검증·원본 반영·임시 정리 완료. 공유 Source/UBT/DLL/검증 예약 해제. 지금 본인 9경로만 main index/ref·origin/main 순차 게시 예약; 원격 일치 시 모든 본인 예약 해제 |
| common-locomotion-jump-03 | 공통 비무장 점프 시작·공중·착지 애니메이션 | RPGPlayerAnimInstance.h/cpp, RPGUnarmedJumpState.h·RPGUnarmedJumpStateTests.cpp·RPGUnarmedTransitionStateTests.cpp, ConfigureCommonLocomotionJump.py, Docs/COMMON_LOCOMOTION_PACK.md, 본인 행, Git 제외 로컬 Jump 6개. ABP 및 이동/전투 코드 불변 | 격리 UHT·9 CPP/두 모듈 링크, Motion 6개 리타게팅·저장/재로드, 실제 CMC 점프/지면 충돌+ABP 포함 Animation native7/7 및 한 클립 제외7/7 검사 실패·경고0. 원본 소스5·클립6 SHA 설치·ABP SHA 불변, 정상 UHT·Editor 12작업 성공, 원본 DLL native7/7 실패·경고0. 본인 임시 3,678,525,488 바이트 및 정션101 제거(잔류0), Saved/BuildChecks/CommonLocomotionJump03/Completion.json | 구현·검증·원본 반영·임시 정리 완료. 원본/공유 UBT·DLL·검증 예약 해제. 지금 본인 8경로만 main index/ref·origin/main 순차 게시 예약; 이 행 커밋 원격 일치 시 본인 전체 예약 해제 |
| coast-wade-limit-20261204 | 해역 수영 제거 및 허리 수심 이동 경계 | RPGCoast CoastPassage.h/cpp·CoastWadingTests.cpp, RPGPlayerMovementComponent.cpp, Project_RPG.Build.cs, RPGCoastMovementIntegrationTests.cpp, Docs/COAST_WADING.md 및 본인 행 | UE5.8.4 독립 플러그인 전체 빌드, a9003901 고정 입력 3,706개로 실제 게임 C++ 2개 컴파일·링크 성공, native ProjectRPG.Coast.Wading 3/3(경고·오류0). L_CoastalPassage 시각 수면=볼륨 상단 Z0, 맵 에셋 SHA 불변. 추가 실제 BP_Player 시연은 Python HitResult 접근 실패로 이동 검증 전 종료(별도 원인 기록); 실제 CMC 스윕 검증 성공과 구분. 본인 소스 SHA 설치 확인, Crownward 원본 실행과 타 GreatSword 미완료 소스 보존하여 정상 DLL 교체하지 않음. 자기 UE/빌드 종료 및 58개 링크 해제, 재귀 삭제 정책 거절 2회로 자체 Temp 6,328,674,499 bytes 잔류(재파싱·자기 실행0). Saved/BuildChecks/CoastWadeLimit20261204/Proof.json | 구현·격리 검증·원본 소스 설치 완료. 정상 UBT/DLL 인계, 자체 정리 정책 거절 기록. 본인 7 소스/계약 경로+이 행만 main index/ref·origin/main 순차 게시 예약; 원격 일치 확인 시 Git 및 소스 예약 해제 |
| debuff-vfx-apply-20261204 | Combat VFX presentation for the eight existing status/CC kinds | RPGCombatStatusVFXComponent h/cpp, RPGCombatControlComponent.cpp, RPGBaseCharacter.cpp, RPGCombatStatusVFXTests.cpp, Content/Effects/CombatStatusVFX/M_StatusDebuffMark.uasset, Docs/COMBAT_STATUS_VFX.md and own row | Private UE5.8.4 UHT, 7 compile actions/link, native 2/2; actual BP_Player and BP_RaidSwordMan on dedicated Iris server + 2 clients, 80-160ms/5% loss, 14 observations per role, correct marks including late observer, stacking/cleanse/expiry/reset, server no marks. Source/asset SHA verified installed. Normal full compile completed but DLL link exits 6 (LNK1104, original editor PID 5088 open); normal integration pending editor close. Own 57 junctions safely released, 5,807,172,757 bytes Temp deletion denied by tool policy. Proof: Saved/BuildChecks/DebuffVFXApply20261204/Network/Network.proof.json; no GPU art/Shipping proof. | Implementation and private verification complete; reserve main index/ref and origin/main for own 7 paths and row, release on remote match. Normal UBT/DLL link handoff pending editor close; no other resources held. |
| debuff-vfx-import-20261204 | Import owned Fab debuff/CC VFX candidates and dependency closure | Local-only Content/InfinityBladeEffects, Content/ParagonGrux, Content/ParagonCrunch; .gitignore, ContentAuthoring/DebuffVFX/{Manifest.json,README.md}, own row | UE5.8.4 isolated discovery 6/6 and selected-only reload 85/85 + 12 engine packages, 0 missing/0 unexpected dependencies, exit 0 and 0 errors/warnings in selected-only run. Installed 85 files (32,632,851 bytes), exact SHA256 85/85; existing UE/Source/assets unchanged. Public Git raw assets excluded per Fab/Epic source sharing terms. Temp deletion blocked twice by tool policy; verified own 5,876,680,259 bytes residual, no reparse points/own UE. Proof: Saved/BuildChecks/DebuffVFXImport20261204/Final.proof.json | Local import and verification complete. Reserve main index/ref and origin/main for own .gitignore, manifest, README and own row only; release on remote match. Temp cleanup handoff only. |
| mine-drip-formation-07 | 천장 틈에서 자라 늘어진 뒤 분리되는 낙수 | SeepPool.cpp/.h 및 본인 행 | UE 5.8 독립 모듈 링크, 폐광 입문1 D3D11 PIE. 기본 맺힘 약 0.9초·최대 높이 3.2cm, 최소 간격 0.15초·착수 파문 및 원거리 비표시 확인. Saved/BuildChecks/MineDripFormation07에 근접 GIF·결과 보관. 임시 329,232,542바이트 정리 | 구현·검증 완료, main index/ref 및 origin/main 본인 3경로 순차 게시 예약. 원격 일치 시 해제 |
| mine-water-splash-audio-06 | 폐광 점프 착지 물보라에 낙하 속도별 공간음 연결 | SeepPool.h/.cpp, Content/Environment/MineWater/{BP_SeepPool,SW_SeepLanding,Source/SeepLanding.wav}, 본인 행 | UE 5.8 모듈 링크 및 4맵 16곳 재로드. 입문1 일반·높은 착지 각 1회, 마른 바닥·발판 0회. 녹음 음높이 1.006배/0.874배. Iris 2클라 관찰 거리 7.57m 재생·31.11m 무음. Saved/BuildChecks/MineWaterSplashAudio06에 녹음·결과 보존, 임시·자동 임포트 중복 477,243,906바이트 정리 | 구현·검증 완료. main index/ref 및 origin/main 본인 6경로 순차 게시 예약, 원격 일치 시 해제 |
| mine-water-landing-05 | 폐광 웅덩이 점프 착지 파문·물보라 | Plugins/RPGMineWater/Source/RPGMineWater/{Public/SeepPool.h,Private/SeepPool.cpp}, 본인 행 | UE 5.8 모듈 링크 성공. 입문1 실제 플레이어 일반 점프·높은 낙하 각 1회, 낙하가 클수록 파문·비말 증가. 마른 바닥·수면 위 발판 0회. Iris 2클라 같은 위치 착지 각 1회. Saved/BuildChecks/MineWaterLanding05에 GIF·결과 보존, 임시 490,787,802바이트 정리 | 구현·검증 완료. main index/ref·origin/main 본인 3경로 순차 게시 예약. 원격 일치 시 해제 |
| mine-water-audio-04 | 폐광 웅덩이 발 착지음을 수면 안팎에 맞춰 전환 | SeepPool.h/.cpp, M_SeepPool, RPGAnimNotify_Footstep.h/.cpp, Project_RPG.Build.cs, RPGFootstepAudioTests.cpp, 본인 행 | 폐광 입문 1 실제 플레이어 왕복 시 마른 바닥 → 물 → 마른 바닥 양방향 재생, 물 3종·물 위 발판 등 자동 검사 3건 통과. Saved/BuildChecks/MineWaterAudio04에 녹음·요약 보관. 자체 임시 3,815,297,851바이트 정리·정션 54개 해제 | 구현·검증·정리 완료. main index/ref와 origin/main에 본인 8경로만 순차 게시 예약, 원격 일치 시 해제 |
| player-surface-footsteps-02 | 플레이어 발 착지별 물리 재질 공간음 | RPGAnimNotify_Footstep.h/.cpp, RPGFootstepAudioTests.cpp, Project_RPG.Build.cs, Config/DefaultEngine.ini, Scripts/Editor/ConfigurePlayerFootsteps.py 계약의 이동 클립 11개·표면 에셋 30개, 신규 Assets/Sounds/Character/Footsteps 및 Assets/Physics/Footsteps, 본인 행 | UE 5.8 모듈 빌드 성공, native 2/2 오류·경고0. 실제 SM_OutskirtsTerrain 돌길/잔디 서로 다른 표면·음원 선택, 11개 클립 22개 접촉·4 BlendSpace·30개 표면 연결 새 프로세스 재로드 성공, 표면별 신규 음원18개. 격리 수정 18개 원본 해시 일치. Saved/BuildChecks/PlayerSurfaceFootsteps02/FinalProof.json. 자동 삭제 승인 거부로 본인 임시 1,420,443,125 bytes 잔류, 자기 UE 종료 확인 | 구현·검증 완료, 공유 빌드 및 편집 예약 해제. 본인 73경로 및 본인 행만 main index/ref·origin/main 순차 게시 예약. 원격 일치 시 해제 |
| player-footsteps-slow-04 | 실제 저속 이동의 발소리 누락 수정 | Content/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.uasset·BS_DefaultLocomotion.uasset·BS_RageLocomotion.uasset, Scripts/Editor/ConfigurePlayerFootsteps.py, 본인 행 | 단독 실제 BP_Player 원래 100cm/s 첫1.8초 재생0, 세 단일 이동 BlendSpace AllAnimations 변경 후 같은 구간2 활성 음원 관측·6초 저속 돌/흙 재생, 정지 새음0·400cm/s 5개 이후 표면 재생. 방향 BlendSpace 설정 유지, 원본 에셋 3개 검증 사본 SHA 일치. 고정 모듈, 본인 Verification.json·실제 녹음. 자동 승인 거부로 본인 Temp 보존 | 구현·검증 완료, 편집/실행 예약 해제. 본인 4경로 및 완료 행만 main index/ref·origin/main 순차 게시 예약. 원격 일치 시 해제 |
| item-rarity-drop-hover | 아이템 정의 등급으로 드롭 표시 및 툴팁 호버 확인 | RPGPickUpBase.cpp, RPGLootPresentationComponent.h/.cpp, RPGLootPresentationTests.cpp, ITEM_LOOT_PRESENTATION·ITEM_INVENTORY_PROJECTION, 본인 로드맵 두 조각 | 드롭 자동화 4건·관련 C++ 5개 통과. Saved/BuildChecks/ItemRarityDropHover의 HoverTemp 사설 게임 검증은 별도로 진행 | 본인 드롭 7경로만 main index/ref·origin/main 순차 게시 예약. 원격 일치 시 해제 |
| loot-ground-contact-01 | 드롭 메시·착지 효과를 실제 지면에 배치 | RPGWorldLoot.cpp, RPGPickUpBase.h/.cpp, RPGLootPresentationComponent.h/.cpp, RPGLootPresentationTests.cpp, Run-LootPresentationTests.ps1, ITEM_LOOT_PRESENTATION.md, 본인 행 | 보행 가능 지면 검사와 착지 자세 적용. UE 자동화 4건, 격리 컴파일 및 실제 가디언 처치에서 대검 지면 간격 0.5cm 확인. Saved/BuildChecks/LootGroundContact01. 임시 350248622 bytes 정리 | 검증 완료. 본인 경로와 행만 main index/ref 및 origin/main 게시 예약, 원격 일치 시 해제 |
| portrait-neutral-light-02 | 장비 창 캐릭터 미리보기의 노란빛 수정 | RPGEquipmentPortrait.cpp, ITEM_INVENTORY_PROJECTION.md 및 본인 로드맵 두 조각 | 사설 UE CPP·링크, D3D11 장비 창 표시·재열기, 노란색 픽셀 11,933→0. 캡처 Saved/BuildChecks/PortraitNeutralLight02, 임시 정리 완료 | 소스·검증 예약 해제. 본인 3개 경로만 main index/ref 및 origin/main 순차 게시. 원격 일치 시 Git 예약 해제 |
| wearable-lower-armor-02 | 하의와 부츠를 Manny 다리·발에 연결 | DA_Item_Pants_DarkKnight/DA_Item_Boots_DarkKnight, BP_WornPants/BP_WornBoots, Config/Tags/WearableArmor.ini, 장비 계약 및 본인 로드맵 두 조각 | 에셋 검증, 격리 D3D11 장착·해제 10회 및 좌우 다리·발 포즈 확인. 31초 영상과 캡처 보존, 임시 정리. Saved/BuildChecks/WearableLowerArmor02 | 소스·검증 예약 해제. 이 기능 7개 경로만 main index/ref 및 origin/main 순차 게시. 원격 일치 시 Git 예약 해제 |
| wearable-helmet-01 | 가죽 투구의 Manny 착용 외형 | DA_Item_Helm_Leather, BP_WornHelmet, ITEM_ASYNC_COMMANDS_AND_EQUIPMENT 및 본인 로드맵 두 조각 | 에셋 검증, 장비 native 5건, 격리 D3D11 가방·장비 창 우클릭 착용·해제/가방 복귀 통과. Saved/BuildChecks/WearableHelmet01에 캡처와 요약 보존, 임시 정리 | 소스·검증 예약 해제. 이 기능 4개 경로만 main index/ref 및 origin/main 순차 게시. 원격 반영 확인 시 Git 예약 해제 |
| illustrated-loading-24 | 전체 화면 일러스트와 하단 로딩 표시 적용 | Private/UI/Loading/RPGExperienceLoadingScreen.cpp, Private/Tests/RPGExperienceClientUIProbe.cpp, Content/UI/Loading/T_LoadingCitadel.uasset, Config/DefaultGame.ini의 UI cook 경로 한 줄, 본인 행 | 사설 컴파일·링크 및 D3D12 정상 전환·실패 상태 통과. Saved/BuildChecks/IllustratedLoading24에 캡처 2장과 결과를 보관하고 임시 139,150,983 bytes와 정션 13개 정리 | 검증 완료. 본인 4파일과 이 행만 main index/ref 및 origin/main 순차 게시, 원격 반영 시 전체 예약 해제 |
| 채팅 도배 방지 / chat-spam-24 | 로비 일반·귓속말, 임시 마을 지역·근거리 일반 도배 제한 및 발신자 안내 | RPGRegionChat.cpp·h, RPGTownChatRateLimiter.h, Project_RPG.Build.cs, Docs/CHAT_SPAM_PROTECTION.md, 본인 행 | 로비 83abf647 게시 및 HTTP·UE 집중 컴파일 통과. 마을 UHT·C++·ICU 링크와 격리 Entry 전용 서버·Generic IP/NullRHI 클라이언트 2인 검사 통과. 중복·한도·입력 보존·재전송·수신 기록·수락 말풍선 확인. D3D12/전체 프로젝트 빌드 별도. 이번 자기 임시 2,741,844,225 bytes 정리. Saved/BuildChecks/ChatSpam24/TownCandidate/PlayResult.json | 마을 구현·검증 완료. 검증 자원 해제. 본인 5경로와 이 행만 main index/ref·origin/main 순차 게시 예약. 원격 일치 시 전체 예약 해제 |
| 설정 개선 / settings-local-commit-20261103 | 사운드 적용 결과 전달·UI 복구와 로컬 확정값 저장 분리 | Source/Project_RPG/{Public,Private}/Manager/SoundManager.{h,cpp}·Settings/RPGGameUserSettings.{h,cpp}·UI/Option/SoundOptionMenu.{h,cpp}, Public/UI/Option/RPGSoundOptionsRuntime.h, Plugins/GameFeatures/RPGOptionsUI/Source/RPGOptionsUIRuntime/Private/RPGSoundOptionsRuntime.{h,cpp}·RPGGraphicsOptionsRuntime.cpp; 신규 Private/Tests/RPGOptionsCommitTests.cpp·RPGSoundOptionsFailureTests.cpp, Docs/OPTIONS_UI_INPUT_OWNERSHIP.md 본인 절/이 행·완료 조각만 | 사설 검증6/UE0 통과·제품9 SHA 불변·기존 에셋 경고139. 임시 전 시도 합계9,134,833,452 bytes 자동 폐기/Temp·자기 프로세스·예외0. 정상 모듈/OBJ/rsp 쓰기0 유지. boss 전체 입력 고정 존중: 검증 완료된 FixtureCandidates의 INI branch→IniPath 읽기 보정2개만 원본 신규 Tests/RPGOptionsCommitTests.cpp·RPGSoundOptionsFailureTests.cpp에 적용해야 하므로 해당2파일 읽기 해제 인계 요청(제품/헤더/ABI 변경0). 현재 원본2 해시는 FixtureHashes.json, 성공/후보 해시는 b349ac65ffb54b79a8db860fe2a6ce64/Result.json·FixtureCandidates에 보존. 인계 전 원본 쓰기0. HEAD60a669b=origin/main/index empty verified. Reserve main index/ref and origin/main publication for own product9/docs/roadmap slice plus tested fixture2 blobs only. Fixture2 index uses verified candidates; worktree old inputs remain untouched until boss handoff, then synchronize exactly to committed HEAD. Candidate2 retained briefly for that handoff only.| 제품/검증 완료 · 본인 main Git 쓰기 순차 예약 · 검사2 워킹트리는 boss 읽기 해제 뒤 HEAD와 정렬 · 해당 커밋 원격 일치 시 Git 예약 해제/원본2=HEAD 시 나머지 자동 해제 |
| HUD 상호작용 입력 / hud-interaction-input-20261102 | 실제 상호작용 입력 태그 해석/해제 연결 결함 수정·Controller 타이머/HUD 검증 | Source/Project_RPG/Public/Component/RPGInputComponent.h·Private/Component/RPGInputComponent.cpp의 PickUp native binding만, 신규 Private/Tests/RPGInteractionInputTests.cpp. Docs/PLAYER_HUD_MODULARIZATION.md 본인 후속/이 표·12절 본인 기록. 자기 Saved/BuildChecks/HudInteractionInput-20261102/ 및 자기 GUID ActionProgress/TrainingPlaytest Temp·TP UserDir만  직접 필요한 유지용 Editor-only Tests/RPGInteractionInputTestTarget.h/cpp2 추가(Shipping 미포함), 완료/취소 호출 계수용·실제 아이템 부작용0. | 정상 증분 Source3/입력1389 불변·최종619D native4/실제 Controller PIE3 통과. 자기 runtime/캐시2,479,299,700 bytes(2364.444MiB) 폐기·Temp/프로세스0. CurrentGame.def905227 bytes는 자동 승인 검토 삭제 차단으로 로컬 예외1/후속 삭제 대상. 모든 본인 공유 입력/빌드/출력/실행/포트 예약 해제. HEAD=origin/main ec3b747/빈 index 재조회. 지금 main index/ref·자기 Source5/계약1/이 행·12절 본인 완료 항목만 선택 스테이징/기능 커밋/origin/main 푸시 순차 예약. 검증 전용 Saved 증거·러너/타 담당 변경은 게시 제외. | 구현·native4/실제 PIE3 완료 · 본인 문서/Git 쓰기 예약 중 · 이 행 포함 기능 커밋의 origin/main 일치 확인 시 본인 Source/문서/Git 전체 예약 자동 해제 · 임시 export 목록 삭제 예외1은 로컬 기록·타 담당 예약/변경 보존 |

### 검사 스크립트와 계약 문서의 참조

일부 검사가 첫 열의 식별자를 직접 검색한다. 아래는 종료된 작업이다. 2026-12-20에 줄인 완료 행과 최근 변경의 원문은 `git show 67f9c384:Docs/Online_RPG_Development_Roadmap.md`에서 확인한다.

| 기존 담당 식별명 | 상태 |
|---|---|
| pb12-portrait | 종료 |
| gwangchon-plan-1220 | 종료 |
| archer-online-1215 · archer-growth-1215 · archer-equipment-1215 · archer-runtime-1215 | 종료 |
| rage-blade-1218 | 종료 |
| skill-fx-1217 | 종료 |
| skill-fx-blade-1217 | 종료 |
| throne-campaign-1217 | 종료 |
| assets-out-1215 | 종료 |
| walk-hips-1214 | 종료 |
| content-folders-1214 | 종료 |
| content-groups-1214 | 종료 |
| berserker-walk-1214 | 종료 |
| berserker-drop-1214 | 종료 |
| berserker-body-1214 | 종료 |
| region-pair-1213 | 종료 |
| party-hp-1213 | 종료 |
| berserker-lower-1214 | 종료 |
| docs-context-1213 | 종료 |
| bow-stream-1213 | 종료 |
| combat-stream-1213 | 종료 |
| stream-stow-1213 | 종료 |
| streamfx-1213 | 종료 |
| 월드 NPC 대화 / narrative-npc-20261105 | 종료 |
| 온라인 아이템 대화 / item-commit-ingress-20261029 | 종료 |
| 온라인 아이템 대화 / item-replay-integrity-20261029 | 종료 |
| 탈것 Dash 몽타주 / riding-dash-presentation-20261117 | 종료 |
| 탈것 승차 자세 입력 / riding-rider-pose-20261117 | 종료 |
| 플레이어 HUD 정돈 / player-hud-layout-20261117 | 종료 |
| 상점 첫 구현 / shop-mvp-20261117 | 종료 |
| 장비·우편 GUIParts 아트 / equipment-mail-art-20261117 | 종료 |
| 상자·럭키 드롭 / loot-sources-20261116 | 종료 |
| 아이템 드롭 연출 / loot-presentation-20261115 | 종료 |
| 탈것 export와 공통 설정 일치 / riding-export-binding-20261116 | 종료 |
| 탈것 공통 콘텐츠 설정 / riding-content-settings-20261116 | 종료 |
| 탈것 PrimaryAsset 등록 / riding-asset-scan-20261116 | 종료 |
| M03 플레이 구간 / chapter-m03-20261115 | 종료 |
| 탈것 콘텐츠 manifest 내보내기 / riding-manifest-export-20261116 | 종료 |
| 탈것 설정 UI / riding-preferences-ui-20261115 | 종료 |
| 거래 창 화면 배치 마감 / trading-window-layout-20261114 | 종료 |
| 탈것 등록 UI / riding-registration-ui-20261114 | 종료 |
| 탈것 등록 정의 UE 조회 / riding-registration-client-20261114 | 종료 |
| 탈것 확정 후 자산 조회 / riding-fresh-assets-20261114 | 종료 |
| 거래 허용 물품 서버 설정 / trading-item-catalog-20261114 | 종료 |
| HTTP 플레이어 입장·포기 분리 / http-player-dungeon-service-20261114 | 종료 |
| 탈것 로비 명령 수명 / riding-lobby-command-owner-20261114 | 종료 |
| 탈것 명령 HTTP 복구 / riding-command-recovery-20261114 | 종료 |
| HTTP 멤버십 책임 분리 / http-membership-service-20261114 | 종료 |
| 탈것 영속 명령 의도 / riding-intent-journal-20261114 | 종료 |
| HTTP 세션 책임 분리 / http-session-service-20261114 | 종료 |
| 이야기 긴 대사 창 배치 / narrative-window-layout-20261114 | 종료 |
| 탈것 로비 보관함 화면 / riding-collection-screen-20261114 | 종료 |
| 탈것 Player 보관함 조회 / riding-owner-read-20261114 | 종료 |
| HTTP 인증 요청 책임 분리 / http-auth-service-20261113 | 종료 |
| HTTP 정산 책임 분리 / http-reward-service-20261113 | 종료 |
| 경매 가방 등록 UI / auction-registration-ui-20261113 | 종료 |
| 공통 슬롯 표시 리팩토링 / shared-slot-frame-20261113 | 종료 |
| 이야기 읽은 대사 기록 / narrative-transcript-20261113 | 종료 |
| 이야기 NPC 개인 표식 / narrative-marker-20261113 | 종료 |
| 경매 등록 정책 확인 / auction-registration-policy-20261113 | 종료 |
| 이야기 의뢰 추적 HUD / narrative-tracking-20261113 | 종료 |
| 경매 대금 수령 화면 / auction-proceeds-20261113 | 종료 |
| 이야기 메인·서브 분류 / narrative-category-20261113 | 종료 |
| 경매 구매·취소 확인 / auction-confirm-20261113 | 종료 |
| 경매 조회·복구 화면 / auction-screen-20261113 | 종료 |
| 이야기 스킵 UE 확인 UI / narrative-skip-ui-20261113 | 종료 |
| 경매 최신 자산 조회 / auction-assets-20261113 | 종료 |
| 탈것 UE 입장 소비 / riding-ue-admission-20261113 | 종료 |
| 탈것 입장 스냅샷 / riding-snapshot-20261113 | 종료 |
| 탈것 개인 설정 저장 / riding-preferences-20261113 | 종료 |
| 탈것 인증 HTTP / riding-http-20261113 | 종료 |
| 탈것 PG 원자 등록 / riding-postgres-20261113 | 종료 |
| 탈것 원자 메모리 등록 / riding-memory-20261113 | 종료 |
| 탈것 백엔드 등록 규칙 / riding-domain-20261113 | 종료 |
| 탈것 시간형 상호작용 / riding-timed-interaction-20261113 | 종료 |
| 탈것 로컬 화면 승인 / riding-local-interaction-20261113 | 종료 |
| 경매 영속 의도·로비 소유 / auction-recovery-20261113 | 종료 |
| 탈것 서버 상호작용 / riding-interaction-20261112 | 종료 |
| 이야기 챕터 스킵 서버 / narrative-skip-20261112 | 종료 |
| UE 경매 Player HTTP / auction-http-20261112 | 종료 |
| 탈것 Emote / riding-emote-20261112 | 종료 |
| UE 경매 클라이언트 계약 / auction-client-20261112 | 종료 |
| 경매 인증 API·조회 / auction-api-20261112 | 종료 |
| 경매 Memory 원자 저장 / auction-memory-20261112 | 종료 |
| 탈것 실제 NetDriver·Iris 수정 / riding-netdriver-20261112 | 종료 |
| 경매 판매대금 수령 PG / auction-claim-pg-20261112 | 종료 |
| 경매 구매 PG 원자 정산 / auction-purchase-pg-20261110 | 종료 |
| 탈것 Dash 로컬 예측 / riding-dash-prediction-20261110 | 종료 |
| 경매 등록 보관 PG / auction-escrow-pg-20261110 | 종료 |
| 이야기 계정 이력 UI / narrative-history-ui-20261110 | 종료 |
| 경매장 상태·정산 계산 / auction-domain-20261110 | 종료 |
| 탈것 Dash 승인 프로필·GAS 키 / riding-dash-grant-20261110 | 종료 |
| 이야기 계정 완료 이력 / narrative-history-20261110 | 종료 |
| 탈것 Dash RMS 재생 경계 / riding-dash-replay-20261110 | 종료 |
| 거래 저널 전송·복구 연결 / trading-persistence-flow-20261110 | 종료 |
| 거래 미확정 저널 기반 / trading-intent-journal-20261110 | 종료 |
| 운영툴 원자 픽업 저장 추적 / operations-pickup-storage-20261110 | 종료 |
| 탈것 회피 키 Dash 입력 / riding-dash-input-20261110 | 종료 |
| 운영툴 부모 span 탐색 / operations-span-navigation-20261110 | 종료 |
| 연속 거래 자산 요약 범위 / trading-assets-session-scope-20261110 | 종료 |
| 이야기 UE 처치 사건 / narrative-kill-ue-20261109 | 종료 |
| 탈것 Dash GAS 연결 / riding-dash-gas-20261109 | 종료 |
| 운영툴 거래 저장 구간 / operations-storage-tracing-20261109 | 종료 |
| 거래 완료 자산 UE 반영 / trading-assets-ui-20261109 | 종료 |
| 탈것 서버 Dash 이동 / riding-dash-motion-20261109 | 종료 |
| 운영툴 개인 거래 추적 / operations-trade-tracing-20261109 | 종료 |
| 이야기 목표 수량 UI / narrative-count-ui-20261109 | 종료 |
| 탈것 Dash 승인 수명 / riding-dash-admission-20261109 | 종료 |
| 거래 완료 자산 조회 / trading-assets-20261109 | 종료 |
| 탈것 제어 결과 / riding-control-20261109 | 종료 |
| 거래 상대 선택 UI / trading-target-ui-20261109 | 종료 |
| 액션바 입력 판정 경계 / actionbar-input-boundary-20261109 | 종료 |
| 운영툴 현재 계측 표시 / operations-instrumentation-20261109 | 종료 |
| 거래 상대 이름 검색 / trading-targets-20261109 | 종료 |
| 이야기 처치 목표 / narrative-kill-20261109 | 종료 |
| 액션바 쿨타임 표시 / actionbar-cooldown-20261109 | 종료 |
| 탈것 피해 결과 / riding-damage-20261109 | 종료 |
| 운영툴 장비 영수증 추적 / operations-equipment-tracing-20261109 | 종료 |
| 거래 가방 제안 편집 / trading-offer-ui-20261108 | 종료 |
| 액션바 프로필 배치 / actionbar-layout-20261108 | 종료 |
| 탈것 소모품 상호 배제 / riding-consume-20261108 | 종료 |
| 운영툴 픽업 영수증 추적 / operations-pickup-tracing-20261108 | 종료 |
| 액션바 아이콘 수명 / actionbar-icon-lifetime-20261108 | 종료 |
| 탈것 중앙 HUD / actionbar-identity-20261108 | 종료 |
| 탈것 전투 입력 차단 / riding-ability-gate-20261108 | 종료 |
| 거래 UE 상세·동의 / trading-preview-ui-20261108 | 종료 |
| 운영툴 로그 연결 탐색 / operations-log-navigation-20261108 | 종료 |
| 운영툴 거래 영수증 추적 / operations-game-transaction-20261108 | 종료 |
| 개인 조사 UE 연결 / narrative-investigation-20261108 | 종료 |
| 거래 로비 소유자·조회 화면 / trading-lobby-20261108 | 종료 |
| 운영툴 게임 HTTP 추적 / operations-game-http-20261108 | 종료 |
| 운영툴 복구 리허설 / operations-recovery-20261108 | 종료 |
| 탈것 CMC 이동 / riding-movement-20261108 | 종료 |
| 탈것 서버 구역 / riding-regions-20261108 | 종료 |
| 탈것 액션바 연결 / actionbar-riding-20261108 | 종료 |
| 인벤토리 탭·정렬 / inventory-tabs-20261108 | 종료 |
| 거래 인증 HTTP / trading-http-20261108 | 종료 |
| 이야기 개인 상호작용 사건 / narrative-interaction-20261108 | 종료 |
| 운영툴 백업 감시 / operations-backup-20261108 | 종료 |
| 거래 UE 요청 상태 / trading-client-20261108 | 종료 |
| 운영툴 장기 Drain 경보 / operations-drain-alert-20261108 | 종료 |
| 거래 물품 미리보기 / trading-preview-20261108 | 종료 |
| 탈것 기본 외형 / riding-presentation-20261108 | 종료 |
| 이야기 던전 자동 반영 / narrative-dungeon-sync-20261106 | 종료 |
| 액션바 사용 불가 안내 / actionbar-feedback-20261108 | 종료 |
| 거래 인증 API / trading-api-20261106 | 종료 |
| 탈것 Actor 연결 / riding-actors-20261106 | 종료 |
| 공통 액션바 전환 / actionbar-context-20261106 | 종료 |
| 운영툴 서비스 UE 표시 / operations-service-ue-20261106 | 종료 |
| 거래 Memory 원자 저장 / trading-memory-20261106 | 종료 |
| 탈것 서버 세션 / riding-session-20261106 | 종료 |
| 이야기 던전 목표 / narrative-dungeon-objective-20261106 | 종료 |
| 탈것 기반 구현 / riding-foundation-20261106 | 종료 |
| 거래 PG 원자 저장 / trading-postgres-20261106 | 종료 |
| 운영툴 서비스 제어 / operations-service-control-20261106 | 종료 |
| 거래 교환 계산 / trading-exchange-plan-20261106 | 종료 |
| 탈것 아키텍처 / riding-architecture-20261106 | 종료 |
| 탈것 상세 설계 / riding-detail-20261106 | 종료 |
| 거래 예약 저장 / trading-reservations-20261106 | 종료 |
| SOLID 보상 계획 / solid-reward-planning-20261106 | 종료 |
| 거래 설계·기반 / trading-foundation-20261106 | 종료 |
| SOLID 개선 / solid-boundaries-20261105 | 종료 |
| 이야기 콘텐츠 저작 / narrative-authoring-20261105 | 종료 |
| 이야기 대화 UI 연결 / narrative-dialogue-20261104 | 종료 |
| 시나리오 매니저 구현 / narrative-managers-20261104 | 종료 |
| 장비 보호막 표시 / equipment-shield-hud-20261103 | 종료 |
| 대검 표시 / greatsword-identity-hud-20261102 | 종료 |
| 대검 구현 / greatsword-prototype-20261102 | 종료 |
| HUD 모듈화 대화 / hud-remaining-20261102 | 종료 |
| 피격 동기화 대화 / player-debuff-hud-20261102 | 종료 |
| HUD 모듈화 대화 / hud-owner-lifecycle-20261102 | 종료 |
| 온라인 아이템 대화 / progression-reward-ue-20261101 | 종료 |
| HUD 모듈화 대화 / vitals-pie-20261101 | 종료 |
| HUD 모듈화 대화 / hud-vitals-asset-20261101 | 종료 |
| 대검 훈련 대화 / menu-frontend-20261101 | 종료 |
| 대검 훈련 대화 / training-completion-install-20261031 | 종료 |
| 대검 훈련 대화 / training-interruption-recovery-20261031 | 종료 |
| 대검 훈련 대화 / training-lobby-ui-20261031 | 종료 |
| 피격 동기화 대화 / airborne-platform-network-20261031 | 종료 |
| HUD 모듈화 대화 / action-progress-installed-audit-20261031 | 종료 |
| 던전·파티 대화 / training-completion-actions-20261031 | 종료 |
| 대검 훈련 대화 / training-development-launcher-20261031 | 종료 |
| 피격 동기화 대화 / platform-player-security-20261031 | 종료 |
| 온라인 아이템 대화 / consume-death-integration-20261031 | 종료 |
| 던전·파티 대화 / training-lobby-profile-20261031 | 종료 |
| 던전·파티 대화 / online-editor-integration-20261030 | 종료 |
| 대검 기여 수신기 대화 / training-playtest-20261030 | 종료 |
| 대검 기여 수신기 대화 / training-charge-release-20261030 | 종료 |
| 던전·파티 대화 / postgres-versioned-startup-20261030 | 종료 |
| 대검 기여 수신기 대화 / training-guide-viewport-20261030 | 종료 |
| 성장 설계 대화 / progression-training-content-20261029 | 종료 |
| HUD 모듈화 대화 / hud-skillbar-module-20261029 | 종료 |
| 피격 동기화 대화 / guardian-melee2-live-20261029 | 종료 |
| 피격 동기화 대화 / guardian-melee2-airborne-20261029 | 종료 |
