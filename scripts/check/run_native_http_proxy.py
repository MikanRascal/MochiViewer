#!/usr/bin/env python3
"""Explicit real-library, loopback-only HTTP proxy smoke. No viewer/build/network setup.

Example: python3 -I -u -X cpu_count=1 scripts/check/run_native_http_proxy.py
  --build-dir /path/to/completed/configured/build --scratch /owned/disk/cache
Not registered in the automatic source stage: completed native archives are required.
"""
import argparse
from collections import deque
import hashlib
import http.server
import os
from pathlib import Path
import subprocess
import signal
import sys
import tempfile
import threading
import time
import urllib.parse


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--scratch', type=Path, required=True)
    args = parser.parse_args()
    os.setpriority(os.PRIO_PROCESS, 0, 19)
    allowed = os.sched_getaffinity(0)
    os.sched_setaffinity(0, {47 if 47 in allowed else min(allowed)})
    deadline = time.monotonic() + 20

    def remaining():
        value = deadline - time.monotonic()
        if value <= 0:
            raise TimeoutError('20-second native fixture bound exceeded')
        return value

    def run_bounded(command, output, environment):
        with subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT,
                              env=environment, start_new_session=True) as process:
            try:
                code = process.wait(timeout=remaining())
            except BaseException:
                # Only this fixture's newly created process group is terminated.
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                raise
            if code:
                raise RuntimeError('native compile/client failed; inspect owned log (exit ' + str(code) + ')')

    build = args.build_dir.resolve()
    cache = (build / 'CMakeCache.txt').read_text()
    values = dict(line.split('=', 1) for line in cache.splitlines() if '=' in line and not line.startswith(('#', '//')))
    if values.get('SL_HTTP_ASSET_TRIAL:STRING') != 'A':
        raise RuntimeError('native smoke requires restored default A configured libraries')
    source = Path(values['CMAKE_HOME_DIRECTORY:INTERNAL'])
    root = Path(__file__).resolve().parents[2]
    args.scratch.mkdir(parents=True, exist_ok=True)
    scratch = args.scratch.resolve()
    if str(scratch).startswith(('/tmp/', '/dev/shm/')):
        raise RuntimeError('use an owned disk cache for native outputs')
    receipt = scratch / ('receipt-' + str(time.time_ns()))
    receipt.mkdir()
    print('native fixture receipt: ' + str(receipt), flush=True)
    package = build / 'packages/lib'
    archives = [build / name / ('lib' + name + '.a') for name in ('llcorehttp', 'llmessage', 'llcommon')]
    for name in ('curl', 'nghttp2', 'ssl', 'crypto', 'boost_fiber', 'boost_context', 'boost_filesystem',
                 'boost_thread', 'boost_chrono', 'boost_url', 'boost_program_options', 'z', 'brotlidec', 'brotlicommon'):
        archives.append(package / 'sse/release' / ('lib' + name + '.a'))
    archives += [package / 'release' / ('lib' + name + '.a') for name in ('apr-1', 'aprutil-1', 'expat')]
    fingerprints = {}
    for archive in archives:
        with archive.open('rb') as stream:
            fingerprints[archive] = hashlib.file_digest(stream, 'sha256').hexdigest()
    with tempfile.TemporaryDirectory(prefix='http-local-proxy-', dir=scratch) as directory:
        binary = Path(directory) / 'client'
        command = [os.environ.get('CXX', 'c++'), '-std=c++20', '-O0', '-Wall', '-Werror',
                   '-DLL_LINUX=1', '-DLL_RELEASE=1', '-DLL_RELEASE_FOR_DOWNLOAD=1', '-DADDRESS_SIZE=64',
                   '-DBOOST_BIND_GLOBAL_PLACEHOLDERS', '-DSL_HTTP_ASSET_TRIAL=0',
                   '-I' + str(source / 'llcommon'), '-I' + str(source / 'llmessage'), '-I' + str(source / 'llcorehttp'),
                   '-I' + str(build / 'packages/include'), '-I' + str(build / 'packages/include/apr-1'),
                   str(root / 'scripts/check/net_http_local_proxy.cpp'), '-Wl,--start-group',
                   *(str(path) for path in archives), '-Wl,--end-group', '-ldl', '-pthread', '-lrt', '-lm', '-o', str(binary)]
        compile_log = receipt / 'compile.log'
        environment = dict(os.environ, TMPDIR=str(scratch))
        with compile_log.open('w') as output:
            run_bounded(command, output, environment)
        stop = threading.Event()
        lock = threading.Lock()
        counts = {'/post-ok': 0, '/post-timeout': 0, '/get': 0, '/pending': 0, '/pending-seen': 0}
        faults = deque(maxlen=8)

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *_):
                pass  # never log paths, headers or payloads

            def serve(self):
                self.connection.settimeout(2)
                target = urllib.parse.urlsplit(self.path)
                if target.scheme != 'http' or target.hostname != '127.0.0.1' or target.port != self.server.server_port or target.query or target.fragment:
                    with lock:
                        faults.append('request was not the configured loopback forward proxy')
                    self.close_connection = True
                    return
                route = target.path
                expected_method = 'POST' if route in ('/post-ok', '/post-timeout') else 'GET'
                size = int(self.headers.get('Content-Length', '0'))
                if route not in counts or self.command != expected_method or size not in (0, 4):
                    with lock:
                        faults.append('unexpected bounded local request')
                    self.close_connection = True
                    return
                body = self.rfile.read(size)
                if self.command == 'POST' and body != b'test':
                    with lock:
                        faults.append('unexpected local POST payload')
                    self.close_connection = True
                    return
                with lock:
                    counts[route] += 1
                    pending_seen = counts['/pending'] > 0
                if route == '/post-timeout':
                    stop.wait(3)
                elif route == '/pending':
                    stop.wait(10)
                response = (b'1' if pending_seen else b'0') if route == '/pending-seen' else b'ok'
                try:
                    self.send_response(200)
                    self.send_header('Content-Length', str(len(response)))
                    self.send_header('Connection', 'close')
                    self.end_headers()
                    self.wfile.write(response)
                except (BrokenPipeError, ConnectionResetError):
                    pass  # expected after native timeout/cancellation
                self.close_connection = True

            do_GET = serve
            do_POST = serve

        class LocalProxy(http.server.ThreadingHTTPServer):
            daemon_threads = True
            block_on_close = False
            slots = threading.BoundedSemaphore(8)

            def process_request(self, request, address):
                if not self.slots.acquire(blocking=False):
                    with lock:
                        faults.append('local fixture connection bound exceeded')
                    self.shutdown_request(request)
                    return
                try:
                    super().process_request(request, address)
                except BaseException:
                    self.slots.release()
                    raise

            def process_request_thread(self, request, address):
                try:
                    super().process_request_thread(request, address)
                finally:
                    self.slots.release()

            def handle_error(self, *_):
                with lock:
                    faults.append('local proxy handler failure')

        server = LocalProxy(('127.0.0.1', 0), Handler)
        server.timeout = 0.1
        thread = threading.Thread(target=server.serve_forever, kwargs={'poll_interval': 0.05}, daemon=True)
        thread.start()
        # Clear inherited proxy routes; the client explicitly selects only this
        # loopback forward proxy, and its sole target is that same loopback port.
        for key in tuple(environment):
            if key.lower().endswith('_proxy'):
                environment.pop(key)
        environment['NO_PROXY'] = ''
        try:
            with (receipt / 'client.log').open('w') as output:
                run_bounded([str(binary), str(server.server_port)], output, environment)
            # Observe beyond the client timeout and completed native worker join.
            # Check final server counts after this extra observation, not before.
            stop.wait(min(0.1, remaining()))
            with lock:
                if faults or counts['/post-ok'] != 1 or counts['/post-timeout'] != 1 or counts['/get'] != 1 or counts['/pending'] != 1:
                    raise RuntimeError('local proxy count/protocol failure: ' + str(counts) + ' faults=' + str(len(faults)))
            if (build / 'CMakeCache.txt').read_text() != cache:
                raise RuntimeError('configured cache changed during fixture; receipt invalid')
            for archive, before in fingerprints.items():
                with archive.open('rb') as stream:
                    if hashlib.file_digest(stream, 'sha256').hexdigest() != before:
                        raise RuntimeError('configured archive changed during fixture; receipt invalid')
            with (receipt / 'archives.txt').open('w') as output:
                for archive, digest in fingerprints.items():
                    output.write(digest + ' ' + str(archive) + '\n')
            with (receipt / 'counts.txt').open('w') as output:
                for route, count in sorted(counts.items()):
                    output.write(route.removeprefix('/') + '=' + str(count) + '\n')
                output.write('faults=' + str(len(faults)) + '\n')
            print('PASS local-only real native proxy: POST success=1 timeout=1; no replay; GET/wake/cancel/shutdown; no runtime-performance claim')
        finally:
            stop.set()
            server.shutdown()
            server.server_close()
            thread.join(timeout=min(1, max(0.01, deadline - time.monotonic())))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, RuntimeError, TimeoutError, subprocess.SubprocessError) as error:
        print('FAIL native local proxy gate: ' + str(error), file=sys.stderr)
        raise SystemExit(1)
