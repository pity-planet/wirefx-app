# 21. 파일과 보고

이 장을 읽으면 내 프리셋과 녹음이 어디 있는지 알고, 다른 컴퓨터로 옮기고, 문제를 제대로 알립니다.

## 파일이 있는 곳

내가 만든 것은 모두 문서 폴더의 **wirefx** 폴더에 있습니다.

| 자리 | 들어 있는 것 |
|---|---|
| `wirefx\Rigs` | 내 프리셋. `.mrig` 파일 |
| `wirefx\Recordings` | **Quick**에서 녹음한 WAV |
| `wirefx\Songs` | **Tracks**의 곡. 곡마다 폴더가 하나씩 있습니다 |
| `wirefx\Sounds` | 이펙터마다 저장한 내 소리 |
| `wirefx\Samples` | 샘플과 NAM, IR을 모아 두는 곳. 필요하면 직접 만듭니다 |
| `wirefx\Set list.json` | 세트리스트 |
| `wirefx\Pedals.json`, `Set list pedals.json` | 가르친 페달 |
| `wirefx\Last phrase.wav` | **Hands free**로 돌린 마지막 연주 |
| `wirefx\Comparison notes.txt` | **Compare**에서 **Neither**를 누르고 고르거나 적은 말 |
| `wirefx\Built-in presets` | **Edit built-ins**를 켜고 고친 앱의 프리셋(17장) |

곡 폴더 안에는 `song.json`과 소리가 든 `Audio`, 내보낸 파일이 든 `Exports`가 있습니다. 리그와 드럼을 곡에 함께 저장했다면 `Session`도 있습니다. 폴더째로 옮기세요.

루프를 WAV로 저장하면 고른 자리에 들어갑니다. 창은 문서 폴더에서 열립니다.

> 이 앱의 예전 이름은 **Modular Rig**입니다. 문서 폴더에 **Modular Rig**가 있고 **wirefx**가 없으면 앱은 그 폴더를 그대로 씁니다. 안에 든 것은 같습니다.

앱이 스스로 기억하는 것은 다른 곳에 있습니다. 파일 탐색기의 주소 칸에 `%APPDATA%\wirefx`라고 쓰면 열립니다.

| 파일 | 들어 있는 것 |
|---|---|
| `wirefx.settings` | 오디오 장치, 입력, 화면 설정, 마지막 리그 |
| `Preset list.txt`, `Effect list.txt` | 별을 붙인 것과 최근에 쓴 것 |
| `Folders.txt` | 없어진 파일을 찾아볼 폴더 |

## 다른 컴퓨터로 옮기기

1. 두 컴퓨터에서 앱과 DAW를 닫습니다.
2. 문서 폴더의 **wirefx** 폴더(예전부터 썼다면 **Modular Rig**)를 통째로 새 컴퓨터의 문서 폴더에 복사합니다.
3. 별 표시와 최근 목록도 옮기려면 `%APPDATA%\wirefx`의 `Preset list.txt`와 `Effect list.txt`를 복사합니다.
4. 새 컴퓨터에서 앱을 켜고 오디오 장치를 고릅니다.

NAM, IR, 샘플은 프리셋 안에 들어가지 않고 파일의 자리만 적힙니다. 옮기기 전에 `wirefx\Samples`에 모아 두면 새 컴퓨터에서도 앱이 이름으로 찾습니다.

> 세트리스트와 내 프리셋에 붙인 별도 파일의 자리를 적어 둡니다. 두 컴퓨터의 Windows 사용자 이름이 다르면 자리가 달라집니다. 그때는 세트리스트에 곡을 다시 넣고 별을 다시 붙이세요.

프리셋 하나만 보낼 때는 `Rigs`에 있는 `.mrig` 파일을 보냅니다. 받은 사람은 자기 `Rigs` 폴더에 넣거나 `Ctrl+O`로 엽니다.

## 모두 지우기

설치 과정이 없는 앱이라 지울 때도 파일만 지우면 됩니다. 앱 파일, 문서의 **wirefx** 폴더, `%APPDATA%\wirefx` 폴더를 지웁니다. 플러그인을 썼다면 `C:\Program Files\Common Files\VST3`의 `wirefx.vst3`도 지웁니다.

> 문서의 **wirefx** 폴더에는 내 프리셋과 녹음이 있습니다. 남길 것이 있는지 먼저 확인하세요.

## 문제를 알리기

1. 설정 오른쪽 아래의 **About**을 엽니다.
2. **Copy details for a report**(보고할 내용 복사)를 누릅니다. 글자가 **Copied**로 바뀝니다.
3. 메일이나 메시지에 붙여 넣습니다. 판 이름, Windows와 컴퓨터의 종류, 오디오 장치, 버퍼 크기, CPU, 프리셋 이름이 들어 있습니다.
4. 마지막 줄 **What happened:** 뒤에 무엇을 했을 때 무슨 일이 있었는지 씁니다. 다시 일어나게 하는 순서를 적으면 가장 빨리 고쳐집니다.
5. 그때 쓰던 프리셋을 `.mrig`로 함께 보냅니다.

앱은 인터넷으로 아무것도 보내지 않습니다. 복사한 내용도 내가 붙여 넣어야만 나갑니다.

![About 화면. 왼쪽 가운데가 보고할 내용을 복사하는 단추입니다](pic:shots/manual14/about.png)

## 한눈에

| 하고 싶은 것 | 방법 |
|---|---|
| 내 프리셋 폴더 찾기 | 문서 > **wirefx** > **Rigs** |
| 녹음 파일 찾기 | **Quick**의 녹음 줄에서 폴더 그림 |
| 곡 폴더 열기 | **Tracks**의 곡 이름 > **Show the folder** |
| 백업 | 문서의 **wirefx** 폴더를 통째로 복사 |
| 판 이름 보기 | 창의 제목, 또는 설정의 **About** |
