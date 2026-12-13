# Description

# Note
This project requires you to have your own hosted Firebase Realtime Database & Firebase Webapp if you wish to use this project with your own credentials. You can even modify the webpage design by simply changing the HTML & CSS Files with ease, but you might have to understand the JavaScript files if you want to change the entire logic.

"controlLogic_Template.js" contains the template for "controlLogic.js" but does not have the Firebase API keys for security purposes. You are required to create a loginLogic.js & controlLogic.js to their respective folder location with the contents of those Templates and Firebase API keys.

## Firmware checks

Run these commands from the project root in a PlatformIO terminal.

### Firmware size

Run `pio run -e esp32dev` and check the Flash line in the build summary.
It measures usage against the 1 MiB application partition. The firmware
uses ESP-IDF's `CONFIG_COMPILER_OPTIMIZATION_SIZE` (GCC `-Os`) to save space.

For easier source-level debugging, run `pio run -e esp32dev -t menuconfig`
and select **Compiler options > Optimization Level > Debug (-Og)**.
This changes `sdkconfig.esp32dev`. Restore **Optimize for size** before
comparing firmware sizes or committing the configuration.

### Static analysis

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

# References

#### Firebase Realtime Database & API References
- https://firebase.google.com/
- https://firebase.google.com/docs/reference/js

#### HTML - CSS - JAVASCRIPT: FUNDAMENTALS
- https://www.w3schools.com/
- https://developer.mozilla.org/en-US/
