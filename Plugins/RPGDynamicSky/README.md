# RPG Dynamic Sky

콘텐츠 브라우저의 설정에서 **플러그인 콘텐츠 표시**를 켜고 `/RPGDynamicSky/Maps/L_DynamicSkyPreview`를 연다. **Play**를 누르면 오후 4시부터 2분에 하루가 지난다. 해시계의 그림자로 태양의 방향을 확인할 수 있다.

## 마을과 외곽 필드

`L_Town`, `L_PortalTown`, `L_PortalField`에는 퍼시스턴트 레벨마다 **Region Dynamic Sky**가 하나씩 있다. 세 맵 모두 UTC 기준 시작 오프셋은 11시이고, 게임 시간 30분마다 낮과 밤이 한 바퀴 돈다. 새 월드의 초기 날씨는 맑음이다.

`L_Town` 광장의 문으로 `L_Field`를 스트리밍하면 같은 하늘 액터가 시각과 날씨를 계속 관리한다. Standalone에서 `L_PortalTown`과 `L_PortalField` 사이의 포털을 밟으면 목적지 맵의 하늘이 같은 UTC 기준으로 시작한다. [지역 이동 경로](../../Docs/REGION_TRAVEL.md#독립-맵-포털)

## 야외 레벨에 배치

퍼시스턴트 레벨에 **RPG Dynamic Sky** 액터 하나를 배치한다. 기존에 사용한 대기용 Directional Light, Sky Light, Sky Atmosphere, Volumetric Cloud, Exponential Height Fog의 중복을 먼저 정리한다. 스트리밍하는 지형이 있다면 하늘은 그 지형을 소유한 퍼시스턴트 레벨에 둔다.

| 액터 설정 | 용도 |
| --- | --- |
| Initial Hour | 시작 시각. 에디터에서 0은 자정, 6은 일출, 12는 정오, 18은 일몰을 미리 보여준다. |
| Day Length Minutes | 한 바퀴에 걸리는 월드 시간(분). 0이면 지정한 시각에 고정한다. |
| Align Start To Utc | 서버 시작 시 UTC를 기준으로 주기를 맞춘다. 마을과 필드에 같은 주기와 시작 시각을 지정하면 두 서버가 서로 다른 때 기동해도 같은 위상에서 이어진다. 기동 후에는 각 월드의 게임 시간이 흐른 만큼 진행한다. |
| Orbit Tilt Degrees | 정오의 태양 고도와 그림자 길이를 조절한다. 액터의 Yaw로 일출 방향을 돌릴 수 있다. |
| Sun Intensity / Moon Intensity | 낮과 밤 주 광원의 최대 조도(lux). |

구름의 레이어 높이·머티리얼은 **Clouds**, 안개의 밀도는 **Height Fog** 컴포넌트에서 조절한다. **Sky Light**는 실시간 캡처로 변하는 환경광을 반영한다. **Night Exposure**는 해가 질 때 노출 보정을 섞어 달빛의 명암을 유지한다. 레벨 고유의 노출 연출은 더 높은 우선순위의 포스트 프로세스 볼륨으로 지정할 수 있다.

## 게임에서 시각 변경

서버의 Blueprint에서 **Set Time Of Day Hours**로 시각을 바꾸고, **Set Day Length Minutes**로 현재 시각을 유지하며 속도를 바꾼다. 예를 들어 보스 등장 연출에서는 길이를 0으로 설정한 다음 시각을 18로 바꾸면 석양에 멈춘다. 양수의 길이를 주면 그 시각부터 다시 진행한다.

클라이언트는 복제된 기준 시각·주기와 GameState의 서버 시간을 사용하며 도중에 입장해도 같은 하늘을 본다. 런타임 값은 **Get Time Of Day Hours**, **Get Current Day Length Minutes**로 읽는다.

## 맑음과 흐림

**Initial Weather**는 Play가 시작될 때 적용할 날씨다. **Clear**는 레벨에서 설정한 구름과 안개를 사용한다. **Overcast**는 같은 구름층의 면적을 넓히고 안개를 짙게 하며 태양광과 달빛을 줄인다. 구름이 덮일수록 그림자 대비도 낮아진다. 액터의 **Sky → Weather**에서 구름량 증가분, 안개 밀도 증가분, 직사광 비율을 조절할 수 있다. 커스텀 볼륨 머티리얼에는 `Cloud_GlobalCoverage` 스칼라 파라미터를 제공하면 구름량도 함께 변한다.

서버 Blueprint의 **Set Weather**에 프리셋과 전환 시간(초)을 전달한다. 0초면 즉시 바뀐다. 진행 중 반대 날씨를 지정하면 현재 혼합 비율에서 되돌아가고, 같은 목표를 다시 지정하면 진행 중인 전환이 이어진다. **Get Overcast Amount**는 맑음 0부터 흐림 1까지의 현재 비율을 반환한다. 날씨는 월드 시간을 사용하므로 하늘 시계를 고정해도 계속 변한다. 서버가 전환 시작과 종료를 알리므로 중간에 입장한 클라이언트도 같은 시간 기준으로 구름과 조명을 갱신한다.

미리보기 맵의 Standalone Play에서 게임 콘솔에 다음 명령을 한 줄씩 입력하면 변화를 비교할 수 있다. 처음 두 줄은 정오로 고정하고, 마지막 줄은 구름이 덮이는 도중에도 입력할 수 있다.

```text
ke RPGDynamicSky SetDayLengthMinutes 0
ke RPGDynamicSky SetTimeOfDayHours 12
ke RPGDynamicSky SetWeather Overcast 8
ke RPGDynamicSky SetWeather Clear 8
```

## 비

서버에서 **Set Weather**의 프리셋을 **Rain**으로 지정하면 흐린 하늘에 비가 내린다. **Overcast**로 바꾸면 구름은 그대로 두고 비만 그친다. 전환 중에는 현재 구름량과 강우량에서 이어지며, **Get Rain Amount**로 강우량을 0부터 1까지 읽을 수 있다. 시작부터 비가 오는 레벨은 하늘 액터의 **Initial Weather**를 **Rain**으로 설정한다.

미리보기 맵의 Standalone 콘솔에서 다음 명령으로 비가 시작되고 그치는 모습을 확인할 수 있다.

```text
ke RPGDynamicSky SetWeather Overcast 0
ke RPGDynamicSky SetWeather Rain 8
ke RPGDynamicSky SetWeather Overcast 4
```

빗줄기는 각 카메라 주변의 월드 좌표에서 떨어지며 앞에 있는 물체의 깊이에 가려진다. **Rain** 컴포넌트는 기본적으로 카메라 위 50m까지 **Visibility** 채널을 검사한다. 지붕의 충돌이 이 채널을 막으면 지붕 아래의 카메라에서 비가 사라진다. 레벨에 맞게 **Shelter Trace Channel**이나 **Shelter Trace Height**를 조절할 수 있으며, 높이를 0으로 설정하면 지붕 검사를 끈다.

### 빗소리

**Rain**으로 전환하면 강우량에 따라 빗소리가 커지고, **Overcast**나 **Clear**로 전환하면 비와 함께 잦아든다. 지붕 아래에서는 기본 볼륨이 실외의 30%로 줄고 높은 음이 잦아든다. 효과음 옵션으로 빗소리의 음량을 조절할 수 있다.

액터의 **Rain → Audio**에서 **Rain Volume**은 실외 음량, **Sheltered Volume Multiplier**는 지붕 아래의 음량 비율을 정한다. **Rain Loop**에는 반복 재생할 사운드를 지정한다. 분할 화면에서는 첫 번째 로컬 플레이어의 오디오 리스너 위치를 기준으로 한 번만 재생한다.

### 번개와 천둥

**Rain**에서는 구름이 잠깐 밝아지고, 일부 섬광에는 먼 하늘에 갈라지는 번개 줄기가 보인다. 마을·외곽 필드·미리보기 맵의 Standalone 콘솔에서 아래 명령으로 바로 비를 내릴 수 있다.

```text
ke RPGDynamicSky SetWeather Rain 0
```

**Lightning → Strike Interval**은 비가 가장 강할 때 번개 사이의 간격이다. 기본값은 7~15초이며, 약한 비에서는 현재 강우량에 비례해 발생 확률이 낮아진다. **Flash Intensity**는 구름과 지형을 비추는 섬광과 번개 줄기의 밝기를 함께 조절한다. 0으로 낮추면 천둥만 들린다.

서버가 번개의 위치·모양·시각을 정한다. 각 클라이언트는 첫 번째 로컬 오디오 리스너까지 소리가 도달했을 때 그 방향에서 천둥을 한 번 재생한다. 거리가 343m 늘어날 때마다 약 1초씩 늦어지고, 멀수록 작고 먹먹하게 들린다. 비가 그친 뒤에도 이미 친 번개의 소리는 도착한다. 도중에 접속하면 아직 도착할 천둥을 들을 수 있다.

**Lightning → Audio**의 **Thunder Sound**와 **Thunder Volume**으로 음원과 음량을 바꾼다. 기본 음원은 효과음(SFX) 설정을 따르며 가청 반경은 4km다. 특정 위치에서 연출을 재현하려면 서버 Blueprint에서 **Trigger Lightning At Location**에 구름의 월드 좌표(cm)를 전달한다. **Show Bolt**를 끄면 구름 속 섬광과 천둥을 연출한다.

## 눈과 적설

마을, 외곽 필드 또는 하늘 미리보기 맵의 Standalone 콘솔에서 첫 줄을 실행하면 구름이 끼면서 눈이 내린다. 지붕과 돌바닥에 눈이 쌓인 뒤 둘째 줄을 실행하면 눈발이 잦아들고 쌓인 눈이 서서히 녹는다.

```text
ke RPGDynamicSky SetWeather Snow 8
ke RPGDynamicSky SetWeather Overcast 4
```

서버 Blueprint의 **Set Snowfall Intensity**에서 눈의 세기(0~1)와 전환 시간(초)을 지정한다. Standalone 콘솔에서 `ke RPGDynamicSky SetSnowfallIntensity 0.25 4`를 실행하면 4초에 걸쳐 25% 강도로 바뀐다. 같은 방식으로 `1`은 최대 강설, `0`은 눈이 그친 흐린 날이다. **Set Weather → Snow**와 **Initial Weather → Snow**는 하늘 액터의 **Default Snowfall Intensity**(기본 1)를 사용한다.

눈송이 발생 수와 초당 적설량은 현재 강설 강도에 비례한다. 예를 들어 기본 설정에서 맨바닥에 30초 동안 일정하게 눈이 내리면 강도 25%·50%·100%에서 적설량은 각각 12.5%·25%·50%가 된다. 날씨를 바꿔도 이미 쌓인 양을 유지하며, 마지막 눈발이 그친 뒤부터 녹는다. **Get Snow Amount**는 현재 강도, **Get Snow Cover**는 누적량을 각각 0~1로 반환한다. 늦게 접속해도 서버 시간에 맞춰 같은 양에서 이어진다.

**Sky → Weather**의 **Snow Build Up Seconds**는 눈이 최대로 내릴 때 맨바닥이 덮이기까지의 시간(기본 60초), **Snow Melt Seconds**는 눈이 완전히 그친 뒤 가득 쌓인 눈이 녹는 시간(기본 120초)이다. 날씨 전환 시간을 0초로 지정해도 이미 쌓인 눈은 현재 양에서 이어진다.

눈송이는 `NS_Snowfall`의 Niagara 스프라이트다. 햇빛과 그림자를 받는 눈 데칼이 하늘에 드러난 지붕, 노점 천막, 통 뚜껑, 상자와 벤치 윗면에도 같은 강설량을 적용한다. 표면 경사가 가파를수록 눈이 옅어지고, 불투명 또는 마스크 재질의 처마·천막은 아래의 진열대와 바닥을 가린다.

새 건물이나 설치물은 메시 컴포넌트의 **Receives Decals**를 켜고 표면 머티리얼의 **Decal Response (DBuffer)**에 **Color**를 포함하면 같은 하늘 액터가 현재 적설량을 자동으로 적용한다.
