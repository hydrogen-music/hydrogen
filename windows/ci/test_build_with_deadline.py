"""Unit tests of build_with_deadline.py."""

import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import build_with_deadline as bwd  # noqa: E402


def python_cmd(code):
    return [sys.executable, "-c", code]


def test_exit_code_is_passed_through(tmp_path):
    start = tmp_path / "start"
    bwd.write_start(str(start))
    assert bwd.run(python_cmd("pass"), str(start), 1) == 0
    assert bwd.run(python_cmd("raise SystemExit(7)"), str(start), 1) == 7


def test_build_past_deadline_is_stopped(tmp_path):
    start = tmp_path / "start"
    # The job started long enough ago that one second is left.
    start.write_text(str(time.time() - 60 + 1))
    marker = tmp_path / "survivor"
    # The child spawns a grandchild, as make does with the compilers. Both
    # have to be stopped.
    grandchild = tmp_path / "grandchild.py"
    grandchild.write_text(
        "import time\ntime.sleep(4)\nopen(%r, 'w').close()\n" % str(marker)
    )
    code = (
        "import subprocess, sys, time\n"
        "subprocess.Popen([sys.executable, %r])\n"
        "time.sleep(30)\n" % str(grandchild)
    )
    begin = time.time()
    assert bwd.run(python_cmd(code), str(start), 1) == bwd.DEADLINE_EXCEEDED
    assert time.time() - begin < 3
    time.sleep(5)
    assert not marker.exists()


def test_deadline_already_passed(tmp_path):
    start = tmp_path / "start"
    start.write_text(str(time.time() - 120))
    marker = tmp_path / "ran"
    code = "open(%r, 'w').close()" % str(marker)
    assert bwd.run(python_cmd(code), str(start), 1) == bwd.DEADLINE_EXCEEDED
    assert not marker.exists()


def test_missing_start_file_counts_from_now(tmp_path):
    assert bwd.run(python_cmd("pass"), str(tmp_path / "missing"), 1) == 0


def test_command_line(tmp_path):
    start = tmp_path / "start"
    script = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          "build_with_deadline.py")
    assert subprocess.call([sys.executable, script, "--write-start",
                            str(start)]) == 0
    assert start.exists()
    assert subprocess.call([sys.executable, script, "--start-file",
                            str(start), "--minutes", "1", "--",
                            sys.executable, "-c", "raise SystemExit(5)"]) == 5


def test_check(tmp_path):
    start = tmp_path / "start"
    script = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          "build_with_deadline.py")
    start.write_text(str(time.time()))
    assert subprocess.call([sys.executable, script, "--start-file",
                            str(start), "--minutes", "1", "--check"]) == 0
    start.write_text(str(time.time() - 120))
    assert subprocess.call([sys.executable, script, "--start-file",
                            str(start), "--minutes", "1", "--check"]) \
        == bwd.DEADLINE_EXCEEDED
