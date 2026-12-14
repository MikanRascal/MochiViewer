"""Bounded CPU fixture for actual baseline poll classification plus #1725 metrics."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("--metrics-root", type=Path, default=root / "indra/llcommon")
    args = parser.parse_args()
    source = (root / "indra/newview/lleventpoll.cpp").read_text()
    begin = source.index("    static LLNetworkMetrics::PollEnd classifyPollEnd(")
    end = source.index("\n    }", begin) + len("\n    }")
    production = source[begin:end]
    assert source.index("pollStart(mMetrics,") < source.index("mHttpRequest->requestPost(")
    assert "pollEnd(mMetrics, classifyPollEnd(status, result), mEndedUsec)" in source
    fixture = Path(__file__).with_suffix(".cpp.in").read_text().replace("@CLASSIFY@", production)
    with tempfile.TemporaryDirectory(prefix="net-1726-metrics-") as directory:
        cpp = Path(directory) / "fixture.cpp"
        executable = Path(directory) / "fixture"
        cpp.write_text(fixture)
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic",
                        "-I" + str(args.metrics_root), str(cpp), "-o", str(executable)],
                       check=True, timeout=45)
        subprocess.run([str(executable)], check=True, timeout=10)


if __name__ == "__main__":
    main()
