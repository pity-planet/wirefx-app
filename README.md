<p align="center"><img src="Docs/pictures/rig.jpg" alt=".wirefx" width="900"></p>

# .wirefx

**기타, 베이스, 목소리, 건반을 위한 무료 멀티이펙터.** Windows와 맥에서 단독 앱으로, 또는 DAW 안에서 씁니다.

**Free multi-effects for guitar, bass, voice and keys.** On Windows and the Mac, as an app or inside your DAW.

**[내려받기 · Download](https://github.com/pity-planet/wirefx-app/releases/latest)**<!-- coffee -->

[한국어 설명](#한국어) · [English](#english) · [엔진 설명](Docs/엔진_설명.md) · [How the engine works](Docs/ENGINE.md)

| | |
|---|---|
| ![프리셋, 캐비닛과 마이크 · Presets, cabinet and microphone](Docs/pictures/presets.jpg) | ![드럼 · Drums](Docs/pictures/drums.jpg) |
| **소리 만들기 · Rig**<br>프리셋 600여 개, 마이크를 직접 옮기는 캐비닛<br>More than 600 presets, cabinets with a microphone you move | **드럼 · Drums**<br>패턴을 그리면 바로 연주합니다<br>Draw a pattern and play to it |
| ![공연 · Play](Docs/pictures/live.jpg) | ![녹음 · Record](Docs/pictures/tracks.jpg) |
| **공연 · Play**<br>장면, 세트리스트, 튜너를 큰 글씨로<br>Scenes, set list and tuner, large enough for the stage | **녹음 · Record**<br>여러 트랙에 녹음하고 내보내기<br>Record several tracks and export them |

| | 앱 · App | VST3 | AU (Logic Pro) |
|---|---|---|---|
| **Windows** 10, 11 (64-bit) | ○ | ○ | |
| **macOS** 11+ | ○ | ○ | ○ |

버전 0.1.0 (test15l). **아직 테스트용이라 공연이나 중요한 녹음에는 쓰지 마세요.** · Version 0.1.0 (test15l), **for testing, not yet for the stage.**

---

## English

- **1013 effects:** pedals, amps, cabinets, microphones, delays, reverbs, pitch, synths. Each device has an engine of its own.
- **Circuit models** are computed from the part values of published schematics, **behavioral models** follow known controls and measurements. Each card says which it is.
- **Everything in one window:** rig, looper, drums, recording, tuner, set list.
- **Nothing is sent anywhere** and no account is needed.

**Windows:** run `wirefx.exe`. For a DAW, copy the folder `wirefx.vst3` to `C:\Program Files\Common Files\VST3`. The files are not signed: if Windows warns, choose "More info", then "Run anyway".

**Mac:** open the `.dmg` and double-click `Install wirefx.pkg`. App, VST3 and AU are installed in one go, without a password. If macOS will not open it, press "Open Anyway" in System Settings > Privacy & Security. The app is in the Applications folder inside your home folder. Allow the microphone: that is how your guitar gets in. In Logic Pro: Audio FX > Audio Units > wirefx > .wirefx.

**First sound:** put headphones on, choose what you play and where it is plugged in, and press one of the four sounds.

More: [Guide in English](README_EN.md) · [Effect list](Docs/Effect_List.md) · [Building](BUILDING.md) · [Contributing](CONTRIBUTING.md) · [Security and privacy](SECURITY.md) · [Names](Docs/open-source/NAMES.md) · [Licence](LICENSE)

---

## 한국어

- **이펙터 1013개:** 페달, 앰프, 캐비닛, 마이크, 딜레이, 리버브, 피치, 신스. 기기마다 자기만의 엔진이 있습니다.
- **회로 모델**은 공개된 회로도의 부품값으로 계산하고, **동작 모델**은 알려진 조작과 측정값에 맞춥니다. 카드마다 어느 쪽인지 적혀 있습니다.
- **한 창에 모두:** 리그, 루퍼, 드럼, 녹음, 튜너, 세트리스트.
- **인터넷으로 아무것도 보내지 않고** 계정도 필요 없습니다.

더 보기: [사용 설명서](Docs/사용설명서.md) · [이펙터 목록](Docs/이펙터_목록.md) · [빌드](BUILDING.md) · [참여](CONTRIBUTING.md) · [보안과 개인정보](SECURITY.md) · [이름과 상표](Docs/open-source/NAMES.md) · [라이선스](LICENSE)

## 설치

### Windows

- **앱:** `wirefx.exe`를 실행합니다. 설치 과정은 없습니다. 서명되지 않은 파일이라 Windows가 경고하면 "추가 정보 → 실행"을 누릅니다.
- **VST3:** `wirefx.vst3` 폴더를 `C:\Program Files\Common Files\VST3`에 복사하고 DAW에서 플러그인을 다시 검색합니다.
- 2013년 이후 프로세서(AVX2)와 64비트 Windows 10 이상이 필요합니다.

### 맥

1. [Releases](https://github.com/pity-planet/wirefx-app/releases/latest)에서 `.dmg`를 받아 열고 `Install wirefx.pkg`를 두 번 누릅니다. 앱, VST3, AU가 비밀번호 없이 한 번에 설치됩니다.
2. 서명되지 않은 파일이라 "열 수 없음" 창이 뜨면 닫고, 시스템 설정 → 개인정보 보호 및 보안 아래쪽의 "그래도 열기"를 누릅니다.
3. 앱은 홈 폴더의 `Applications` 안에 있습니다. 처음 켤 때 마이크를 물으면 "허용"을 누릅니다. 기타 소리가 들어오는 길입니다.
4. **로직 프로:** 오디오 트랙의 Audio FX → Audio Units → wirefx → .wirefx. 로직이 켜져 있었다면 껐다가 다시 켭니다.

macOS 11 이상이 필요합니다. 인텔 맥에서는 아직 확인하지 못했습니다.

## 처음 켰을 때

1. **헤드폰을 쓰거나 볼륨을 낮춥니다.**
2. 무엇을 연주하는지, 어디에 꽂았는지, 어디로 듣는지 고릅니다. 줄을 튕기면 케이블이 꽂힌 번호를 찾고 입력 음량을 맞춥니다.
3. 네 가지 소리 가운데 하나를 누르면 입력이 켜지고 그 소리로 연주합니다.
4. 이름 옆 화살표로 다음 프리셋을 들어 보고, 이름을 누르면 왼쪽에 전체 목록이 열립니다. 리그를 보면서 누르는 대로 바뀝니다.

위쪽 가운데에 다섯 자리가 있습니다. **Rig**는 소리 만들기, **Play**는 공연, **Loop**, **Drums**, **Record**입니다. 설정은 오른쪽 끝 톱니바퀴입니다.

전체 이펙터는 [이펙터 목록](Docs/이펙터_목록.md)에 있습니다. 영어는 [Effect list](Docs/Effect_List.md)입니다.

## 조작

맥에서는 Ctrl 대신 Cmd, Alt 대신 Option을 누릅니다.

| 하고 싶은 것 | 방법 |
|---|---|
| Rig 화면으로 돌아가기 | 왼쪽 위 로고 누르기 (창이 좁으면 숨습니다), 또는 Ctrl+1 |
| 새로 시작하기 | 프리셋 목록 맨 위의 New. **Init**은 케이블뿐인 빈 리그, 그 아래는 기타, 베이스, 목소리, 건반용 기본 구성 12개입니다 |
| 이펙터 놓기 | 빈 칸을 누르고 왼쪽 목록에서 고르기, 또는 목록에서 끌어다 놓기 |
| 목록 접고 펴기 | 버튼은 왼쪽 맨 위, 또는 Ctrl+L. Ctrl+F는 목록 검색 |
| 찾기 | 원본 이름, 다른 멀티이펙터에서 쓰는 이름 모두 됩니다 |
| 회사별로 보기 | 목록의 Makers, 또는 큰 분류 안의 회사 이름 (예: Amp에서 Marshall) |
| 프리셋 찾기 | 이름을 누르면 소리, 베이스, 목소리, 가수별 갈래가 나옵니다. 검색창에는 가수, 곡, 이펙터 이름을 씁니다. 별은 Favorites |
| 신스 연주 | Effects의 Instrument. MIDI 건반, 화면 건반, 컴퓨터 자판(A가 도, Z X는 옥타브, C V는 세기, Shift는 서스테인) |
| 프리셋을 지금 리그 옆에 놓기 | 프리셋 목록에서 줄 끝의 + 버튼. 지금 쓰는 줄은 그대로 두고 빈 줄에 들어갑니다 |
| 건반 도크 | 창 왼쪽 위의 건반 그림. 아르페지오, 16스텝, 기타나 베이스로 연주, MIDI(MPE 포함), 두 악기 나누기, 모든 음 끄기 |
| 브레이크업 찾기 | 게인 다이얼의 점(breaks up)에 맞추면 약하게 칠 때 맑고 세게 칠 때 깨집니다. 카드 아래 Input으로 들어가는 크기를 바꿉니다 |
| 세트리스트 | Play 위쪽의 Set list. 곡을 순서대로 두고 Page Up, Page Down, MIDI로 넘깁니다 |
| 켜고 끄기 | 카드 오른쪽 위의 점, 또는 고르고 Space |
| 시작 소리 고르기 | 이펙터 이름 아래 줄. + Save sound로 내 소리를 남기고, 오른쪽 클릭으로 시작 소리로 정합니다 |
| 바꾼 프리셋과 원본 비교 | 이름 앞의 점은 바뀌었다는 표시. 이름을 길게 누르는 동안 원본이 납니다 |
| 여러 트랙 녹음 | Record의 Tracks. 트랙에 파일을 끌어 놓고, 빨간 점으로 트랙을 고르고 R |
| 입력 크기 맞추기 | 설정의 Set the gain from my playing |
| 옮기기, 끼워 넣기 | 다른 이펙터 사이로 끌어 놓기 (나머지가 옆으로 밀립니다), 또는 Alt+방향키 |
| 앰프와 캐비닛 함께 넣기 | 목록에서 앰프를 고르면 어울리는 캐비닛이 같이 들어옵니다. Amp 목록 맨 위에서 끌 수 있습니다 |
| 이전, 다음 프리셋 | 이름 옆 화살표, 또는 Page Up, Page Down |
| 반주에 맞춰 연주 | Record에서 파일 열기. "Send through the rig"를 켜면 악기 대신 파일에 이펙터가 걸립니다 |
| 잡음 없애기 | 줄 위의 Gate 버튼. 줄을 막고 Set from noise를 누르면 알맞게 맞춰 줍니다 |
| 전체 소리 다듬기 | 줄 위 오른쪽의 Master 버튼, 또는 M. 이퀄라이저 점을 끌고 휠로 넓이를 바꿉니다. 컴프레서, 리미터, 전체 음량도 여기 있고, 프리셋을 바꿔도 그대로입니다 |
| 다른 이펙터로 교체 | 리그의 카드를 고르고 왼쪽 목록에서 이펙터를 누르기. 카드의 ⇄ 단추나 R 키도 됩니다 |
| 실행 취소, 다시 실행 | 위쪽 화살표 버튼, Ctrl+Z, Ctrl+Y |
| 사이에 새로 넣기 | 두 카드 사이의 + 누르기, 또는 오른쪽 클릭 후 Insert before / after |
| 신호 갈라 보내기 | 선 위 칸 경계의 +를 다른 줄로 끌기 |
| 갈림길 옮기기 | 세로선을 옆으로 끌면 위치가, 양 끝의 점을 끌면 줄이 바뀝니다. 리그 밖으로 끌면 없어집니다 |
| 줄 순서 바꾸기 | 줄 이름을 위아래로 끌기. 이펙터와 갈림길이 함께 갑니다 |
| 줄 비우기, 지우기 | 줄 이름이나 칸을 오른쪽 클릭, 또는 Shift+Delete. 아래 줄이 올라오고 Ctrl+Z로 되돌립니다 |
| 입력 옮기기 | 줄 왼쪽 끝의 점을 다른 줄로 끌기 |
| 줄을 다른 줄로 잇기 | 줄 오른쪽 끝의 점을 다른 줄로 끌기 |
| 이펙터 복사, 빼기 | Alt를 누른 채 끌면 복사, 리그 밖으로 끌면 빠집니다 |
| 11개보다 많이 넣기 | 그냥 계속 넣으면 줄이 길어집니다 (한 줄에 24개까지). 좁으면 휠로 옆으로 넘깁니다 |
| 줄 입력, 음량, 뮤트 | 왼쪽 줄 이름 클릭 |
| 장면 저장 | Shift를 누른 채 장면 번호. 빈 번호를 그냥 누르면 저장할지 아래에 단추가 나옵니다 |
| 프리셋을 바꿔도 이펙터 그대로 두기 | 이펙터 화면 아래의 Stay |
| 프리셋을 잘못 눌렀을 때 | Ctrl+Z로 이전 리그가 돌아옵니다 |
| 프리셋 파일 열기 | Ctrl+O |
| 값 직접 입력 | 노브를 오른쪽 클릭 → 값 직접 입력. 노브를 두 번 클릭하면 기본값 |
| 자주 안 쓰는 값 | 이펙터 화면 아래의 "All settings" |
| MIDI, 매크로 연결 | 노브를 오른쪽 클릭. 장면, 켜고 끄기, 탭 템포, 튜너, 루퍼, 다음 프리셋은 Play의 Pedals에서 |

## test14에서 바뀐 것

- **이름과 아이콘:** .wirefx가 됐습니다. 전에 저장한 프리셋과 설정은 그대로 씁니다.
- **실물 그대로 한 블록:** 채널이 여럿인 앰프와 여러 모드가 든 페달을 통째로 만들었습니다. 마샬 18종, 펜더 Deluxe와 Twin, 복스 AC30과 AC15, 메사 Mark IV와 Rectifier, 보그너 Ecstasy, 5150III, BigSky와 TimeLine 등입니다.
- **곡별 프리셋:** 라디오헤드, 킹 크룰, 지미 헨드릭스, 너바나, 악틱 몽키즈, 혁오, Men I Trust 등 아티스트마다 곡과 장면으로 나눴습니다. 공개된 장비가 없는 곡은 추정입니다.
- **프리셋의 음량과 손맛:** 프리셋끼리 크기를 맞췄고, 약하게 치면 맑아지고 세게 치면 깨집니다.
- **신스:** DX7, TB-303, 웨스트코스트, 폴리, 웨이브테이블, 샘플러 등을 우리 엔진으로 만들었습니다.
- **브레이크업:** 새로 넣는 드라이브와 앰프는 실제 기타에 가까운 크기로 신호를 받습니다. 깨지기 시작하는 자리가 게인 다이얼에 점으로 보이고, 오버드라이브는 그 자리에서 시작합니다.
- **딜레이와 리버브:** 새로 넣으면 원음이 앞에 섭니다. 기존 프리셋은 그대로입니다.
- **프리셋 목록:** 갈래, 즐겨찾기, 최근에 쓴 것이 첫 화면에 있고 검색에서 이펙터도 함께 찾습니다.
- **입력 게인:** 인터페이스마다, 기타와 베이스마다 따로 기억합니다.
- **스튜디오:** 신스 연주를 음표로 녹음하고 고칠 수 있습니다. Play에는 세트리스트가 생겼습니다.

## 알려진 문제

- **앰프는 CPU를 많이 씁니다.** Ryzen 7 8745HS에서 앰프 하나가 보통 코어 하나의 9%, 무거운 것은 15~24%입니다. 프리셋은 보통 10%쯤이고, 앰프와 퍼즈를 겹친 몇 개는 순간적으로 100% 가까이 올라갑니다. 끊기면 버퍼를 키우세요.
- 앰프 기본값과 입력 크기가 바뀌었습니다. test7까지 저장한 프리셋은 더 깨끗하게 들릴 수 있으니 게인을 올려 맞추세요.
- 앰프 볼륨 노브의 곡선이 바뀌었습니다. 전에 저장한 프리셋은 같은 소리가 나도록 숫자가 자동으로 바뀝니다.
- BE-100과 Trainwreck은 원본의 느낌과 차이가 있을 수 있습니다.
- 녹음한 루프는 프로젝트에 저장되지 않습니다. 루프의 Save로 WAV로 남기세요.
- 캐비닛과 마이크는 녹음한 IR이 아니라 계산한 소리입니다. 가진 IR은 "IR"의 IR loader로 불러옵니다.
- 새 이펙터들은 소리가 나고 폭주하지 않는 것까지만 확인했고, 귀로 들어 맞춘 것은 아닙니다.
- 실제 `.nam` 파일은 아직 시험하지 못했습니다. DAW는 맥의 로직 프로에서만 열어 봤습니다.
- 맥에서 소리가 Windows와 똑같은지는 아직 재지 않았습니다.

## 원본과 얼마나 같은가

블록마다 만든 방식이 적혀 있습니다.

- **회로 모델:** 공개된 회로도의 부품값으로 계산합니다. 단순화한 부분은 블록 이름 위에 마우스를 올리면 나옵니다.
- **동작 모델:** 원본 내부가 공개되지 않아 알려진 조작과 특성에 맞췄습니다.

써 보신 느낌은 `TESTING.md`에 적힌 방법으로 알려 주세요.

## 라이선스와 상표

AGPL-3.0-or-later입니다. `LICENSE`와 `THIRD_PARTY.md`를 보세요.

제품명과 회사명은 각 소유자의 상표입니다. 어떤 기기와 비교해야 하는지 알리려고만 적었으며, 해당 회사들과 제휴하거나 승인을 받은 관계가 아닙니다. 코드, 화면, 소리는 모두 새로 만들었고 제조사의 코드, 프리셋, 샘플은 들어 있지 않습니다.

© 2026 yhk.
