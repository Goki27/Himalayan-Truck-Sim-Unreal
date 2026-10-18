"""Runs a Python file inside the open Unreal editor through Epic's remote execution (DefaultEngine.ini enables it).
Usage: python Tools/kumaon/ue_run.py <script.py> [timeout_s]
Prints the editor-side output. Uses the engine's own client (remote_execution.py)."""
import os, sys, time

sys.path.insert(0, r'D:\UE\UE_5.8\Engine\Plugins\Experimental\PythonScriptPlugin\Content\Python')
import remote_execution as rx


def main():
    script = os.path.abspath(sys.argv[1])
    timeout = float(sys.argv[2]) if len(sys.argv) > 2 else 1800.0
    cfg = rx.RemoteExecutionConfig()
    cfg.multicast_bind_address = '127.0.0.1'
    r = rx.RemoteExecution(cfg)
    r.start()
    try:
        t0 = time.time()
        while not r.remote_nodes and time.time() - t0 < 15:
            time.sleep(0.25)
        if not r.remote_nodes:
            print('ERROR: no Unreal editor answered (is it open with remote execution enabled?)'); sys.exit(2)
        node = r.remote_nodes[0]['node_id']
        r.open_command_connection(node)
        code = open(script, encoding='utf-8').read()
        res = r.run_command(code, unattended=True, exec_mode=rx.MODE_EXEC_FILE, raise_on_failure=False)
        for o in res.get('output', []):
            print(o.get('output', '').rstrip())
        print('RESULT', res.get('success'), res.get('result', ''))
    finally:
        r.stop()


if __name__ == '__main__':
    main()
