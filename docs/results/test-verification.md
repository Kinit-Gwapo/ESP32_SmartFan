# Native tests and static-analysis terminal evidence

Run date: 19 December 2026. Source checkpoint: `a34d5bd`.

## Native unit tests

Command: `pio test -e native`.

| Suite | Passed cases |
|---|---:|
| `test_fan_logic` | 18 |
| `test_firebase` | 23 |
| `test_network` | 14 |
| `test_startup` | 2 |
| Total | 57 |

All four suites passed. The screenshot shows the complete four-suite summary; the transcript retains all 57 named results. The final captured rerun took 5.284 seconds.

![Actual VS Code terminal showing the native test run](unit-tests-vscode.png)

[Full test output](unit-tests-output.txt).

Tests use the repository's existing fakes, production C modules, and managed cJSON parser. GCC and G++ from the installed CodeBlocks MinGW toolchain were added to the terminal PATH. No firmware was uploaded and no live Firebase session was used.

## Static code analysis

Command: `pio check -e esp32dev --fail-on-defect low --fail-on-defect medium --fail-on-defect high`.

Cppcheck passed and reported **No defects found**, in 0.492 seconds for the captured run. The configured analysis uses a 32-bit model, C11 parsing, and warning/style/performance/portability checks on project sources; SDK package headers are skipped. No finding needed a source-code change during this run. This does not prove the absence of defects outside that scope.

![Actual VS Code terminal showing the Cppcheck result](static-analysis-vscode.png)

[Full analysis output](static-analysis-output.txt).

## Capture method and limits

Both PNGs are direct captures of the fan repository's real VS Code integrated terminal. Green PASSED text comes from PlatformIO's colored output. They are not HTML reconstructions or generated terminal mockups. Screenshots supplement the committed test sources and transcripts.

The native suites do not establish physical GPIO timing, Wi-Fi operation, motor operation, or live Firebase behavior. Coverage and the separate whole-project unused-function scan were not rerun for this evidence update; earlier README figures remain historical records.

An ESP-IDF firmware-build attempt on this new checkout failed during local CMake/Ninja configuration: CMake reported an empty detected Ninja version. This evidence update does not claim a successful firmware build. The declared cJSON dependency was resolved and the native suites and configured Cppcheck completed successfully. Build-generated changes to tracked SDK configuration were discarded; application code and test logic are unchanged.
