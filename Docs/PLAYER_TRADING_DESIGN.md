# 유저 거래·경매장 개발 계약

작성: 2026-11-06 · 담당: trading-foundation-20261106

## 1. 목표와 결정 수준

로비의 1:1 거래와 정가 즉시 구매 경매장을 기존 ASP.NET Core/PostgreSQL에 추가한다.
두 기능은 자산 예약·이전·영수증을 공유하되 제안/동의와 등록/가격/만료는 각각 소유한다.
이 문서는 사용자의 설계 정리·개발 착수 요청에 따른 구현 기준이다. 기존 콘텐츠의 귀속이나
재화 가치는 자동 변경하지 않는다. 실제 출시 허용 목록과 아래 조정 항목은 콘텐츠 결정으로 남긴다.

| 구분 | 개발 기본값/방향 | 출시 전 조정 항목 |
|---|---|---|
| 일반 거래 | 로비, 서로 다른 계정의 캐릭터 2명, 한 캐릭터당 활성 거래 1개 | 초대 TTL·거리/동일 방·차단/초대 제한 |
| 물품 | 서버 정의 ID+버전별 명시 허용, 미등록 정의 거절 | 거래할 재료·소모품·미귀속 제작 장비 목록 |
| 귀속 | Unbound/미장착 BindOnEquip만 일반 거래 후보 | 핵심 장비의 획득 파티 제한 교환 여부 |
| 재화 | 거래당 서버가 선택한 재화 1종, 정수 최소 단위 | 실제 통화 코드·상한·수수료·등록 보증금 |
| 경매장 | 정가 판매, 판매자 오프라인 허용, 본인 계정 구매 금지 | 기간·등록 수·가격/검색 범위 |
| 초기 규모 | 기존 백엔드/동일 DB, 별도 분산 거래 서비스 없음 | 부하 측정 뒤 인덱스/검색 개선 |

실시간 입찰, 통합 서버 경제, 현금 거래, 유저 간 우편 송금은 초기 범위에 포함하지 않는다.
파티 전리품 교환은 일반 거래의 귀속 검사 우회로 만들지 않고 T6의 별도 권한으로 구현한다.

## 2. 기존 근거와 확장 경계

- [아이템 모델](../Backend/ProjectRpg.Backend/Domain/ItemModels.cs): 안정 ID, 소유자, 위치,
  Revision, 귀속/만료/사용자 잠금과 Trade/Auction 위치가 존재한다. 위치 enum만으로 거래가 구현된 것은 아니다.
- [아이템 계약](../Backend/ITEM_API_V2.md): CAS, 위치 유일성, 다중 변경/영수증 원자 저장을 재사용한다.
- [재화 계약](../Backend/ECONOMY_API.md): Account/Roster/Character 지갑 범위와 잔액 상한을 존중한다.
  일부 보상 설명은 과거 우편 우선 흐름이며 현재 배달 정책은 아래 최신 계약을 우선한다.
- [보상 배달](DUNGEON_REWARD_INVENTORY_FIRST.md), [우편](REWARD_MAIL.md): 가방 우선·초과분 우편,
  기존 우편은 아이템 첨부 중심이다. 판매대금을 기존 우편 기능으로 처리할 수 있다고 가정하지 않는다.
- PostgresItemRepository.CommitInTransactionAsync와 PostgresEconomyRepository.CommitBatchInTransactionAsync는
  외부 트랜잭션 참여 경계가 있다. 던전 문맥 권한을 거래에 그대로 재사용하지 말고 T2에서 공통 저장 연산을 분리한다.
- UE 인벤토리 플러그인 이동과 독립적으로 Backend/Domain/Trading에서 시작한다.
  UE 연결은 당시 최신 플러그인 계약/호출자를 다시 확인한 후 예약한다.

## 3. 책임과 호출

| 구성 | 책임 |
|---|---|
| UE ViewModel/화면 | 제안 표시·명령 제출·결과 확인 중 표시·확정 데이터 새로고침 |
| Trade application | 인증된 두 참여자, 로비/제재/세션 검사, 동의와 예약의 수명 |
| Auction application | 등록·검색·구매·취소·만료 및 정산 수령 |
| Trading domain | 정의별 거래 정책, 제안 버전, 준비/확인 상태 전이, 변경 계획 |
| Asset transaction store | 예약·아이템·지갑·수령 대기금·영수증의 단일 원자 저장 |

UI는 소유자 변경 후 Record나 잔액 delta를 제출하지 않는다. API는 본인 제안/확인/구매 같은 의도만 받는다.
인증 계정에서 캐릭터 소유권을 조회하며, 상대방의 확인을 대신 제출할 수 없다.
일반 아이템/재화 commit의 기존 게임 서버 전용 권한은 완화하지 않는다.
같은 프로세스 안의 역할 분리이며 역할마다 별도 서버를 배포하지 않는다.

## 4. 직거래 상태와 자산 예약

`Invited → Negotiating → 양측 Ready → 양측 Confirm → 원자 교환/Completed`

- Session Revision은 모든 변경의 CAS 기준이다. OfferRevision은 어느 쪽이든 제안을 수정할 때 증가한다.
- 초대는 지정된 상대만 수락한다. 본인 계정의 부캐와 거래하지 않으며 제안은 본인 측만 바꾼다.
- 최초 양측 제안은 비어 있다. 양쪽 모두 빈 거래는 Ready할 수 없지만 한쪽만 자산을 주는 증여는 허용한다.
- 제안은 아이템 ID/예상 Revision/수량과 재화 금액이다. T1은 한쪽 최대 8개, 중복 ID/음수 금액을 거절한다.
  이는 제안 상한이며 분할/병합 후 DB mutation 수 제한과 동일하지 않다. T2는 최대 변경 수를 별도 산정한다.
- 제안 수정은 양측 Ready/Confirm를 해제하고 OfferRevision을 증가시킨다. 이전 버전의 확인은 거절한다.
- 준비 철회는 양측 Ready/Confirm와 예약을 해제한다. 내용은 유지하므로 OfferRevision은 같고 Session Revision이 증가한다.
- Ready는 해당 자산의 DB 예약과 함께 저장한다. Confirm는 양측 Ready와 같은 OfferRevision을 요구한다.
- 마지막 Confirm의 도메인 결과 `Agreed`는 양측 동의만 의미한다. 실제 완료 영수증이 아니다.
  T2는 마지막 동의·재검증·자산 이동·Completed 영수증을 한 트랜잭션에 확정하며 Agreed만 따로 성공 저장하지 않는다.
- 직거래 아이템은 원래 가방 칸에 남겨두고 예약한다. 사용자 보호 잠금 IsLocked와 거래 예약은 별개다.
- 아이템은 초기에는 스택 전체에 독점 예약을 걸고, 제안 수량만 최종 분할한다. 재화는 실제 지갑 소유 단위로 금액을 예약한다.
- 사용 가능 잔액은 실제 잔액에서 활성 예약 합계를 뺀 값이다. 본 거래 확정 시 자신의 예약을 인식하여 이중 차감하지 않는다.
- 소비/분해/강화/장착/슬롯 이동/다른 등록/운영 회수와 모든 재화 지출도 같은 예약 규칙을 따른다.
  모든 쓰기 경로에 연결되기 전에는 거래 API를 공개하지 않는다.
- 제안 수정/취소/만료는 상태 변경과 예약 해제를 함께 저장한다. DB 잠금은 명령 처리 동안만 유지한다.
- Ready 유지 중 아이템 자연 만료, 계정 제재, 던전 입장 경합은 최종 확정 때 다시 검사한다.
  거래와 입장 잠금 순서를 기존 계정/캐릭터/리스 경계와 통합한다. UI의 로비 표시만 신뢰하지 않는다.

## 5. 원자 저장·복구 계약

추가 저장 개념: trade_sessions/offers, 자산 예약, auction_listings, seller_payables, trading_receipts.
T2a에서 자산 예약은 v8의 `trade_asset_reservations`와 `trade_reserved_items`로 구현했다.
PostgreSQL 세션 동의/실제 교환 영수증은 v10의 `trade_sessions`/`trade_session_receipts`로 구현했다. 경매장 테이블은 후속이다.

1. 인증/소유 범위를 확인한 후 요청 ID와 전체 명령 지문으로 기존 영수증을 찾는다.
2. 거래/판매글과 관련 계정·캐릭터·리스·아이템 소유자·지갑을 일관된 순서로 잠근다.
   기존 쓰기 경로의 순서와 맞춰야 하며 새 기능만 임의로 정한 순서로 잠그지 않는다.
3. 현재 상태/제안 버전/쌍방 동의/예약/소유/리비전/귀속/만료/잔액/한도를 재검사한다.
4. 교환 후 가방을 계획한다. 나가는 물품이 비우는 칸을 고려한다. 초기 직거래는 수령 공간 부족 시
   전부 거절하고 준비/예약을 해제한다. 거래 수령을 몰래 우편으로 바꾸지 않는다.
5. 양측 아이템·재화와 수수료·예약 해제·완료 상태·영수증을 같은 DB 트랜잭션에 확정한다.
6. DB 커밋 뒤 화면/UE 캐시를 갱신한다. 알림 유실은 지급 유실이 아니며 재조회로 복구한다.

아이템 통째 이전은 ID/옵션을 보존한다. 분할은 새 ID와 출처 연결을 영수증에 저장하고,
병합은 정의 버전·귀속·옵션·만료 등 기존 스택 호환성을 지키며 소멸 ID를 tombstone으로 남긴다.
재화는 checked 정수 연산과 최소/최대 잔액 검사를 사용한다. 수수료를 제외한 총재화와 총수량 보존을 검증한다.

요청 ID는 재전송에도 유지하고 다른 내용 재사용은 충돌로 처리한다. Session Revision과 영수증은 서로 대체하지 않는다.
응답 타임아웃에는 `결과 확인 중`을 표시하고 같은 요청/거래를 조회한다. 임의 환불/다른 ID 재지급을 하지 않는다.
프로세스 재시작 후 DB에서 상태/예약/영수증을 복원한다. 만료 작업도 정상 명령과 같은 잠금/트랜잭션 경계를 사용한다.
재시도 가능한 DB 경합은 같은 명령으로 제한 재시도하고, 이미 커밋됐는지 불확실하면 영수증으로 판별한다.

## 6. 정가 경매장

- 등록: 서버 정의/귀속/가격/기간/수량 검사 후 물품을 Auction 보관 위치로 이동하고 판매글과 함께 저장한다.
- 구매: 판매글 Active/미만료와 본인 계정 구매 금지를 검사하고, 결제·구매자 물품 귀속·판매 대기금·수수료·Sold를 함께 저장한다.
- 구매/취소/만료는 같은 판매글을 잠가 하나만 성립한다. 검색 결과는 참고이며 구매 시 가격/버전을 재검사한다.
- 구매품/취소품은 가방 우선·초과분 우편으로 전달한다. 우편 누적·기존 500개 조회 한도를 처리하기 전 무제한 등록하지 않는다.
- 판매대금은 별도 수령 대기금이다. 수령 가능한 잔액 범위에서 대기금 차감+입금을 원자 처리한다.
  오프라인/잔액 상한 때문에 확정된 판매나 환불을 잃지 않는다.
- 초기에는 부분 구매/가격 수정 없이 등록 단위 전체 구매, 가격 수정은 취소 후 재등록한다.
- 검색은 정렬 키+ID 기반 페이지네이션과 제한된 필터를 제공한다. 거래 이력/상대 계정의 비공개 정보는 공개하지 않는다.
- 경매장 수수료는 편의 기능 이용료로 시작하는 제안이다. 직거래 무료 여부와 경제 전체 재화 회수 정책은 출시 결정 항목이다.

## 7. 파티 전리품 제한 교환

T6에서 보상 생성 시 확정한 eligible character/account 목록, 원래 획득자, 던전/정산 ID,
교환 기한과 장착/강화 후 자격 소멸 규칙을 저장한다. 현재 파티만 검사하거나 문자열 태그로 귀속을 우회하지 않는다.
일반 거래/경매 정책은 기존 CharacterBound/AccountBound를 계속 거절한다.
핵심 장비 정책이 확정되고 출처 증거가 영속화되기 전에는 이 예외를 켜지 않는다.

## 8. 단계별 구현과 종료 기준

| 단계 | 구현 범위 | 완료 기준 |
|---|---|---|
| T0 | 본 문서/조율 기록 | 현재 호출·계약 확인, 정책 기본값과 미결 분리 |
| T1 | 서버 정의별 허용 정책, 불변 제안, 양측 동의 상태 전이 | 실제 Backend 빌드와 정책/위조 참여자/오래된 버전/변경 시 동의 해제/만료 회귀 |
| T2a | Memory/PG 자산 예약·해제·만료와 기존 변이/지출 차단 | 실제 PG 병렬 예약/지출/아이템 변경·취소 봉인·중간 실패 롤백·저장소 재생성 |
| T2b | 교환 계획(11절)·PostgreSQL 원자 저장(12절)·Memory 원자 저장/내부 DI(13절) 완료 | 실제 PG 양측 교환/취소·입장 경합, 주입 실패 전체 롤백, 재시작/응답 유실 복구; Memory 동등 계약 |
| T3 | 인증된 직거래 API/조회/만료 처리 구현(14절), 기본 비활성 | 실제 HTTP 두 계정·세 번째 계정 거절·요청 충돌·응답 유실·재시작, 제한/영수증 감사 |
| T4 | 상세 API·UE 수명/조회/동의·가방 기반 제안 편집·상대 검색/선택·초대·완료 자산 조회/로비 Projection 반영 구현(15~24절) | 실제 두 클라이언트 제안·준비·확정·취소·재접속, 기존 인벤토리 명령과 충돌 검사 |
| T5 | 경매장 등록/검색/구매/취소/만료/대금 수령/API/UI | 동시 구매 1명 성공·취소 경합·오프라인 판매·포화/잔액 상한·재시작 실연결 |
| T6 | 파티 전리품 자격/제한 교환 | 획득 당시 참여자만 허용·시간/장착/강화/재이전 규칙·정산 출처 보존 |

각 단계는 구현→범위에 맞는 검증→자기 임시 정리→기능별 커밋/푸시→원격 해시 확인 순서로 끝낸다.
T1은 보안/DB 거래 완성이 아니다. T2/T3 전에는 기능 노출·잔액 변경·새 귀속 정책 적용을 하지 않는다.
Memory 테스트를 PG 동시성 증거로, 도메인 테스트를 실제 HTTP/UE 증거로 보고하지 않는다.

## 9. 현재 진행과 재개 지점

- T0/T1과 T2a 구현·검증 완료. T1에서 서버 허용 목록·아이템 소유/상태/귀속/수량 검사, 불변 제안,
  초대 수락·준비/철회·양측 확인·제안 변경 시 동의 해제·취소/만료를 구현했다.
  T2a는 10절, 교환 계획은 11절, PostgreSQL 원자 저장은 12절, Memory 동등 저장과 내부 DI는 13절,
  인증 application/API·초대 제한·만료 작업은 14절에 기록한다. 실제 콘텐츠 허용과 UE 화면은 후속이다.
- T1 당시 게시 Backend 96081fe7+본인 거래 코드의 Release 빌드 경고0/오류0,
  도메인 6그룹/105 assertion 통과. 첫 실행의 잘못된 귀속 enum 기대 오류 코드를 기존
  ItemRecordRules의 invalid_trade_item으로 보정했으며 제품 검증을 완화하지 않았다.
  러너의 Windows PowerShell stderr 처리는 종료 코드/전체 실패 로그를 보존하도록 수정했다.
- 이 단계에서는 도메인만 검증했다.

  로컬 근거: Saved/BuildChecks/TradingFoundation-20261106/e45fa8a8542f412aae4635bd6ad50d59/Result.json.
- T1 경로: Backend/ProjectRpg.Backend/Domain/Trading, Backend/ProjectRpg.Backend.TradingTests.
- 검증: `powershell -NoProfile -File Scripts/Tests/Run-TradingTests.ps1`.
  게시된 Backend 사본에 자기 거래 코드만 덧씌워 빌드하며 Temp는 finally 폐기한다.
- T4의 참여자 전용 상세 물품 미리보기 API는 15절까지 구현했다. 다음은 UE 표시/거래 화면 연결이다. T3 API는 기본 비활성이며 실제 콘텐츠 허용 목록은 비어 있다.
  출시 허용 정책·초대 상대 선택/차단·거리 또는 같은 방 조건과 최신 조율 표의 UE 담당 범위를 재확인한다.

## 10. T2a 자산 예약 저장·소비 차단 (2026-11-06)

### 구현과 불변식

- 내부 `ITradeReservationRepository`의 Reserve/Release/Find와 Memory/PG 구현을 추가했다.
  `ReservationId`는 한 참여자의 한 제안 세대를 나타내며 같은 ID의 내용 변경은 충돌이다.
  ID/TradeId/OfferRevision/참여자/통화/정렬된 아이템 ID·revision·수량/금액/UTC 만료를 지문에 포함한다.
- Reserve는 서버 정의 정책·현재 아이템/지갑을 검사한 뒤 아이템 전체 스택과 해당 금액을 함께 예약한다.
  한 캐릭터의 활성 예약은 하나이며 Account/Roster/Character 실제 지갑 범위별로 금액을 합산한다.
  예약 자체는 소유권·아이템 리비전·실제 잔액·사용자 잠금을 바꾸지 않는다.
- Release는 예약과 무관하게 새로운 아이템/금액 지급을 하지 않는다. 먼저 도착한 취소도 Released 기록으로
  봉인하므로 늦은 Reserve나 동일 ID 재시도는 예약을 되살리지 못한다. 해제/만료 뒤 새 제안은 새 ID를 사용한다.
- Memory는 기존 item/economy와 같은 InMemoryTransactionGate를 강제한다. PostgreSQL은
  캐릭터 KEY SHARE → 예약 ID advisory → 아이템 owner advisory → 재화 정의 SHARE/지갑 UPDATE → 아이템 행 순서다.
  기존 보상 정산이 owner를 지갑보다 먼저 잠그므로 이 순서를 따른다. 캐릭터 KEY SHARE는 이후 FK 검사와
  장비의 character→owner 잠금 순서가 역전되지 않게 먼저 취득한다.
- PG의 활성 판정은 잠금 이후 `clock_timestamp()`, Memory는 공유 gate의 서버 TimeProvider를 사용한다.
  외부 명령의 committedAt을 미래로 바꿔도 예약을 우회하지 못한다. 만료 작업이 지연되어도 만료된 예약은 소비를 막지 않는다.
- 기존 확정 아이템/재화 영수증 재생은 예약보다 먼저 처리한다. 이미 끝난 명령을 재실행하거나
  새 예약 때문에 과거 성공을 실패로 바꾸지 않는다.
- 새 예약 생성/해제에는 DB 트랜잭션을 사용한다. 임의 Operation 이름이나 ReservationId 문자열을
  일반 Commit에 넣어도 예약 우회 권한은 생기지 않는다.

### 현재 연결한 쓰기 경로

| 경로 | 공통 검사/현재 동작 |
|---|---|
| 일반 아이템 Commit, 우편 수령/소비/이동/장착 | Memory CommitCore와 PG 일반 Commit에서 예약된 ID의 변이 전체 거절(기존 ValidationFailed) |
| 제작/분해/강화/이전, 픽업, 운영 보상 | 기존 Memory 공통 Commit 및 PG CommitInTransactionAsync의 같은 검사 사용 |
| 캐릭터 시작 장비 | 서버가 새 ID만 생성하는 기존 직접 삽입; 기존 예약 아이템 변경 경로 없음 |
| 단일/배치 재화 변경과 정산 내부 배치 | 현재 실제 잔액-활성 예약까지만 지출 가능(기존 InsufficientBalance), 배치 실패 시 전체 롤백 |
| 던전 보상 스택 합치기 | 예약 스택은 병합 후보에서 제외하지만 원래 칸은 점유 상태 유지; 가방 포화 시 기존 우편 정책 유지 |

v1~v7 SQL은 수정하지 않고 `0008_trade_reservations.sql`을 카탈로그와 배포 출력에 추가했다.
운영 DB 적용/서비스 재배포는 수행하지 않았다. 이 코드의 운영 기동에는 정식 마이그레이션 경로로 v8이 필요하다.

### 확인한 범위

- 최종 dbe7e392+본인 사본 Release 빌드 경고0/오류0, T1 105 / 예약 Memory 69 / 실제 PostgreSQL 81 assertion 통과.
- PG v7→v8만 적용·반복 적용0·기존 캐릭터 보존, 동일 요청 경합·아이템/지출 경합·취소 봉인,
  계정/원정대 부캐 지갑, 미래 committedAt 거절, 중간 삽입 실패 전체 롤백, 새 연결 풀의 복원,
  실제 지갑 행 잠금 대기 중 만료, 가방 포화 우편/확정 보상 재생을 확인했다.
- 기존 제작/분해 Memory·PG와 보상 Memory/실제 bearer HTTP·PG 28그룹 통과.
  이후 변경은 Memory 외부 소유 아이템의 오류를 PG와 같은 NotFound로 통일한 부분과 신규 검사뿐이며,
  이 변경과 포화 경계는 최종 예약 집중 검사에서 재검증했다. 기존 공통 저장소/계획/스키마 SHA는 동일하다.
- 첫 확대 실행은 Docker 초기화용 임시 소켓 서버의 기동 완료 오인으로 중단됐다.
  TCP 기동 확인으로 러너를 수정한 뒤 통과했다.

  잔여 Temp·자기 DB·정리 예외0. 작은 명령/해시/로그만 유지하며 폐기 사본의 재실행 가능성을 주장하지 않는다.
- 최종 proof: Saved/BuildChecks/TradeReservations-20261106/4ccd0490566f49cbbe2fe12e7e53495d/Result.json.
  기존 기능 회귀 proof: 같은 루트/571cad88886a42809c992c2d2cb3c171/Result.json.
- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradeReservationTests.ps1`.
  `-SkipRegression`은 거래 집중 검사만 실행하며 기존 제작/보상 재검증으로 보고하지 않는다.

### T2b 인계 조건

T2a 당시에는 단독 예약 저장만 구현했다. PostgreSQL의 T1 Ready와 동일 트랜잭션 저장, 양측 자산 이전,
완료 영수증과 제재/던전 입장 재검사는 이후 12절에서 연결했다. 현재 public HTTP/UE 거래 노출은 없고
DI의 실제 물품 허용 목록도 비어 있다. T2b/T3는 인증/로비/제재/서버 TTL과 실제 콘텐츠 허용 목록을 연결해야 한다.

T2b에서는 단독 ReserveAsync를 두 번 호출해 원자 교환으로 간주하지 않는다. 동일 connection/transaction에 참여하는
내부 예약 연산과 상태 CAS를 추가하고, Memory도 예약 사전까지 포함한 snapshot/rollback을 사용한다.
완료 영수증과 해제는 함께 저장하여 중간 Release 때문에 예약 자산을 먼저 소비하는 틈이 없게 해야 한다.
기존 원정대/계정 지갑과 owner 잠금 순서를 유지하며 참여자 2명의 키를 정렬하고, lease 경합은 기존 NOWAIT 계약을 검토한다.

## 11. T2b 양측 교환 계산기 (2026-11-06)

당시 운영툴 서비스 제어 담당이 공통 입장/계정 잠금과 마이그레이션 카탈로그·Backend csproj를 수정 중이었으므로,
저장소 통합에 필요한 순수 `TradeExchangePlanner`를 독립적으로 구현했다. T2b 전체 완료는 아니다.

### 입력과 계산 결과

- 서버가 같은 트랜잭션 안에서 로드한 양측 전체 가방(각 80칸), 실제 범위의 지갑과 다른 거래의 예약 합계/아이템 ID,
  마지막 Confirm으로 만든 Agreed, 양측의 실제 활성 예약을 받는다. 플레이어가 제출할 DTO가 아니다.
- 동의/만료·예약 지문/참여자/제안 세대/내용/통화/실제 지갑을 대조하고, 제안 아이템의 소유·리비전·귀속·잠금·만료를 재검사한다.
  재화는 Account/Roster/Character의 실제 소유자를 사용하며, 차액이 0이어도 양측 제시 금액 전체가 다른 예약을 제외하고 충당되어야 한다.
- 양쪽에서 나가는 물품을 먼저 제거한 뒤 도착분을 계산한다. 전체 가방 맞교환은 나가는 칸을 재사용하며,
  공간이 부족하면 계획 전체를 거절한다. 우편으로 우회하거나 입력 상태를 수정하지 않는다.
- 통째 이전은 기존 ID/seed/옵션을 유지한다. 부분 이전은 원본 수량을 줄이고 trade ID·offer revision·원본 ID로 결정한
  새 ID와 분할 출처/수량을 결과에 남긴다. 같은 입력 재시도는 같은 결과를 만든다.
- 병합은 정의/버전·귀속·내구도·만료·seed·태그·옵션이 같고 성장 상태가 없는 스택만 허용한다.
  보호 잠금·다른 예약·자기 측 부분 출고 잔여 스택·증가할 수 없는 리비전은 병합 대상에서 제외한다.
  먼저 도착한 호환 스택에도 병합할 수 있으며 완전히 합쳐진 원본/분할 ID는 Consumed tombstone을 생성한다.
- 아이템 변경은 expected revision을 그대로 보존한 읽기 전용 스냅샷, 재화 변경은 실제 소유자별 이전/이후 잔액과 expected revision이다.
  정수 overflow·잔액 상한을 거절한다. 가방 160개와 신규 분할 최대 16개를 포함한 내부 계획 상한은 176개다.
  공용 아이템 API의 16개 제한을 완화하거나 DungeonReward 명령으로 위장하지 않았다.

### 검증과 저장소 인계

- 게시9a991435+본인 명시 입력 사본 Release 빌드 경고0/오류0. 교환 6그룹 8,985 assertion,
  T1 105·기존 Memory 예약69 통과. 고정 난수 80회 양측 최대8개 제안의 수량/CAS/슬롯 유일성/입력 순서 독립성을 포함한다.
  실제 Memory 예약 저장소가 만든 예약 지문·소유자 호환과 계산 시 잔액/예약 불변도 확인했다.
- 첫 실행은 검사 fixture의 캐릭터 이름 중복으로 마지막 Memory 연동 그룹에서 실패해 이름을 구분했다.
  마지막 한 칸의 다중 도착 스택 병합 경계도 보완하여 재검증했다.

- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradeExchangePlanTests.ps1`.
  근거: Saved/BuildChecks/TradeExchangePlan-20261106/3c1b802fcf9b45eb90170735fbe2a4cd/Result.json.
