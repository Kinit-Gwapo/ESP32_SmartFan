# Description

# Note
This project requires you to have your own hosted Firebase Realtime Database & Firebase Webapp if you wish to use this project with your own credentials. You can even modify the webpage design by simply changing the HTML & CSS Files with ease, but you might have to understand the JavaScript files if you want to change the entire logic.

"controlLogic_Template.js" contains the template for "controlLogic.js" but does not have the Firebase API keys for security purposes. You are required to create a loginLogic.js & controlLogic.js to their respective folder location with the contents of those Templates and Firebase API keys.

## Firmware checks

Run these commands from the project root in a PlatformIO terminal.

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

The native Unity suite compiles `src/fan.c` and `src/fan_logic.c` with warnings
treated as errors. It needs `gcc` and `g++` on the terminal's PATH and runs
without an ESP32 or Firebase credentials.

The tests register the firmware's interrupt handlers with simulated GPIOs.
They check output switching, debounce, simultaneous requests, queue overflow,
and remote commands received during the one-second lockout. The test doubles
in `test/test_fan_logic/fakes` simulate task notifications and delays. Actual
interrupt timing and electrical behavior still need hardware verification.

```sh
pio test -e native
```

On Windows, if you unpacked portable MinGW-w64 under `.pio/host-tools`, run
this in the same PowerShell terminal before starting the tests.

```powershell
$env:Path = "$PWD\.pio\host-tools\mingw64\bin;$env:Path"
```

# References

#### Firebase Realtime Database & API References
- https://firebase.google.com/
- https://firebase.google.com/docs/reference/js

#### HTML - CSS - JAVASCRIPT: FUNDAMENTALS
- https://www.w3schools.com/
- https://developer.mozilla.org/en-US/
