"""python tools/keys_test/run.py   Tests the keyboard code on the PC. Needs ziglang."""
import subprocess, sys, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "keys.exe"
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-w", "-I", HERE / "stub", HERE / "test.cpp", HERE.parents[1] / "src/keys.cpp", "-o", exe], check=True)
    sys.exit(subprocess.run([exe]).returncode)
