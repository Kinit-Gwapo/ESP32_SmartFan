"""Link each Unity suite with the firmware modules it exercises."""

import os
from pathlib import Path

Import("env")

sources = {
    "test_startup": ["main.c"],
    "test_fan_logic": ["fan.c", "fan_logic.c"],
    "test_network": ["network_provision.c"],
    "test_firebase": ["firebase.c", "fan_logic.c"],
}

suite = env.get("PIOTEST_RUNNING_NAME")
if suite:
    env.Replace(SRC_FILTER=["+<%s>" % name for name in sources[suite]])
    env.Prepend(CPPPATH=[f"$PROJECT_TEST_DIR/{suite}/fakes"])

if os.environ.get("SMARTFAN_COVERAGE") == "1":
    env.Append(CCFLAGS=["--coverage", "-fprofile-abs-path"], LINKFLAGS=["--coverage"])

if suite == "test_firebase":
    # Reuse the exact parser installed by the ESP-IDF component manager.
    cjson = Path(env.subst("$PROJECT_DIR")) / "managed_components/espressif__cjson/cJSON"
    if not (cjson / "cJSON.c").is_file():
        raise RuntimeError("Run 'pio run -e esp32dev' once to install the managed cJSON component.")
    env.Append(CPPPATH=[str(cjson)])
    env.BuildSources("$BUILD_DIR/cjson", str(cjson), src_filter="+<cJSON.c>")
