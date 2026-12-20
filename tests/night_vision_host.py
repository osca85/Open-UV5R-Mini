#!/usr/bin/env python3
"""Build and run the night-vision RGB565 color-filter host test."""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    out = os.path.join(ROOT, 'build', 'host')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'night_vision_host.exe' if os.name == 'nt' else 'night_vision_host')
    env = dict(os.environ, TMPDIR=out, TEMP=out, TMP=out)
    command = [
        'gcc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-DTHEME_DYNAMIC',
        '-I', os.path.join(ROOT, 'src'),
        os.path.join(ROOT, 'tests', 'night_vision_host.c'),
        os.path.join(ROOT, 'src', 'app', 'night_vision.c'), '-o', exe,
    ]
    result = subprocess.run(command, env=env, capture_output=True, text=True)
    if result.returncode:
        print(result.stdout + result.stderr)
        return 1
    result = subprocess.run([exe], env=env)
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