- 계획은 자산 이전/인증 성공/완료 영수증이 아니다. 이 단계에 DB migration, 저장소 write 연결, HTTP/UE 노출은 없다.
  다음 저장소는 운영툴의 계정/서비스/입장 잠금 인계를 확인하고, 전체 입력을 같은 잠금/트랜잭션에서 읽어야 한다.
  분할 ID는 두 가방 밖의 기록까지 전역 충돌 검사하고, 최대176개 CAS·교환 후 슬롯 유일성을 한 번에 적용해야 한다.
  가방이 꽉 찬 맞교환은 중간 쓰기 순서의 슬롯 UNIQUE 충돌도 처리해야 한다.
  최종 동의·계획 적용·예약 해제·완료 영수증을 함께 저장하고, 용량/정책 거절은 준비 철회/예약 해제와 함께 저장한다.
  다른 예약 합계에서 이 거래를 정확히 제외해야 하며 내부 전용 저장 경계 외에는 예약 우회를 허용하지 않는다.
  이 인계의 PostgreSQL 통합과 동시 확정/취소/입장·롤백·재시작 검증은 아래 12절에서 수행했다.

## 12. PostgreSQL 동의·예약·자산 교환 원자 저장 (2026-11-06)

운영툴 서비스 제어 9c8e4022 인계 후 `ITradeSessionRepository`와 `PostgresTradeSessionRepository`를 구현했다.
이 단계에서는 내부 포트를 DI/HTTP/UE에 공개하지 않았다. 이후 13절에서 Memory 구현과 내부 DI를 연결했다.
Actor는 이후 application이 인증 결과에서 만들어야 하며, Expire는 서버 만료 작업 전용이다.

### 저장과 수명

- 새 v10 `trade_sessions`/`trade_session_receipts`를 배포 카탈로그에 추가했다. 기존 v1~v9 SQL은 변경하지 않았다.
  운영 DB migration/서비스 재배포는 수행하지 않았으며 새 백엔드 배포에는 정식 v10 적용이 필요하다.
- 초대 생성 시 서버 DB 시간 기준 5분 TTL과 캐릭터당 활성 거래 1개를 적용한다. 요청 ID와 전체 명령 지문으로
  정확한 결과를 재생하고, 같은 요청 ID의 다른 내용은 충돌로 거절한다. 세 번째 참여자 조회/명령은 거절한다.
- 초대 수락·제안 변경·Ready·철회·Confirm·취소·만료를 저장한다. Ready와 자산 예약은 같은 트랜잭션이고,
  수정/철회/취소/만료는 양측 동의 상태와 예약을 함께 갱신한다. 상태 CAS가 오래된 명령은 새 동의를 철회하지 않는다.
- 마지막 Confirm은 교환 계산 결과를 재검사하고 아이템/재화·예약 해제·Completed·명령 영수증을 함께 저장한다.
  Agreed만 따로 커밋하지 않는다. 결과의 Exchange는 expected revision을 담은 감사용 계획이며 실제 아이템/지갑은
  그 리비전에서 1 증가한다. 호출자는 완료 후 권위 인벤토리/지갑을 다시 조회해야 한다.
- 양측 전체 가방을 잠그고 신규 분할 ID를 전역 검사한다. 바뀌는 기존 아이템을 트랜잭션 내부 Terminal 상태로
  잠시 옮겨 슬롯 UNIQUE를 유지한 채 꽉 찬 가방 맞교환을 저장한다. 모든 CAS 확인 후 최종 위치/수량을 기록한다.
- Ready/Confirm의 용량·잔액·예약·정책·접근 거절은 savepoint로 해당 시도를 되돌린 뒤 준비 철회/양측 예약 해제와
  거절 영수증을 함께 저장한다. SQL/접속/취소 예외는 전체 트랜잭션을 롤백하며 동일 요청으로 재시도한다.

### 공통 잠금과 접근 경계

잠금 순서는 서비스 공유 gate → 정렬한 양측 account gate → 요청 ID → 거래 ID → 정렬한 character KEY SHARE →
예약 ID → 기존 정렬 규칙의 양측 item owner → 재화 정의 SHARE/정렬 지갑 → 아이템 행이다.
서비스 Open/계정 제재/활성 character lease를 DB 서버 시간으로 재검사한다. 기존 입장 경로가 같은 계정 gate를
사용하므로 입장 트랜잭션 뒤에 대기한 확정은 커밋된 리스를 보고 거절한다. 잠금 대기 후 거래 만료도 다시 확인한다.
이미 확정된 영수증 재생과 취소/철회는 Drain/제재 중에도 가능하다. 이것이 HTTP 인증 생략을 허용하지는 않는다.
만료는 조회만으로 자동 저장하지 않으며 Expire 명령 또는 다음 변경 명령에서 원자적으로 닫는다.

### 검증과 후속

- 게시 d546e392+본인 명시 overlay 사본 Release 빌드 경고0/오류0. 실제 PG 세션 5그룹318 assertion,
  별도 dotnet 프로세스 재시작/동일 영수증 재생4, 기존 T1 105·계획8985·예약 Memory69/PG81 통과.
  v9→v10/반복 적용0/기존 캐릭터 보존, 가방 맞교환, 분할/병합, Ready 저장 실패 및 마지막 영수증 실패의 전체 롤백,
  요청 재전송/ID 충돌·외부 조회 거절·제안 수정/준비 철회/취소/만료·공간 부족·제재/Drain을 확인했다.
- 동시 Ready 1예약, 최종 Confirm/Cancel 1승자, 계정 잠금 대기 후 리스 관찰, 실제 GameRepository 입장 후 교환 거절,
  계정 잠금 대기 중 만료를 확인했다. 계정 잠금 경합 검사는 사설 TX로 동일 gate/리스 SQL을 사용했고,
  실제 입장 저장소 검사는 별도로 실행했다. HTTP/UE/다중 PC 거래 검증과 구분한다.
- 초기 DB 복원에서 ReadOnlyCollection 역직렬화 실패를 고쳐 IReadOnlyList 계약/읽기 전용 생성 결과를 사용한다.
  첫 맞교환 fixture는 호환 스택 병합으로 ID가 소멸했으므로 양측 seed를 구분해 슬롯 교환 자체를 검증했다.
  검사를 약화하지 않고 병합은 별도 실제 DB 사례로 유지했다.
- 마이그레이션 패키지의 v9 고정 기대를 v10으로 갱신하고 마이그레이션 순수/실제 배포 명령 검사7개를 별도 실행했다.
- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradeSessionTests.ps1`.
  `-MigrationOnly`는 패키지/배포 명령 검사만 실행한다. 전체 근거는 Saved/BuildChecks/TradeSession-20261106/2cb5fefd78544f8b8ffc4f252f5b1195/Result.json,
  마이그레이션 후속은 같은 루트/ca99daba959341e6afa18126feb6c378/Result.json. 작은 로그/해시만 보존한다.
- 당시 후속이었던 Memory의 동일 세션/예약/자산 rollback과 서비스/계정/리스 직렬화·내부 DI는 13절에서 구현했다.
  인증 application·서버 초대 제한·만료 worker/API, 실제 거래 허용 콘텐츠와 UE 화면은 남아 있다. API나 기본 허용 목록은 열지 않았다.

## 13. Memory 원자 거래와 공통 저장소 계약 (2026-11-06)

`InMemoryTradeSessionRepository`를 구현하고 Memory/PostgreSQL 모두 `ITradeSessionRepository`로 내부 DI에 등록했다.
명령 검증·참여자 판정·요청 지문·준비 예약 ID는 `TradeSessionRules`를 공유한다. HTTP/UE 호출은 아직 없다.

### 저장·잠금·롤백

- Memory는 실제 게임 저장소의 dungeon gate → 기존 item/economy 공통 transaction gate 순서로 실행한다.
  생성 시 게임/아이템/재화 저장소의 gate 일치를 강제하고, 기존 입장·서비스 Drain·계정 제재와 같은 경계에서 접근을 재검사한다.
  이 경계 안에서는 동기적으로 끝나는 구체 Memory 저장소만 호출하며 외부 I/O나 await를 넣지 않는다.
- 초대/수락/제안/준비/확정/철회/취소/만료에 PG와 같은 5분 TTL·캐릭터당 활성 거래 1개·상태 CAS·요청 재생을 적용한다.
  세션/영수증을 직렬화해 보관하므로 반환 결과 수정이 저장 상태를 바꾸지 않는다. 같은 gate로 저장소를 재생성해도 재생 가능하지만,
  Memory 데이터는 프로세스 종료 시 사라진다. 프로세스 재시작 복구는 PostgreSQL의 별도 검증이다.
- 마지막 확정은 전체 가방과 최신 지갑/다른 예약을 읽고 교환 계산 후 아이템·재화·예약 해제·완료·영수증을 한 번에 반영한다.
  내부 전용 적용은 전역 아이템 ID/CAS·최종 슬롯 유일성·재화 상한을 다시 확인한다. 꽉 찬 양측 가방의 맞교환과 분할/병합을 지원한다.
- 아이템/재화와 각각의 기존 영수증·거래 예약·세션·명령 영수증을 함께 snapshot/복원한다. Ready/Confirm의 정책/접근 거절은
  해당 시도만 되돌리고 양측 준비/예약 해제와 거절 영수증을 저장한다. 취소 예외나 예기치 않은 실패는 전체 명령을 롤백해 같은 요청으로 재시도한다.
- Memory 지갑에 저장됐던 재화 정의가 오래되어 변경된 잔액 상한을 놓치는 문제도 수정했다. 지갑 조회 시 현재 정의를 사용하고,
  교환 적용 시 다시 검사한다. 일반 아이템/재화 명령의 예약 차단은 유지한다.

### 검증·정리·다음 연결

- 게시 e93a4e1d와 본인 명시 overlay의 분리 Release 빌드 두 개 모두 경고0/오류0. Memory 세션 6그룹320 assertion,
  실제 PostgreSQL 세션 5그룹320·별도 프로세스 영수증 재생4, 양쪽에 동일한 공통 세션 계약을 실행했다.
  요청 재생/CAS/소유권/반환 결과 격리, 동시 Ready·확정/취소, 실제 게임 저장소 입장 경합, Drain/제재/만료,
  꽉 찬 가방 맞교환·분할/병합·상한 변경·중간 실패/취소 전체 롤백을 확인했다.
- 기존 T1 105·교환 계획8985·예약 Memory69/PG81, 제작 Memory9그룹·보상 Memory7그룹도 통과했다.
  제작/보상 검사는 실제 bearer HTTP를 포함하며 거래 HTTP 검증은 아니다. 검증 후 제품/검사 소스11개의 해시가 동일하다.
- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradeMemorySessionTests.ps1` (dotnet·Docker·Node 필요).
  근거는 Saved/BuildChecks/TradeMemorySession-20261106/4ac60af9cfbd4654a789b7b0745aad00/의 Result.json·CleanupRecovery.json·CompletionAudit.json이다.
  최초 러너 결과는 모든 동작 검사를 통과한 뒤 Windows 긴 경로 정리에서 실패했다. 전용 정리 함수를 보완해 남은 실제 경로를 삭제했고,
  자기 DB/프로세스/Temp 잔여와 정리 예외는0, 작은 로그/해시만 남긴다. 폐기한 바이너리는 재실행 가능한 증거로 취급하지 않는다.
- 당시 후속이던 인증 application/API·초대 제한·서버 만료 작업은 14절에서 구현했다.
  운영 거래 허용 목록은 계속 비어 있으며 실제 콘텐츠 허용·UE 화면·다중 PC 거래 검증은 후속이다.

## 14. 인증된 직거래 API·초대 제한·서버 만료 (2026-11-07)

실제 Player bearer와 캐릭터 소유권으로 Actor를 만들고 상대 캐릭터의 계정은 저장소에서 조회한다.
관리자/게임 서버 토큰으로 플레이어 거래를 대신 실행할 수 없다. 계정 ID·재화 종류·만료 시간·예약 ID·교환 후 Record는 요청으로 받지 않는다.
기존 일반 아이템 commit의 게임 서버 전용 권한은 유지한다.

### 활성화와 조회

- `Trading:Enabled` 기본값은 false, `Trading:CurrencyCode` 기본값은 `Gold`다. 잘못된 재화 코드 설정은 기동 시 거절한다.
  이 변경은 설정/운영 DB/실행 중 백엔드를 활성화하거나 재배포하지 않았다. 기존 아이템 허용 목록도 비어 있다.
- 비활성 상태에서도 인증된 본인 조회·취소·준비 철회와 서버 만료 작업은 가능하다. 나머지 명령은 404 `trading_disabled`다.
  금전만 주는 거래도 활성화 설정의 영향을 받는다. 활성화 여부는 기동 시 읽으며 변경 시 프로세스 재기동이 필요하다.
- 기본 경로는 `/api/characters/{characterId}/trades`다. GET은 미완료·미만료인 본인 진행 거래를 `{ session }`으로 반환하며 없으면 null이다.
  초대받은 캐릭터도 이 경로로 초대를 발견한다. GET `/{tradeId}`는 완료/취소/만료된 거래도 참여자에게 반환한다.
  제삼자의 거래와 없는 거래는 동일한 404다. 소유하지 않은 캐릭터 경로는 403이며 응답은 `no-store`다.
- 응답은 양측 캐릭터 ID·제안·준비/확인·버전·만료·완료 상태다. 계정 ID·예약 ID·지갑 소유자·내부 교환 계획은 노출하지 않는다.
  완료 시 상태 문자열은 `Completed`다. 기존 명령 응답의 제안 물품은 ID/수량/예상 버전이며 상세 미리보기는 15절의 별도 GET으로 조회한다.
  완료 후 기존 권위 인벤토리/지갑 GET으로 최신 자산을 읽는다.

### 명령과 오류

모든 변경은 POST `/{tradeId}/{action}`이며 클라이언트는 불확정 응답의 `requestId`·`tradeId`·본문을 유지해 재전송한다.
요청/응답의 리비전·재화 금액은 64비트 정밀도를 보존하는 10진 문자열이다. 선행 0·부호·공백·숫자 JSON 타입은 거절한다.

| action | requestId 외 필드 |
|---|---|
| invite | inviteeCharacterId |
| accept / withdraw / cancel | expectedRevision |
| offer | expectedRevision, offer: { items: [{ itemId, expectedRevision, quantity }], currencyAmount } |
| ready / confirm | expectedRevision, expectedOfferRevision |

예를 들어 offer의 재화 20은 `"currencyAmount":"20"`, 리비전 2는 `"expectedRevision":"2"`로 전송한다.
items는 최대 8개이며 quantity는 양의 JSON 정수다. 서버 전용 Expire HTTP 경로는 없다.

- 요청은 JSON 콘텐츠 타입/최대 16KiB/깊이 12를 적용한다. chunked 요청도 읽기 상한을 지킨다.
  알 수 없는 필드·중복 JSON 키·누락 필수값·동작과 맞지 않는 필드는 400, 콘텐츠 타입은 415, 크기 초과는 413이다.
- 성공 및 기존 영수증 재생은 200 `{ requestId, session, rejection, committedAt }`다.
  Ready/Confirm의 저장된 정책/접근 거절은 **409이면서 같은 결과 형식**을 반환한다. 이때 session에는 준비/예약 해제가 반영돼 있으므로
  HTTP 오류라는 이유로 상태를 버리지 않는다. CAS/요청 ID 충돌 등 저장되지 않은 거절은 409 `{ error }`다.
- 서비스 Drain에서 새 초대/수락은 503, 계정 제재에 따른 인증 세션 회수는 기존 401 규칙을 따른다.
  유효한 상대방의 Ready/Confirm에서 제재를 발견하면 409 거절 영수증과 양측 준비 해제를 저장한다.
  취소·조회·기존 영수증 재생은 저장소의 기존 계약을 따른다. 다만 API 비활성/요청 제한은 재전송에도 먼저 적용된다.
- 초대는 보내는 계정당 5회/분, 받는 계정당 10회/분, 그 외 변경은 계정당 120회/분이다.
  부캐·재로그인 토큰도 같은 계정 예산이며 실패/재전송 시도도 소모한다. 429와 `Retry-After: 60` 뒤 같은 요청으로 재시도한다.
  이 제한은 기존 ingress/player 제한에 추가한 **백엔드 프로세스 단위** 보호다. 재시작 시 초기화되며 다중 인스턴스 공용 제한은 아니다.
  초대 차단 목록/거리·같은 방 검사는 아직 없다.

### 만료·검증·후속

- `TradeExpiryWorker`는 API 비활성 여부와 무관하게 기동 시/5초마다 만료 후보를 최대 100개 조회한다.
  Memory는 공유 gate의 서버 시간, PostgreSQL은 DB 시간을 사용한다. 조회는 자산을 바꾸지 않으며 실제 만료는 기존 ExecuteAsync의
  잠금/CAS/영수증/예약 해제 트랜잭션으로 실행한다. 거래 ID와 관측 리비전에서 만든 동일 요청 ID로 여러 worker/재시작의 중복을 처리한다.
  중간 CAS 경합은 다음 조회로, 저장 실패는 다음 sweep으로 재시도한다. 캐릭터 조회는 만료 대기 중인 거래를 진행 거래로 표시하지 않는다.
- 분리 Release 빌드 경고0/오류0. 실제 bearer HTTP에서 Memory209·PostgreSQL213 assertion으로 두 계정 교환/분할·정확한 금액·
  제삼자/관리자/실제 서버 자격 거절·큰/중복/위조 요청·초대/부캐/수신 제한·입장/Drain/제재·취소·동시 만료 worker를 확인했다.
  기존 세션 Memory320/PG320·저장소 별도 프로세스4도 통과했다. 신규 실제 Program 별도 프로세스에서 HTTP 완료 영수증의 정확한 재생과
  등록된 hosted worker의 자동 만료를 5 assertion으로 확인했다. 실제 Steam/UE/다중 PC/운영 배포 검증은 아니다.
- 첫 빌드는 검사 코드의 ItemRecord 수량 접근을 State.Quantity로 수정했다. 후속 자식 프로세스 검사의 DB 연결 실패와
  appsettings의 고정 3000 포트 충돌을 확인하고, 사설 DB 원본 연결값/설정 우선순위와 명시 동적 Kestrel 포트를 보완했다.
  기존 서버/에디터를 종료하지 않았으며 실패 기록도 남겼다. 제품 10개 입력은 검증 시도 사이 동일하다.
- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradeApiTests.ps1`. `-ApiOnly`는 API 검사만,
  `-RestartOnly`는 새 사설 PG의 HTTP 데이터 생성과 실제 Program 재시작 검사를 실행한다.
  최종 PG/Program 근거는 Saved/BuildChecks/TradeApi-20261106/36c58f2d6f814351b90ff9b959868347/Result.json,
  Memory API는 17d3999f67b447298fe379f57fa26e36, 기존 저장소 회귀는 0200fb5c288e47fa99ce3d9368a00e8c의 해당 PASS 로그다.
  앞선 두 전체 결과는 마지막 자식 프로세스 검사 실패를 포함하므로 전체 PASS로 표시하지 않는다.
  종합 근거는 같은 루트의 CompletionAudit.json이며 폐기한 바이너리 해시는 당시 증거다.
- 상세 제안 물품 조회는 15절에서 구현했다. 다음은 실제 거래 허용 정책과 UE 거래 화면/재접속·불확정 요청 복구다.
  경매장/파티 전리품 교환은 각각 T5/T6로 남아 있다.

## 15. 참여자 전용 상세 물품 미리보기 (2026-11-08)

`GET /api/characters/{characterId}/trades/{tradeId}/preview`를 추가했다. 기존 Player bearer/본인 캐릭터 검사를 사용하고
거래 참여자에게만 응답한다. 제삼자의 거래와 없는 거래는 동일한 404, 다른 사람의 캐릭터 경로/관리자 역할은 403이다.
기존 조회처럼 API 신규 거래가 비활성이어도 조회 가능하며 `Cache-Control: no-store`다.

### 응답·개인정보 경계

- 응답은 기존 공개 `session`, 서버 `observedAt`, `isOpen`, `allItemsAvailable`, `initiatorItems`, `inviteeItems`다.
  양측 배열은 각 제안의 itemId·문자열 expectedRevision·quantity와 `availability`/`details`를 담는다.
- `Available` 물품은 정의 type/name/version, instanceTags, statValues, 선택적 equipmentProgression,
  귀속 상태 문자열, 내구도 current/maximum, 선택적 expiresAtUtc를 제공한다. 수량은 전체 보유량 대신 **제안한 수량**이다.
  정의의 로컬 표시 이름/아이콘/기본 능력치와 결합할 수 있지만 이 API가 로컬 콘텐츠를 배포하거나 표시명을 만들어주지는 않는다.
- ItemRecord 자체를 직렬화하지 않는다. 계정/소유자·컨테이너/슬롯·생성 출처·생성 난수 seed·예약 ID·지갑/내부 교환 계획은 숨긴다.
  instanceTags와 statValues는 서버 물품의 게임플레이 속성으로 공개하며 운영용 비밀정보를 이 필드에 넣지 않는다.
- 현재 물품이 해당 제안자의 가방에 있고 **제안의 정확한 리비전**과 일치할 때만 기존 거래 정책으로 검사한다.
  누락/제삼자 소유/변경된 리비전/잠금/귀속/자연 만료/허용 목록 밖 물품은 모두 `Unavailable`, `details: null`로 반환한다.
  서로 다른 거절 원인이나 새 소유자/새 리비전/새 물품 정보는 공개하지 않는다. 나머지 정상 물품의 상세는 유지한다.
- 완료·취소·만료 또는 서버 기한이 지난 거래는 `isOpen: false`와 상세 없는 물품 배열을 반환한다.
  이 조회는 과거 거래 당시 상세 기록이 아니며, 종료된 거래를 통해 양도 후 물품을 추적하지 않는다.

### 관측 일관성과 UE 인계

- Memory는 기존 dungeon→asset 공유 gate 안에서 세션과 양측 물품을 읽는다.
  PostgreSQL은 하나의 `REPEATABLE READ`, `READ ONLY` 트랜잭션에서 같은 스냅샷의 세션과 최대 16개 제안 물품을 읽는다.
  같은 응답에 이전 세션과 이후 물품을 섞지 않는다. 정의 허용 정책은 기존 서버 불변 객체를 사용한다.
- 반환 속성 목록은 복사한 읽기 전용 컬렉션이다. 미리보기는 예약·영수증·상태·자산을 저장하지 않으며 응답 이후의 변경을 잠그지 않는다.
  기존 명령 응답/완료 영수증 형식도 변경하지 않았다. Ready/Confirm는 현재 자산을 다시 검사해 오래된 물품을 거절한다.
- UE는 미리보기의 session revision/offerRevision을 현재 거래와 맞추고, 더 새 응답이 도착한 뒤 오래된 미리보기로 덮어쓰지 않아야 한다.
  새 제안/미확정 요청/버전 불일치 시 표시를 다시 조회한다. 정의 type/name/version을 로컬 데이터에서 해석할 수 없으면 잘못된 기본 물품으로 대신 표시하지 않는다.
- `allItemsAvailable`은 그 스냅샷의 **물품 검사만** 의미한다. 빈 제안도 물품 검사를 통과할 수 있으며,
  재화·가방 수용량·다른 예약·로비/제재·동의·TTL까지 확정할 수 있다는 뜻은 아니다. 기존 session 상태와 Ready/Confirm 결과를 함께 사용한다.
  응답이 지연된 동안 기한이 지날 수 있으므로 observedAt/거래와 물품 만료 시간도 고려한다.

### 검증·정리

- 게시 0101dfa6 Backend+본인 명시 사본 Release 빌드 경고0/오류0. 실제 HTTP Memory 미리보기73/전체 API282,
  PostgreSQL 미리보기77/전체 API290 assertion, 별도 실제 Program 프로세스의 완료 영수증 재생/hosted 만료5를 통과했다.
  공개 속성/정밀 리비전·제삼자/위조 제안·미등록/잠금/귀속/만료·변경 후 Ready 거절·종료 후 비공개·기존 거래 회귀를 확인했다.
- PG 검사는 사설 item_records 잠금으로 미리보기의 물품 SELECT를 대기시킨 뒤 같은 TX에서 물품과 세션 버전을 변경/커밋했다.
  대기하던 조회는 이전의 일관된 상세를 반환했고 다음 조회는 새 세션 버전과 상세 없음으로 변경을 관측했다.
  테스트용 허용 목록/속성 fixture이며 실제 콘텐츠 거래 허용·UE 화면/Steam/다중 PC 검증은 아니다.
- 처음에는 Docker 미기동으로 DB 준비가 실패해 사본을 정리했다. 로컬 Docker를 시작한 뒤 위 검사를 통과했다.
- 실행: `powershell -NoProfile -File Scripts/Tests/Run-TradePreviewTests.ps1`.
  근거 Saved/BuildChecks/TradePreview-20261108/fb3624102b0b40a7a27b801511cb9752/Result.json 및 같은 루트 CompletionAudit.json.
  작은 로그/해시만 보존하며 폐기한 바이너리는 재실행 가능한 증거로 취급하지 않는다.
- 검증 뒤 게시된 08d86718의 Backend9 변경은 별도 Narrative 경로이며 거래 입력/Program은 바뀌지 않았음을 대조했다.
  위 결과는 고정 사본의 근거로 최신 전체 게임 빌드 성공을 의미하지 않는다. 다음은 이 응답을 소비하는 UE 거래 화면/복구 연결이다.

## 16. UE 거래 요청·세션 상태 기반 — 2026-11-08

`Source/Project_RPG/Public/Trading/RPGTradeClient.h`와 Private의 동명 구현은 T4의 HTTP 어댑터가 사용할 게임 스레드 전용 상태다.
실제 HTTP/인증 토큰·Subsystem/UMG/물품 상세 미리보기 연결은 다음 단위이며, 이 클래스를 추가했다고 게임 화면에 거래 기능이 노출되지는 않는다.

### 데이터와 명령

- 세션·양측 제안·동의·종료 상태를 §14 공개 응답에서 읽는다. 금액과 리비전은 JSON 숫자를 허용하지 않고
  정규 10진 문자열을 overflow 없이 int64로 변환한다. `9007199254740993` 같은 값도 double로 경유하지 않는다.
  조회 리비전의 int64 최댓값은 표시할 수 있지만 서버가 거절하는 소진 리비전으로 새 명령을 만들지 않는다.
- 응답은 최대 32KiB/깊이12, 중복 JSON 키·잘못된 필수 타입·외부 참여자·중복 물품·8개 초과 제안·불일치 동의 상태를 거절한다.
  파싱 실패는 기존 세션을 바꾸지 않는다. 추가 응답 필드는 허용하지만 알려지지 않은 거래 상태는 거절한다.
- `PrepareInvite`는 거래 ID와 요청 ID를 한 번 생성한다. `Prepare`는 현재 세션에서 expectedRevision을 가져오고
  Ready/Confirm에만 expectedOfferRevision, Offer에만 offer를 넣는다. actor/account/통화/TTL/내부 물품 정보는 보내지 않는다.
  자기 초대·초대자의 Accept·양측 준비 전 Confirm·종료 거래의 명령은 로컬에서 차단하며 실제 권한/자산/기한 판단은 서버가 한다.
- `GetPending()`의 상대 경로·본문은 대기 중 수정할 수 없다. 어댑터는 전송 직전 값을 복사하고 인증 헤더를 별도로 붙인다.
  날짜는 UE의 ISO8601 표시 값으로 읽으며 로컬 시각이나 표시 정밀도로 서버 만료/정산 여부를 확정하지 않는다.

### 응답 유실·조회·수명

- `BeginAttempt`의 티켓을 callback에 캡처한다. 한 요청의 동시 전송은 막으며 timeout/접속 실패도 반드시
  `CompleteAttempt(ticket, 0, ...)`로 전달한다. 401/408/429/5xx, 손상된 성공 응답, 다른 요청의 영수증은 `Unknown`으로 남는다.
  어댑터가 인증 복원·Retry-After/backoff를 처리한 후 **같은 요청 ID·거래 ID·경로·본문**으로 다시 전송해야 한다.
- 일치하는 200 성공 또는 409 저장된 거절 영수증만 불확정 요청을 확정한다. 저장된 거절도 세션을 반영하고 rejection을 보관한다.
  첫 시도의 명확한 `{error}` 400/403/404/409는 거절로 해제할 수 있지만, 앞선 시도가 불확정이면 같은 4xx도 요청을 버리지 않는다.
  이때 새 ID로 대체하거나 클라이언트가 자산을 되돌리지 않는다.
- `BeginRead`는 활성 거래 또는 지정 거래 GET의 티켓이다. 더 최근 GET이 시작됐거나 신원이 바뀐 뒤의 callback은 무시한다.
  `{session:null}`은 `NoActiveTrade` 관측일 뿐, 보유 세션·불확정 요청을 지우지 않는다. 최신 조회 뒤 과거 영수증이 와도
  요청은 확정할 수 있지만 더 낮은 세션 리비전으로 표시를 되돌리지 않는다. 같은 리비전의 다른 내용·다른 거래/참여자·
  통화/기한 변경·제안 리비전 역행·종료 거래 재개는 거절한다.
- `Bind(endpoint, accountId, characterId)`는 신원 경계다. 같은 바인딩의 재접속은 대기 요청을 유지하고,
  endpoint/계정/캐릭터 변경이나 `Reset()` 로그아웃은 새 세대를 만들고 이전 callback을 무효화한다.
  토큰 갱신이나 일반 네트워크 재접속에 `Reset()`을 호출하면 안 된다. 클래스에 토큰/인증 파일을 보관하지 않는다.
- 종료 상태를 확인했고 대기 요청이 없을 때 `ClearClosedSession`으로 선택을 해제한 뒤 다음 거래를 열 수 있다.
  프로세스 재시작·클래스 재생성 뒤의 요청 저널 복원은 아직 없다. 어댑터는 같은 계정/캐릭터 동안 인스턴스를 유지해야 하며,
  재시작 시 활성 거래와 알려진 거래를 다시 조회하는 복구 흐름은 후속 구현이다. 영수증 없는 active-null을 정산 성공/실패로 표시하지 않는다.

### 검증 범위와 다음 연결

`Scripts/Tests/Run-TradeClientTests.ps1`는 제품 헤더/CPP와 회귀 검사를 `Saved/TC/<guid8>`에 고정해 설치 UE5.8로
독립 빌드·링크·native automation을 수행하고, 자기 임시 DLL/PDB/OBJ/cache/runtime을 finally에서 폐기한다.
검사 범위는 Wire/Commands/UncertainRetry/Ordering/Lifetime/Receipts다. 전체 게임 빌드·실제 HTTP·Steam·거래 UI 검증과 구분한다.
다음은 인증 HTTP 어댑터와 수명 소유자, §15 상세 미리보기의 정확한 세션/제안 리비전 결합, 거래 화면/결과 후 인벤토리 갱신이다.
기본 거래 비활성·실제 콘텐츠 허용 목록 공백은 유지한다.

- 최종 독립 UE5.8 NoPCH 빌드/링크 8단계·UE 종료0, 위 native6개 전부 Success/검사 오류0·경고0,
  제품2소스·검사·러너 SHA 불변을 확인했다. 기동 중 기존 환경 Error15는 검사 시작 이후 오류0과 구분한다.
  최초 검사 플래그 타입/명시 JSON 헤더 누락 및 중복 물품 fixture의 TArray 자기 참조 실패를 보완한 뒤 통과했다.
- 자동 승인 검토가 중복 로그 삭제를 거절해 8,008,182 bytes는 로컬에 남겼다.

  근거: Saved/BuildChecks/TradeClient-20261108/CompletionAudit.json 및 e0e8891a21a34e228f198117ada1f0fd/Result.json.
  DLL 해시는 당시 실행 증거이며 폐기한 바이너리 재실행을 보장하지 않는다.

## 17. 거래 player HTTP와 재시도 조율 — 2026-11-08

`UHttpWebManager::CreatePlayerTradeTransport()`가 player 전용 `IRPGTradeTransport`를 만든다.
로컬 소유자는 이 전송 객체와 `FRPGTradeCoordinator`를 한 계정/선택 캐릭터의 수명 동안 유지하고 게임 스레드에서 `Pump()`를 호출한다.
UI는 SelectCharacter/Refresh/Invite/Submit/Retry와 OnChanged를 통해 사용한다. 아직 로비 위젯/LocalPlayer 수명 소유자에 연결하지 않았다.

### 인증과 HTTP 경계

- 인증은 기존 UHttpWebManager의 private PlayerAuth가 계속 소유한다. 거래 상태/결과에는 bearer를 넣지 않고,
  HTTP 전송 중의 메모리 사본만 사용한다. 계정·endpoint 신원은 토큰 만료/재인증/로그아웃 요청 중에도 유지하며
  재인증/로그아웃 중에는 새 HTTP를 보내지 않는다. 전용/설정된 던전 서버에서 player 거래 전송은 사용할 수 없다.
- 실제 GET은 활성 거래 또는 특정 거래, POST는 invite/accept/offer/ready/withdraw/confirm/cancel만 만든다.
  캐릭터/거래 GUID로 경로를 구성하고 임의 URL/액션을 받지 않는다. player bearer만 붙이며 서비스 인증으로 대체하지 않는다.
  POST 본문은 기존 Client가 고정한 UTF-8 최대16KiB, 응답 본문은 최대32KiB다. 타임아웃은 기존 설정을 1~30초로 제한한다.
- callback은 게임 스레드로 오고, 요청 당시 endpoint/계정/인증 세대가 현재와 일치해야 유효하다.
  현재 인증의 401만 해당 player credential을 무효화한다. 이후 갱신된 인증을 과거 요청의 401로 무효화하지 않는다.
  토큰이 바뀐 동안 완료된 과거 callback은 불확정으로 처리하고 같은 요청을 새 인증으로 재전송한다.
- 전송 객체마다 동시 HTTP는 하나다. 취소/파괴는 자기 delegate를 해제하고 자기 요청만 취소한다.
  취소 자체를 서버 미커밋 증거로 사용하지 않는다.

### 재시도와 수명

- 성공 영수증/저장된 거절은 §16 Client가 확정한다. 접속 실패·응답 유실·손상된 응답·401/429/5xx는 같은 pending을 유지한다.
  새 명령을 준비하거나 새 요청 ID를 만드는 방식으로 해결하지 않는다. 준비된 의도는 인증이 없으면 전송하지 않고 기다린다.
- 초기 시도 뒤 자동 재시도는 최대5회, 기본 대기는 1/2/4/8/16/30초 상한의 지수 대기다.
  429/503의 정수 Retry-After는 1~3600초로 반영하고 누락/잘못된 값은60초로 처리한다.
  마지막 응답을 받은 시점의 단조 시계로 기한을 잡아 오래된 tick 시각이나 시계 역행으로 대기를 줄이지 않는다.
  예산 소진 뒤에도 의도를 버리지 않고 명시적 Retry로 같은 요청을 이어갈 수 있다. 수동 Retry도 서버 대기를 우회하지 않는다.
- 활성/특정 거래 GET은 명시적 Refresh다. GET 응답은 pending을 확정하거나 이미 정해진 재전송 대기 시간을 줄이지 않는다.
  자동 상태 polling과 화면 표시 주기는 후속 UI 소유자가 결정한다.
- 같은 캐릭터 재선택/인증 복원은 의도를 유지한다. 계정/endpoint 변경·로그아웃 완료·명시적 Reset은 자기 HTTP를 취소하고
  캐릭터 선택과 Client 세대를 지운다. 새 계정에서 캐릭터를 명시적으로 선택하기 전에는 이전 캐릭터로 요청하지 않는다.
  늦은 callback과 OnChanged의 재진입도 이전 작업을 되살리지 않는다. 객체/프로세스 재생성 뒤 의도 저널 복원은 여전히 후속이다.

### 검증 도구와 범위

- `Scripts/Tests/Run-TradeTransportTests.ps1`는 실제 Client/Transport/Coordinator를 NoPCH 최소 UE5.8 모듈로 빌드/링크하고,
  기존 Client6개와 신규 AuthRetry/RetryBounds/ContextLifetime/ReadAndFailure/RealHttp native 검사를 수행한다.
  실제 UE HTTP는 엔진 Python의 자기 loopback 서버/자동 배정 포트를 사용한다. 서버는 초대를 한 번 저장한 뒤 첫 응답을 끊고,
  동일 요청/본문 재전송에 기존 영수증을 돌려준다. GET·player 인증 헤더·허용 경로/본문·401·커밋1/재생을 대조한다.
- 이 서버는 전송 검증 fixture이며 실제 ASP.NET/PostgreSQL 정산 검증은 기존 거래 API/세션 검사의 범위다.
  `Run-TradeIntegrationCompile.ps1`는 게시된 전체 프로젝트의 닫힌 Source/Config/Plugins 사본과 본인 명시 overlay만 사용해
  UHT 및 실제 HttpWebManagerTrading.cpp를 컴파일한다. 전체 모듈 링크·Steam·다중 PC·거래 위젯 검증과 구분한다.
- 두 러너 모두 자기 Saved/TH 임시 사본/객체/모듈/runtime/cache와 자기 UE/fixture 프로세스를 finally에서 정리한다.
  원본 게임 DLL/공유 Intermediate/DB는 바꾸지 않으며 작은 결과/해시/필요한 진단만 Saved/BuildChecks/TradeHttp-20261108에 남긴다.
  다음은 로비/LocalPlayer 수명 소유자, 상세 미리보기 결합과 거래 화면, 정산 후 인벤토리 갱신이다.

- 최종 독립 NoPCH 빌드/링크11단계·native11 Success/오류0·예상 밖 경고0/UE 종료0.
  의도한 연결 종료의 libcurl52/상세 메시지/해당 invite 실패 로그만 예상 메시지로 등록했다.
  실제 HTTP fixture 결과는 POST2/커밋1/동일 본문 영수증 재생1/GET2/401거절1/fixture 오류0이다.
  게시 cff62eb6 사본의 전체 UHT와 실제 인증 factory CPP 컴파일도 성공했고 두 검사의 제품 입력 SHA 불변을 확인했다.
  기동 중 기존 환경 Error15는 검사 시작 이후 Error 심각도0과 구분한다.
- 초기 검사 공유 포인터 변환/시스템 Python 별칭/의도한 단절 경고의 strict gate 실패는 최종 성공과 구분해 남겼다.
  기존 보존 예외 로그·공유 UBT Trace.uba는 변경하지 않았다. 실행 근거는 Saved/BuildChecks/TradeHttp-20261108/CompletionAudit.json,
  최종 native 696740c070724bd388550410f9f7b59d/Result.json과 Integration-93e6bb67fe5c4b0aa8f8f1f04abb89ef/Result.json이다.
  폐기한 모듈의 SHA는 당시 실행 증거이며 이후 같은 바이너리 재실행을 보장하지 않는다.

## 18. 로컬 거래 소유자와 로비 내역 화면 — 2026-11-08

`URPGTradeSubsystem`이 첫 번째 LocalPlayer의 `FRPGTradeLobbyOwner`를 소유한다.
거래/로비 위젯 재생성은 요청 수명과 분리하고, LocalPlayer 종료 때 자기 ticker/HTTP/delegate를 정리한다.
기본 화면은 비활성이다. 명시적인 검증 환경에서는 Game.ini의 아래 설정으로 화면만 노출한다.

```ini
[/Script/Project_RPG.RPGTradeSubsystem]
bTradingUIEnabled=true
```

서버 Trading:Enabled와 실제 물품 허용 목록은 변경하지 않는다. 이번 UI는 활성 거래 조회·초대 수락·취소·준비 해제·미확정 결과 재확인까지다.
상대 선택/초대 전송 UI, 물품 편집·상세 미리보기·Ready/Confirm·정산 후 인벤토리 갱신은 후속이다.
제안 요약만 제공하는 화면에는 자산 이전에 동의하는 준비/최종 확정 버튼을 만들지 않는다.

- 소유자는 0.25초 ticker에서 현재 계정/endpoint/선택 캐릭터/로비·인증·소유 목록 조건을 읽는다.
  화면이 닫혀도 활성 거래를 최대2초 간격으로 조회한다. 진행 중 HTTP/미확정 명령과 polling을 겹치지 않는다.
  종료 상태는 확인할 때까지 표시하고, 종료 내역을 닫은 뒤 활성 거래 조회를 재개한다.
- 화면은 소유자를 약하게 참조한다. 화면 닫기·재생성·같은 계정의 인증 만료/갱신은 세션/요청 ID/고정 본문/재전송 대기를 지우지 않는다.
  로비 밖에서는 새 재전송을 일시 중지하고, 이미 보낸 요청의 응답은 현재 신원 검사 후 처리할 수 있다.
  로비·인증 복원 후 같은 의도를 이어간다. 프로세스/객체 재생성 뒤 저널 복원은 아직 없다.
- 계정/endpoint 변경·로그아웃은 이전 소유 세대를 지우고 새 선택을 기다린다. 새 신원에 이전 선택 캐릭터를 자동으로 넘기지 않는다.
  외부 코드가 선택을 직접 바꾸더라도 이전 거래가 열려 있거나 미확정이면 그 의도를 버리지 않는다.
  다른 선택 캐릭터가 이전 초대를 수락할 수 없으며 같은 계정의 이전 거래 조회/취소/기존 요청 재확인은 가능하다.
- 로비 메뉴의 `거래 내역`은 플래그가 켜졌거나 진행 중인 거래 복구가 필요할 때 표시한다.
  실제 로컬 Standalone 로비·인증·소유 목록의 선택 캐릭터를 확인하고 연다. 전용/던전 서버·다른 LocalPlayer는 소유자가 되지 않는다.
  진행 중 세션/미확정 명령/HTTP 중에는 일반 로비의 캐릭터 변경·던전 생성/복원/입장·로그아웃을 막는다.
  로그아웃 최종화 때도 재검사한다. 같은 서버의 로비 페이지 진입은 화면 재생성 후 복구를 위해 허용한다.
  이 UI 검사는 권한/동시성/자산에 대한 서버 검사를 대체하지 않는다.
- 화면은 상태와 양측 제안의 물품 종류 수/정확한 int64 재화 요약을 표시한다. 참가자/물품 UUID 입력란이나 가짜 이름/아이콘은 만들지 않는다.
  초대 수락은 invitee만, 취소는 열린 거래만, 준비 해제는 협의 중만 허용한다. 미확정 요청은 새 수락/취소로 대체하지 않는다.
  닫기/Escape는 화면만 닫고 로비 거래 버튼으로 초점을 돌려준다. 로비 파괴는 화면 delegate만 해제한다.
  닫을 때 실제 종료 세션의 표시만 해제하며 열린 거래/미확정 요청은 남긴다.

검증 도구 `Run-TradeLobbyTests.ps1`는 실제 소유자·native UMG를 최소 모듈로 빌드/링크하고 버튼 delegate/닫기·재생성/로비 밖 중단/
신원·선택 격리/유계 polling/자산 동의 차단과 기존 Client/Transport/loopback HTTP를 검사한다.
`Run-TradeLobbyIntegrationCompile.ps1`는 게시 HEAD 사본+명시 overlay에서 전체 UHT 및 실제 Subsystem/로비 연결 CPP4개를 컴파일한다.
실제 게임 viewport/GPU/Steam/다중 PC/실제 backend 정산 E2E와 구분한다. 자기 Saved/TL 사본·OBJ/DLL/PDB/cache/runtime과 자기 UE/fixture만 폐기한다.

- 최종 NoPCH 빌드/링크15단계·native16 Success/검사 오류·예상 밖 경고0/UE0.
  신규5개는 실제 UMG 수락/취소 delegate·닫기/재생성 중 동일 요청·로비 밖 중단/복원·신원 격리·유계 polling/기본 비활성·준비/확정 부재를 확인했다.
  기존 HTTP 회귀도 커밋1/POST2/동일본문 영수증 재생1/GET2/401거절1로 통과했다. 기동 Error15/검사 시작 이후 Error 심각도0을 구분한다.
- 게시 fb5b0176 사본+명시 overlay 전체 UHT/실제 CPP4개 NoPCH 컴파일 성공과 원본 입력 SHA 불변을 확인했다.
  native 실행은 fa700fe8 기반이며 그 사이 변경은 별도 Backend 운영 진단 경로임을 대조했다. 다른 담당의 진행 중 UE 변경은 포함하지 않았다.
- 초기 UI 지역 변수 shadow/기존 메뉴의 GameInstance 명시 include 누락, HTTP fixture 준비10초 제한/포트 파일 빈 내용 읽기 경쟁 실패를 보존했다.
  유효한 포트1~65535와 준비 완료를 기다리도록 고친 뒤 위 검사를 통과했다.
  근거 Saved/BuildChecks/TradeLobby-20261108/CompletionAudit.json, native ff73e954e7104b648857101bff93cf32/Result.json,
  Integration-ff3a1f7bc51b4260bffa9e3f2148eeb2/Result.json. 폐기한 DLL의 SHA는 당시 실행 근거로만 유지한다.

## 19. 정확한 물품 상세와 명시적인 준비·최종 확정 — 2026-11-08

거래 화면은 협의 중 `GET /trades/{tradeId}/preview`를 조회하고 양측 물품 상세와 제안 요약을 함께 표시한다.
`양쪽 제안과 물품 상세를 확인했습니다` 체크 후 준비를 요청하고, 양쪽 준비가 확인된 새 상태를 다시 확인한 뒤 최종 확정한다.
현재 제안과 다른 물품·알 수 없는 정의/속성·만료/이용 불가·미확정 요청에는 확인 체크와 자산 동의를 허용하지 않는다.
기본 UI/서버 비활성·실제 거래 허용 목록 공백은 유지한다. 상대 선택/초대 전송·가방 기반 제안 편집·완료 후 인벤토리 갱신은 후속이다.

### 읽기·일관성 경계

- `FRPGTradePreview`는 공개 필드만 읽는다. 기존 세션 JSON 검사기를 공유하고 preview는 최대128KiB/깊이12,
  양측 최대8개 물품/물품당 태그64·스탯128개로 제한한다. 중복 키·잘못된 타입·비정상 수치/내구도·중복 속성·기한 지난 상세를 거절한다.
  서버가 더 큰 유효 데이터를 제공하더라도 이 클라이언트 한도를 넘으면 상세를 확인할 수 없는 상태로 남기며 동의하지 않는다.
- 각 물품은 공개 session 제안의 정확한 순서·itemId·문자열 리비전·수량과 일치해야 한다.
  Available/details 객체와 Unavailable/details:null, isOpen/allItemsAvailable도 세션/서버 관측 시각/배열 내용과 대조한다.
  64비트 리비전/재화는 기존 정규 문자열 파싱을 사용하고 double로 변환하지 않는다.
- 미리보기의 session을 기존 단조 리비전 흐름에 적용한 후 **실제 현재 세션과 전체 내용이 같은** 상세만 보관한다.
  오래된 미리보기는 최신 세션을 되돌리거나 이전 상세를 다시 유효하게 하지 못한다. 계정/캐릭터/endpoint 세대가 다른 callback도 무시한다.
  새 명령은 상세를 무효화하고, 읽기 실패/현재 세션 변경도 상세를 무효화한다. 협의 중 polling은 별도 GET 두 개 대신 preview 한 응답을 사용한다.
- 확인용 상세는 수신 후 최대30초만 사용한다. 서버 observedAt에서 거래/물품 만료까지의 남은 시간과 왕복 지연을 반영하고
  0.1초 여유를 뺀 보수적인 단조 시계 기한을 사용한다. 화면이 잠깐 갱신되지 않아도 전송 직전에 기한을 재검사한다.
  이 표시 유효성은 예약·잔액·수용량·최종 정산의 성공 증거가 아니며 서버가 명령 시 다시 검사한다.

### 로컬 정의·표시

- 실제 Subsystem은 같은 GameInstance의 UDataManager 정의 view catalog에서 정확한 type/name/version과 유효한 view를 찾는다.
  알 수 없는 정의를 기본 아이템/서버 원시 ID로 대신 표시하지 않는다. 이름/설명·수량·귀속·내구도·기한·추가 속성·강화 정보를 표시한다.
- `TradeStatLabels`, `TradeTagLabels`는 wire 속성 태그의 명시적인 사용자 표시 이름이다.
  `TradeGrowthLabels`는 `<growthBandId>:<ruleVersion>` 키에 표시 이름을 등록한다. 이름이 없거나 비어 있으면 그 물품의 전체 상세는 확인 불가다.
  이 맵은 기본 비어 있으며 콘텐츠 담당이 실제 허용 정의/버전에 맞춰 등록해야 한다. 태그 ID를 플레이어에게 노출하는 fallback은 없다.
  스탯 값은 유한 double을 최대17자리 표현으로 표시하고 재화는 정확한 int64 표시를 유지한다. 현재 인식하는 재화는 Gold뿐이다.

### 확인 표시와 명령

- 확인 토큰은 현재 preview와 실제 표시한 양측 제안·물품 내용에 묶인다. 같은 관측 내용의 재조회는 토큰을 유지할 수 있지만
  리비전/물품 상세/로컬 표시/유효성·신원이 달라지면 체크를 해제한다. 화면 재생성도 새로 확인해야 한다.
- 준비는 아직 준비하지 않은 본인만, 최종 확정은 양측 준비가 확인되고 본인이 아직 확정하지 않은 상태만 허용한다.
  비어 있는 양측 제안에는 동의할 수 없다. 미리보기 없이 기존 Submit 경로로 Ready/Confirm를 보내지 않고 별도 SubmitConsent가
  체크 당시 토큰·현재 상태·기한·표시 해석 가능 여부를 다시 확인한 뒤 기존 expectedRevision/expectedOfferRevision 명령을 생성한다.
- Ready/Confirm 결과가 유실되면 새 체크/새 ID로 대체하지 않는다. 이미 보낸 의도는 미확정 상태를 유지하고 기존 동일 ID·본문으로 재전송한다.
  토큰이 만료됐다고 이전 의도를 버리거나 자산을 클라이언트에서 되돌리지 않는다. 상대 준비/확정 등 상태 변경 뒤 새 명령에는 새 확인이 필요하다.

검증 도구 `Run-TradePreviewUiTests.ps1`는 실제 DTO/HTTP/조율/UMG와 기존 회귀를 함께 빌드·실행한다.
카탈로그 연결은 `Run-TradePreviewUiIntegrationCompile.ps1`의 게시 사본 전체 UHT/실제 Subsystem CPP 컴파일로 확인한다.
native 정의 resolver/loopback wire fixture는 실제 에셋 로드·backend/PG·두 PC 거래·전체 게임 viewport 검증과 구분한다.
기존 Client/Transport/Lobby 러너는 공유 JSON 헤더와 preview 코드 캡처 의존성만 갱신했다.

- 최종 NoPCH 빌드/링크17단계·native22 Success/검사 오류·예상 밖 경고0/UE0.
  신규6개는 상세 타입/수량·리비전/가용성·중복 키/한도, 세션 역행 방지·동일 내용 토큰 유지/상세 변경 무효화,
  준비/확정의 정확한 버전·미확정 재전송, 정의/표시 변경·기한, 실제 체크박스 해제·준비 버튼, 실제 preview HTTP를 확인했다.
  HTTP fixture는 preview GET1과 기존 POST2/커밋1/동일본문 재생1/일반 GET2/401거절1·오류0을 기록했다.
- 게시19965ce7 사본+명시 overlay의 전체 UHT/실제 Subsystem 카탈로그 CPP 컴파일도 성공했으며 두 검사의 원본 입력/러너 SHA를 대조했다.
  기동 중 기존 Engine Error15와 검사 시작 이후 Error 심각도0은 구분한다. 실제 콘텐츠 정의/표시 매핑을 로드한 게임 viewport·backend 정산 검증은 아니다.
- 최초 UI 검사는 Slate 소유 참조를 즉시 버려 NativeDestruct가 확인 표시를 지우는 수명 때문에 실패했다.
  실제 viewport처럼 Slate 참조를 유지하도록 고치고, 동의 전 유효 토큰 경계와 같은 세션의 상세/로컬 표시 변경 검사도 보강한 뒤 통과했다.
  근거 Saved/BuildChecks/TradePreviewUi-20261108/CompletionAudit.json, native 07c1471cba8f4105ace8d82e89a5fd4e/Result.json,
  Integration-7cd211538c1f41fa8631bf12d3465c45/Result.json. 폐기한 DLL SHA는 당시 실행 근거로만 유지한다.

## 20. 소유 가방에 기반한 제안 편집 — 2026-11-08

협의 중 거래 화면에서 `최신 가방 불러오기` → `현재 내 제안 불러오기`로 편집한다.
물품·수량을 선택해 추가/수정하거나 제안 항목을 삭제하고, 골드를 입력한 뒤 `수정한 제안 보내기`를 누른다.
이 작업은 제안과 양측 준비/확인을 바꾸며 실제 교환은 기존 준비/최종 확정의 서버 트랜잭션이 담당한다.
기본 UI/서버 거래 기능·실제 콘텐츠 허용 목록은 계속 비활성이다. 전송하지 않은 편집값도 같은 로컬 소유자 안에서 화면 재생성 동안 유지한다.

- 실제 Subsystem은 기존 URPGEquipmentMutationSubsystem의 player 전용 items API와 읽기 projection을 재사용한다.
  기존 인증/계정·캐릭터 검사·record codec·inventory/mail projection 검사를 통과한 가방만 소비한다.
  우편/장비 슬롯은 선택하지 않고 원시 ItemRecord·생성 seed·서비스 자격을 UI에 전달하지 않는다.
- 조회 전에 OpenCharacter로 기존 장비 명령의 내구성 있는 복구 상태를 읽고, 미확정/저장 차단이 있으면 새 편집용 가방을 채택하지 않는다.
  기존 의도를 자동 전송하거나 journal을 지우지 않는다. 다른 요청이 진행 중일 때도 새 가방 읽기를 시작하지 않는다.
- 이 화면이 시작한 loading→ready 전이만 채택한다. 이전 ready나 다른 캐릭터 이벤트를 완료로 추정하지 않는다.
  500개 한도에 도달해 전체 목록인지 알 수 없는 응답은 기존 서비스가 실패 처리한다. 불완전한 페이지를 완전한 가방으로 표시하지 않는다.
- 알려진 로컬 정의/버전·잠금/귀속/기한·저장 탭/칸을 검사하고, 선택 불가 물품을 기본 아이템으로 대신 넣지 않는다.
  표시는 기존 80칸 탭 정책으로 저장 칸을 탭 내부 번호로 변환하며 UUID를 입력시키거나 표시하지 않는다.
  이는 최종 허용 정의/예약 검사를 대신하지 않고, preview/Ready가 실제 자산과 거래 정책을 재검사한다.
- 가방은 endpoint/계정/캐릭터·새 토큰에 묶여 최대30초만 사용한다. 신원/선택·공유 장비 상태 변경은 캐시를 무효화한다.
  공유 서비스의 HTTP를 거래 화면이 임의 취소하지 않으며 종료 때 자기 delegate/캐시만 해제한다.
- FRPGTradeOfferDraft는 거래 전체 snapshot/선택 캐릭터/가방 토큰에 묶인다. 새 읽기나 상대 상태 변경을 현재 리비전으로 자동 rebasing하지 않는다.
  골드는 부호·공백·소수·지수·앞자리0 없는 정규 10진 int64, 물품은 스택 범위의 양의 정수/최대8종/중복 ID 없이 만든다.
  보이는 수량은 예약 보장이 아니며, 골드 잔액을 클라이언트에서 차감하지 않는다.
- 이미 제안한 물품이 가방에서 사라지거나 리비전이 다르면 확인 불가 항목으로 남긴다. 삭제하거나 명시적으로 삭제 후 다시 선택해야 한다.
  리비전을 새 스냅샷으로 자동 교체하지 않는다. 가방/거래 버전이 달라진 초안은 전송을 막고 현재 제안을 다시 불러오게 한다.
- 편집 중에는 기존 서버 제안의 준비/최종 확정도 잠근다. `편집 취소`는 로컬 초안만 지우고 미확정 서버 요청은 취소하지 않는다.
  전송 시 기존 Client가 expectedRevision, 정확한 item expectedRevision/quantity와 문자열 currencyAmount를 한 번 고정한다.
  의도 준비 후 로컬 초안은 지우고 pending이 수명을 소유한다. 동기 callback 재진입/중복 전송도 새 의도로 대체하지 않는다.
- 응답 유실 뒤에는 새 가방/초안/ID가 필요하지 않다. 가방 만료·화면 닫기에도 원래 ID·본문으로 재전송한다.
  거절 뒤에는 최신 세션/가방을 확인해 새로 편집한다. 영수증의 과거 기록을 현재 가방에 덮어쓰지 않는다.

server EnsureTradeAccess는 character lease가 있으면 Waiting 파티도 거절하므로 던전 파티 명단을 거래 허가 대상 목록으로 재사용할 수 없다.
§22의 상대 선택 UI가 §21의 player 전용 정확한 이름 검색 API를 소비한다.
UUID 직접 입력을 정상 UI로 노출하거나 다른 계정의 캐릭터 목록을 조회하는 우회는 만들지 않았다.

`Run-TradeOfferUiTests.ps1`는 기존 회귀와 신규 초안/범위·기한/UMG 입력·창 수명/실제 offer HTTP·유실 재생을 검사한다.
`Run-TradeOfferUiIntegrationCompile.ps1`는 게시 사본 UHT/실제 가방 bridge CPP를 컴파일한다.
native 가방 provider/loopback fixture는 실제 게임에서 owner items API를 읽어 두 플레이어가 교환하는 E2E와 구분한다.
기존 Item/EquipmentMutation 코드·backend·원본 에셋은 수정하지 않았고, 기존 UI 러너는 초안 코드 캡처 의존성만 갱신했다.

- 2026-11-08 최종 NoPCH 빌드/링크19단계·native27 Success/검사 오류·예상 밖 경고0/UE0.
  신규5개는 정밀 금액/수량·8종 한도·가방/거래/신원/기한·명시적 리비전 재선택·미확정 의도 재전송·실제 UMG 편집/창 재생성을 확인했다.
  loopback offer POST2/저장1/동일본문 재생1과 기존 preview1/일반 GET2/초대 POST2·저장1·재생1/401거절1·fixture 오류0을 기록했다.
- aafa1533 게시 사본+명시 overlay 전체 UHT/실제 가방 bridge CPP 컴파일도 통과했다. 장비 복구 상태 진입과 탭 내부 칸 표시는 최종 컴파일에 반영됐다.
  기존 Engine 기동 Error15는 검사 시작 이후 Error 심각도0과 구분한다. 최초 UI 검사는 프로그램상 SetText와 사용자 입력 delegate의 차이로 실패했고,
  실제 입력 delegate를 호출하도록 보강한 뒤 통과했다. 실제 게임 items API·카탈로그·두 플레이어 거래 E2E 성공을 의미하지는 않는다.
  근거 Saved/BuildChecks/TradeOfferUi-20261108/CompletionAudit.json, native 636b1cee038945efae7504ffa0bcbe83/Result.json,
  Integration-dc7c1a840aca40958fc195b026be4ad9/Result.json. DLL SHA는 폐기 전 당시 실행 근거로만 유지한다.
- 2026-11-09 재개 때 제품 입력·러너 SHA가 위 검증과 일치하고 자기 임시/프로세스0임을 재확인했다.
  이후 cd8182dd는 별도 Riding 소모품 처리 경로로 대조했으며 최신 전체 게임 링크/실행 결과로 확대하지 않는다.

## 21. 거래 상대의 정확한 이름 검색 — 2026-11-09

`GET /api/characters/{characterId}/trades/targets?name=<캐릭터 이름>`은 인증된 Player가 소유한 선택 캐릭터를 기준으로
초대할 후보를 찾는다. 기존 MapTradeApi 안에 연결하므로 Program/DI·스키마 변경은 없다. 서버 거래 옵션은 계속 기본 비활성이다.
후속 UE 화면은 이름을 입력하고 반환한 캐릭터 이름을 선택하며, 불투명한 characterId는 기존 Invite 의도에만 사용한다.
UUID 입력 화면이나 다른 계정의 캐릭터 전체 목록·인벤토리·온라인 상태 조회를 제공하지 않는다.

- query는 name 한 개만 허용한다. 원문 최대64자, 앞뒤 공백을 제거한 길이2~20자/제어 문자 금지다.
  정규화된 전체 이름으로만 대조하고 대소문자 판정은 기존 이름 중복 검사 방식(Memory OrdinalIgnoreCase/PG lower 인덱스)을 따른다.
  접두어/부분 일치·페이지·와일드카드 검색은 없으며 %, _도 문자로 대조한다. 실제 이름의 대소문자·한글 표시는 보존한다.
- 성공은 `{ "targets": [{ "characterId": "...", "name": "..." }] }`이며 최대1명이다.
  없는 이름·자기 계정의 본인/다른 캐릭터·다른 월드·활성 제재·유효한 character lease·진행 중 거래인 대상은 모두 같은 빈 배열이다.
  만료된 거래 행은 worker가 아직 종료하지 않았어도 검색을 막지 않는다. 계정/Steam ID·월드 ID·구체적 부재 사유·활동 시각은 내보내지 않는다.
- 검색 본인도 소유권·서비스 Open·제재/lease·진행 중 거래를 검사한다. Memory는 기존 dungeon→공통 asset gate 안에서,
  PG는 기존 service→account→character 잠금 순서와 공개 후보 SQL로 읽는다. 검색은 자산/거래/예약/영수증을 생성하거나 수정하지 않는다.
- 이름만으로 찾은 결과는 온라인·거래 가능 상태의 보장이나 초대 예약이 아니다. 같은 월드는 이 검색의 노출 범위이며 새 초대 허용 정책을 추가하지 않는다.
  사용자가 선택한 뒤에도 기존 Invite 트랜잭션이 소유권·서로 다른 계정·lease/제재·서비스·거래 중 여부를 다시 검사한다.
  오래된 검색 결과의 ID로 재검사를 우회하거나 거래를 자동 승인할 수 없다.
- 인증 없음/만료401, Player 외 또는 본인 소유가 아닌 actor403, 정상 query의 기능 비활성404,
  잘못된 query400, actor lease/거래 중409, Drain503이다. 검색은 계정별 분당30회 고정 창 제한을 추가하며
  초과429/Retry-After60초를 반환한다. 다른 캐릭터/토큰도 계정 예산을 공유하며 초대/수신 예산과는 분리한다.
  기존 ingress/player 제한도 계속 적용되고, 응답은 Cache-Control:no-store다. 이 분당 예산은 단일 backend 인스턴스 기준이다.

검증은 `Scripts/Tests/Run-TradeTargetTests.ps1`의 게시 Backend+명시10 C# 사본으로 수행한다.
.NET Release 빌드0경고/0오류, 실제 bearer/loopback HTTP Memory449·PG459 assertions를 통과했다.
신규 검색 검사 Memory167·PG169는 정확한 이름/공개 응답·한글·무변경 지문·자기/다른 계정·다른 월드·제재/lease/Drain·바쁜/만료된 거래·
오래된 결과의 초대 거절·검색 예산 공유와 초대 예산 분리를 확인한다. 기존 preview/양측 동의·정산/재생·만료/취소/제한도 같은 실행에서 통과했다.
첫 검사는 같은 계정의 추가 캐릭터 fixture가 공유 지갑도 충전함을 잔액 기대에 반영하지 못해 실패했고,
검색 전후 실제 잔액을 비교하도록 보강한 최종본이 통과했다. UE 검색/선택·초대 버튼은 §22에서 연결했으며 정산 후 인벤토리 갱신과 실제 게임 두 플레이어 E2E는 후속이다.

근거는 `Saved/BuildChecks/TradeTargets-20261109/Completion.json`이다.

## 22. UE 상대 검색/선택과 초대 화면 — 2026-11-09

진행 중 거래가 없는 화면의 '거래 상대 찾기'에서 정확한 캐릭터 이름을 입력하고 '이름으로 검색'을 누른다.
최대 한 명의 공개 이름을 표시하며, 사용자가 콤보에서 직접 선택한 뒤 '선택한 상대에게 초대 보내기'를 누른다.
검색/결과 선택만으로 초대나 수락을 보내지 않으며 UUID 입력·계정/온라인 상태·상세 부재 사유 표시를 추가하지 않는다.
UI/서버 거래 기본 비활성과 콘텐츠 허용 목록은 유지한다. 현재 파티/lease 제한도 기존 backend가 최종 판정한다.

- FRPGHttpTradeTransport.SendTargets는 기존 private player context/현재 인증 검사를 사용한다.
  이름은 길이/제어 문자 검사를 통과한 뒤 UTF-8 URL 인코딩하므로 공백·&, ?, + 등을 URL 경로나 별도 query로 해석하지 않는다.
  원래 초대/조회와 하나의 진행 중 HTTP를 공유하며 쓰기 중 검색이나 검색 중 중복 명령을 발행하지 않는다.
- FRPGTradeTargets는 중복 키/4096 UTF-8 bytes/최대1개 행, public characterId/name 두 필드와 정확한 검색 이름을 검사한다.
  자기 캐릭터·다른 이름·추가 필드·잘못된 ID/타입/공백 이름은 채택하지 않는다. 빈 배열은 유효한 검색 결과이며 새 대상을 추정하지 않는다.
- 검색은 명시적 버튼으로만 수행하고 자동 입력 검색/자동 재시도는 없다. 로컬 최소2초 간격과 429/503의 Retry-After를 지키며
  검색어를 바꿔도 현재 대기 시간을 지우지 않는다. 서버의 계정별30회/분 및 별도 초대 예산은 계속 적용된다.
- 결과 토큰은 현재 endpoint/계정/선택 캐릭터·검색 세대와 이름에 묶인다. 이름 편집·신원/캐릭터·인증/로비 자격 변경이나
  거래/초대 의도 생성은 결과를 폐기한다. 늦은 이전 callback은 새 결과를 만들지 않고 자기 HTTP 진행 상태만 해제한다.
- 유효 시간은 dispatch 때부터 최대30초에서0.1초 여유와 응답 대기 시간을 뺀 값이다. 유한/음수 아닌 단조 시계를 검사하고
  관측한 시각을 뒤로 돌려 만료된 결과를 되살리지 않는다. 초대 버튼을 누르는 시점에 현재 문맥/토큰/대상/기한을 다시 확인한다.
  결과는 온라인 보장이나 자산/초대 예약이 아니며 실제 초대 트랜잭션이 대상의 최신 권한·lease·활성 거래를 재검사한다.
- FRPGTradeLobbyOwner가 검색어/유효 결과를 화면보다 오래 보유한다. 화면 재생성 시 검색어는 복원할 수 있지만 상대를 자동 선택하지 않는다.
  UI 이벤트도 현재 입력 문맥 토큰과 대조하므로 이전 캐릭터 화면의 이름/선택을 새 캐릭터에 옮기지 않는다.
- 올바른 결과의 명시적 초대는 기존 Coordinator.Invite → Client.PrepareInvite 한 번으로 고정 ID/본문을 만든다.
  후보 기한 만료·창 닫기/재생성·같은 계정의 인증 갱신은 이미 보낸 의도를 대체하지 않는다.
  응답 유실은 기존 pending의 같은 tradeId/requestId/body 재전송으로 복구하며, 결과를 모르는 동안 새 검색/초대를 막는다.

검증 도구는 Run-TradeTargetUiTests.ps1의 실제 DTO/HTTP/조율/로컬 소유자·UMG/기존 거래 회귀와
Run-TradeTargetUiIntegrationCompile.ps1의 게시 사본 전체 UHT/실제 Transport·Coordinator·Owner·Widget CPP 컴파일이다.
loopback 전송 fixture와 사설 native UMG는 실제 ASP.NET/PG·두 게임 클라이언트·Steam/viewport/GPU 검증과 구분한다.
기존 HTTP/Lobby/Preview/Offer native 러너는 새 DTO 코드 캡처 의존성만 갱신했다. 정산 후 인벤토리/지갑 갱신과 실제 게임 E2E는 후속이다.

- e9eff8ca 고정 입력의 최종 NoPCH21단계 빌드/링크·native32 Success/검사 오류·예상 밖 경고0/UE0.
  신규5개는 이름/공개 응답·경계/기한·문맥·대기·명시적 선택/창 재생성·실제 검색 URL과 유실 초대 재전송을 확인했다.
  fixture 합계 target GET1/일반 GET3/초대 POST4·저장2·재생2, 기존 preview1/offer POST2·저장1·재생1/401거절1/오류0이다.
  실제 프로젝트 전체 UHT/CPP4 집중 컴파일도 통과했으며 양쪽 입력/러너를 대조했다. Engine 기동 Error15와 검사 시작 이후 Error0은 별도로 기록한다.
  근거 Saved/BuildChecks/TradeTargetUi-20261109/CompletionAudit.json, native ebe16e2d91f04e6a9bfd530a7b537ec2/Result.json,
  Integration-e409b4e58e0e462ca3fc3105568a025c/Result.json. 폐기한 DLL SHA는 당시 실행 근거로만 유지한다.

## 23. 완료된 거래 이후 본인 자산의 일관된 재조회 — 2026-11-09

`GET /api/characters/{characterId}/trades/{tradeId}/assets`는 거래 완료를 확인한 뒤, 현재 본인 지갑과 활성 아이템 전체를
하나의 스냅샷으로 읽는다. 이 절은 backend 읽기 API이며 UE 로비 읽기 캐시/지갑 반영은 §24에서 연결한다.
이미 저장된 정산을 다시 실행하거나, 과거 제안/교환 계획의 수량을 현재 자산에 더하거나 빼지 않는다. 기본 거래 비활성은 유지한다.

- 현재 Player가 소유한 actor와 해당 거래의 참여자 관계를 모두 검사한다. 자신의 다른 캐릭터로도 같은 계정의 거래를 대신 조회할 수 없다.
  인증 없음/만료401, Player 외(Admin/GameServer 포함)·다른 계정 actor403, 본인이 참여하지 않은 거래/없는 거래404다.
  초대/협의/한쪽 확정·취소/만료는409 trade_not_completed이며 자산 필드를 반환하지 않는다.
- 성공은 공개 완료 session, characterId, observedAt, isComplete:true, wallet, items를 포함한다.
  wallet은 기존 CurrencyWalletResponse, items는 기존 ItemRecordContract로 본인 소유의 Active 행만 반환한다.
  인벤토리/장착/우편 등 현재 활성 위치를 유지하고 Terminal 행을 제외한다. 지갑은 활성 재화 정의의 Account/Roster/Character 소유 범위를 따른다.
  본인의 기존 player 지갑/아이템 API와 같은 데이터 권한이며, 상대의 지갑/소유 아이템·내부 exchange/예약/원래 영수증 전체는 내보내지 않는다.
  기존 소유자/위치/생성 정보는 codec/projection 입력이며 UI에 원시 레코드를 출력하거나 클라이언트 수정 권한으로 해석하지 않는다.
- Memory는 기존 dungeon→공통 asset gate 안에서 완료 상태/현재 소유권·아이템·지갑을 읽고 컬렉션을 분리한다.
  PG는 READ ONLY REPEATABLE READ의 동일 연결/트랜잭션에서 같은 데이터를 읽는다. 기존 지갑 SQL을 연결/트랜잭션을 받는 helper로 추출해
  활성 정의·잔액/리비전0 기본값·소유 범위와 원래 일반 지갑 조회의 의미를 보존했다. balance row 생성/예약·세션·아이템 쓰기는 없다.
- limit501로 초과 여부를 감지해 정확히500개까지 완전한 결과를 제공한다. 초과/소유·목록 불일치는409 trade_assets_unavailable이며
  일부 아이템이나 지갑만 성공 응답으로 반환하지 않는다. 페이지를 완전한 스냅샷으로 오인하지 않는다. 응답은 Cache-Control:no-store다.
- 신규 거래 옵션이 꺼지거나 Drain 상태라도 유효한 본인 인증의 완료 자산 조회는 허용한다. 상대 제재가 본인의 완료 후 조회를 막지 않는다.
  본인 제재로 폐기된 인증을 우회하지 않는다. 이 API는 입장/변경 권한을 부여하거나 현재 lease를 해제하지 않는다.
- 공개 session의 거래 리비전은 문자열이고, 기존 wallet/items 계약의 int64는 정확한 JSON 정수 토큰이다.
  후속 UE codec은 기존 지갑/아이템 codec처럼 원문 정수 정밀도를 보존하고 double을 거쳐 변환하지 않아야 한다.
  observedAt은 현재 조회의 서버 관측 시각이며, 자산 변경 CAS/클라이언트 요청 세대나 정산 시각을 대신하지 않는다.
- 같은 완료 거래를 다시 조회하면 후속 소비/보상/다른 거래에 따른 최신 자산을 볼 수 있다. 이는 불변 완료 영수증과 구분한다.
  완료 session 리비전이 같다는 이유로 더 최신 아이템/지갑 조회를 버리거나 옛 자산을 덮어쓰지 않는다.
  조회 실패는 교환 실패/롤백이 아니며, 완료 확인만으로 미확정 원래 명령을 지우지 않는다. 원래 confirm ID/본문의 영수증 재확인은 별도로 유지한다.

후속 UE 반영은 현재 endpoint/계정/선택 캐릭터·요청 세대/현재 인증을 재검사하고, 이전 callback·다른 캐릭터/서버의 자산 적용을 막아야 한다.
공유 아이템 변경/미확정 journal·더 최신 캐시가 있으면 덮어쓰지 않고 재조회한다. 로비의 player 읽기 projection과 전투 서버의 권위/복제 캐시는 구분한다.
이 API 완료가 UE 반영·실제 두 게임 클라이언트/Steam E2E 완료를 뜻하지 않는다.

검증 러너 `Scripts/Tests/Run-TradeAssetsTests.ps1`는 게시7a35731c+본인9 C# 고정 사본의 Release 빌드0경고/0오류와
실제 bearer HTTP Memory541·PG553 assertions를 통과했다. 신규92/94는 소유/참여자·완료 전 거절/교환 후 실제 수량·지갑,
정밀 int64와 세 소유 범위·비활성 정의·완전500/초과501·이전 값 분리·무변경 DB 지문·Drain/기능 비활성·상대 제재/역할을 확인했다.
PG는 아이템 SELECT를 잠근 상태에서 아이템/지갑을 한 번에 변경하고, 진행 중 조회가 옛 쌍을 유지하며 다음 조회가 새 쌍을 함께 보는지 확인했다.
기존 검색/미리보기/양측 동의·정산·재생·만료/제한도 같은 실행에서 통과했다. 최초 Docker 미기동은 시작 후 복구했고,
첫 대량 mail fixture의16개 변이 한도 누락은 허용 크기의 batch로 보완한 최종본과 구분한다.

근거는 `Saved/BuildChecks/TradeAssets-20261109/Completion.json`이다.

## 24. UE 완료 자산의 조회/로비 캐시 반영과 표시 — 2026-11-09

완료 상태이며 원래 미확정 명령이 없는 거래는 로컬 소유자가 현재 문맥에서 한 번 자산을 조회한다.
'완료 후 자산 다시 불러오기'로 다시 조회할 수 있다. 읽기 실패/기한·문맥/캐시 충돌은 거래 롤백이 아니며
완료 상태를 유지한 채 재조회를 안내한다. 진행 중 confirm은 assets GET이나 완료 화면으로 지우지 않고 원래 ID/본문 영수증을 확인한다.

- SendAssets는 기존 player 인증의 같은 단일 HTTP 경로로 /assets를 읽는다. Coordinator는 쓰기/pending과 겹치지 않게 진행 상태를 소유한다.
  클라이언트 자산 본문은4MiB/깊이12/최대500행 제한이다. 더 큰 유효 응답도 불완전하게 반영하지 않고 확인 불가로 남긴다.
  기존 세션/preview/검색의 개별 본문 한도는 유지한다. 공통 JSON 검사기의 허용 최대만 자산용으로 확장했다.
- FRPGTradeAssets는 중복 키·isComplete·정확한 완료 session/actor/계정과 관측 시각을 검사한다.
  기존 아이템/지갑 codec을 사용하고 지갑을 다시 직렬화하기 전에 StoreNumbersAsStrings로 수치 원문을 보존한다.
  wallet의 캐릭터/계정·유효한 roster 및 각 재화 owner 범위, 모든 아이템의 Active/정확한 소유자/중복 ID와 투영을 확인한다.
  정밀 리비전/재화를 double로 계산하지 않으며, 수신 당시 원시 ItemRecord·seed/소유 위치는 검증 후 기존 읽기 projection으로 줄인다.
- 데이터 대상은 URPGEquipmentMutationSubsystem의 로비 player 읽기 캐시다. Items/MailItems와 Wallet/bWalletReady를 한 번에 공개하고
  기존 OnEquipmentMutationsChanged를 통지해 성장/제작 등 이 캐시를 읽는 화면도 갱신한다. 서버의 PlayerState/복제 인벤토리·지갑에는 쓰지 않는다.
  일반 아이템 읽기/명령 publication은 지갑 준비 상태를 지워 오래된 지갑을 새 응답으로 표시하지 않게 한다.
- 외부 읽기 ticket은 현재 endpoint/계정/actor scope와 캐시 세대에 묶인다. 시작/적용/현재 표시 때 실제 요청 진행 여부와 기존 journal을 검사한다.
  journal은 Missing이어야 하며, 미확정·복구 불가/저장 차단·인증 불가 상태에서는 시작/적용하지 않는다. journal을 전송하거나 지우지 않는다.
  아이템 읽기/변경/새 publication 또는 새 ticket이 이전 ticket을 무효화한다. 적용 통지의 동기 callback이 새 읽기/명령을 시작해도 이전 결과를 최신으로 표시하지 않는다.
- Owner는 현재 문맥/완료 session·pending 부재와 요청 세대를 재검사한 후에만 cache sink를 호출한다.
  계정/캐릭터/endpoint·인증/로비 문맥 변경의 늦은 응답과 superseded cache는 적용하지 않는다.
  적용한 뒤 캐시가 바뀌면 거래 요약도 숨기고 재조회를 안내한다. 원래 자산에 제안 수량을 더하거나 지갑 잔액을 차감하지 않는다.
- 표시에는 알려진 Gold의 정확한 정수와 가방/장착·우편 entry 종류 수만 사용한다. Gold 정의가 없으면0 대신 확인 불가를 표시한다.
  raw owner/seed/생성 source·서버 오류 원문은 표시하지 않는다. 원시 지갑 계약은 기존 캐시의 소유 범위 확인용으로만 보유한다.
  창을 닫아도 진행 중 완료 자산 읽기의 소유자는 유지되며 새 창에서 결과를 볼 수 있다. 읽기가 끝나면 닫기로 종료 세션을 정리할 수 있다.

검증 러너 Run-TradeAssetsUiTests.ps1는 게시 RPGInventory plugin을 독립 사본에서 실제 빌드하고 기존 지갑 codec/새 DTO·로컬 소유자·UMG·실제 loopback HTTP를 검사한다.
장비 캐시의 세대 계약은 실제 FRPGEquipmentReadGuard를 사용하되 native 소유자 검사는 주입한 cache sink이며,
실제 URPGEquipmentMutationSubsystem/TradeSubsystem 연결은 Run-TradeAssetsUiIntegrationCompile.ps1의 전체 프로젝트 UHT/CPP7 컴파일로 구분한다.
실제 정상 DLL 설치·로비/장비 journal/아이템 HTTP를 포함한 두 게임 클라이언트·GPU/Steam E2E와 거래 기능/콘텐츠 활성화는 이 검사 범위가 아니다.
기존 Lobby/Preview/Offer/Target UI native 러너는 새 읽기 모델·지갑 codec과 게시 plugin 캡처 의존성을 추가했다.

- 최종 ad065f67+명시 입력/게시 plugin 942dfc9c의57단계 빌드/링크·native37 Success/검사 오류·예상 밖 경고0/UE0,
  전체 프로젝트 UHT/실제 CPP7 컴파일0·입력/러너 SHA 동일. 신규5개는 정밀 코덱/불완전·범위·중복 거절, 캐시 세대·실패/재시도·문맥/원래 pending 보존,
  실제 UMG 골드 표시/조회 실패·창 닫기 수명과 실제 HTTP 자산 조회를 검사했다. assets GET1/완료 active GET1 및 기존 검색/preview/초대/offer HTTP 회귀·fixture 오류0이다.
  Engine 기동 Error15와 검사 시작 후 Error0은 구분한다.
- 최초 검사는 소수 리비전의 기존 codec 정수 변환 허용과 fixture 전용 경로 처리 순서로 실패했다. 자산 입구에서 정수 필드의 원문 정규형·범위를 검사해
  소수/지수/잘못된 타입의 손실 변환을 막고, fixture를 수정했다. 후속 UE5.8 공유 JSON key의 명시 변환 컴파일 실패는 변환 보완 후 최종 성공과 구분한다.
  기존 제안 수량의 미초기화 경고도 초기값을 명시해 없앴다. 플러그인 원본 codec/소스는 수정하지 않았다.
  근거 Saved/BuildChecks/TradeAssetsUi-20261109/CompletionAudit.json, native ee8b7097b2c74ef9b84ce185b4ddd177/Result.json,
  Integration-e1b747c947934607b73ec12a036fdd4f/Result.json. 폐기한 모듈 SHA는 당시 실행 근거로만 유지한다.

## 25. 연속 거래의 완료 자산 요약 범위 (2026-11-10)

완료 자산 요약은 현재 완료 세션의 TradeId와 자산을 조회한 TradeId가 같을 때만 표시한다.
같은 계정·캐릭터·endpoint와 유효한 장비 캐시 세대가 유지돼도 다른 거래의 조회 결과를 새 거래의 완료 후 자산으로 표시하지 않는다.
첫 거래를 닫은 뒤 다음 거래의 완료 응답이 도착하고 자동 재조회 ticker가 실행되기 전에도 이전 요약은 숨긴다.
새 거래의 자산 조회가 성공하면 기존 범위·세대 확인을 거쳐 요약을 다시 표시한다.

이 변경은 로컬 화면의 신선도 조건만 강화한다. 백엔드 정산, 장비 캐시의 자산 값, 원래 거래 명령의 재전송 계약은 유지한다.
회귀 검사는 첫 완료 조회→닫기→다음 거래 관측→다음 완료 응답→첫 ticker 전 이전 요약 차단→새 조회 후 표시를 확인한다.

## 26. 미확정 거래 명령 저널 기반 (2026-11-10)

재시작 뒤에도 원래 명령을 재전송할 수 있도록 `FRPGTradeClient::ExportPending/RestorePending`과
`FRPGTradeIntentJournal`을 추가한다. 이번 단위는 저장·검증·클라이언트 상태 복원 API까지다.
기존 coordinator/LocalPlayer/로비가 이 API를 자동 호출하는 연결은 후속이며, 현재 화면의 재시작 자동 복구가 완료됐다는 뜻은 아니다.

- scope는 정규화한 endpoint·계정·캐릭터다. credential/query/fragment가 섞인 endpoint는 거절한다.
  디스크 파일명과 scope 필드는 별도 SHA-256 영역의 해시이며 raw endpoint/계정과 인증 토큰은 기록하지 않는다.
  파일에는 version 문자열 `1`, scope 해시, 캐릭터·거래·요청 ID, 원래 상대 경로·본문과 전체 명령 지문만 기록한다.
- 모든 원래 명령 7종의 경로/본문 일치, 정확한 ID, 중복/알 수 없는 필드, 정규 10진 revision/금액,
  최대 8개 물품·정수 quantity와 16KiB 본문 한도를 검사한다. 원래 JSON 본문은 다시 직렬화하지 않는다.
  지문은 손상·다른 scope의 파일 오용을 검출하는 장치이며 서버 권한 확인이나 정산 영수증을 대신하지 않는다.
- Windows에서 scope별 배타 `.lock`을 잡고 읽기/생성/비교 삭제한다. 동일 디렉터리의 임시 파일을 flush한 뒤
  기존 대상을 교체하지 않는 move로 생성한다. 기존/손상/새 버전·64KiB 초과 파일은 보존하며 새 명령으로 덮어쓰지 않는다.
  junction/symlink와 상대·드라이브 루트 경로는 거절한다. 다른 플랫폼은 검증된 배타 잠금 구현 전까지 Unavailable이다.
- 복원은 같은 scope에 바인딩한 빈 클라이언트에만 가능하다. 과거 callback ticket을 무효화하고 세션 결과를 추정하지 않으며,
  저장 시점이 Prepared였어도 반드시 Unknown으로 복원한다. 이후 active-null 또는 일반 400/403/404/409로 원래 명령을 지우지 않는다.
  일치하는 서버 영수증이 기존 클라이언트의 확인 규칙을 통과해야 불확정 상태가 해소된다.
- `Clear`는 scope·요청/거래 ID·경로·원문 본문을 같은 잠금에서 비교한다. 호출자는 확인된 결과에 대해서만 삭제해야 한다.
  후속 coordinator는 전송 전 저장 실패와 결과 확인 후 삭제 실패를 모두 새 명령 차단 상태로 유지해야 한다.

유지 러너 `Scripts/Tests/Run-TradeIntentJournalTests.ps1`는 원래 거래 상태 회귀와 실제 Windows 파일 I/O를 검사하고,
UE writer가 종료된 뒤 별도 UE reader에서 저장한 요청 ID·경로·본문을 복원하는 두 프로세스 검사를 수행한다.
실제 HTTP/PG 재전송, coordinator 저장 장벽, 로비 재로그인/자동 재개와 Steam 검증은 이 단위의 범위가 아니다.

최종 독립 UE 모듈 빌드·링크와 writer 11개/별도 reader 1개가 Success·오류/경고0·두 UE 종료0으로 통과했다.
정수 JSON 원문 처리와 초대 fixture 형식의 초기 실패를 보완했으며, 손상 보존·scope 격리·배타 잠금/junction 거절과
원래 명령의 Unknown 복원과 일치 영수증 확인을 포함한다.

근거: `Saved/BuildChecks/TradeIntentJournal-20261110/Completion.json`. 폐기한 모듈 해시는 당시 실행 증거다.

## 27. 거래 명령 전송 전 저장과 로비 재시작 복구 (2026-11-10)

26절의 기반을 coordinator와 LocalPlayer 로비 소유자에 연결한다. 제품의 `URPGTradeSubsystem`은 절대 경로로 변환한
`Saved/TradingIntents/v1`을 전달한다. 빈 저장 경로는 기존 독립 상태 검사의 메모리 모드이며 제품 생성 경로에서는 사용하지 않는다.
`bTradingUIEnabled` 기본값은 유지한다.

- 새 명령을 준비하기 전에 현재 scope의 기존 저널을 확인하고, 준비한 명령을 저장한 뒤에만 POST한다.
  저장 실패나 배타 잠금·손상·다른 명령과의 충돌은 신규 명령/상대 검색/제안 편집/동의/이동을 차단한다.
  준비 후 저장이 실패했다면 원래 명령을 메모리에 유지하고 저장부터 재시도한다. 기존 파일을 덮어쓰거나 손상 파일을 자동 삭제하지 않는다.
- endpoint·계정·캐릭터가 일치하는 저장 명령은 선택 시 Unknown으로 복원한다. 복원한 경로의 원래 action을 사용하며
  요청 ID·거래 ID·본문을 새로 만들지 않는다. 재시작 이전의 callback은 기존 operation/ticket 세대로 무효화한다.
  같은 플레이어의 전송 가능한 인증이 있고 로컬 로비가 재개되면 기존 backoff/자동 재시도 한도 안에서 원래 명령을 보낸다.
  로그아웃·다른 계정·화면 종료는 디스크 명령을 삭제하지 않는다.
- 기존 클라이언트가 결과를 확정한 뒤에는 전송 전에 캡처한 명령과 비교해 저널을 삭제한다.
  확정 후 삭제가 실패하면 확인된 session은 유지하고 신규 명령을 차단하며 **삭제만** 재시도한다.
  같은 프로세스에서 이미 확인한 명령을 삭제 재시도 때문에 다시 POST하지 않는다. 이때 재시작하더라도 남은 원래 명령은 Unknown으로 복원하여 영수증으로 확인한다.
  저널이 실제로 없는 경우도 정리 완료로 취급하되, 다른 명령/손상/읽기 실패는 정리 완료로 간주하지 않는다.
- 저장 차단은 2초 간격으로 자동 재확인하거나 기존 재시도 버튼으로 확인한다. 신규 저장 명령이나 정리 대기 중에는 닫기/이동으로 의도를 유실하지 않는다.
  일반 네트워크 재시도는 기존 횟수 제한과 Retry-After를 유지한다.
- 인증된 로컬 로비는 기능 플래그나 일반 거래 자격에 앞서 선택 캐릭터의 기존 저널을 확인한다.
  기능이 꺼져 있어도 기존 pending/저장 차단은 복구 상태를 노출하고 이동을 막는다. 기존 기록이 없는 비활성 로비는 active GET을 보내거나 이동을 막지 않는다.
  다른 캐릭터로 선택을 바꾸더라도 이전 캐릭터의 미확정 명령을 새 캐릭터 명령으로 전송하지 않는다.

유지할 검사 `Run-TradePersistenceTests.ps1`은 실제 Windows journal과 coordinator/lobby owner를 사용한다.
저장 실패 시 POST 0회, 확인 후 삭제 실패 시 중복 POST 0회, 과거 callback 무효화/인증 대기,
손상 파일 보존/경쟁 명령 발견, 비활성 로비 복구와 기존 거래 회귀를 검사한다.
별도 loopback 영수증 fixture를 유지한 채 첫 UE 프로세스를 종료하고 두 번째 UE 프로세스를 실행해,
503으로 결과 확인에 실패한 명령의 정확히 같은 경로·본문 재전송과 일치 영수증 후 디스크 삭제를 확인한다.
이 HTTP fixture 검사는 실제 운영 backend/PG 재시작 검사와 구분한다. 제품 LocalPlayer 연결은 별도 전체 UHT/실제 CPP 컴파일로 확인한다.
실제 배포 DLL 설치·게임 로비 재접속/Steam·다중 PC의 프로세스 종료 시나리오는 이 단위의 검증 범위 밖이다.

최종 독립 빌드·링크(59단계)와 native writer 44개/별도 UE reader 1개가 모두 Success·검사 오류/경고0·각 종료0으로 통과했다.
재시작 HTTP fixture는 POST2/처리1/원래 명령 replay1·오류0이며 기존 HTTP 회귀 횟수도 유지했다.
전체 프로젝트 UHT/관련 실제 CPP7 컴파일 종료0과 최종 제품 입력 SHA 일치를 확인했다.
첫 검사 코드의 TSharedRef 해제 컴파일 실패는 TSharedPtr로 수정한 뒤 전체 재검사한 최종 결과와 구분한다.
기동 진단과 검사 오류는 구분한다. `Saved/BuildChecks/TradePersistence-20261110/Completion.json` 참조.

폐기한 모듈 해시는 당시 실행 근거다.

## 28. T5a 정가 경매장 상태와 정산 계산 (2026-11-10)

직거래 복구 이후 경매장의 첫 구현 단위다. `AuctionTerms`, `AuctionListing`, `AuctionMoney`는
서버의 등록/구매 동의/취소/만료 판단과 금액 계산만 수행한다. 등록 자산의 실제 보관·예약,
판매대금 저장·입금, 동시 구매의 단일 승자, HTTP/API/UI는 아직 구현하지 않았다.
기존 거래 기능 플래그·실제 콘텐츠 허용 목록·아이템/지갑 저장 경로는 변경하지 않는다.

- `AuctionTerms`는 서버가 지정한 재화 코드, 총가격 범위, 등록 기간 범위와 수수료를 불변 값으로 보관한다.
  출시 통화/수수료/기간을 코드의 새 기본값으로 확정하지 않는다. 가격은 양수 int64, 수수료는 0~10,000 basis points다.
  등록 시의 조건이 판매글에 남으므로 이후 다른 정책 객체를 생성해도 기존 판매 조건이 바뀌지 않는다.
- `Prepare`는 원본 소유 가방·예상 아이템 Revision·수량을 기존 `TradeItemPolicy`의 **Auction** 채널로 검사한다.
  Direct 허용과 Auction 허용은 독립적이다. 귀속/장착/잠금/자연 만료·정의 버전·스택 상한을 우회하지 않는다.
  등록 종료는 물품 자연 만료보다 늦을 수 없다. 원본 아이템을 그대로 둔 변경 제안이며 실제 보관을 의미하지 않는다.
- 상태는 `Active → SaleAgreed / Cancelled / Expired`다. 구매자는 다른 계정·캐릭터여야 하고, 서버 시각의 만료 경계와
  판매글 Revision·본인이 확인한 재화/총가격을 검사한다. 등록 수량 전체만 동의하며 부분 구매나 가격 변경은 제공하지 않는다.
  취소는 정확한 판매자만 요청한다. 만료 시각 이후 취소는 Expired를 제안한다. 닫힌 객체의 재구매/재취소/재만료는 거절한다.
  원본 스냅샷은 변하지 않으므로 서로 다른 구매자가 같은 원본으로 각각 계획을 만들 수 있다. 단일 승자는 저장소 CAS가 결정해야 한다.
- **SaleAgreed는 정산 성공이나 Sold 영수증이 아니다.** 후속 저장소는 현재 자산/정책·계정/캐릭터/예약·보관 상태를 잠금 안에서
  다시 검사하고, 구매자 결제·물품 배달·판매 대기금·수수료·종료 상태·명령 영수증을 함께 커밋해야 한다.
  판매자 오프라인 허용은 판매자의 인증 세션을 결제 조건으로 요구하지 않는다는 뜻이며 소유권/제재 검사를 생략하지 않는다.
- 수수료는 등록 단위 총가격에 한 번 적용하고 소수 최소 단위를 내림한다. 중간 곱은 Int128으로 계산하고 결과는 int64로 유지한다.
  `구매자 지불 = 판매 대기금 + 수수료`가 최대 int64 가격에서도 성립한다. 판매대금을 기존 우편으로 대체하지 않는다.
- 대금 수령 계산은 잠긴 지갑 잔액/상한과 현재 대기금을 입력받아 요청액·대기금·지갑 여유 중 최솟값만 입금하도록 계획한다.
  포화 지갑은 입금 0·대기금 보존이며, 잔여 대기금을 버리지 않는다. 계정/로스터/캐릭터 지갑 소유 범위와 수령 권한,
  대기금 차감·지갑 증가·영수증의 원자 저장은 후속 저장소 책임이다. 계산 결과를 클라이언트의 잔액 delta로 받지 않는다.

유지 러너 `Scripts/Tests/Run-AuctionDomainTests.ps1`은 게시 Backend 사본에 본인 입력만 덧씌워 실제 Release 빌드와
경매장 6그룹/1,134 assertion·기존 직거래 6그룹/105 assertion을 검사했다. 임의 정밀도 정수를 독립 기준으로 사용해
int64 한도/수수료 내림·수령 보존을 확인하고, 소유·채널·귀속·기간·동일 계정·오래된 Revision·가격 바꿔치기·종료 전이를 검사한다.
도메인 검사이며 실제 DB 동시성·원자 정산·API/UE 검증과 구분한다. 작은 근거는 `Saved/BuildChecks/AuctionDomain-20261110/Completion.json`이다.
다음 구현은 기존 예약/아이템 쓰기 경계와 결합한 등록 보관·취소/만료 반환의 원자 저장이다.

## 29. T5b1 PostgreSQL 등록 보관·취소·만료 반환 (2026-11-10)

`IAuctionEscrowRepository`/`PostgresAuctionEscrowRepository`는 등록과 미판매 반환의 내부 저장 경로다.
구매 결제·판매 대기금 수령·Memory 경매 저장소·경매 API/UI·DI 공개는 후속이며 기본 거래/콘텐츠 정책은 유지한다.
판매자와 가격/기간 조건은 인증·소유 확인을 마친 서버 application이 구성해야 한다. 명령에 클라이언트 ItemRecord/잔액 delta를 받지 않는다.

- 스키마 v12 `0012_auction_escrow.sql`은 판매글과 요청 영수증을 추가한다. 활성 보관 물품은 부분 UNIQUE로 하나의 판매글만 참조하고,
  종료된 물품은 새 판매글에 다시 등록할 수 있다. 기존 v1~v11 SQL은 수정하지 않는다. 배포 시에는 기존 명시적 migration 절차를 따라야 하며,
  운영 시작의 읽기 검증으로 DDL을 대신하지 않는다. 이번 실행은 사설 PG에만 v11→v12를 적용했고 원본 개발 DB는 변경하지 않았다.
- 잠금 순서는 service(shared)→판매자 account→요청/판매글 gate→캐릭터 FK→정렬된 아이템 owner→아이템 행이다.
  신규 등록은 Open·계정 제재·현재 던전 lease·서버 재화 정의를 검사한다. 취소/만료와 이미 확정한 영수증 재생은 Drain·제재 중에도 자산 회수가 가능하다.
  요청 ID와 전체 정규화 명령의 SHA-256을 비교하고, 같은 ID의 다른 내용은 거절한다. 영수증 조회는 현재 상태/정책 재검사보다 먼저 한다.
- 등록은 현재 소유 가방/Revision·Auction 허용/귀속/잠금/만료와 기존 직거래 예약을 다시 검사한다.
  전체 수량은 ID를 보존하며, 일부 수량은 판매글에서 유도한 새 ID와 source/split/quantity 출처를 남긴다.
  실제 물품은 `System:auction:<listingId>` 소유·Auction 위치로 이동한다. 원본 감소/보관 물품·판매글·영수증을 한 트랜잭션에서 저장한다.
- 일반 아이템 commit의 Auction 목적지/전용 보관 owner 생성은 거절한다. PG 공통 예약 검사도 현재 Auction 물품과 전용 owner의
  tombstone을 보호하므로 일반 이동/강화/분해 등으로 꺼내거나 소비된 분할 ID를 부활시킬 수 없다.
  정상 경매 반환은 해당 판매글의 실제 보관 레코드가 등록 당시 스냅샷과 일치하는지 확인한 뒤 전용 경로로 처리한다.
- 반환은 기존 배달 planner의 동일 버전·귀속·옵션·만료 스택 합치기를 재사용하고 직거래 예약 스택을 건너뛴다.
  해당 가방 탭의 빈 슬롯을 우선하며 초과분은 판매글별 우편 위치로 보낸다. 완전히 합쳐진 보관 ID는 Consumed tombstone으로 남긴다.
  이미 자연 만료된 물품은 Expired tombstone으로 처리해 가방/우편에 되살리지 않는다. 이 상태 변경·모든 물품 변경·반환 영수증도 같은 트랜잭션이다.
- 열린 판매글은 계정 단위의 서버 한도를 적용하며 만료됐어도 반환이 막힌 미종료 판매글은 한도에 포함한다.
  반환 후 캐릭터의 전체 Active 레코드가 서버 한도(최대500)를 넘으면 전부 롤백하고 보관 물품과 미종료 판매글을 유지한다.
  지갑·판매 대기금은 이번 경로에서 변경하지 않는다. 구매/취소/만료 전체 경합은 구매 저장이 연결된 뒤 추가 검증해야 한다.
- JSON에는 원래 정밀도의 명령 시각과 불변 영수증을 보존한다. SQL의 만료 인덱스는 마이크로초로 표현하고 해당 정밀도로 비교한다.
  상태 JSON 복원 시 도메인 불변식, 인덱스/본문의 ID·판매자·Revision·종료 상태와 보관 스냅샷을 확인한다.

유지 러너 `Run-AuctionEscrowTests.ps1`의 최종 실제 PG130 assertion·별도 프로세스 재개2·경매 도메인1134·직거래105,
기존 player HTTP Memory541/PG553 및 migration 순수/명령 검사를 통과했다. 두 Release 빌드는 경고0/오류0이며 입력/러너 SHA가 같다.
PG에서는 일반 변경/동일 source 두 등록·취소/만료 경합, 같은 ID 중복 명령·다른 내용 충돌, 영수증 trigger 실패의 전체 롤백,
전체/부분 보관과 출처·가방/합치기/우편·수령 상한·자연 만료·Drain/제재·기존 v11 아이템 보존과 별도 프로세스의 원래 영수증 복원을 확인했다.
초기 검사 생성자 누락·SQL/JSON 시각 정밀도·운영 fixture 사유 길이 실패를 보완한 최종 결과와 구분한다.
작은 근거는 `Saved/BuildChecks/AuctionEscrow-20261110/Completion.json`이며 폐기한 모듈 해시는 당시 실행 근거다.
다음은 이 보관 상태와 구매자 결제·배달·판매 대기금·수수료·판매 영수증을 묶는 원자 구매 저장이다.

## 30. T5b2 PostgreSQL 구매·배달·판매 대기금 원자 저장 (2026-11-11)

`IAuctionPurchaseRepository.PurchaseAsync`와 `PostgresAuctionEscrowRepository.Purchase.cs`가 내부 구매 저장 경로를 담당한다.
서버 application이 인증한 Buyer·요청 ID·판매글 ID·검토한 Revision/재화 코드/총가격만 전달한다.
클라이언트가 지갑 소유자·입출금 delta·판매자·수수료·ItemRecord를 지정하는 경로는 제공하지 않는다.
이번 범위는 PG 저장소까지이며 판매대금 수령, Memory 경매 저장소, 경매 API/DI/UI 연결은 후속이다.

- 스키마 v13 `0013_auction_sales.sql`은 판매글당 하나의 `auction_sales`와 `auction_seller_payables`를 추가한다.
  판매 증거는 요청 ID UNIQUE와 명령 SHA-256, 구매자, 재화, 총액/수수료/순대금, 불변 결과 JSON을 보관한다.
  대기금은 판매글별로 보존하며 최초 금액·잔여 금액·판매자와 서버가 해석한 Account/Roster/Character 지갑 소유 범위·Revision을 기록한다.
  여러 판매금의 합계를 bigint 한 행에 누적하지 않는다. 기존 v1~v12 SQL은 변경하지 않는다.
- 잠금 순서는 service(shared)→정렬한 양측 account→공통 요청 gate→판매글 gate→캐릭터 FK→정렬된 양측 아이템 owner와 보관 owner
  →재화 정의(FOR SHARE)→구매자 지갑→아이템 행이다. 동일 계정 구매는 금지한다.
  구매자만 로비 lease 부재를 요구하며 판매자의 인증 세션은 요구하지 않는다. 판매자가 던전에 있어도 판매할 수 있지만 양측 제재와 Open은 검사한다.
  입장·제재 변경은 기존 공통 계정 잠금으로 구매와 순차 처리한다.
- 판매글의 Active·Revision·가격·재화·기간과 실제 보관 물품의 등록 스냅샷을 검사한다.
  현재 Auction 허용 목록·버전·귀속·잠금·자연 만료·수량/중첩 상한도 다시 적용한다.
  등록 뒤 중첩 상한이 줄었다면 구매자 스택 합치기에 현재 상한과 등록 당시 상한 중 작은 값을 적용하며 등록 증거는 유지한다.
  잠금/배달 계획 뒤 DB 시각으로 판매글 만료와 물품 사용 가능 여부를 다시 검사한다.
- 구매 가능 잔액은 해당 지갑의 잔액에서 다른 캐릭터를 포함한 활성 직거래 예약금을 뺀 값이다.
  결제와 일반 지출이 같은 지갑 잠금을 사용해 초과 지출을 막는다. 구매자 지갑의 CAS/Revision과 서버 재화 정의의 활성/상한도 확인한다.
  판매자 지갑은 생성하거나 즉시 입금하지 않는다. 지갑이 가득 차거나 판매자가 오프라인이어도 순대금은 별도 대기금으로 보존한다.
- 물품은 기존 배달 planner로 동일 옵션 스택 합치기→해당 가방 탭의 빈 칸→우편 순서로 전달하고 직거래 예약 스택은 건너뛴다.
  전체/분할 보관 ID와 옵션을 유지하며 전량 합쳐진 보관 ID는 Consumed tombstone으로 남긴다.
  구매자 Active 레코드 한도를 초과하면 구매 전체를 거절한다. 실패를 판매 완료로 남기거나 결제만 먼저 확정하지 않는다.
- 구매자 차감·모든 아이템 변경·판매글 종료·판매 증거/수수료·판매 대기금이 하나의 트랜잭션에서 커밋된다.
  `총가격 = 수수료 + 순대금`을 최대 int64까지 정수로 보존한다. 순수 `SaleAgreed` 제안만으로는 판매 완료가 아니며,
  저장된 판매글은 검증된 `AuctionSaleSettlement`와 일치해야 한다. 판매글 요약에 구매자 잔액은 넣지 않는다.
- 구매/취소/만료는 같은 판매글 gate와 Revision을 사용하므로 하나의 처분만 성립한다.
  등록/반환과 구매의 요청 ID도 공통 gate로 보호하며 다른 종류 또는 다른 내용으로 재사용하면 거절한다.
  확정 영수증은 현재 상태·정책 검사보다 먼저 복원한다. 구매 물품이 다시 판매되거나 지갑 잔액이 바뀌고 Drain/제재가 적용돼도 원래 결과를 재생하며 재차감/재배달하지 않는다.
  과거 등록 영수증은 원래의 미판매 스냅샷으로 유지하며 `Sale=null`을 생략해 v12 JSON 형식을 보존한다.

유지 러너는 `Scripts/Tests/Run-AuctionPurchaseTests.ps1`이다. 게시 HEAD와 명시한 변경 입력을 사설 사본에 고정하고,
본인 라벨의 loopback PG17/tmpfs에만 v12→v13을 적용한다. 구매/만료/취소·일반 지출 경합, 양쪽 저장 테이블의 trigger 실패 롤백,
분할/전체 배달·합치기·우편·수령 상한, 예약금/예약 물품, 제재/Drain/입장, 서버 지갑 범위와 최대 int64 정산,
별도 프로세스의 불변 영수증 재생 및 기존 경매/직거래 HTTP 회귀를 검사한다.
최종 수치·명령·입력/모듈 해시·정리 근거는 `Saved/BuildChecks/AuctionPurchase-20261110/Completion.json`에 로컬 보관한다.
최종 실제 구매 PG218/별도 프로세스2·등록/반환 PG131/재개2·경매 도메인1134·직거래105·기존 HTTP Memory541/PG553,
migration 순수/실제 명령7을 통과했다. 두 Release 빌드는 경고0/오류0이며 고정 입력/러너 SHA가 일치한다.
Git 분리 스테이징의 중복 문서 `Saved/BuildChecks/AuctionPurchase-20261110/Roadmap.staged.md` 991,130 bytes는
자동 승인 검토가 명시적 삭제를 `blocked by policy`로 거절하여 로컬 정리 예외1로 보존한다. 게시 대상에는 포함하지 않는다.
원본 개발 DB migration과 UE/Steam 실행 검증은 수행하지 않는다. 다음 구현은 판매 대기금 차감·지갑 입금·수령 영수증의 원자 저장이다.

## 31. T5b3 PostgreSQL 판매대금 부분 수령·영수증 (2026-11-12)

`IAuctionClaimRepository`/`PostgresAuctionClaimRepository`가 수령 대기금 조회와 원자 수령을 담당한다.
인증한 application이 Claimant·판매글 ID·요청 ID·대기금 Revision·검토한 재화 코드·요청액을 구성한다.
입금할 지갑 소유자나 잔액 delta는 명령으로 받지 않는다. 내부 PG 경로이며 Memory 경매 저장소·경매 API/DI/UI 연결은 후속이다.

- 스키마 v14 `0014_auction_claims.sql`은 요청별 불변 수령 영수증을 추가한다. 기존 v1~v13 SQL은 변경하지 않는다.
  요청 ID와 전체 명령 SHA-256, 실제 수령자, 판매글, 지급액, 결과 JSON과 DB 시각을 기록한다.
  대기금의 원래 판매자·재화·지갑·최초 금액은 v13 구매 증거와 비교하며 불일치하면 쓰기 전에 실패한다.
- 조회/수령은 판매자와 같은 계정이며 현재 캐릭터 문맥에서 해석한 지갑이 판매 당시 지갑과 같아야 한다.
  Account는 동일 계정 부캐, Roster는 동일 계정·동일 로스터 부캐 수령을 허용한다. Character는 판매한 캐릭터만 허용한다.
  다른 계정과 다른 로스터/캐릭터의 대기금은 조회에서 숨기고 수령은 거절한다. 타인 캐릭터 ID 위조도 기존 소유 검사로 거절한다.
- 수령액은 `min(요청액, 잔여 대기금, 현재 지갑 상한-현재 잔액)`이다. 최대 int64 범위를 정수로 처리한다.
  일부만 지급돼도 나머지는 같은 대기금에 남긴다. 지갑 포화나 소진된 대기금은 지급액0의 성공 영수증으로 확정하며
  대기금/지갑 Revision을 증가시키지 않는다. 이후 지갑 여유가 생겼다면 새 요청 ID로 수령해야 한다.
  같은 요청 재시도는 0원 결과를 포함해 원래 결과만 재생한다.
- service(shared)→수령 계정→공통 요청/판매글 gate→캐릭터 FK→재화 정의(FOR SHARE)→지갑 순서로 잠근다.
  Open·계정 제재·수령 캐릭터 로비 lease·활성 재화 정의·지갑 범위/상한을 검사한다. 입장/제재 변경은 공통 계정 잠금으로 순차 처리한다.
  대기금 CAS/Revision과 지갑 CAS/Revision, 수령 영수증은 하나의 트랜잭션에서 커밋한다.
  일반 입금과 다른 판매글의 수령도 같은 지갑 잠금을 사용하므로 지갑 상한을 초과하거나 잔여 대기금을 버리지 않는다.
  기존 직거래 예약은 해제/소비하지 않으며 입금 뒤에도 기존 사용 가능 잔액 규칙이 적용된다.
- 같은 판매글의 서로 다른 요청은 검토한 대기금 Revision으로 한 번만 차감된다. 등록/구매/반환/수령 전체가 요청 gate와
  교차 영수증 검사를 공유하므로 다른 종류에 같은 요청 ID를 쓰면 충돌한다.
  수령 영수증은 현재 정책/Revision 검사보다 먼저 조회한다. 이후 추가 수령으로 대기금이 소진되거나 Drain/제재가 적용돼도
  원래 수령 결과를 복원하며 재입금하지 않는다. 구매 당시 불변 영수증도 수령으로 바뀌지 않는다.

유지 러너 `Scripts/Tests/Run-AuctionClaimTests.ps1`은 게시 HEAD에 명시한 입력만 덧씌운 사설 사본과
본인 라벨 PG17/tmpfs·동적 loopback 포트·독립 DB를 사용한다. v13→v14/기존 아이템 보존, 부분/0원/소진 수령,
세 저장 단계의 trigger 실패 전체 롤백, 중복/교차 종류 요청, 동일/다른 대기금과 일반 입금 경합, 직거래 예약 보존,
지갑 세 범위/최대 int64·제재/Drain/lease·별도 프로세스 영수증 복원을 검사한다.
실제 PG 수령111/별도 재개2·구매219/재개2·등록/반환131/재개2·경매 도메인1134·직거래105,
기존 HTTP Memory541/PG553·migration 순수/명령7이 통과했다. Release 두 빌드 경고0/오류0이며 입력/러너 SHA가 일치한다.
작은 명령/입력·모듈 해시/최종 정리 근거는 `Saved/BuildChecks/AuctionClaim-20261112/Completion.json`에 로컬 보관한다.
원본 개발 DB migration·UE/Steam 실행 검증은 수행하지 않는다. 다음은 Memory 경매 저장소의 동일 계약과 경매 조회/인증 API 연결이다.

## 32. T5c Memory 경매 원자 저장 (2026-11-12)

`InMemoryAuctionRepository`가 기존 `IAuctionEscrowRepository`·`IAuctionPurchaseRepository`·`IAuctionClaimRepository`를 구현한다.
등록/부분 보관/취소/만료, 구매자 차감/배달/판매 대기금/수수료, 판매대금 부분·0원 수령에 PostgreSQL과 같은 명령·도메인 규칙을 적용한다.
이번 범위는 내부 Memory 저장소이며 경매 조회·검색/인증 API·DI/UI 공개는 후속이다.

- 기존 `InMemoryGameRepository`의 dungeon gate→아이템·재화가 공유하는 `InMemoryTransactionGate` 순서로 처리한다.
  생성자는 game/item/economy가 같은 gate를 사용하는지 검사한다. 잠금 안에서는 동기 완료하는 구체 Memory 저장소만 호출하며 외부 I/O는 하지 않는다.
- 아이템·지갑·판매글·대기금·영수증을 하나의 작업으로 처리한다. 예외나 마지막 취소 검사 실패 시 아이템/재화 스냅샷과 경매 상태를 모두 복원한다.
  직거래 예약금/예약 스택은 기존 공통 gate로 보호하며 임의 해제하지 않는다. 일반 아이템 commit은 실제 Auction 위치/전용 보관 owner와
  그 owner에 남은 tombstone의 변경을 거절하므로 보관 물품 탈취나 소비 ID 부활이 불가능하다.
- 등록 수/소유 레코드 한도, 현재 Auction 허용·만료·귀속·중첩 상한, 검토한 Revision/가격/재화,
  계정 제재/Open/입장 lease, 가방 합치기→빈 칸→우편, Account/Roster/Character 지갑 권한과 수령 잔여금 보존을 적용한다.
  판매자 던전 lease는 구매를 막지 않으며 구매자/수령자만 로비를 요구한다. 취소/만료 반환과 확정 영수증 복원은 Drain/제재 중에도 가능하다.
- 등록/반환·구매·수령의 공통 요청 ID와 종류/명령 지문을 함께 비교해 교차 종류 재사용도 거절한다.
  판매글/대기금/영수증은 gate에 JSON으로 저장해 호출자가 반환 컬렉션을 수정해도 저장 상태가 바뀌지 않는다.
  같은 gate를 사용하는 저장소 인스턴스를 다시 만들어도 원래 영수증을 복원한다. 프로세스 종료 뒤의 영속성은 제공하지 않는다.

유지 러너 `Scripts/Tests/Run-AuctionMemoryTests.ps1`이 게시 HEAD+명시7소스/러너를 자기 사본에서 고정했다.
최종 실제 Memory 경매186·경매 도메인1134·기존 Memory 직거래 세션320·기존 직거래 HTTP541·직거래 도메인105를 통과했다.
전체/부분 보관·반환/자연 만료·배달/우편·예약 자산/수령 한도·세 지갑 범위/최대 int64·제재/Drain/입장,
반환 JSON 격리/같은 gate 재개방·구매/취소/두 구매자/수령 경합과 구매/수령의 늦은 취소 전체 복원을 확인했다.
기존 `MemorySessionCases`의 재료 슬롯/교환 위치 fixture 두 곳만 현재 재료 탭160~239 기준으로 갱신해 실제 직거래 회귀를 유지한다.
초기 결과 컬렉션 형식 가정 실패와 기존 탭 이전 fixture 실패는 최종 성공과 구분한다. 최종 Release 경고0/오류0·입력/러너 SHA 동일이다.
작은 명령/소스·모듈 해시/정리 근거는 `Saved/BuildChecks/AuctionMemory-20261112/Completion.json`에 로컬 보관한다.
이번 결과는 Memory 내부 원자 처리/기존 직거래 HTTP 검사이며 PostgreSQL 재검증·경매 API/UE/Steam 검증과 구분한다.
다음은 두 저장소에 대한 경매 조회·검색 및 인증 API 연결이다.

## 33. T5d 경매 조회·인증 API·만료 worker 연결 (2026-11-12)

`AuctionApplication`/`AuctionApiEndpoints`와 `AddAuctionServices`가 PG/Memory 경매 저장소를 실제 Backend에 연결한다.
`Auctions:Enabled`는 기본 false이며 기존 `TradeItemPolicy([])`는 유지한다. 이 연결은 실제 콘텐츠의 거래 허용이나 UE/UI 공개를 뜻하지 않는다.
새 DDL은 없으며 기존 스키마 v14가 필요하다. 새 정책 설정은 `AuctionOptions`에서 가격/기간/수수료·등록 수/보유 레코드 한도를 검사한다.
비활성 기본값은 출시 경제 정책 확정이 아니다.

경로 기준은 `/api/characters/{characterId}/auctions`다. 모든 요청은 유효한 Player bearer와 해당 캐릭터 소유권을 요구한다.
관리자·GameServer·telemetry 전용 자격은 거절하며 요청 body에서 계정/판매자/구매자/지갑/서버 수수료/ItemRecord를 지정할 수 없다.

| 메서드/하위 경로 | 동작 |
|---|---|
| `GET /` | 현재 미만료 Active 공개 검색 |
| `GET /mine` | 인증 계정의 판매글/종료 이력 페이지 |
| `GET /{listingId}` | 공개 Active 상세 또는 본인 계정의 종료/대기 상세 |
| `GET /{listingId}/payable` | 저장소의 지갑 범위 권한을 만족하는 현재 대기금 |
| `GET /requests/{requestId}` | 같은 계정·같은 캐릭터가 실행한 불변 요청 영수증 |
| `POST /{listingId}/register` | `requestId,itemId,expectedItemRevision,quantity,totalPrice,expiresAt` |
| `POST /{listingId}/purchase` | `requestId,expectedRevision,expectedCurrencyCode,totalPrice` |
| `POST /{listingId}/cancel` | `requestId,expectedRevision` |
| `POST /{listingId}/claim` | `requestId,expectedRevision,expectedCurrencyCode,requestedAmount` |

- 공개 검색은 `limit`(기본20/최대50), 정확한 `definitionName`/`currencyCode`, `minimumPrice`/`maximumPrice`, 불투명 `cursor`만 받는다.
  SQL/Memory 모두 마이크로초 만료 시각→판매글 UUID 순서로 이동한다. 고정된 필터로 다음 cursor를 사용하며 검색 중 종료된 행은 빠질 수 있다.
  응답은 가격/재화/수량/아이템 옵션/만료·Revision만 제공하고 계정·지갑 소유자·보관 ID·생성 seed/출처·내부 영수증을 내보내지 않는다.
  본인 계정의 상세/이력에만 판매 캐릭터와 판매 순대금을 표시한다. 종료된 외부 판매글과 외부 대기금/요청 영수증은 404로 숨긴다.
- 금액과 Revision은 정규형 십진 문자열이다. 양수·int64 범위·Revision 소진 여부를 검사하며 숫자 JSON/부호/선행0을 거절한다.
  본문은 JSON만 허용하며 8KiB/깊이12 한도, 중복 키·알 수 없는 필드·동작에 맞지 않는 필드를 거절한다. chunked 본문도 같은 한도를 적용한다.
  등록 만료 시각은 절대 시각으로 보내고 재시도 때 유지한다. 재화/가격 범위/수수료는 서버가 구성하며 등록 이후 재시도는 원래 서버 조건을 사용한다.
- 새 등록/구매/공개 검색은 기능 플래그를 검사한다. 플래그를 꺼도 내 이력/영수증·취소·대금 수령은 열어 자산 회수와 확정 결과 확인을 유지한다.
  등록/구매 재전송이 비활성으로 거절되면 원래 요청 ID의 GET 영수증으로 복구한다. 404는 현재 확인된 영수증이 없다는 뜻이며 진행 중 커밋의 실패 증거가 아니다.
  불확정 요청은 원래 ID/본문을 보존하고 임의의 새 ID로 다시 지급받으려 하지 않는다. mutation/영수증의 아이템·잔액은 커밋 당시 스냅샷이며,
  이를 현재 자산에 delta로 재적용하지 않는다. UE 연결 시 기존 소유 아이템/지갑 조회로 최신 상태를 갱신해야 한다.
- 계정 기준 검색30회/분·명령/기타 조회120회/분 제한을 적용하며 부캐도 예산을 공유한다. 이는 단일 Backend 인스턴스 제한이다.
  인증 실패401·역할/소유 거절403·숨김/비활성404·입력400·충돌409·제한429와 Retry-After를 사용한다.
  실제 제재는 세션을 회수하므로 기존 토큰은401로 거절된다. 저장소 Open/제재/입장·자산 최종 검사는 유지하며 Drain은503으로 응답한다.
  경매 핸들러에서 처리한 응답은 오류와 함께 no-store를 사용한다.
- `AuctionExpiryWorker`는 비활성/Drain 중에도 5초마다 최대50개를 조회해 서버 전용 Expire 명령을 수행한다.
  새 worker 요청 ID와 판매글 CAS가 다중 worker의 중복 반환을 막는다. 막힌 반환이 앞50개를 채워도 cursor로 뒤의 판매글을 순회하고 끝에서 다시 재시도한다.
  HTTP에 Expire 동작은 제공하지 않는다. 보유 한도 등으로 반환이 막히면 보관/미종료 상태를 유지한다.

유지 러너 `Scripts/Tests/Run-AuctionApiTests.ps1`은 게시 HEAD+명시15소스/러너의 사설 사본과 라벨 PG17/tmpfs·독립 DB·loopback 동적 HTTP 포트를 사용한다.
실제 bearer HTTP에서 Memory405/PG306, 새 실제 Program 프로세스의 인증/DI·비활성 영수증 복구·hosted 만료4를 확인했다.
공개 필드/외부 이력 비공개, 같은 만료 시각의 페이지 이동, 중복 구매/수령·정책 변경 뒤 등록 재시도, 최대 int64,
역할/소유·제재 세션 회수·Drain/입장·본문/쿼리 한도와 계정 예산, 두 만료 worker/막힌50개 뒤 반환을 검사한다.
기존 Memory경매186/경매 도메인1134/직거래105·기존 직거래 HTTP Memory541/PG553·migration 순수/명령7도 통과했다.
최종 명령·소스/러너·모듈 해시와 정리 근거는 `Saved/BuildChecks/AuctionApi-20261112/Completion.json`에 로컬 보관한다.
최종 Release 빌드 두 건에 오류·경고가 없었다.

원본 개발 DB migration·경매 UE/Steam/다중 PC 검증은 수행하지 않는다. 다음은 UE 경매 화면·전송/복구·최신 자산 갱신 연결이다.

## 34. T5e1 UE 경매 계약·명령·불확정 요청 모델 (2026-11-12)

`FRPGAuctionClient`와 `RPGAuction::DecodeListing/DecodePage/DecodePayable`가 UE 화면/전송 계층의 기반 계약을 제공한다.
순수 게임 스레드 모델이며 UObject·HTTP·디스크 저널·로비 수명·실제 경매 위젯에는 아직 연결하지 않았다.
기존 거래의 계정/캐릭터/Endpoint scope와 엄격 JSON 읽기를 재사용하며 별도 경매 명령/영수증 상태를 유지한다.

- 가격·대기금·Revision은 십진 문자열을 int64로 복원하고 숫자 JSON·선행0·부호·지수·오버플로를 거절한다.
  등록 의도의 수량은 정수 JSON 토큰만 허용한다. DTO의 수량/정의 버전/옵션·내구도·귀속·성장 정보도 범위를 검사한다.
  엔진 기본 ISO 파서의 밀리초 반올림 대신 소수점7자리/UTC offset을 직접 검사해 백엔드의100ns 시각을 보존한다.
  등록 본문의 만료 시각도 같은 정밀도로 기록하며 재시도 때 다시 만들지 않는다.
- 공개/내 판매글 구분, Sold/Cancelled/Expired 상태, 내 대기금의 최초/잔여 금액, 공개 최대50행·중복 ID·cursor 문자/512자 한도를 검사한다.
  JSON 중복 키/깊이·UTF8 크기를 검사하며 상세64KiB·페이지2MiB·영수증4MiB·명령8KiB를 상한으로 둔다.
  잘못되거나 상한을 넘은 응답은 적용하지 않고 출력/불확정 요청을 보존한다.
- 등록/구매/취소/수령은 새 UUID와 `/api/characters/.../auctions/...` 경로·원래 본문을 한 번만 만든다.
  서버 전용 Expire·계정/지갑·수수료·인증정보를 명령에 넣지 않으며, 준비된 요청이 있으면 다른 명령을 만들지 않는다.
  준비/전송 중/불확정 상태와 세대/순번 ticket으로 이전 시도와 Endpoint·계정·캐릭터 변경 전 callback을 무시한다.
- 200 응답이어도 원래 요청 ID·종류·판매글·예상 Revision·검토한 가격/재화·정상 종료 상태·커밋 시각을 만족하는 영수증만 완료로 처리한다.
  수령은 지급액≤요청액, 잔여금/잔액과 양수 지급의 Revision 증가를 확인한다. 지급액0도 Revision 유지의 정상 완료다.
  성공은 최신 자산 재조회 필요 플래그만 세우며 과거 영수증 수량/잔액을 게임 자산에 delta로 적용하지 않는다.
  최신 자산 반영 완료의 확인도 요청 ID와 일치해야 하므로 오래된 갱신 callback이 새 완료 상태를 지우지 못한다.
- 첫 시도의 알려진 명시적 거절만 요청을 해제한다. 응답 유실·401/429/5xx·잘못된 성공 응답·nonce 충돌과
  한 번이라도 불확정이었던 요청은 원래 ID/본문을 유지한다. 요청 영수증 GET의404도 미커밋 증거로 취급하지 않는다.
  재시도와 영수증 조회는 서로 겹치지 않으며 일치하는 영수증이 있어야 불확정을 해제한다.
- `ExportPending/RestorePending`은 scope·경로·종류·요청 ID·본문을 검사한다. 인증정보나 추론한 결과는 내보내지 않는다.
  새 모델에 같은 scope로 복원한 명령은 저장 당시 준비 상태였어도 항상 Unknown이다.
  Bind/Reset은 신원 경계이며 재시도 수단이 아니다. 전송 전 디스크 저장 장벽과 세션 종료/재생성 시 저널 연결은 다음 단계에서 수행해야 한다.

유지 러너 `Scripts/Tests/Run-AuctionClientTests.ps1`은 게시 Backend 사본+명시2검사 소스로 실제 Memory 저장/검색과
프로덕션 `AuctionApiContracts`에서 JSON13개를 생성한다. Native 검사에서는 최상위 requestId만 현재 클라이언트 nonce로 바꿔 대입하며 실제 HTTP 왕복은 아니다.
선택한 UE 소스와 기존 거래 읽기 의존성만 최소 모듈로 컴파일/링크하고, 동일한 private DLL을 실제 UE5.8 Cmd/NullRHI에서 로드했다.
최종 경매6+기존 거래6 native Success·검사 오류/경고0·UE 종료0, Backend Release 및 native 빌드0·컴파일 경고/오류0·11입력/러너 SHA 동일이다.
초기 proof 디렉터리/UE5.8 JSON 키 저장 타입/최소 모듈 링크 의존성과 수량 토큰·검사 배열 자기 참조 실패는 최종 성공과 구분한다.
작은 명령·fixture/소스/모듈 해시와 결과는 `Saved/BuildChecks/AuctionClient-20261112/Completion.json`에 로컬 보관한다.
폐기한 DLL 해시는 당시 근거이며 원본 게임 DLL 설치/전체 게임 링크·경매 HTTP·저널 파일·실제 UI/Steam 검증과 구분한다.
다음은 Player 인증 HTTP 어댑터·전송 전 저널 저장/복구·로비 수명 연결 후 경매 위젯/최신 자산 갱신이다.

## 35. T5e2 UE Player 경매 HTTP 전송 (2026-11-12)

`UHttpWebManager::CreatePlayerAuctionTransport()`가 비공개 Player 인증을 사용하는 `IRPGAuctionTransport`를 만든다. DungeonServer/dedicated 역할과 잘못된 Player 신원은 생성한 어댑터의 전송 문맥에서 거절한다. 로그인 갱신·로그아웃 중에는 신원만 유지하고 새 전송을 막는다. 완료 시에도 같은 계정·설정 주소·정확한 인증 값과 Player 전송 가능 상태를 확인하며, 이전 문맥의 상태 코드·본문·재시도 지연을 전달하지 않는다. 현재 인증의 401만 기존 인증 상태를 무효화한다. 서비스/관리자 인증으로 대체하지 않는다.

- 모델이 검증한 등록/구매/취소/수령 의도의 계정·캐릭터·주소를 현재 문맥과 비교하고 원래 요청 ID/본문을 그대로 POST한다. 모델의 `/api/characters/...` 경로를 기존 API 루트 주소(`/api`)에 맞춰 연결해 중복 `/api`를 만들지 않는다. 어댑터는 자동 재시도·nonce 교체·영수증의 자산 delta 적용을 하지 않는다.
- 검색/내 판매글·상세·대기금·원래 요청의 영수증 조회를 별도 고정 경로로 제공한다. 검색은 형식화된 limit/정의명/재화/양수 int64 가격 범위/불투명 cursor만 받고 값을 URL 인코딩한다. 임의 URL/헤더/동작을 받는 공개 전송 메서드는 없다.
- 게임 스레드 단일 요청, 1~30초 timeout, JSON/no-store, 페이지 2MiB·상세/대기금64KiB·명령/영수증4MiB 응답 한도를 적용한다. 429/503의 숫자 Retry-After를 1~3600초로 제한하고 없는/잘못된 값은60초로 돌려준다. 빈/초과 응답의 최종 결과 판정은 기존 모델이 맡는다. 취소/폐기 후 늦은 콜백을 막고, 정상 콜백 전에 단일 요청 상태를 해제해 다음 요청의 재진입을 허용한다.

유지 검사 `Run-AuctionTransportTests.ps1`은 사설 소스 사본의 최소 UE5.8 HTTP 모듈과 실제 ASP.NET Memory bearer 경매 API를 실행한다. 테스트 전용 저장소 decorator만 첫 구매의 **커밋 후 503**을 주입한다. 실제 원래 요청 영수증 복구와 동일 UUID/본문 재전송의 성공을 함께 확인하며 POST2회의 SHA가 같고 구매자 잔액301/수량4로 결제·배달이 한 번이다. 공개/내 판매 이력·대기금·인코딩된 한글/구분자 필터, 잘못된 토큰401·관리자/외부 캐릭터403, 토큰/계정/주소 변경 응답 차단·인증 부재/변조 의도/검색 입력 거절·단일 요청·콜백 재진입·취소/폐기를 검사한다. 실제 배포 factory 실행이나 Steam 증명은 아니다.

최종 native `ProjectRPG.Auction.Transport.MemoryHttp` Success/검사 오류·경고0/UE 종료0, 최소 모듈12단계 컴파일/링크0·Backend Release 경고0/오류0이다. native 시작 전 기존 자동화 조건 Error15·ACL 에셋 경고4는 검사 결과와 구분한다. `Run-AuctionIntegrationCompile.ps1`은 게시 프로젝트/플러그인 전체 UHT와 실제 Manager factory·어댑터 CPP2를 분리 NoPCH로 컴파일해 종료0을 확인했다. 전체 게임 모듈 링크·설치 DLL 반영·PG/Steam/화면/저널 파일 검증은 포함하지 않는다. 14개 native/Backend 입력 및 통합4입력·실행기 SHA가 유지됐다. 초기 테스트 서버 필드/latent 캡처 컴파일 실패와 최종 성공을 구분한다.

## 36. T5e3 경매 영속 의도·로비 소유 조율자 (2026-11-13)

`FRPGAuctionIntentJournal`은 Windows의 `Saved/AuctionIntents/v1`에 경매 명령 하나의 원래 요청 ID·판매글 ID·동작·경로·본문을 보관한다. 정규화한 API 주소/계정/캐릭터의 SHA-256으로 파일 범위를 나누고 주소·계정·인증 값을 JSON에 기록하지 않는다. 별도 `AuctionIntentScope.v1`/`AuctionIntent.v1` 접두어로 직거래 파일과 구분한다. 체크섬은 로컬 손상 감지이며 인증·서버 커밋 증거가 아니다.

- 64KiB·엄격 JSON/필수9필드·버전/범위·동작/경로/nonce/본문 계약·체크섬을 검사한다. 로드한 의도는 항상 Unknown이다. 상대 경로·연결된 경로/조상·디렉터리 파일·잘못된 파일은 거절한다. Windows 파일 잠금으로 각 저장 연산을 직렬화하고 같은 디렉터리의 고유 임시 파일 쓰기/flush 후 기존 파일을 교체하지 않는 이동을 사용한다. 기존 정상/손상 파일은 새 명령으로 덮어쓰지 않는다.
- 삭제는 메모리에서 확인한 원래 범위·요청·판매글·동작·경로·전체 본문과 디스크의 정상 파일이 모두 같은 경우에만 수행한다. 손상·잠금·다른 명령은 보존한다. 프로세스 종료/화면 폐기/로그아웃/전송 취소는 삭제 조건이 아니다. 여러 클라이언트의 실제 결제 중복은 서버의 동일 요청 원자 저장으로 막으며 파일 잠금을 서버 트랜잭션의 대체물로 사용하지 않는다.

`FRPGAuctionCoordinator`는 새 의도를 **디스크에 먼저 저장한 뒤** 기존 Player HTTP 어댑터로 보낸다. 저장 실패 때 전송/교체를 막고 오류를 노출한다. 정상 영수증 또는 불확정이 되기 전의 명시적인 확정 거절만 원래 의도를 compare-clear한다. 삭제 실패 중에는 결과와 삭제할 원래 의도를 유지하며 다음 명령을 막는다. 새로 실행한 조율자·Tick·위젯 재생성은 HTTP를 보내지 않는다. 사용자가 `Recover()`로 원래 요청 영수증을 조회하거나 `Retry()`로 원래 UUID/본문을 재전송한다. 복원된 요청의 404·일반4xx·잘못된 성공·인증/전송 오류는 성공/실패 증거로 바꾸지 않는다.

Retry-After가 있는429/503은 1~3600초(잘못된 값/누락60초), 그 외 미확정은 최소1초 뒤에만 다음 조회/재전송을 허용하며 단조 시간으로 시계 역행을 막는다. 인증 만료는 신원을 유지하고 전송을 기다린다. 자동 네트워크 재시도는 없으며 저장 차단의 로컬 재검사만2초 간격이다. 시작/종료/저장 오류 해소를 변경 알림으로 전달하고 재진입 종료에 안전하게 처리한다.

`URPGAuctionSubsystem`이 주 LocalPlayer마다 조율자를 소유한다. 로컬 로비·현재 Player/선택 캐릭터 문맥을 확인하고, 강제 캐릭터 변경/여행 시 이전 콜백을 취소해 디스크 의도만 보존한다. 계정/서버가 바뀌면 기존 선택을 새 신원의 권한으로 사용하지 않고 선택 해제/다른 선택을 기다린다. 유효한 신원으로 돌아오면 원래 파일을 불확정으로 다시 읽는다. UI의 수명과 독립된0.25초 ticker는 명령을 자동 전송하지 않는다.

새 등록/구매용 클라이언트 `bAuctionsEnabled`는 기본 false다. 비활성 중에도 기존 요청 복구와 적격 문맥의 취소/대금 수령 경로는 유지한다. 로비 표시·frontend busy·로그아웃의 최초 검사 및 실제 로그아웃 직전 검사에 경매 busy/미확정/저장 차단을 추가해 캐릭터 선택·입장·로그아웃을 막는다. 경매 화면 버튼/목록/재시도 안내는 이번 변경에 포함하지 않았다.

영수증의 잔액/아이템을 현재 자산에 적용하지 않는다. 성공 후에는 기존 모델의 `NeedsAssetRefresh`를 유지하며 최신 자산을 읽은 native projection 소유자가 동일 요청 ID를 확인해야 다음 명령을 준비할 수 있다. 실제 최신 인벤토리/우편/지갑 조회와 경매 화면 연결은 후속이다.
검증은 `Run-AuctionRecoveryTests.ps1`의 게시 Backend 저장/조회/실제 API 매퍼 JSON13과 사설 UE5.8 최소 모듈을 사용했다. 전송은 모의 어댑터이며 원래 JSON의 요청 ID만 각 명령에 맞춘 계약 검사다. 최종 같은 DLL의 첫 UE12개·별도 두 번째 UE 재시작1개, 총13 Success/검사 오류·경고0·각 종료0이다. 원본문/범위 복원·저장 선행·기존/손상/중복/큰 파일·잠금/연결 경로·정확한 compare-clear·삭제 실패/수리·명시 복구/404·Retry-After/시계 역행·인증 만료·캐릭터/계정/여행·늦은 응답·재진입 종료·상태 알림을 확인했다. 기동 자동화 Error15와 ACL 경고4는 각 프로세스의 검사 시작 전 기록으로 구분한다. 초기 출력 경로 제한/최소 러너의 HTTP CPP 링크 누락을 고쳤고 최종 저장 해소/시작 알림까지 보강한 입력으로 재검사했다.

Backend Release 경고0/오류0, 최소 native14단계 링크0·`Run-AuctionRecoveryIntegrationCompile.ps1`의 전체 게시 UHT 및 실제 저널/조율자/Subsystem/로비 Widget/로그아웃 Subsystem CPP5 컴파일0이다. native17입력·통합8입력/러너 SHA가 유지됐다. 전체 게임 모듈 링크·설치 DLL 반영·실제 로비 UI 실행·프로세스 재시작 HTTP 왕복·PG/Steam은 이번 증거에 포함하지 않는다. 자기6회 사본/저널fixture/PID/OBJ/DLL/cache **447,427,873 bytes**를 finally 폐기해 `Saved/AR` 잔여/새 예외0이며, 원본 DLL/공유 빌드/DB/다른 담당 변경을 보존했다. 작은 로컬 근거는 `Saved/BuildChecks/AuctionRecovery-20261113/Completion.json`이다. 폐기한 모듈 해시는 당시 증거만 유지한다.

## 37. T5e4 영수증 이후 최신 자산 일관 조회 (2026-11-13)

`GET /api/characters/{characterId}/auctions/requests/{requestId}/assets`는 해당 Player 계정·캐릭터의 확정 경매 요청을 확인한 뒤 **현재** Character 소유 물품과 Account/Roster/Character 지갑을 함께 읽는다. 응답은 `requestId,characterId,observedAt,isComplete,wallet,items`이며 기존 아이템/지갑 계약을 사용한다. 불변 등록/구매/취소/수령 영수증의 과거 자산을 다시 내보내는 경로가 아니다. 이후 다른 지급/소비가 발생하면 같은 요청 ID의 자산 조회도 최신 값으로 바뀌며 영수증은 유지된다.

- Memory는 기존 dungeon→자산 공통 read gate 안에서 영수증·현재 소유·아이템·지갑을 읽고 컬렉션을 복사한다. PG는 읽기 전용 Repeatable Read 트랜잭션 하나에서 같은 조회를 수행한다. schema 변경/자산 쓰기는 없다.
- ActorAsync의 Player 역할/현재 캐릭터 소유·계정당 기타 조회 예산120/분을 적용한다. 동일 계정 부캐도 원래 요청 캐릭터가 다르면404이며, 외부 요청/없는 요청도404로 숨긴다. 관리자/서버 자격으로 대체하지 않는다. 기능 비활성 중에도 복구용 조회를 유지하고 no-store를 사용한다.
- 활성 Character 소유 레코드만 최대501개를 조사한다. 500개를 넘으면 완전한 응답으로 표시하지 않고 오류를 반환한다. 시스템 보관·다른 캐릭터/계정 소유 기록은 제외하며 인벤토리와 우편을 기존 projection mapper로 분리한다. 금액/Revision은 이 조회에서 기존 자산 API의 숫자 토큰 계약을 따르며 경매 명령의 문자열 int64 계약과 구분한다.

UE의 `SendAssets`는 기존 비공개 Player HTTP 문맥/단일 요청/4MiB 한도를 재사용한다. 조율자의 명시적인 `ReloadAssets()`는 확정 영수증의 요청 ID를 고정하고 pending/저장 차단/다른 전송이 있으면 시작하지 않는다. 기능 플래그가 꺼져도 적격 로비·인증 문맥의 갱신은 허용한다. 공통 `FRPGTradeAssets::DecodeOwned`가 계정/캐릭터·완전성·정수 토큰/int64·중복/외부 소유·수량·지갑 범위/상한·최대 레코드를 검사하고 기존 직거래의 Decode는 먼저 원래 세션 검사를 유지한다.

`URPGAuctionSubsystem`은 기존 `URPGEquipmentMutationSubsystem`의 BeginExternalRead/ApplyExternalRead/IsExternalReadCurrent에 연결한다. 같은 읽기 ticket의 최신 projection이 성공한 경우에만 해당 경매 요청의 NeedsAssetRefresh를 해제하고 다음 명령 준비를 허용한다. 더 새로운 읽기/변경·신원/캐릭터/여행·종료·잘못된 요청 ID·형식 오류·실패한 반영은 현재 자산으로 승인하지 않는다. 델타/영수증 아이템 재적용 없이 스냅샷으로 교체하고 재조회도 중복 지급하지 않는다. 이 단계는 조회와 native projection 연결이며 경매 화면·버튼·목록·가격 동의 UI는 후속이다.

최종 검증은 실제 bearer HTTP 경매 Memory456/PG357·기존 직거래 Memory541/PG553, Backend Release 경고0/오류0이다. 사설 프로젝트에만 fixture의 Item.Ore/Stat.Value 태그를 등록하고 원본 태그 사전/허용 정책은 보존했다. 실제 저장/조회+생산 매퍼 JSON14를 최소 UE5.8+게시 inventory plugin에 읽혀 full int64·정수 토큰·완전성/소유/중복/미지 태그·기본 장비 보존·우편 분리·잘못된 요청·projection 세대/반영 실패·즉시 선택 변경·재진입/늦은 응답을 검사했다. 전송/반영 sink는 모의이며 실제 경매 HTTP↔UE 자산 왕복이나 실제 로비 화면 검증은 아니다. 최종 native15+별도 재시작1, 총16 Success/검사 오류·경고0/각 UE0·독립51단계 링크0·전체 게시 UHT/실제 조율자·Subsystem·HTTP·공통 codec CPP4 컴파일0이다. native32·통합10·API18입력/러너 SHA를 확인했다. 기존 재시작 검사 진입점은 같은 기존13검사를 포함하는 유지 러너로 위임해 새 codec/plugin 의존성을 반영했다.

초기 시작 아이템 수 가정·매퍼 접근/테스트 문자열 오버로드·사설 태그 사전 누락에 따른 실패와 최종 성공을 구분한다. 각 native 기동 Error15/ACL 경고4는 검사 이전 기록이다. 자기11회 사본/PCH/OBJ/DLL/fixture/PID와 사설 PG를 정리하고 **11,706,684,339 bytes**를 폐기해 Saved/AA 잔여/새 예외0이다. 원본 DLL/공유 빌드·DB/에셋/다른 담당 변경을 보존했다. 작은 로컬 근거 Saved/BuildChecks/AuctionAssets-20261113/Completion.json·당시 모듈/소스 해시만 유지하며 폐기된 바이너리의 재실행 가능성을 뜻하지 않는다. 경매 조회·복구 화면은 후속이다.

## 38. T5e5 경매 조회·복구 UMG 화면 (2026-11-13)

로비의 `경매 내역 · 처리 결과` 메뉴가 LocalPlayer의 기존 `URPGAuctionSubsystem`/조율자를 바라보는 `URPGAuctionWidget`을 연다. 화면은 공개 판매 목록(현재 클라이언트 경매 플래그가 켜진 경우)·내 판매 내역·다음 페이지·선택한 내역의 현재 상세 조회만 제공한다. 클라이언트 플래그가 꺼져도 적격 로비/선택 캐릭터의 내 내역과 기존 요청 복구 화면은 유지하며 공개 목록 버튼은 숨긴다. 새 등록/구매/취소/대금 수령을 만드는 버튼은 이 단계에 없다.

- 조회는 명시적으로 누른 버튼에서만 전송한다. 위젯 생성·재생성·Tick·목록 선택·닫기는 HTTP를 자동 호출하지 않는다. 조율자의0.25초 view 알림은 로컬 상태/인증/재시도 마감과 버튼 표시를 갱신하며 기존 OnChanged 구독을 덮어쓰지 않는다.
- 조회 역시 기존 단일 전송/신원 세대와 Retry-After/단조 시간을 사용한다. 페이지가 바뀌면 선택과 상세를 지우고 새로운 PageToken을 발급한다. 상세/다음 페이지는 표시한 토큰과 현재 페이지의 ID/cursor를 다시 검사하며, 다른 캐릭터/계정/주소/여행의 늦은 응답은 적용하지 않는다. GET 실패/잘못된 성공은 불변 명령·영수증을 바꾸지 않는다.
- 사용자가 직접 선택하기 전에는 상세 버튼이 활성화되지 않는다. 같은 이름/가격의 항목도 표시 순번과 내부 ID 배열로 구분하고 GUID·요청 경로·태그·계정 ID를 표시 문자열로 사용하지 않는다. 물품의 이름/버전/옵션은 기존 직거래의 로컬 정의/표시 사전으로 해석하며 알 수 없는 항목은 표시 정보 미확인으로 안내한다. Gold 외 재화는 임의의 표시명을 만들지 않는다.
- 미확정 요청에는 결과 확인(GET)과 원래 요청 재시도(동일 UUID/본문)를 구분해 보여준다. 재시도가 이전 내용으로 실제 처리될 수 있음을 설명하며 새 거래를 만들지 않는다. 저장 차단에는 별도의 `저장 상태 다시 확인`만 제공한다. 이 재검사는 파일을 복원해도 HTTP를 보내지 않는다.
- 확정 요청에는 최신 물품/우편/재화 읽기를 연결한다. 화면은 기존 자산 조회/읽기 ticket·projection 승인을 사용하며 영수증 delta를 재적용하지 않는다. 최신 projection의 소지·장착 칸/우편 물품 칸과 보유 Gold를 표시한다. 복구·저장·자산 버튼/도움말은 관련 상태가 있을 때만 보인다.
- 닫기/Escape·로비 Widget 해제는 view 구독과 포커스만 정리한다. 조율자/저널·진행 중 요청은 유지하고, 닫힌 위젯의 지연 클릭은 무시한다. 로비가 다시 열거나 위젯을 다시 만들어도 명령을 자동 재전송하지 않는다. 기존 로비의 선택/입장/로그아웃 차단은 조율자 상태를 계속 사용한다.
- 위젯은 처음 표시한 서버/계정/캐릭터에 고정하며, 신원이 달라지면 닫는다. 클릭 직전에도 신원을 재확인해 다음 view Tick 전에 발생한 캐릭터 변경이 다른 캐릭터의 저장된 요청 재시도로 이어지지 않게 한다. 명시적으로 소유자를 다시 연결할 때는 이전 선택/목록을 즉시 비우고 새 소유자의 캐시만 복원한다.

유지 러너 `Scripts/Tests/Run-AuctionScreenTests.ps1`은 게시 `9af2aa24`의 inventory plugin과 명시36입력, 실제 Backend 매퍼 JSON14를 사용한다. 최종 사설 DLL `15FCEC91`을 UE5.8 Cmd/NullRHI의 별도 writer/reader에 로드해 조회·페이지 토큰/cursor·429/시계 역행·늦은 응답·실제 UMG 버튼/목록·닫기/재생성·소유자 재연결·Tick 전 캐릭터 변경·저장 재검사·동일 요청 복구/재시도·최신 자산 반영을 확인했다. 신규 화면4검사와 기존 자산/명령/복구를 합친 writer19+reader1 모두 Success, 검사 오류/경고0·각 UE 종료0·54단계 빌드/링크0이다. Backend Release도 오류/경고0이며 기동 중 기본 자동화 Error15/ACL 경고4는 기능 검사 결과와 구분해 기록했다.

`Scripts/Tests/Run-AuctionScreenIntegrationCompile.ps1`은 같은 게시 HEAD와 명시15입력으로 전체 UHT와 조율자/전송/서브시스템·경매/로비 위젯의 실제 CPP7 컴파일을 통과했다. 최종 두 러너와 고유42입력 SHA가 검증 후에도 일치한다. 실제 UMG 트리/델리게이트와 모의 HTTP 범위이며 실제 로비 viewport/GPU·경매 HTTP 왕복·설치 게임 DLL/전체 게임 링크·Steam 검증은 아니다.

## 39. T5e6 구매·판매 취소의 명시 확인 (2026-11-13)

기존 경매 화면에 `구매 내용 확인`과 `판매 취소 내용 확인`을 연결한다. 목록만 선택한 상태에서는 실행할 수 없으며, 현재 페이지에 속한 항목의 상세 GET이 성공하고 선택 ID와 일치해야 검토를 열 수 있다. 구매는 해석 가능한 로컬 물품 이름과 Gold 총액이 있어야 한다. 본인 계정의 판매글은 구매할 수 없고, 판매 취소는 상세의 판매 캐릭터가 현재 캐릭터와 일치해야 한다. 클라이언트 플래그가 꺼져도 본인 물품 회수를 위한 취소는 유지하며 표시 사전에 없는 물품도 회수할 수 있다.

- `ReviewListing`은 상세의 물품/수량/총액·Revision을 복사하고 무작위 검토 토큰과 표시 문구를 만든다. 검토를 여는 것만으로 요청 ID/저널/HTTP를 만들지 않는다. 구매는 표시 수량 전체와 정확한 int64 총액으로 수행하며, 구매/취소 모두 가방 우선·부족분 우편 전달을 안내한다.
- `위 내용으로 실행`에서만 `ConfirmListing`을 호출한다. 표시한 검토 토큰·서버/계정/캐릭터·인증/적격 로비·기능 플래그·단일 전송·Retry-After·저장 차단/미확정 요청·최신 자산 반영 상태를 다시 검사한다. 디스크 재조정 후에도 같은 신원과 검토인지 재확인하고 기존 Client 준비→저널 저장 선행→HTTP 경로에 연결한다. 중복 클릭은 새 명령을 만들지 않는다.
- 목록/상세 재조회·선택 변경·닫기·위젯 파괴/소유자 재연결·신원 변경은 제출 전 검토를 폐기한다. 예전 토큰으로 새 확인을 대신할 수 없다. `실행하지 않고 돌아가기`는 검토만 닫으며 이미 제출된 요청/저널을 취소하거나 지우지 않는다. 응답이 유실된 요청은 기존 동일 ID/본문 재시도·영수증 복구와 최신 자산 갱신을 계속 사용한다.
- 상세 요청의 선택 ID는 성공 데이터와 별도로 추적한다. 실패 안내는 해당 선택에 계속 표시하며, 다른 항목을 선택했을 때 이전 물품의 상세/구매 버튼이 새 항목에 적용되지 않게 한다.
- 검토 문구와 명령은 상세를 읽은 시점의 값이다. 서버가 구매/취소 트랜잭션에서 만료·현재 Revision/가격·판매 상태·본인 계정·잔액/배달 한도를 최종 판단한다. 첫 시도의 확정 거절은 현재 내역을 다시 확인하도록 안내하고 내부 오류 코드는 표시하지 않는다. 미확정 요청을 거절로 추정하지 않는다.

신규 등록과 판매 대금 수령 UI, 실제 로비 viewport/GPU·경매 HTTP 왕복·설치 게임 DLL/전체 게임 링크·Steam 검증은 별도 후속 범위다. 기본 경매 플래그/서버 허용 목록과 기존 원자 저장 규칙은 바꾸지 않는다.

`Scripts/Tests/Run-AuctionScreenTests.ps1 -Confirmation`의 최종 사설 DLL `128DBC50`은 실제 UMG 버튼/선택/닫기와 모의 HTTP에서 신규 확인3검사·기존 조회/자산/명령/복구의 writer22+별도 reader1 모두 Success(검사 오류/경고0·각 UE0)를 확인했다. 최대 int64 총액·상세 없는/다른 항목/본인 구매 거절·확인 전 요청0·저널 저장 뒤 전송·중복/오래된 동의 차단·비활성/표시 사전 미확인 물품의 취소·상세 갱신/실패 안내·응답 유실 보존·Tick 전 캐릭터 변경·기능/인증/적격 로비 변경·확정 거절 안내를 포함한다. 선택한 상세의 실패 안내를 보완한 뒤 최종 재실행했으며, 첫 성공 DLL과 최종 근거를 구분한다.

게시 `4d05bd17`+명시36 native/15 통합 입력을 사용했고 최종 고유42입력/러너2 SHA가 검증 뒤에도 일치한다. native54단계 빌드/링크와 Backend Release(컴파일 오류/경고0), `Run-AuctionScreenIntegrationCompile.ps1 -Confirmation`의 전체 UHT/실제 CPP7 컴파일이 통과했다. 기본 UE 기동 Error15/ACL 경고4는 기능 검사와 별도로 보관한다. 자기4사본6,093,445,857 bytes·중복 로그787,090 bytes를 폐기했다(합계 약5.676GiB). 임시 경로/소유 검사 프로세스/새 정리 예외0이며 작은 결과·명령·해시는 `Saved/BuildChecks/AuctionConfirm-20261113/Completion.json`에 로컬 보관한다. 폐기한 모듈 해시는 당시 근거다. 본문에서 명시한 모의 HTTP/UMG 범위를 실제 로비·HTTP/PG 왕복 검증으로 확대 해석하지 않는다.

## 40. T5e7 판매 대금 조회·수령 화면 (2026-11-13)

선택한 본인 판매 완료 내역의 상세를 확인한 뒤 `현재 수령 대기금 불러오기`로 현재 payable을 명시 조회한다. 최초 물품의 표시 사전 유무와 클라이언트 경매 플래그에 관계없이 본인 판매 캐릭터의 대금 회수를 유지한다. 목록/상세/화면 열기·Tick은 대기금을 자동 조회하지 않으며, 수령 요청은 별도의 검토와 최종 실행을 거친다.

- 대기금 GET은 현재 페이지/선택/판매 캐릭터·Sold 상세를 요구하고, 결과의 판매글 ID·재화·최초 대금이 상세의 서버 판매 대금과 일치해야 캐시한다. 원래 단일 전송·신원 세대·응답 크기/엄격 JSON·공유 Retry-After를 재사용한다. 실패/잘못된 성공에는 새 수령을 허용하지 않으며 늦은 응답을 다른 캐릭터에 적용하지 않는다.
- `대금 수령 내용 확인`은 조회한 Gold 잔여 대기금 전액과 payable Revision을 고정한다. int64 문자열/표시를 사용하며 숫자 입력·float 변환·판매글 Revision으로의 대체를 하지 않는다. 대기금이 0이거나 재화 표시를 알 수 없으면 새 수령을 만들지 않는다. 검토만으로 요청/저널/POST를 만들지 않는다.
- 마지막 실행에서 기존 저장 선행·본인 범위·인증/적격 로비·현재 자산 반영/미확정 요청/Retry-After와 검토 토큰을 다시 검사하고 `PrepareClaim`에 연결한다. 대기금/상세/페이지 재조회·선택/신원 변경·닫기/재연결은 제출 전 검토를 폐기한다. 응답 유실 후에는 원래 UUID/본문과 영수증 복구를 유지한다.
- 서버는 잔액 상한에 따라 요청보다 적게 또는 0을 지급할 수 있다. 일치하는 영수증의 실제 지급액·처리 당시 잔여 대기금을 최근 결과로 표시하고 현재 지갑 잔액으로 추정하거나 delta로 재적용하지 않는다. 0원 지급도 정상 확정으로 처리하며 잔여 대금을 보존한다. 이후 최신 자산 조회/반영을 거쳐야 새 명령을 허용한다. 영수증에 재화 표시명이 없으므로 결과 문구에 임의의 통화 이름을 붙이지 않는다.

이 단계는 판매 대금 UI 연결이다. 등록 UI와 실제 로비 viewport/GPU·경매 HTTP/PG 왕복·설치 게임 DLL/전체 게임 링크·Steam 검증은 후속으로 남기며 기본 플래그·서버 거래 허용 목록/원자 저장 규칙을 바꾸지 않는다.

`Run-AuctionScreenTests.ps1 -Proceeds`는 게시 `9929a505`+명시36입력·생산 매퍼 JSON14의 최종 사설 DLL `AE76C6CE`를 실제 UE5.8 Cmd/NullRHI에서 실행했다. 신규 대금3검사와 기존 구매/취소/조회/자산/명령/복구의 writer25+별도 reader1 모두 Success, 검사 오류/경고0·각 UE0·54단계 빌드/링크0·Backend Release 오류/경고0이다. 실제 UMG의 명시 GET/검토/최종 버튼·전액의 정확한 int64 요청·저장 뒤 전송·중복 확인 차단·부분200/0원 지급·동일 nonce 영수증 복구·다른 판매 캐릭터/판매글/재화/최초 대금 거절·빈 대기금·429·재조회 동의 폐기·이전 캐릭터 응답 무시를 확인했다. HTTP 전송/응답은 모의이며 실제 경매 HTTP/PG 왕복은 아니다.

`Run-AuctionScreenIntegrationCompile.ps1 -Proceeds`의 같은 게시 HEAD+명시15입력 전체 UHT/관련 CPP7 컴파일도 통과했다. 최종 고유42입력/러너2 SHA가 검증 후 일치하며 기본 UE 기동 Error15/ACL 경고4는 기능 검사와 별도로 기록한다. 자기2사본3,048,118,346 bytes·중복 로그393,465 bytes를 정리했다(합계 약2.839GiB). 임시 경로/소유 검사 프로세스/새 정리 예외0·원본 DLL/공유 출력/DB/에셋/타 담당 보존이며 작은 결과·명령·해시는 `Saved/BuildChecks/AuctionProceeds-20261113/Completion.json`에 로컬 보관한다. 폐기한 모듈 해시는 당시 근거다. 다음 UI 구현은 가방 물품의 신규 등록이다.

## 41. T5e8a 등록 정책 조회·동의 조건 (2026-11-13)

등록 UI를 연결하기 전에 서버 재화·가격 범위·기간·수수료를 읽고 같은 정책으로 제출하는 계약을 추가했다. 기존 등록 API는 서버 정책을 사용하지만, 클라이언트가 검토할 정책 조회/변경 감지 수단이 없었다. 이 단계는 그 선행 계약이며 가방 선택·등록 초안/최종 UI와 UE 요청 모델 연결은 아직 후속이다.

- `GET /api/characters/{characterId}/auctions/registration-policy`는 소유 캐릭터의 Player 인증·기존 계정 조회 예산·쿼리 금지·`no-store`를 적용한다. 경매 비활성이면 404이며 기존 요청 영수증/회수 읽기는 유지한다. 응답은 `policyTag`, `currencyCode`, 문자열 int64 `minimumTotalPrice`/`maximumTotalPrice`, 정수 `minimumDurationSeconds`/`maximumDurationSeconds`, `feeBasisPoints`, 서버 `observedAt`이다. 계정/물품/지갑/비밀정보를 반환하지 않는다.
- `policyTag`는 서버의 불변 `AuctionTerms` 전체(재화·최소/최대 가격·최소/최대 기간 ticks·수수료)의 버전 접두사/문화권 독립 정규 문자열을 SHA256으로 계산한 소문자64자리 값이다. 시간 관측은 버전에 포함하지 않는다. 동의한 조건의 식별자이며 인증/권한 토큰이 아니다.
- 등록 본문의 선택 필드 `expectedPolicyTag`를 제공하면 서버가 실제 명령에 사용할 불변 Terms와 일치해야 한다. 형식 오류/다른 종류 명령의 필드 혼입은 400, 정상 형식의 정책 불일치는 409 `auction_policy_conflict`다. 비교한 같은 Terms 객체를 기존 원자 보관 명령에 전달하므로 이후 옵션 변경이 그 등록의 재화/수수료를 바꾸지 않는다. 플레이어가 재화/수수료 자체를 명령에 지정하지 않는다.
- 기존 판매글/영수증이 있는 재전송은 현재 옵션 대신 등록 당시 Terms를 선택한다. 같은 원래 UUID/본문/태그는 정책 변경 뒤에도 원래 영수증을 재생하며, 새 태그/가격으로 같은 요청을 바꾸지 않는다. 태그 없는 구형 요청의 호환성은 유지한다. 새 UE 등록 화면은 정책 조회·표시·검토를 거치고 태그를 필수로 포함하도록 후속 연결해야 한다.
- 정책 불일치는 이 시도의 등록 전 거절이며 이전 미확정 시도의 미커밋 증거가 아니다. 응답 유실 뒤에는 태그를 갱신하거나 새 UUID로 대체하지 않고 원래 요청/영수증을 확인한다. 소유/귀속/허용 물품·입장/제재·기간/등록 수/보관 한도 등의 최종 판단과 원자 저장은 기존 서버 저장소가 계속 맡는다.

`Run-AuctionAssetsApiTests.ps1 -RegistrationPolicy`는 게시 `068d93c6` Backend 사본+명시18입력(러너 포함)으로 실제 bearer HTTP Memory 경매518/PG 경매419·기존 직거래541/553을 통과했다. 정책 금액/기간/수수료·모든 경제 조건의 태그 참여·서버 시각·조회 권한/no-store·형식/다른 명령 필드 혼입·정책 충돌 때 물품/영수증 무변경·정확한 정책 캡처·변경 후 원래 영수증 재생·비활성 영수증 복구·구형 등록 호환을 확인했다. Release 빌드 오류/경고0·입력/러너 SHA 일치다. 활성 타 담당의 `Backend/Program.cs`를 읽어 덮어넣지 않고 게시 사본을 사용했으며 실제 Program 재기동/UE/UI 검증은 아니다.

## 42. T5e8b 가방 기반 경매 등록 UI (2026-11-13)

기존 경매 창에 서버 등록 조건/최신 가방 읽기와 물품 선택·등록 수량·총 판매 가격·판매 기간(초, 정수) 입력을 연결한다. 등록 조건과 가방은 버튼을 눌렀을 때만 새로 읽으며 열기/Tick/닫기는 자동 전송하지 않는다. 가방은 기존 직거래의 정의/버전·소유 인벤토리·잠금/귀속/기한·분류 슬롯 검사 경로를 재사용한다. 이를 위해 공유 읽기 브리지만 제공하고 직거래 소유자나 별도의 읽기 저장소를 만들지 않는다.

- 가방의 서버/계정/캐릭터·토큰/30초 유효성·물품 ID/revision/수량/적격성을 검사한다. 선택 목록에는 사람이 읽는 이름·분류/칸·현재 수량을 표시하고 ID/태그는 숨긴다. 선택을 자동으로 만들지 않으며 재조회/만료 시 선택을 지운다.
- 서버 정책은 엄격8KiB JSON·문자열 int64 가격·기간/수수료 범위·64자리 정책 태그·100ns 서버 시각을 읽는다. 화면에서는 Gold 표시를 확인한 정책만 등록에 사용하고 60초 후 새 조회를 요구한다. 수량/총액/기간은 기존 정규 십진 정수 파서로 읽으며 지수/소수/부호/선행0/오버플로·초과 수량·가격/기간 범위 밖 입력을 거절한다.
- `등록 내용 확인`은 물품과 revision/선택 토큰·수량·총액·정책 태그·고정 종료 시각을 복사하고 이름/가방 칸·수량·골드 총액·정확한 백분율 수수료·종료 시각·보관 이동을 안내한다. 종료 시각은 정책의 서버 관측 시각과 단조 경과 시간에서 만든다. 최종 서버는 실제 접수 시각의 허용 기간과 물품/등록 한도를 다시 검사하므로 오래된/경계 기간 요청은 거절될 수 있다. 검토만으로 요청 nonce/저널/POST를 만들지 않는다.
- 마지막 확인에서 신원/인증/적격 로비·경매 플래그·단일 전송/Retry-After·미확정 요청·최신 자산 반영·정책/가방 만료·물품 revision/수량과 확인 토큰을 다시 검사한다. 직전 영수증의 자산 반영을 먼저 완료해야 하며, 이후 새 가방 읽기가 이전 자산 투영 티켓을 갱신하면 등록은 새 가방 토큰/revision을 사용한다. 같은 범위의 디스크 조정 뒤에도 재검사하고 `PrepareRegister`→저널 저장→기존 POST로 연결한다. 정책 태그·가격·수량·종료 시각·요청 UUID는 최초 본문에서 고정하며 재시도 때 새 정책이나 시각으로 교체하지 않는다.
- 입력/물품/목록 선택·정책/가방/상세 재조회·닫기/소유자 재연결·신원 변경은 제출 전 확인을 폐기한다. 제출 후 닫기는 원래 요청/저널을 유지한다. 선택 태그가 있는 본문도 기존 저널의 엄격 검증/복원에 포함하고 구형 태그 없는 본문도 계속 읽는다. 첫 명시 정책 충돌은 거절이지만, 한 번이라도 미확정이었던 요청은 정책 충돌 뒤에도 영수증 복구 대상으로 남긴다.

서버 기본 비활성·허용 물품 목록과 기존 원자 보관/정산/반환을 바꾸지 않는다. 이 단계의 UI/모의 전송 검증과 실제 로비 viewport/GPU·경매 HTTP/PG 왕복·설치 게임 DLL/전체 링크·Steam 통합 검증은 구분한다.

`Run-AuctionScreenTests.ps1 -Registration`은 게시 `bf4dfb1b` 사본+고정40입력으로 실제 생산 JSON16/UMG/모의 HTTP에서 writer29+reader1을 모두 통과했다. 신규 정책/등록 초안·가방/revision/기한·위젯 검사4와 기존 구매/취소/부분·0원 대금/자산/저널 재시작 회귀를 포함하며 검사 오류·경고0, 각 UE 종료0, native57단계 링크0·Backend Release 오류·경고0이다. 특히 직전 영수증 자산 반영 전 후속 등록 차단, 반영 뒤 새 가방이 이전 투영 티켓을 갱신한 경우의 후속 등록, 최종 동의 전 nonce/POST0, 중복 동의·입력 변경·닫기·신원/가방 변경, int64 최대 금액·333bp 표시, 태그 포함 저널/응답 유실 후 원래 본문 재시도를 확인했다.

`Run-AuctionScreenIntegrationCompile.ps1 -Registration`의 게시 사본+명시19입력은 전체 UHT/실제 호출부 CPP10 컴파일0이다. 두 검증의 고유47입력/러너2 SHA가 현재 파일과 일치하며, 기존 Assets 실행기의 새 의존성과 PowerShell 파싱도 확인했다. 초기 날짜 함수 이름 충돌과 불완전한 호출부 사본 입력은 보완 후 성공 결과와 구분해 기록했다. 각 UE 기동의 기존 Error15/ACL 경고4는 검사 오류·경고0과 별도로 보존했다.

이 검사는 실제 HTTP/PG·전체 게임 링크·Steam을 포함하지 않는다.

## 43. 거래 허용 물품의 서버 설정 (2026-11-14)

`TradeItemCatalogConfiguration.Load`가 `Trading:Items`를 일반 HTTP 서버 기동 때 한 번 읽어 불변 `TradeItemPolicy`를 만든다. 실제 Program의 직거래 예약/세션·경매 저장소가 같은 인스턴스를 사용한다. 이전의 빈 목록 하드코딩을 대체하며 기본 `Trading:Enabled=false`, `Auctions:Enabled=false`, `Trading:Items=[]`는 유지한다. 실제 출시 물품 선정이나 운영 서버 활성화·배포는 이 변경에 포함하지 않는다.

- 각 항목은 `DefinitionType`, `DefinitionName`, `DefinitionVersion`, `AllowDirect`, `AllowAuction`, `MaximumStackSize` 여섯 필드를 모두 명시한다. 정의 ID·버전의 일치는 기존 도메인의 ordinal 비교를 사용하며 주변 공백을 정규화하거나 물품 태그로 권한을 추론하지 않는다. 채널별 허용 값은 각각 명시적인 true/false이며, 버전과 최대 중첩 수는 양의 int32다.
- 미설정/빈 목록은 모든 **물품**의 직거래·경매를 거절한다. 목록을 채워도 별도의 기능 플래그를 켜지 않으면 새 거래/등록/구매는 열리지 않는다. 재화만의 직거래 허용 여부는 기존 거래 기능 플래그와 규칙을 따른다.
- 항목/필드의 스칼라·중첩 구조, 빠진 필드·알 수 없는 필드, 비연속/잘못된 목록 인덱스, 잘못된 정수/불리언, 빈/잘못된 ID·중복 정의 ID+버전은 일반 서버 기동을 실패시킨다. 잘못된 항목을 건너뛰거나 일부 목록만 적용하지 않는다. 일반 기동에서 이 검사는 저장소 스키마 초기화보다 먼저 수행한다.
- 표준 JSON/환경 변수 설정을 지원한다. 예를 들어 `Trading__Items__0__AllowAuction=true`는 해당 항목의 경매 허용 값이다. 환경 변수로 목록을 만들 때도 모든 필드와 0부터 연속인 인덱스가 필요하다. 예시와 운영 절차는 [Backend 설정 안내](../Backend/README.md#거래경매-허용-물품-서버-설정-2026-11-14)를 따른다.
- 정책은 기동 시 스냅샷이므로 적용/제거에는 서버 재시작이 필요하다. 이미 확정한 영수증은 현재 목록 검사보다 먼저 재생하고, 목록에서 제거한 물품의 판매 취소·반환은 기존 회수 경로를 유지한다. 새 등록과 직거래 준비·확정 시점의 물품 예약/이전은 현재 목록을 적용한다. 직거래 제안 편집 자체는 기존과 같이 의도를 저장하며 준비 시점에 허용 정책을 최종 검사한다. 소유권·귀속·잠금·만료·lease·Revision·중첩/수량·원자 이전 규칙은 기존 도메인/저장소가 계속 검사한다.

유지 검사 `Scripts/Tests/Run-TradeCatalogTests.ps1`은 게시 Backend에 본인 설정/DI/검사 입력만 덧씌운 사설 사본으로 실행한다. 엄격 설정 파싱·기동 스냅샷과 실제 Program/Player HTTP/PostgreSQL의 기본 차단·직거래 전용/경매 전용 허용·버전/중첩 거절·정책 제거 뒤 재시작/원래 영수증 재생·취소 반환·기본 비활성을 확인한다. 기존 직거래/경매 Memory HTTP와 도메인 회귀도 같은 사본에서 실행한다. 작은 결과·명령·소스/모듈 해시·정리 근거는 로컬 `Saved/BuildChecks/TradeCatalog-20261114/Completion.json`에 기록한다. 원본 UE/개발 DB/실행 중 서버를 변경하지 않는다.

최종 Release 빌드는 오류·경고0이며 실제 Program/PostgreSQL 포함 설정 검사73, 기존 직거래 HTTP Memory541·경매 HTTP Memory518·직거래 도메인105·경매 도메인1134를 통과했다. 직거래 정책은 기존 준비/예약 시점에서 검사하고, 영속 거절 응답의 갱신된 session/rejection을 유지하는 계약으로 검증했다. 초기 검사 fixture의 Gold 정의 누락·직거래 검사 시점/거절 응답 형식 기대 오류는 보완 뒤 최종 성공과 구분한다. 자기5시도 사본/OBJ/bin 및 사설 PG를 정리해 138,393,989 bytes(약131.98MiB)를 폐기했으며 Temp/소유 PID/컨테이너/예외0이다. 실행 입력6개/러너 SHA는 검증 뒤에도 일치한다. 전체 UE/Steam·운영 콘텐츠 활성화·기존 경매 PG 정산 전체 재검증은 이번 범위가 아니다.

## 44. 거래 창의 화면 배치와 세션 마감 (2026-11-14)

직거래/경매 창의 기존 고정 너비·최대 높이가 작은 창이나 높은 DPI의 논리 뷰포트보다 커지면 내용과 닫기 버튼이 화면 밖으로 잘렸다. `FRPGTradingWindowLayout`으로 두 native 위젯의 공통 프레임을 만들고, 각 위젯의 실제 배치 geometry를 사용해 실행 중 창 크기/배율 변경에 맞춘다. 직거래의 최대640×680, 경매의 최대680×720은 유지하며 작은 화면에서는 여백/패딩도 함께 줄인다.

- 제목과 닫기는 고정 영역에, 기존 제안/등록/조회/동의/결과·복구 조작은 내용 스크롤에 배치한다. 제목은 16pt 한 줄 말줄임과 전체 문구 툴팁, 일반 문구/버튼은 14pt 줄바꿈을 사용한다. 긴 상태·옵션 텍스트가 있어도 닫기가 밀려나지 않으며, 스크롤 자식은 항상 클립하고 포커스 이동 시 해당 컨트롤을 보이게 한다.
- 원래 버튼 이름·델리게이트와 명령 확인/nonce·저널·닫기/미확정 상태 계약은 유지한다. 배치 계산은 요청 전송·거래 취소·저널 삭제·서버 정책 변경을 하지 않는다. Escape 반복 입력은 추가 닫기 알림을 만들지 않는 기존 동작을 유지한다.
- 유지 검사 `Scripts/Tests/Run-TradingWindowLayoutTests.ps1`은 실제 두 위젯을 UE5.8 사설 타깃에 링크해 4개 해상도와 4개 배율의 Slate 배치, 고정 닫기/스크롤·Escape와 기존 로비 수명/명령 회귀를 검사한다. D3D12 오프스크린 1280×720/640×360/320×240의 두 창 PNG6개에서 실제 렌더 geometry와 hit-test 경로를 사용해 휠 및 pointer move/down/up이 native 닫기까지 도달하는지 확인한다. GPU 검사는 NonNullRHI로 표시하며 캡처만으로 입력 성공을 추정하지 않는다.
- 새 공통 h/cpp 의존성을 사용하는 기존 UI 검사 러너13개도 입력 목록을 갱신했다. 게임 모듈의 유지 GPU 검사가 직접 호출하는 RenderCore 의존성도 명시했다. 전체 계약/DB 검사를 이유 없이 다시 반복하지 않으며, 앞선 실제 두 LocalPlayer·HTTP/PostgreSQL 증거와 이번 독립 렌더/합성 입력 증거를 구분한다. 작은 실행/소스·모듈 해시·정리/최종 캡처는 로컬 `Saved/BuildChecks/TradingWindowLayout-20261114/Completion.json`에 기록한다.

이 세션에서 구현한 서버/UE 거래 흐름·영속 복구·실제 PG/로비 자산 연결·서버 허용 목록 설정과 화면 배치는 개발 환경 검증 범위다. 실제 출시 품목/귀속/수수료 정책 선정과 기능 활성화, 실제 Steam의 서로 다른 계정·배포본/실제 LobbyMap에서의 최종 확인은 별도 결정·환경이 필요하다. 물리 PC 여러 대를 특정 구현의 필수 요건으로 추가하지 않으며 개발 bearer/합성 Slate 입력을 Steam·물리 장치 입력 성공으로 표시하지 않는다. 기본 비활성·빈 `Trading:Items`는 유지한다.

최종 사설 검사8개는 모두 Success·오류/경고0이며, 두 창×4해상도×4배율의 배치32조합과 GPU 최종6캡처/휠·pointer 닫기를 확인했다. 원본 Editor는 Private RenderCore 직접 의존성을 보완한 뒤 전체810작업 빌드/링크를 통과했다. Source/Config/Plugins/uproject1731입력은 빌드 전후 불변이며 같은 설치 DLL의 NullRHI 배치/닫기·잘못된 geometry 검사2개도 Success·검사 오류/경고0·UE 종료0이다. 기존 API 컴파일 경고5·자동화 시작 전 기존 환경 Error15는 검사 시작 이후 Error0과 구분한다. 초기 사설 헤더/입력 fixture 보정과 원본 링크 실패는 최종 성공으로 덮어쓰지 않고 로컬 진단에 남긴다.

자기 사설3회 사본/OBJ/DLL/cache·설치 smoke UserDir/캐시·중복 로그/캡처 약8.19GiB를 정리했다. 최종 PNG6개와 작은 실행/모듈·소스 해시·실패/성공/정리 근거만 유지하며 임시·소유 실행·정리 예외0이다. 원래 프로젝트 Binaries/Intermediate의 정상 Editor 빌드 결과는 최종 사용 모듈로 보존한다. 원본 전체 읽기 고정과 출력/UBT·실행 예약은 검증 종료 후 해제한다.
