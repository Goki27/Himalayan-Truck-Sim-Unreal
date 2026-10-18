"""Runs an editor Python script in a separate, windowless Unreal process (the pythonscript commandlet), the way a build
machine does: the artist's editor is never blocked, the job has its own log, and a crash only kills the job.
Usage: python Tools/kumaon/ue_batch.py <script.py> [timeout_s] [--force]
  - refuses to start while UnrealEditor.exe is open on this project (both would write the same map files) unless --force
  - streams the important lines (LogPython, LogHtsMap, LogRoadBuilder, errors) and keeps the full log in
    Saved/Logs/batch_<script>.log
  - exit code: 0 ok, 1 script/editor error, 2 timeout, 3 editor open
The script runs in an empty editor world: Tools/kumaon/ue_load_all.py (exec'd by every map script) opens Kumaon."""
import os, re, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
UPROJECT = os.path.join(ROOT, 'HimalayanTruckSim.uproject')
EXE = r'D:\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
SHOW = re.compile(r'LogPython|LogHtsMap|LogRoadBuilder|Error:|Fatal|Assertion failed|Unhandled Exception|=== Critical|Ran out of memory|Commandlet->Main return')


def editor_open():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq UnrealEditor.exe', '/FO', 'CSV', '/NH'], capture_output=True, text=True).stdout
    return 'UnrealEditor.exe' in out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    script = os.path.abspath(args[0]); timeout = float(args[1]) if len(args) > 1 else 3600.0
    if editor_open() and '--force' not in sys.argv:
        print('ERROR: UnrealEditor.exe is open; close it first (or --force)'); sys.exit(3)
    name = os.path.splitext(os.path.basename(script))[0]
    log = os.path.join(ROOT, 'Saved', 'Logs', 'batch_%s.log' % name)
    cmd = [EXE, UPROJECT, '-run=pythonscript', '-script=%s' % script.replace('\\', '/'), '-unattended', '-nosplash', '-nullrhi',
           '-nop4', '-stdout', '-FullStdOutLogOutput', '-abslog=%s' % log]
    t0 = time.time()
    print('batch:', name, 'log', log, flush=True)
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    failed = False
    try:
        for line in p.stdout:
            if SHOW.search(line):
                print('[%5.0fs] %s' % (time.time() - t0, line.rstrip()[:300]), flush=True)
                if re.search(r'Error: .*Traceback|Fatal|Assertion failed|Unhandled Exception|=== Critical|Ran out of memory', line): failed = True
            if time.time() - t0 > timeout:
                p.kill(); print('ERROR: timeout after %.0f s' % timeout); sys.exit(2)
        p.wait()
    finally:
        if p.poll() is None: p.kill()
    print('batch done: exit %s in %.0f s' % (p.returncode, time.time() - t0))
    sys.exit(1 if (failed or p.returncode) else 0)


if __name__ == '__main__':
    main()
