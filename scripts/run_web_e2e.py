"""Run browser regression with an owned server and a temporary test database."""

import argparse
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path


def wait_for_server(server, url, timeout=15):
    # Readiness checks stay local even when dependency downloads use a proxy.
    http = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if server.poll() is not None:
            raise RuntimeError(f'Test server exited with code {server.returncode}')
        try:
            with http.open(url + '/api/v1/health', timeout=1) as response:
                health = json.load(response)
                if health.get('ok') and health.get('data', {}).get('status') == 'ok':
                    return
        except (urllib.error.URLError, TimeoutError, OSError):
            pass
        time.sleep(0.1)
    raise RuntimeError('Test server did not become ready within 15 seconds')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--configuration', choices=['Debug', 'Release'], default='Debug')
    parser.add_argument('--port', type=int, default=0, help='0 selects an unused local port')
    parser.add_argument('--output', type=Path, default=Path('verification/browser'))
    parser.add_argument('--browser', help='Optional installed Chromium or Edge executable')
    args = parser.parse_args()
    if not 0 <= args.port <= 65535:
        parser.error('--port must be 0 through 65535')
    project = Path(__file__).resolve().parent.parent
    executable = project / 'build-msvc' / 'server-cpp' / args.configuration / 'weiqi_server.exe'
    web_root = project / 'client-web' / 'dist'
    if not executable.is_file() or not (web_root / 'index.html').is_file():
        parser.error('Build the server and frontend first with scripts/build.ps1')
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with socket.socket() as reservation:
        # Never connect regression clients to an already running production server.
        reservation.bind(('127.0.0.1', args.port))
        port = reservation.getsockname()[1]
    url = f'http://127.0.0.1:{port}'
    with tempfile.TemporaryDirectory(prefix='weiqi-web-e2e-') as temporary:
        database = Path(temporary) / 'browser.sqlite3'
        with (output / 'server.log').open('w', encoding='utf-8') as log:
            server = subprocess.Popen(
                [str(executable), str(database), str(port), str(web_root)],
                cwd=project,
                stdout=log,
                stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NO_WINDOW,
                # This suite verifies the unavailable-engine state; real AI has its own test.
                env={key: value for key, value in os.environ.items()
                     if key.upper() not in {'WEIQI_AI_ENGINE', 'WEIQI_KATAGO_COMMAND',
                                            'WEIQI_GNUGO_PATH'}},
            )
            try:
                wait_for_server(server, url)
                print(f'Test server ready: {url}; isolated temporary database', flush=True)
                command = [sys.executable, str(project / 'scripts' / 'web_e2e.py'),
                           '--url', url, '--output', str(output)]
                if args.browser:
                    command.extend(['--browser', args.browser])
                return subprocess.run(command, cwd=project, check=False).returncode
            finally:
                # Only stop the process created by this runner, including on test failure.
                if server.poll() is None:
                    server.terminate()
                try:
                    server.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    server.kill()
                    server.wait()


if __name__ == '__main__':
    sys.exit(main())
