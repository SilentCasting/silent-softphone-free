# Architecture · Архітектура

[English](#english) · [Українська](#українська)

```mermaid
flowchart TB
    subgraph QML["QML (qml/)"]
        Main --> DialerPage & ContactsPage & HistoryPage & SettingsPage
        DialerPage --> CallPanel & DialPad
        Main --> IncomingCallWindow
    end

    subgraph Cpp["C++ (src/)"]
        Application -- creates --> PhoneController & AccountManager & CodecModel & TrayController & ThemeManager
        PhoneController -- ISipService --> Mock[MockSipService]
        PhoneController -- ISipService --> Pjsip[PjsipService]
        PhoneController --> CallSession
        ContactFilterModel --> ContactModel
    end

    QML -- "singletons of SilentSoftphone.Core" --> Cpp
```

## English

### Principles

- **Dependency inversion.** `PhoneController` only knows the abstract `ISipService`.
  The mock, PJSIP or another stack is chosen in one place, `Application`.
- **One composition root.** `Application` creates and wires all objects; QML receives
  them as singletons of the `SilentSoftphone.Core` module.
- **No logic in the UI.** QML shows state and calls `Q_INVOKABLE` methods. Rules such as
  "one active call", history records and SIP URI building live in C++.
- **Qt models.** Lists are `QAbstractListModel`s; search and sorting use `QSortFilterProxyModel`.

### Classes

| Class | Responsibility |
|---|---|
| `ISipService` | Abstract SIP stack boundary: registration, calls, hold, mute, DTMF, media info, codecs |
| `PjsipService` | Implementation on PJSIP pjsua2 |
| `MockSipService` | In-process PBX simulation for development and tests |
| `CallSession` | One call: direction, state, duration, mute, live audio levels, codec, encryption |
| `PhoneController` | Call workflows for the UI, current call, history records |
| `AccountManager` | SIP accounts, the active account, persistence; QML list model |
| `FilePicker` | The system's file dialog, for the CA certificate |
| `CallSettings` | DTMF method, key tones |
| `CodecModel` | Stack codecs: enable/disable, order → priorities, persistence |
| `ContactModel` / `ContactFilterModel` | Contacts and search |
| `CallHistoryModel` | Call log |
| `ThemeManager` | Light/dark palettes; System mode follows the OS |
| `TrayController` | Tray icon with status and missed calls, menu, show/hide window |
| `WindowSettings` | Close/minimize to tray |
| `AutoStart` | Start with the system: `Run` registry key on Windows, LaunchAgent on macOS |
| `Diagnostics` | Log file location, "Open log folder", call simulation in mock mode |
| `SmokeTest` | CI scenario: state-driven steps with timeouts, screenshots |
| `runSipProbe()` | `--sip-probe`: `PjsipService` without the UI, driven by `tests/sip_test.py` |
| `Permissions` | Microphone, notifications and other permissions on macOS and Android |
| `Mobile` | Bridge to the Java part on Android; on the desktop it only says that it isn't there |

### QML API (`import SilentSoftphone.Core`)

| Singleton | Type |
|---|---|
| `Theme` | `ThemeManager` |
| `Phone` | `PhoneController` |
| `Accounts` | `AccountManager` |
| `FilePicker` | `FilePicker` |
| `CallSettings` | `CallSettings` |
| `Codecs` | `CodecModel` |
| `Contacts` | `ContactFilterModel` |
| `History` | `CallHistoryModel` |
| `Diagnostics` | `Diagnostics` |
| `Tray` | `TrayController` |
| `WindowSettings` | `WindowSettings` |
| `AutoStart` | `AutoStart` |
| `Permissions` | `Permissions` |
| `Mobile` | `Mobile` |

### PJSIP integration

- **Build.** `tools/build_pjsip.sh` builds PJSIP 2.17 with its CMake build (static, audio only);
  the app links `Pj::pjsua2`. The CMake build does not support the Schannel/Apple backends, so the
  script also builds a static OpenSSL (pinned version and checksum) into `<prefix>/openssl`.
- **Threads.** PJSIP runs without worker threads (`threadCnt = 0`). A `QTimer` calls
  `libHandleEvents` every 10 ms, so all pjsua2 callbacks and signals arrive on the GUI thread.
  Audio runs on the sound device's own threads.
- **Call state changes** are queued (`Qt::QueuedConnection`) so `PhoneController` creates the
  `CallSession` before the first event arrives.
- **`pj::Call` objects** are deleted after `DISCONNECTED`, outside the callback.
- **Incoming calls** get `180 Ringing` right away; declining answers `603 Decline`.
- **DTMF** uses `Call::sendDtmf`; in Auto mode RFC 2833 first, SIP INFO if that fails
  (no `telephone-event` in the remote SDP).
- **Key tones** use a `pj::ToneGenerator` connected to the speaker only while playing, so the
  sound device can close when idle.
- **Transports.** One UDP and one TCP transport live as long as the app. The TLS transport is
  created for the first TLS account and replaced when an account trusts another CA file, because
  PJSIP keeps the trusted CAs in the transport. OpenSSL can't read the Windows and macOS
  certificate stores, so the CAs come from `QSslConfiguration::systemCaCertificates()`.
- **Call URIs** get `;transport=tcp|tls` to match the account: PJSIP starts an encrypted call only
  if the URI says that signaling uses TLS. With a proxy the account's `Route` header
  (`<sip:proxy;transport=…;lr>`) does this instead.
- **SRTP** is allowed only with TLS, because SDES keys are readable in SIP messages. The app offers
  SDES and also answers DTLS-SRTP offers. The lock icon follows the state of the audio stream, not
  the account setting. Keys are masked before PJSIP's messages reach the log.
- **STUN** is used for audio only; the public address for signaling comes from the PBX's replies
  (`received`/`rport`). The server is checked in the background after the account is created and
  switched on when it answers, so a dead server can't block the GUI thread during a call.
- **Audio levels** come from `AudioMedia::getRxLevel/getTxLevel` of the call port, polled
  10 times a second. In pjsua2 "Rx" is bridge → call port, i.e. what we send.

### Android

The same C++ and QML, without the tray, autostart, Qt Widgets and the incoming call window.
What only Android can do is in `android/src/` (Java); `Mobile` connects both sides through JNI.

| Class (Java) | Responsibility |
|---|---|
| `Phone` | Meeting point of both sides: state of the call and the registration, calls between threads |
| `PhoneActivity` | The app's only screen: lock screen, permission and file questions, "Answer" from a notification |
| `CallService` | Foreground service that keeps the process, the CPU and, during a call, the Wi-Fi awake |
| `Notifications` | Connection status, incoming, ongoing and missed calls |
| `CallAudio` | Communication mode, audio focus, earpiece, speaker, headset, Bluetooth, proximity sensor |
| `Ringer` | Ringtone and vibration, following the phone's ring mode |
| `NetworkMonitor` | Reports a change of network, so that PJSIP reconnects and moves a running call |
| `AppPermissions` | Status of the permissions and the questions to the user |

- **Threads.** Qt runs on a thread of its own. `Phone` keeps its state on Android's UI thread;
  calls in both directions are posted, never waited for.
- **Background calls** need no server: the app stays registered. The service has the type
  `specialUse` while it waits (Android 14+) and `phoneCall|microphone` during a call.
- **Leaving the app.** Back goes to the first tab, then to the background. "Quit" in the
  notification uses `QCoreApplication::exit()`, because `quit()` asks the window, which refuses to
  close on a phone. The process then ends itself: running C++ destructors while Android's drawing
  threads are alive crashes.
- **Sound** goes through PJSIP's JNI backend (`AudioRecord`, `AudioTrack`). Without the microphone
  permission that backend can't open the device, so calls use the speaker only. Key tones outside
  a call come from Android's `ToneGenerator`: PJSIP would turn the microphone on for them.
- **Certificates.** Qt for Android comes without OpenSSL, so `QSslCertificate` can't read anything.
  The system's CAs and the user's own CA file are read with the OpenSSL that PJSIP uses.

## Українська

### Принципи

- **Інверсія залежностей.** `PhoneController` знає лише абстрактний `ISipService`.
  Mock, PJSIP чи інший стек обирається в одному місці — в `Application`.
- **Один composition root.** `Application` створює та зв'язує всі об'єкти; QML отримує їх
  як singleton-и модуля `SilentSoftphone.Core`.
- **UI без логіки.** QML показує стан і викликає `Q_INVOKABLE` методи. Правила на кшталт
  «один активний дзвінок», записи в історію та формування SIP URI — у C++.
- **Моделі Qt.** Списки — `QAbstractListModel`; пошук і сортування — `QSortFilterProxyModel`.

### Класи

| Клас | Відповідальність |
|---|---|
| `ISipService` | Абстрактна межа SIP-стека: реєстрація, дзвінки, hold, mute, DTMF, медіа, кодеки |
| `PjsipService` | Реалізація на PJSIP pjsua2 |
| `MockSipService` | Симуляція АТС у процесі для розробки й тестів |
| `CallSession` | Один дзвінок: напрям, стан, тривалість, mute, рівні звуку, кодек, шифрування |
| `PhoneController` | Сценарії дзвінків для UI, поточний дзвінок, записи в історію |
| `AccountManager` | SIP-акаунти, активний акаунт, збереження; модель списку для QML |
| `FilePicker` | Системне вікно вибору файлу для сертифіката CA |
| `CallSettings` | Метод DTMF, тони клавіш |
| `CodecModel` | Кодеки стека: увімкнення/вимкнення, порядок → пріоритети, збереження |
| `ContactModel` / `ContactFilterModel` | Контакти та пошук |
| `CallHistoryModel` | Журнал дзвінків |
| `ThemeManager` | Світла/темна палітри; режим System слідує за ОС |
| `TrayController` | Іконка в треї зі статусом і пропущеними, меню, показ/приховування вікна |
| `WindowSettings` | Закриття/згортання в трей |
| `AutoStart` | Автозапуск: ключ реєстру `Run` на Windows, LaunchAgent на macOS |
| `Diagnostics` | Розташування журналу, «Open log folder», симуляція дзвінка в mock-режимі |
| `SmokeTest` | Сценарій для CI: кроки, що чекають стану з тайм-аутом, скріншоти |
| `runSipProbe()` | `--sip-probe`: `PjsipService` без UI, яким керує `tests/sip_test.py` |
| `Permissions` | Мікрофон, сповіщення та інші дозволи на macOS і Android |
| `Mobile` | Міст до Java-частини на Android; на десктопі лише повідомляє, що її немає |

### QML API (`import SilentSoftphone.Core`)

Singleton-и ті самі, що в англійському розділі вище.

### Інтеграція PJSIP

- **Збірка.** `tools/build_pjsip.sh` збирає PJSIP 2.17 через його CMake (статично, лише аудіо);
  застосунок підключає `Pj::pjsua2`. CMake-збірка не підтримує Schannel/Apple, тому скрипт також
  збирає статичний OpenSSL (зафіксовані версія й контрольна сума) у `<prefix>/openssl`.
- **Потоки.** PJSIP працює без робочих потоків (`threadCnt = 0`). `QTimer` кожні 10 мс викликає
  `libHandleEvents`, тож усі колбеки pjsua2 і сигнали надходять у GUI-потоці. Аудіо обробляють
  власні потоки звукового пристрою.
- **Зміни стану дзвінка** ставляться в чергу (`Qt::QueuedConnection`), щоб `PhoneController`
  створив `CallSession` до першої події.
- **Об'єкти `pj::Call`** видаляються після `DISCONNECTED`, поза колбеком.
- **Вхідний дзвінок** одразу отримує `180 Ringing`; відхилення відповідає `603 Decline`.
- **DTMF** — через `Call::sendDtmf`; у режимі Auto спершу RFC 2833, а якщо не вдалося
  (немає `telephone-event` у SDP співрозмовника) — SIP INFO.
- **Тони клавіш** — `pj::ToneGenerator`, підключений до динаміка лише під час відтворення,
  щоб звуковий пристрій міг закриватися в простої.
- **Транспорти.** По одному транспорту UDP і TCP на весь час роботи. Транспорт TLS створюється
  для першого TLS-акаунта й замінюється, коли акаунт довіряє іншому файлу CA, бо PJSIP зберігає
  довірені CA в транспорті. OpenSSL не читає сховища сертифікатів Windows і macOS, тож CA надає
  `QSslConfiguration::systemCaCertificates()`.
- **URI дзвінка** отримує `;transport=tcp|tls` відповідно до акаунта: PJSIP починає зашифрований
  дзвінок, лише якщо в URI вказано, що сигналізація йде через TLS. З проксі це робить заголовок
  `Route` акаунта (`<sip:proxy;transport=…;lr>`).
- **SRTP** дозволено лише з TLS, бо ключі SDES відкрито записані в SIP-повідомленнях. Застосунок
  пропонує SDES і приймає також DTLS-SRTP. Значок замка показує стан аудіопотоку, а не
  налаштування акаунта. Ключі маскуються до запису повідомлень PJSIP у журнал.
- **STUN** використовується лише для звуку; публічну адресу для сигналізації дають відповіді АТС
  (`received`/`rport`). Сервер перевіряється у фоні після створення акаунта й вмикається, коли
  відповів, тож недоступний сервер не блокує GUI-потік під час дзвінка.
- **Рівні звуку** — `AudioMedia::getRxLevel/getTxLevel` порту дзвінка, 10 разів на секунду.
  У pjsua2 «Rx» — це напрям міст → порт дзвінка, тобто те, що ми відправляємо.

### Android

Ті самі C++ і QML, але без трею, автозапуску, Qt Widgets і вікна вхідного дзвінка. Те, що вміє
лише Android, лежить в `android/src/` (Java); `Mobile` з'єднує обидві частини через JNI.

| Клас (Java) | Відповідальність |
|---|---|
| `Phone` | Місце зустрічі обох частин: стан дзвінка й реєстрації, виклики між потоками |
| `PhoneActivity` | Єдиний екран застосунку: екран блокування, запити дозволів і файлів, «Answer» зі сповіщення |
| `CallService` | Foreground service: не дає заснути процесу, процесору, а під час розмови й Wi-Fi |
| `Notifications` | Стан з'єднання, вхідні, поточні та пропущені дзвінки |
| `CallAudio` | Режим розмови, аудіофокус, розмовний динамік, гучний зв'язок, гарнітура, Bluetooth, датчик наближення |
| `Ringer` | Мелодія й вібрація відповідно до режиму дзвінка телефона |
| `NetworkMonitor` | Повідомляє про зміну мережі, щоб PJSIP перепідключився й переніс поточну розмову |
| `AppPermissions` | Стан дозволів і запити до користувача |

- **Потоки.** Qt працює у власному потоці. `Phone` тримає свій стан у UI-потоці Android; виклики в
  обидва боки ставляться в чергу, і їх ніхто не чекає.
- **Дзвінки у фоні** не потребують сервера: застосунок лишається зареєстрованим. Сервіс має тип
  `specialUse`, поки чекає (Android 14+), і `phoneCall|microphone` під час розмови.
- **Вихід.** «Назад» веде на першу вкладку, потім у фон. «Quit» у сповіщенні викликає
  `QCoreApplication::exit()`, бо `quit()` питає вікно, а на телефоні воно відмовляється
  закриватися. Далі процес завершує себе сам: деструктори C++ за живих потоків малювання Android
  спричиняють аварію.
- **Звук** іде через JNI-бекенд PJSIP (`AudioRecord`, `AudioTrack`). Без дозволу на мікрофон цей
  бекенд не відкриває пристрій, тому дзвінки використовують лише динамік. Тони клавіш поза
  розмовою дає `ToneGenerator` Android: PJSIP вмикав би заради них мікрофон.
- **Сертифікати.** Qt для Android постачається без OpenSSL, тож `QSslCertificate` нічого не читає.
  Системні CA і власний файл CA читає OpenSSL, який використовує PJSIP.
