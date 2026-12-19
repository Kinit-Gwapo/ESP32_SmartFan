<div align="center">

![ESP32 Smart Fan with four selectable settings](docs/assets/smart-fan.svg)

# ESP32 Smart Fan

**Four physical buttons and a voice dashboard share one ESP32 fan controller.**

![ESP32](https://img.shields.io/badge/ESP32-ESP--IDF-293969) ![C](https://img.shields.io/badge/C-FreeRTOS-166d74) ![PlatformIO](https://img.shields.io/badge/build-PlatformIO-d96029) ![Firebase](https://img.shields.io/badge/Firebase-Realtime_DB-965300) [![Recorded native tests](https://img.shields.io/badge/native_tests-57_passed-14765c)](#verification)

[Overview](#overview) · [Architecture](#architecture) · [Hardware](#hardware) · [Setup](#setup) · [Verification](#verification) · [Demo](#demo) · [Troubleshooting](#troubleshooting)

</div>

<a id="overview"></a>
## 🌀 Project overview

Say **“high”** in the browser, then press **Low** on the controller. Which setting should the dashboard show? This project separates the last voice request from the setting the ESP32 actually selected. Once the board reports the button press, the dashboard should show **low**, even though the last remote command still says **high**.

### Motivation and features

A fan should remain usable when the router goes offline. Physical controls run on the ESP32, while Wi-Fi, authentication and database updates run in separate tasks.

| Control | What happens |
| --- | --- |
| Local buttons | Select off, low, normal or high without signing in. |
| Browser voice input | An authenticated user can say “stop”, “slow”, “medium” or “fast” in a supported browser. |
| Live status | The browser subscribes to the board's last reported setting. The project has no RPM sensor. |
| Wi-Fi setup | A local setup page accepts network credentials. The firmware saves them in NVS and retries dropped connections. |

### Learning objectives

- Trace a GPIO interrupt through a FreeRTOS notification to an output change.
- Choose between a queue, a mutex and an event group based on what each task needs.
- Test parsing, failure recovery and startup on a computer before connecting hardware.

<a id="architecture"></a>
## 🧭 System architecture

```mermaid
flowchart LR
    Voice["Browser microphone"] --> Web["Signed-in dashboard"]
    Web -->|speed + commandId| Cmd[("fan/command")]
    Cmd -->|HTTPS event stream| ESP["ESP32 controller"]
    Buttons["Four buttons"] --> ESP
    ESP --> Pins["Four selector outputs"]
    ESP -->|applied setting| State[("fan/state")]
    State -->|speed| Web
```

*Figure 1. Firebase Realtime Database carries requests and reports on separate paths. The short path from buttons to outputs stays on the board.*

### How it works

1. The [browser](WebPage/controlFiles/controlLogic_Template.js) matches a transcript to a speed and writes a timestamped command such as `{"speed":"high","commandId":1720000000000}`.
2. The [Firebase listener](src/firebase.c) signs in, reads server-sent events and checks the speed and numeric ID. It skips a repeat of the last successfully queued ID.
3. The [fan task](src/fan.c) clears the selector outputs before asserting the selected line. Both local and remote requests use this routine.
4. The uploader sends the selected speed to `/fan/state`. The page reads `/fan/state/speed`. See the [initial database structure](WebPage/DataStructure.json).

### FreeRTOS architecture

```mermaid
flowchart TD
    Form["Setup form"] -->|one saved request| Net["network_task"]
    Events["Wi-Fi and IP callbacks"] -->|event bits| Net
    Net -->|connectivity| Auth["Firebase listener"]
    Auth -->|command queue + notification| Fan["fan_task"]
    ISR["Button ISR"] -->|button bits| Fan
    Fan -->|GPIO| Outputs["Speed selectors"]
    Fan -->|latest speed| Up["State uploader"]
    Auth -->|write token| Token["Mutex-protected token"]
    Token -->|read token| Up
```

*Figure 2. Notifications wake the fan task. Queues retain the data it needs, and the mutex lets the two Firebase tasks share a token.*

#### Task design

[`app_main()`](src/main.c) initializes the fan outputs before starting the network and fan tasks. [Firebase startup](src/firebase.c) creates the other two tasks.

| Task | Priority | Stack | Responsibility and scheduling |
| --- | ---: | ---: | --- |
| `network_task` | 5 | 6 KiB | Handles connection events and provisioning. Waits up to 250 ms for configuration. |
| `firebase_auth_listener_task` | 4 | 12 KiB | Signs in, reads the command stream and backs off after failures. |
| `firebase_state_uploader_task` | 4 | 12 KiB | Publishes the latest selection and retries failed uploads after 4 s. |
| `fan_task` | 3 | 2 KiB | Blocks on notifications between commands. Applies a button press before the 1 s debounce delay. |

The network task has the highest application priority because both Firebase tasks depend on connectivity. Their blocking waits give the lower-priority fan task time to run. Button latency under load still needs measurement.

#### Inter-task communication

| Mechanism | Design choice |
| --- | --- |
| Five-entry command queue | Preserves accepted speed and ID pairs in order. A full queue rejects a submission without recording its ID as accepted. |
| Single-entry state queue | New reports overwrite pending ones so a slow upload can catch up to the latest setting. |
| Single-entry Wi-Fi queue | The most recent form submission replaces a pending configuration. |
| Task notifications | Bits 0–3 identify buttons. Bit 4 signals remote work. A wake-up can represent several commands. |
| Shared data | A mutex protects the authentication token. A short critical section protects the current speed. |
| Wi-Fi event group | Network callbacks and the network task track connected, disconnected, station configured and reconnect requested in bits 0–3. |

### State machine

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Select
    Low --> Select
    Normal --> Select
    High --> Select
    state Select <<choice>>
    Select --> Off : off
    Select --> Low : low
    Select --> Normal : normal
    Select --> High : high
```

*Figure 3. Each accepted selection can take the controller directly to any speed. The diamond represents a decision on input. Only the four named settings persist.*

Invalid speed names leave the current setting unchanged. When a notification contains both sources, the task drains remote requests before processing button bits. Commands arriving during debounce can wait until the delay ends.

<a id="hardware"></a>
## 🔌 Hardware and connections

### Components and pin configuration

Use an ESP32 development board, a USB data cable, four momentary buttons and a logic analyzer or four indicator LEDs with individual current-limiting resistors for a bench demonstration. A computer with a microphone and a Wi-Fi network are needed for the browser demo.

| Setting | Button input | Selector output | Voice example |
| --- | ---: | ---: | --- |
| Off | GPIO 18 | GPIO 23 | stop |
| Low | GPIO 19 | GPIO 25 | slow |
| Normal | GPIO 21 | GPIO 26 | medium |
| High | GPIO 22 | GPIO 27 | fast |

```text
Button inputs                 ESP32              Logic-level outputs
GND ──[ Off    ]── GPIO 18   │     │   GPIO 23 ── Off
GND ──[ Low    ]── GPIO 19   │     │   GPIO 25 ── Low
GND ──[ Normal ]── GPIO 21   │     │   GPIO 26 ── Normal
GND ──[ High   ]── GPIO 22   │     │   GPIO 27 ── High
```

*Figure 4. Logic wiring derived from [fan.c](src/fan.c). Inputs use internal pull-ups and falling-edge interrupts. At startup GPIO 23 is high.*

The outputs are logic signals. Do not connect a motor or mains load directly to GPIO. The repository does not specify a motor driver or power circuit.

<a id="setup"></a>
## 🚀 Getting started

### 1. Clone and build the project

Install Git and PlatformIO Core or the PlatformIO extension for VS Code. Open the repository root in a PlatformIO terminal.

```sh
git clone https://github.com/Kinit-Gwapo/ESP32_SmartFan.git
cd ESP32_SmartFan
pio run -e esp32dev
```

The [PlatformIO environment](platformio.ini) uses ESP-IDF and C. The first build installs dependencies including cJSON. You can [run the native tests](#verification) without Firebase credentials.

### 2. Configure Firebase for a live demo

1. Create a Firebase web app, enable Email/Password authentication and create accounts for the device and operator.
2. Create a Realtime Database and import [DataStructure.json](WebPage/DataStructure.json) into an empty demo database. Restrict access so the operator can write commands and read state, and the device can read commands and write state.
3. In your local [firebase.c](src/firebase.c), replace `FIREBASE_DATABASE_URL`, `FIREBASE_API_KEY`, `FIREBASE_AUTH_EMAIL` and `FIREBASE_AUTH_PASSWORD` with the database URL, API key and device sign-in details. **This file is tracked. Keep credentials out of commits.**
4. Copy the two templates below and fill in `firebaseConfig` in both copies. Git ignores the generated files.

| Template | Local copy |
| --- | --- |
| [Login](WebPage/loginFiles/loginLogic_Template.js) | `WebPage/loginFiles/loginLogic.js` |
| [Controls](WebPage/controlFiles/controlLogic_Template.js) | `WebPage/controlFiles/controlLogic.js` |

### 3. Upload and provision Wi-Fi

Confirm the board's flash capacity before flashing. The PlatformIO profile expects 4 MB while the checked-in ESP-IDF configuration specifies 2 MB.

```sh
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

When the setup network appears, join `ESP32-Device` using the `AP_PASSWORD` configured in [network_provision.c](src/network_provision.c). Open [the setup page](http://192.168.4.1/), submit the Wi-Fi details and watch the serial log for the connection and command stream. Change the shared setup password before deployment.

### 4. Open the dashboard

Reconnect the computer to a network with internet access. From the project root run the following command.

```sh
python -m http.server 8000 --bind 127.0.0.1 --directory WebPage
```

Open [the login page](http://localhost:8000/login.html), sign in and allow microphone access in a browser with speech recognition.

### Running a Wokwi simulation

This repository has no `diagram.json` or `wokwi.toml`. Figure 4 documents the GPIO connections for a future simulation. The native suites below simulate firmware dependencies on the host.

<a id="verification"></a>
## ✅ Verification results

| Recorded software check | Result |
| --- | --- |
| ESP32 build on `main` at `2fcbda7` | Passed · 97.5% app flash · 12.5% RAM |
| Native Unity suites | 57 of 57 passed |
| GCC coverage | 42/42 functions · 655/677 lines (96.8%) · 381/481 branches (79.2%) |
| PlatformIO Cppcheck and whole-project scan | No findings reported |

These figures describe a recorded run. The badges above are static.

### Static analysis

![PlatformIO Cppcheck results in the actual VS Code terminal](docs/results/static-analysis-vscode.png)

*Direct VS Code terminal capture, 19 December 2026: Cppcheck passed with no defects reported for the configured project-source scope. [Full output](docs/results/static-analysis-output.txt).*

```sh
pio check -e esp32dev --fail-on-defect low --fail-on-defect medium --fail-on-defect high
```

PlatformIO runs Cppcheck on each source file with a 32-bit data model and
skips SDK package headers. The command fails on any finding. To detect unused
functions across files, run Cppcheck on the whole firmware in one invocation.

```sh
cppcheck --platform=unix32 --enable=unusedFunction --inline-suppr --error-exitcode=1 -Iinclude src
```

On Windows, PlatformIO's copy of `cppcheck.exe` is usually in
`$HOME\.platformio\packages\tool-cppcheck`. The only unused-function
exception is `app_main`, which ESP-IDF calls at startup.

Run `pio run -e esp32dev` to build the firmware. GCC also analyzes execution
paths in project sources with `-fanalyzer` using the actual ESP-IDF headers.

If Windows reports `WinError 32` under `managed_components`, a process has
a dependency file open. Let any other build or IDE configuration finish and
retry the command.

### Unit tests

![Four native Unity suites passing in the actual VS Code terminal](docs/results/unit-tests-vscode.png)

*Direct VS Code terminal capture, 19 December 2026: all 57 tests passed across the four native suites. [Full output](docs/results/unit-tests-output.txt) · [Run details and limits](docs/results/test-verification.md).*

The native Unity suites run on a computer with `gcc` and `g++` on PATH.
Build the firmware once with `pio run -e esp32dev` to install the managed
cJSON parser used by the Firebase suite. Tests use simulated devices, clocks,
FreeRTOS calls and HTTP responses. No board or Firebase credentials are required.

On Windows, if you unpacked portable MinGW-w64 under `.pio/host-tools`, run
this in the same PowerShell terminal before starting the tests.

```powershell
$env:Path = "$PWD\.pio\host-tools\mingw64\bin;$env:Path"
```

Run all suites with `pio test -e native`. Use `-f` to select one suite,
for example `pio test -e native -f test_network`.

| Suite | Behavior under test |
| --- | --- |
| `test_startup` | Initialization order and network task creation failure |
| `test_fan_logic` | Speed mapping, command IDs, GPIO interrupts, debounce and queued commands |
| `test_network` | Wi-Fi forms, saved networks, NVS recovery and reconnect timing |
| `test_firebase` | Sign-in, retry limits, command streams, duplicate IDs and state uploads |

For coverage, run `python test/run_coverage.py` with PlatformIO and GCC's
`gcov` on PATH. It runs the tests in a fresh temporary build directory and
reports functions, executable lines and branches for the C files in `src`.
Actual GPIO timing, Wi-Fi connectivity and live Firebase behavior require
separate integration testing.

<a id="demo"></a>
## 🎙️ Demonstration and functional verification

<p align="center"><img src="docs/assets/control-preview.png" width="660" alt="Dashboard preview with the sample transcript high and a reported setting of high"></p>

*Figure 5. Local browser rendering of [control.html](WebPage/control.html) with sample values and Firebase scripts disabled. The transcript and reported setting occupy separate panels.*

### Hardware and live test plan

The following checks are pending. Record the output pins, serial log and database changes together when running the demo.

| Action | Expected observation |
| --- | --- |
| Boot with no saved network | Off line high. Local buttons work while Wi-Fi setup is available. |
| Press Low | GPIO 25 becomes the only high selector. |
| Sign in and say “high” | A new command ID appears, GPIO 27 goes high and the dashboard eventually shows high. |
| Press Low again after debounce | Reported speed changes to low while the previous voice request remains high. |
| Disconnect Wi-Fi and select Normal | GPIO 26 goes high. After reconnection, compare the reported state with the active selector. |

## 🛠️ Engineering decisions and lessons learned

| Challenge | Decision and lesson |
| --- | --- |
| A stream can deliver a partial or oversized event | [Discard oversized events through their delimiter](https://github.com/Kinit-Gwapo/ESP32_SmartFan/commit/6084813). Parsing the tail as a fresh command could change the output. |
| An HTTP error can contain a plausible command | [Check stream success](https://github.com/Kinit-Gwapo/ESP32_SmartFan/commit/9cc8507) before acting on the body. A valid payload alone is insufficient. |
| A button interrupt may fail to register | [Restore only registered interrupts](https://github.com/Kinit-Gwapo/ESP32_SmartFan/commit/0f27f98) after debounce. Recovery must account for partial initialization. |
| Hardware dependencies complicate tests | Keep speed and ID validation in [fan_logic.c](src/fan_logic.c). Fakes let tests exercise failure paths without a board. |

### Limitations and future improvements

- A one-second button lockout can delay queued commands. Measure input latency and evaluate a nonblocking debounce timer.
- The most recent command ID lives in RAM. Test replay after reboot and reconnection before relying on persistent duplicate suppression.
- Browser speech support varies. Add a manual dashboard control for browsers without speech recognition.
- Move device credentials out of tracked source, verify flash capacity and capture a complete hardware demonstration.
- Add a Wokwi button and indicator circuit, then automate the native suites and static checks on pull requests.

## 📁 Repository structure

| Path | Contents |
| --- | --- |
| [src/](src/) | Startup, fan control, validation, network provisioning and Firebase integration |
| [include/](include/) | Public firmware interfaces and command types |
| [WebPage/](WebPage/) | Login and control pages, JavaScript templates and database seed |
| [test/](test/) | Native suites, simulated dependencies and coverage runner |
| [docs/assets/](docs/assets/) | Project banner and dashboard preview |
| [platformio.ini](platformio.ini) | ESP32 and native build environments |

[Browse the source](https://github.com/Kinit-Gwapo/ESP32_SmartFan) · [Development history](https://github.com/Kinit-Gwapo/ESP32_SmartFan/commits/main/)

<a id="troubleshooting"></a>
## 🔧 Troubleshooting

| Symptom | Check |
| --- | --- |
| Tests cannot find cJSON | Build `esp32dev` once from the root, then retry the native suite. |
| Page stays on Loading | Verify the local JavaScript filenames, Firebase config, account access and browser console. |
| Transcript updates but the setting stays unchanged | Compare `fan/command` with `fan/state` and check the serial log for authentication or stream errors. |
| A second button press is missed | Wait for the 1 s debounce period to expire before trying again. |

## 📚 References and acknowledgments

- [ESP-IDF programming guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/) · [FreeRTOS](https://www.freertos.org/) · [PlatformIO testing](https://docs.platformio.org/en/latest/advanced/unit-testing/index.html)
- [Firebase Realtime Database REST API](https://firebase.google.com/docs/database/rest/start) · [Firebase web authentication](https://firebase.google.com/docs/auth/web/password-auth) · [Web Speech API](https://developer.mozilla.org/en-US/docs/Web/API/Web_Speech_API)
