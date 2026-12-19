"""Runs a build command, but stops it a given time after the job started.

AppVeyor kills jobs exceeding their time limit without saving the build
cache. A build with a cold ccache may not finish in time, so the cache would
never get filled. Stopping the build before the limit lets the job fail
normally, so the cache filled so far is saved (APPVEYOR_SAVE_CACHE_ON_ERROR)
and the next build gets further.

usage:
    build_with_deadline.py --write-start FILE
    build_with_deadline.py --start-file FILE --minutes N -- COMMAND...
    build_with_deadline.py --start-file FILE --minutes N --check
"""

import argparse
import os
import signal
import subprocess
import sys
import time

# Same as coreutils' timeout.
DEADLINE_EXCEEDED = 124


def write_start(sPath):
    with open(sPath, "w") as f:
        f.write(str(time.time()))


def read_start(sPath):
    try:
        with open(sPath) as f:
            return float(f.read().strip())
    except (OSError, ValueError) as e:
        print("*** No job start in [%s] (%s). Counting from now. ***"
              % (sPath, e), flush=True)
        return time.time()


def kill_tree(process):
    # make spawns the compilers, which have to be stopped as well.
    if os.name == "nt":
        subprocess.call(["taskkill", "/T", "/F", "/PID", str(process.pid)],
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        os.killpg(process.pid, signal.SIGKILL)
    process.wait()


def check(sStartFile, fMinutes):
    if read_start(sStartFile) + fMinutes * 60 > time.time():
        return 0
    print("*** More than %g minutes passed since the job started. ***"
          % fMinutes, flush=True)
    return DEADLINE_EXCEEDED


def run(command, sStartFile, fMinutes):
    fRemaining = read_start(sStartFile) + fMinutes * 60 - time.time()
    if fRemaining <= 0:
        print("*** No time left for [%s]. ***" % " ".join(command),
              flush=True)
        return DEADLINE_EXCEEDED

    if os.name == "nt":
        process = subprocess.Popen(command)
    else:
        process = subprocess.Popen(command, start_new_session=True)
    try:
        return process.wait(timeout=fRemaining)
    except subprocess.TimeoutExpired:
        kill_tree(process)
        print("*** [%s] stopped %g minutes after the job started. The cache "
              "filled so far is kept for the next build. ***"
              % (" ".join(command), fMinutes), flush=True)
        return DEADLINE_EXCEEDED


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--write-start", metavar="FILE",
                        help="store the current time as job start and exit")
    parser.add_argument("--start-file", metavar="FILE")
    parser.add_argument("--minutes", type=float)
    parser.add_argument("--check", action="store_true",
                        help="fail if the minutes have passed already")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()

    if args.write_start:
        write_start(args.write_start)
        return 0

    if args.check:
        if args.start_file is None or args.minutes is None:
            parser.error("--start-file and --minutes are required")
        return check(args.start_file, args.minutes)

    command = args.command
    if command and command[0] == "--":
        command = command[1:]
    if not command or args.start_file is None or args.minutes is None:
        parser.error("--start-file, --minutes and a command are required")
    return run(command, args.start_file, args.minutes)


if __name__ == "__main__":
    sys.exit(main())
