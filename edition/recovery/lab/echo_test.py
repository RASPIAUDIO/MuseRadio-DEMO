"""Run deterministic echo-path checks with a host C++17 compiler and ESP shims."""
from pathlib import Path
import os
import subprocess
import tempfile

lab = Path(__file__).resolve().parent
wake = lab.parents[1] / "targets/muse-radio/network_audio_components/muse_wake"

with tempfile.TemporaryDirectory() as work:
    stubs = Path(work)
    (stubs / "esp_timer.h").write_text(
        "inline long long esp_timer_get_time() { static long long us=0; return us+=10000; }\n"
    )
    (stubs / "esp_heap_caps.h").write_text(
        "#include <cstdlib>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\n"
        "#define heap_caps_aligned_calloc(a,b,c,d) calloc(b,c)\n"
    )
    out = stubs / ("echo.exe" if os.name == "nt" else "echo")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-O3",
                    "-I", str(wake), "-I", work, str(lab / "echo_test.cpp"),
                    "-o", str(out)], check=True)
    subprocess.run([str(out)], check=True)
