"""Compile and run only the standalone production event-poll CPU fixture."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile


def main():
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("--allocation-failures", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="net-1726-fixture-") as directory:
        executable = str(Path(directory) / "eventpoll-fixture")
        subprocess.run([
            os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-pedantic", "-I" + str(root / "indra/newview"),
            str(root / "scripts/check/eventpoll_1726_fixture.cpp"), "-o", executable,
        ], check=True, timeout=45)
        subprocess.run([executable], check=True, timeout=10)
        source = (root / "indra/newview/lleventpoll.cpp").read_text()
        begin = source.index("namespace LLEventPolling")
        end = len(source)
        production = source[begin:end]
        template = (root / "scripts/check/eventpoll_1726_client.cpp.in").read_text()
        cpp = Path(directory) / "client.cpp"
        cpp.write_text(template.replace("@PRODUCTION@", production))
        subprocess.run([
            os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-pedantic", "-I" + str(root / "indra/newview"), str(cpp), "-o", executable,
        ], check=True, timeout=45)
        subprocess.run([executable] + (["allocation-failures"] if args.allocation_failures else []),
                       check=True, timeout=10)


if __name__ == "__main__":
    main()
