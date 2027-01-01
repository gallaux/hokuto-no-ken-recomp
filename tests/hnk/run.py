"""Runs the game tests: python tests/hnk/run.py [group or test ...] [--pictures] [--keep] [--jobs N]

Needs the finished window build and the PS2 files in local/ps2. Without names everything runs, about 100 plays.
--pictures  also saves pictures and one overview per test in local/test-runs/sheets
--keep      keeps the folders of tests that passed
"""
import argparse
import os
import shutil
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

import harness
from cases import GROUPS


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('names', nargs='*')
    p.add_argument('--pictures', action='store_true')
    p.add_argument('--keep', action='store_true')
    p.add_argument('--jobs', type=int, default=min(8, max(1, (os.cpu_count() or 2) // 2)))
    a = p.parse_args()
    jobs = [j for group, make in GROUPS.items() for j in make() if not a.names or group in a.names or j.name in a.names]
    if not jobs:
        sys.exit('no such test; groups: ' + ', '.join(GROUPS))
    began, bad = time.time(), []
    sheets = os.path.join(harness.RUNS, 'sheets')
    os.makedirs(sheets, exist_ok=True)
    with ThreadPoolExecutor(a.jobs) as pool:
        waiting = {pool.submit(harness.play, j, a.pictures): j for j in sorted(jobs, key=lambda j: -j.frames)}
        for done in as_completed(waiting):
            job, result = waiting[done], done.result()
            wrong = harness.problems(result)
            if a.pictures:
                files = result.pictures()
                harness.sheet(files[::max(1, len(files) // 48)], os.path.join(sheets, job.name + '.png'), 8, 240)
            print('FAIL' if wrong else 'ok  ', job.name, '; '.join(wrong), flush=True)
            if wrong:
                bad.append(job.name)
            elif not a.keep:
                shutil.rmtree(result.folder, ignore_errors=True)
    print(f'{len(jobs) - len(bad)} of {len(jobs)} passed in {time.time() - began:.0f} s' + (': ' + ', '.join(bad) + ' failed' if bad else ''))
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
