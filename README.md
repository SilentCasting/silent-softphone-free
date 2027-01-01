<div align="center">

<img src="assets/icon/app.png" width="96" alt="Silent Softphone Free">

# Silent Softphone Free

A lightweight, free and open-source SIP softphone for Windows, macOS and Android<br>
Легкий, безкоштовний SIP softphone з відкритим кодом для Windows, macOS і Android

[![Latest release](https://img.shields.io/github/v/release/SilentCasting/silent-softphone-free?label=release)](https://github.com/SilentCasting/silent-softphone-free/releases/latest)
[![Build](https://github.com/SilentCasting/silent-softphone-free/actions/workflows/build.yml/badge.svg)](https://github.com/SilentCasting/silent-softphone-free/actions/workflows/build.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue)](LICENSE)
![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20Android-lightgrey)

[![Download for Windows](https://img.shields.io/badge/Download-Windows%20x64-2563EB?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Windows-x64.zip)
[![Download for macOS](https://img.shields.io/badge/Download-macOS%20Apple%20Silicon-2563EB?style=for-the-badge&logo=apple&logoColor=white)](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-macOS-arm64.zip)
[![Download for Android](https://img.shields.io/badge/Download-Android%20APK-2563EB?style=for-the-badge&logo=android&logoColor=white)](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Android-arm64.apk)

[Website](https://silentcasting.github.io/silent-softphone-free/) · [All releases](https://github.com/SilentCasting/silent-softphone-free/releases) · [English](#english) · [Українська](#українська)

<img src="site/images/wide-dark.png" width="720" alt="Silent Softphone Free, wide layout, dark theme">

</div>

## English

A lightweight, free and open-source SIP softphone for **Windows**, **macOS** and **Android**,
built with Qt 6 and PJSIP.

> **Status:** early development. The Windows and macOS builds are not code-signed yet (see
> [Download](#download)).

### Features

- SIP over UDP, TCP and TLS; several accounts, one active, switched from the header or the
  tray menu
- Encrypted calls: SRTP, off, optional or required per account, with a lock icon during a call
  that is really encrypted (see [Encryption, proxy and STUN](#encryption-proxy-and-stun))
- SIP proxy and STUN server per account, for PBXs behind a proxy or on the internet
- Calls: dial pad, hold, mute, DTMF for voice menus (RFC 2833 with automatic SIP INFO fallback;
  digits can be typed on the keyboard during a call), key tones; if a call doesn't go through,
  the dial screen says why (busy, number not found, declined, no common codec, …)
- Incoming call popup on top of other windows, even when the app is hidden in the tray;
  ringtone for incoming calls and ringback while the other side is ringing
- On Android: calls in the background and over the lock screen, answered from the notification;
  earpiece, speaker, headset or Bluetooth; a call goes on when Wi-Fi changes to mobile data
- Live microphone and speaker level meters and the active codec during a call
- Codec list: enable, disable and reorder (G.722 and G.711 A-law/µ-law by default)
- Contacts with search; call history with incoming, outgoing and missed calls, and the SIP
  status of calls that failed; both are saved between launches
- Tray icon with registration status and missed calls; closing the window keeps the app
  running in the tray; optional start with the system
- Light, dark and system themes; compact and wide layouts
- SIP log file for troubleshooting

<p>
  <img src="site/images/call-light.png" width="240" alt="Call in progress, light theme">
  <img src="site/images/call-dark.png" width="240" alt="Call in progress, dark theme">
  <img src="site/images/settings-light.png" width="240" alt="Settings: accounts, DTMF and codecs">
</p>

### Download

| System | Download |
|---|---|
| Windows 10/11, 64-bit | [SilentSoftphoneFree-Windows-x64.zip](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Windows-x64.zip) |
| macOS 13+, Apple Silicon | [SilentSoftphoneFree-macOS-arm64.zip](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-macOS-arm64.zip) |
| Android 9+, 64-bit ARM | [SilentSoftphoneFree-Android-arm64.apk](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Android-arm64.apk) |

Every release with its notes: [Releases](https://github.com/SilentCasting/silent-softphone-free/releases). No installer is needed:

- **Windows:** unzip and run `SilentSoftphoneFree.exe`. If SmartScreen warns about an
  unrecognized app, choose **More info → Run anyway**.
- **macOS (Apple Silicon):** unzip, move **Silent Softphone Free.app** to Applications and open
  it. If macOS blocks it, open **System Settings → Privacy & Security** and press
  **Open Anyway**, or run
  `xattr -dr com.apple.quarantine "/Applications/Silent Softphone Free.app"` in Terminal.
  On first launch the app asks for the **microphone** and **notifications**; macOS also asks
  about the **local network** when the PBX is on your LAN. Settings → Permissions shows the
  status of each and opens System Settings if one was refused.
- **Android:** open the APK on the phone. It doesn't come from an app store, so Android first asks
  you to allow your browser to install apps. Then allow **unrestricted battery use** in
  Settings → Permissions, otherwise Android may stop the app.
  - Calls arrive in the background as long as the app stays connected, which its notification
    shows. There is no push server, so this uses more battery; Settings → Calls turns it off.
  - Swiping the app away in the list of recent apps stops the calls, and the app doesn't start by
    itself after a restart of the phone.

### Encryption, proxy and STUN

All of this is set per account in **Settings → SIP accounts**.

- **TLS** encrypts the signaling. The server certificate is always checked: it must be valid,
  issued by a trusted CA and match the name in *Domain / server* (or in *SIP proxy*, if one is set).
  Wildcard certificates (`*.example.com`) are not accepted for SIP (RFC 5922). If the PBX has
  a certificate of its own, choose its CA file in the account settings.
- **Media encryption (SRTP)** encrypts the audio. It needs TLS, because the keys are sent in SIP
  messages. *Required* refuses calls that can't be encrypted; *Optional* offers encryption and
  falls back to plain audio. The lock icon shows what the current call really uses.
- **SIP proxy** is an outbound proxy as `host` or `host:port`; the account keeps its own domain.
- **STUN server** (`host` or `host:port`) finds the public address for audio. It helps with a PBX
  on the internet that doesn't work out the address itself; on a local network or over a VPN it
  isn't needed.

Example for Asterisk (PJSIP):

```ini
[transport-tls]
type=transport
protocol=tls
bind=0.0.0.0:5061
cert_file=/etc/asterisk/keys/pbx.crt
priv_key_file=/etc/asterisk/keys/pbx.key
method=tlsv1_2

[1001]
type=endpoint
; ...the usual endpoint settings...
media_encryption=sdes
```

### Building from source

Requirements: Qt 6.9+ (CI uses 6.10.1), CMake 3.21+, a C++17 compiler (MSVC 2022 on Windows,
Xcode on macOS), Perl; on Windows, Git Bash, Ninja and Strawberry Perl for the PJSIP script
(NASM is optional and makes the encryption code faster). The script also builds OpenSSL.

```bash
tools/build_pjsip.sh "$PWD/pjsip"
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt>/6.10.1/<arch> -DPj_DIR="$PWD/pjsip/lib/cmake/Pj"
cmake --build build --config Release
```

On Windows, run `build_pjsip.sh` from a Visual Studio developer environment (it builds with
Ninja and MSVC). Without `Pj_DIR` the app builds with the mock SIP backend only.

#### Android

Needs Linux or macOS, JDK 17, the Android SDK (platform 36, build-tools 36.0.0), NDK
27.2.12479018, and Qt for Android next to the desktop Qt of the same version. The app runs on
Android 9 and newer.

```bash
export ANDROID_SDK_ROOT=<sdk> ANDROID_NDK_ROOT=<sdk>/ndk/27.2.12479018
ANDROID_ABI=arm64-v8a tools/build_pjsip.sh "$PWD/pjsip-android"
<Qt>/6.10.1/android_arm64_v8a/bin/qt-cmake -G Ninja -S . -B build-android \
  -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=<Qt>/6.10.1/gcc_64 \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DQT_ANDROID_DEPLOYMENT_TYPE=DEBUG -DPj_DIR="$PWD/pjsip-android/lib/cmake/Pj"
cmake --build build-android --target apk
```

`DEBUG` gives an APK that installs right away; `RELEASE` gives one that has to be signed first
(the CI job *Android* shows how). For an emulator use `x86_64` and `android_x86_64`.

Releases are signed with a key from the repository secrets; `tools/create_android_key.sh` creates
it. Without that key the CI build of a version tag fails.

| Option | Effect |
|---|---|
| `--mock-sip` | Simulated PBX instead of PJSIP (sandbox: demo account, nothing saved) |
| `--minimized` | Start hidden in the tray (used by "start with the system") |
| `--sip-check` | Start PJSIP, print its version, transports and codecs, check that TLS works, exit |
| `--sip-probe …` | Register and make one call without the UI; used by `tests/sip_test.py` (CI) |
| `--smoke-test` | Run the call scenario against the mock backend and exit (CI) |
| `--screenshots <dir>` | With `--smoke-test`: save screenshots of key UI states |
| `--output <file>` | Write the log messages to a file; used by `tests/android_test.sh` (CI) |

**Logs:** Settings → Diagnostics → Open log folder. The log is `silentsoftphone.log`
(`%LOCALAPPDATA%\SilentSoftphone\SilentSoftphoneFree\logs` on Windows,
`~/Library/Application Support/SilentSoftphone/SilentSoftphoneFree/logs` on macOS);
the previous run is kept as `.log.1`. On Android: Settings → Diagnostics → Share the log.

### Project layout

```
src/
  app/           Application (composition root), Diagnostics, Logging, AutoStart, SmokeTest
  core/          Domain types and the SIP boundary: ISipService, MockSipService, CallSession
  sip/           PjsipService: ISipService on PJSIP (pjsua2)
  controllers/   PhoneController: call workflows for the UI
  models/        Contacts, call history, codecs
  settings/      Accounts, call settings, window settings
  platform/      Permissions, and the bridge to Android (Mobile)
  ui/            ThemeManager, TrayController
qml/             Screens and components
android/         Android manifest, resources and the Java part: background service,
                 notifications, sound outputs, ringing
assets/          App icon, macOS Info.plist, Windows resources
tests/           sip_test.py: the real SIP stack against a small local SIP server;
                 android_test.sh: the app's own checks in an Android emulator
tools/           make_icons.py (icons), build_pjsip.sh (PJSIP and OpenSSL build),
                 create_android_key.sh (signing key of the Android releases)
docs/            Architecture, roadmap, release notes
site/            Website (GitHub Pages)
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/ROADMAP.md](docs/ROADMAP.md).

### License

**GPL-3.0-or-later** with additional terms under GPLv3 section 7 — see [LICENSE](LICENSE) and
[NOTICE.md](NOTICE.md).

- Free and open source, provided "as is", without warranty or liability of the authors
  (GPL sections 15–16).
- Anyone who modifies and distributes the code must mark their version as modified, give it a
  different name and logo, and is responsible for it.
- Third-party components (PJSIP under GPL-2.0-or-later, Qt under LGPL-3.0 and others) are listed
  in NOTICE.md.
- Building this code into a closed-source commercial product requires a commercial PJSIP
  license from Teluu.

---

## Українська

Легкий, безкоштовний SIP softphone з відкритим кодом для **Windows**, **macOS** і **Android**
на Qt 6 та PJSIP.

> **Статус:** рання розробка. Збірки для Windows і macOS поки не підписані (див.
> [Завантаження](#завантаження)).

### Можливості

- SIP через UDP, TCP і TLS; кілька акаунтів, один активний, перемикання в шапці або в меню трею
- Зашифровані дзвінки: SRTP вимкнено, за можливості або обов'язково для кожного акаунта; значок
  замка під час розмови, яка справді зашифрована (див.
  [Шифрування, проксі та STUN](#шифрування-проксі-та-stun))
- SIP-проксі та STUN-сервер для кожного акаунта: для АТС за проксі або в інтернеті
- Дзвінки: номеронабирач, hold, mute, DTMF для голосових меню (RFC 2833 з автоматичним переходом
  на SIP INFO; цифри можна вводити з клавіатури під час розмови), тони клавіш; якщо дзвінок не
  пройшов, екран набору пояснює чому (зайнято, номер не знайдено, відхилено, немає спільного кодека…)
- Спливаюче вікно вхідного дзвінка поверх інших вікон, навіть коли застосунок у треї;
  мелодія вхідного дзвінка і гудки, поки викликається співрозмовник
- На Android: дзвінки у фоні та поверх екрана блокування, відповідь прямо зі сповіщення; динамік
  біля вуха, гучний зв'язок, навушники або Bluetooth; розмова триває, коли Wi-Fi змінюється на
  мобільний інтернет
- Шкали рівня мікрофона й динаміка та активний кодек під час розмови
- Список кодеків: увімкнення, вимкнення, порядок (за замовчуванням G.722 і G.711 A-law/µ-law)
- Контакти з пошуком; історія вхідних, вихідних і пропущених дзвінків із SIP-статусом невдалих;
  контакти й історія зберігаються між запусками
- Іконка в треї зі статусом реєстрації та пропущеними; закриття вікна залишає застосунок
  працювати в треї; автозапуск разом із системою
- Світла, темна та системна теми; компактний і широкий макети
- SIP-журнал у файл для діагностики

<p>
  <img src="site/images/call-light.png" width="240" alt="Розмова, світла тема">
  <img src="site/images/call-dark.png" width="240" alt="Розмова, темна тема">
  <img src="site/images/settings-light.png" width="240" alt="Налаштування: акаунти, DTMF і кодеки">
</p>

### Завантаження

| Система | Завантаження |
|---|---|
| Windows 10/11, 64-біт | [SilentSoftphoneFree-Windows-x64.zip](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Windows-x64.zip) |
| macOS 13+, Apple Silicon | [SilentSoftphoneFree-macOS-arm64.zip](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-macOS-arm64.zip) |
| Android 9+, 64-біт ARM | [SilentSoftphoneFree-Android-arm64.apk](https://github.com/SilentCasting/silent-softphone-free/releases/latest/download/SilentSoftphoneFree-Android-arm64.apk) |

Усі релізи з описами змін: [Releases](https://github.com/SilentCasting/silent-softphone-free/releases). Інсталятор не потрібен:

- **Windows:** розпакуйте й запустіть `SilentSoftphoneFree.exe`. Якщо SmartScreen попереджає
  про невідомий застосунок, натисніть **Докладніше → Виконати в будь-якому разі**.
- **macOS (Apple Silicon):** розпакуйте, перенесіть **Silent Softphone Free.app** у «Програми»
  і відкрийте. Якщо macOS блокує запуск, відкрийте **Системні параметри → Приватність і безпека**
  і натисніть **Усе одно відкрити**, або виконайте в Терміналі
  `xattr -dr com.apple.quarantine "/Applications/Silent Softphone Free.app"`.
  При першому запуску застосунок попросить доступ до **мікрофона** й **сповіщень**; якщо АТС
  у локальній мережі, macOS також запитає про **локальну мережу**. Settings → Permissions показує
  стан кожного дозволу й відкриває системні налаштування, якщо доступ було відхилено.
- **Android:** відкрийте APK на телефоні. Він не з магазину застосунків, тому Android спершу
  попросить дозволити браузеру встановлювати застосунки. Потім дозвольте **необмежене
  використання батареї** в Settings → Permissions, інакше Android може зупинити застосунок.
  - Дзвінки надходять у фоні, поки застосунок на зв'язку; це показує його сповіщення. Push-сервера
    немає, тому батарея витрачається швидше; вимкнути можна в Settings → Calls.
  - Якщо змахнути застосунок зі списку недавніх, дзвінки припиняться. Після перезавантаження
    телефона він сам не запускається.

### Шифрування, проксі та STUN

Усе це налаштовується для кожного акаунта окремо: **Settings → SIP accounts**.

- **TLS** шифрує сигналізацію. Сертифікат сервера перевіряється завжди: він має бути дійсним,
  виданим довіреним центром сертифікації (CA) і відповідати імені в полі *Domain / server* (або
  *SIP proxy*, якщо воно заповнене). Wildcard-сертифікати (`*.example.com`) для SIP не
  приймаються (RFC 5922). Якщо в АТС власний сертифікат, вкажіть файл його CA в налаштуваннях
  акаунта.
- **Media encryption (SRTP)** шифрує звук. Працює лише з TLS, бо ключі передаються в
  SIP-повідомленнях. *Required* відхиляє дзвінки, які не можна зашифрувати; *Optional* пропонує
  шифрування, а якщо АТС його не підтримує — звук іде без нього. Значок замка показує, що
  насправді відбувається в поточному дзвінку.
- **SIP proxy** — вихідний проксі у вигляді `host` або `host:port`; домен акаунта не змінюється.
- **STUN server** (`host` або `host:port`) визначає публічну адресу для звуку. Допомагає з АТС в
  інтернеті, яка сама цю адресу не визначає; у локальній мережі чи через VPN він не потрібен.

Приклад для Asterisk (PJSIP):

```ini
[transport-tls]
type=transport
protocol=tls
bind=0.0.0.0:5061
cert_file=/etc/asterisk/keys/pbx.crt
priv_key_file=/etc/asterisk/keys/pbx.key
method=tlsv1_2

[1001]
type=endpoint
; ...звичайні налаштування endpoint...
media_encryption=sdes
```

### Збірка з вихідного коду

Потрібно: Qt 6.9+ (CI використовує 6.10.1), CMake 3.21+, компілятор C++17 (MSVC 2022 на Windows,
Xcode на macOS), Perl; на Windows — Git Bash, Ninja і Strawberry Perl для скрипта PJSIP (NASM
необов'язковий, він пришвидшує шифрування). Скрипт збирає також OpenSSL.

```bash
tools/build_pjsip.sh "$PWD/pjsip"
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt>/6.10.1/<arch> -DPj_DIR="$PWD/pjsip/lib/cmake/Pj"
cmake --build build --config Release
```

На Windows запускайте `build_pjsip.sh` із середовища розробника Visual Studio (збірка через
Ninja і MSVC). Без `Pj_DIR` застосунок збирається лише з mock-бекендом.

#### Android

Потрібні Linux або macOS, JDK 17, Android SDK (platform 36, build-tools 36.0.0), NDK
27.2.12479018 і Qt для Android поруч із десктопним Qt тієї самої версії. Застосунок працює на
Android 9 і новіших.

```bash
export ANDROID_SDK_ROOT=<sdk> ANDROID_NDK_ROOT=<sdk>/ndk/27.2.12479018
ANDROID_ABI=arm64-v8a tools/build_pjsip.sh "$PWD/pjsip-android"
<Qt>/6.10.1/android_arm64_v8a/bin/qt-cmake -G Ninja -S . -B build-android \
  -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=<Qt>/6.10.1/gcc_64 \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DQT_ANDROID_DEPLOYMENT_TYPE=DEBUG -DPj_DIR="$PWD/pjsip-android/lib/cmake/Pj"
cmake --build build-android --target apk
```

`DEBUG` дає APK, який можна одразу встановити; `RELEASE` — такий, що його спершу треба підписати
(як саме, видно в завданні CI *Android*). Для емулятора вкажіть `x86_64` і `android_x86_64`.

Релізи підписуються ключем із секретів репозиторію; його створює `tools/create_android_key.sh`.
Без цього ключа збірка тегу версії в CI завершується помилкою.

| Параметр | Дія |
|---|---|
| `--mock-sip` | Симуляція АТС замість PJSIP (пісочниця: демо-акаунт, нічого не зберігається) |
| `--minimized` | Запуск одразу в трей (так стартує автозапуск) |
| `--sip-check` | Запустити PJSIP, вивести версію, транспорти й кодеки, перевірити TLS, вийти |
| `--sip-probe …` | Зареєструватися й зробити один дзвінок без UI; для `tests/sip_test.py` (CI) |
| `--smoke-test` | Прогнати сценарій дзвінків на mock-бекенді й вийти (CI) |
| `--screenshots <dir>` | Разом із `--smoke-test`: зберегти скріншоти ключових станів UI |
| `--output <file>` | Писати повідомлення журналу у файл; для `tests/android_test.sh` (CI) |

**Журнал:** Settings → Diagnostics → Open log folder. Файл `silentsoftphone.log`
(`%LOCALAPPDATA%\SilentSoftphone\SilentSoftphoneFree\logs` на Windows,
`~/Library/Application Support/SilentSoftphone/SilentSoftphoneFree/logs` на macOS);
попередній запуск зберігається як `.log.1`. На Android: Settings → Diagnostics → Share the log.

### Структура проєкту

```
src/
  app/           Application (composition root), Diagnostics, Logging, AutoStart, SmokeTest
  core/          Доменні типи та межа SIP: ISipService, MockSipService, CallSession
  sip/           PjsipService: ISipService на PJSIP (pjsua2)
  controllers/   PhoneController: сценарії дзвінків для UI
  models/        Контакти, історія дзвінків, кодеки
  settings/      Акаунти, налаштування дзвінків і вікна
  platform/      Дозволи та міст до Android (Mobile)
  ui/            ThemeManager, TrayController
qml/             Екрани та компоненти
android/         Маніфест, ресурси та Java-частина для Android: фоновий сервіс,
                 сповіщення, вибір динаміка, мелодія дзвінка
assets/          Іконка, Info.plist для macOS, ресурси Windows
tests/           sip_test.py: справжній SIP-стек проти невеликого локального SIP-сервера;
                 android_test.sh: власні перевірки застосунку в емуляторі Android
tools/           make_icons.py (іконки), build_pjsip.sh (збірка PJSIP і OpenSSL),
                 create_android_key.sh (ключ підпису релізів для Android)
docs/            Архітектура, план розвитку, описи релізів
site/            Вебсайт (GitHub Pages)
```

Див. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) і [docs/ROADMAP.md](docs/ROADMAP.md).

### Ліцензія

**GPL-3.0-or-later** з додатковими умовами за розділом 7 GPLv3 — див. [LICENSE](LICENSE) і
[NOTICE.md](NOTICE.md).

- Безкоштовний і відкритий; надається «як є», без гарантій і відповідальності авторів
  (розділи 15–16 GPL).
- Хто змінює й поширює код, зобов'язаний позначити свою версію як змінену, дати їй іншу назву
  й логотип і сам відповідає за неї.
- Сторонні компоненти (PJSIP під GPL-2.0-or-later, Qt під LGPL-3.0 та інші) перелічені в NOTICE.md.
- Для вбудовування цього коду в закритий комерційний продукт потрібна комерційна ліцензія PJSIP
  від Teluu.
