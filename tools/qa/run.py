"""Run pluginval and the probe independently for every VST3, including after a failure."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import traceback
from metrics import evaluate, observations


def execute(command, cwd, log):
    with log.open('wb') as stream:
        try:
            return subprocess.run(command, cwd=cwd, stdout=stream, stderr=subprocess.STDOUT,
                                  timeout=300, check=False).returncode
        except subprocess.TimeoutExpired:
            stream.write(b'\nTIMEOUT\n')
            return 124
        except OSError as exc:
            stream.write(str(exc).encode())
            return 125


def main():
    parser = argparse.ArgumentParser()
    for arg in ('dir','probe','pluginval','out'):
        parser.add_argument('--'+arg, type=lambda s:Path(s).resolve(), required=True)
    parser.add_argument('--strictness', type=int, default=5, choices=range(1,11))
    parser.add_argument('--expected',type=int)
    parser.add_argument('--deep',action='store_true',help='Also log level 10 without blocking a release on that extra check')
    args = parser.parse_args()
    files = sorted(args.dir.glob('*.vst3'))
    if not files or args.expected is not None and len(files)!=args.expected:
        parser.error('Wrong number of VST3s: '+str(len(files)))
    out = args.out
    out.mkdir(exist_ok=True,parents=True)
    rows = []
    failed = False
    for bundle in files:
        name=bundle.stem
        print('Validating', name, flush=True)
        folder=out/name
        folder.mkdir(exist_ok=True)
        log=folder/'pluginval.log'
        row=dict(plugin=name, commit=os.getenv('BINARY_SHA') or os.getenv('GITHUB_SHA','local'),
                 qa_commit=os.getenv('GITHUB_SHA','local'), level10='-', strictness=args.strictness,
                 seed=421, pluginval='ERROR', probe='ERROR', flags='')
        try:
            binary = bundle if bundle.is_file() else next(p for p in bundle.rglob('*') if p.is_file() and p.suffix in ('.vst3','.so'))
            row['binary_sha256']=hashlib.sha256(binary.read_bytes()).hexdigest()
            with tempfile.TemporaryDirectory() as work:
                code=execute([args.pluginval, '--strictness-level',str(args.strictness),
                              '--random-seed','421','--timeout-ms','60000','--validate',bundle],work,log)
                row['pluginval']=code
            if args.deep:
                with tempfile.TemporaryDirectory() as work:
                    row['level10']=execute([args.pluginval,'--strictness-level','10','--random-seed','421',
                                            '--timeout-ms','60000','--validate',bundle],work,folder/'level10.log')
                    if row['level10']:
                        print(f"Level 10 finding: {name} ({row['level10']})",flush=True)
            with tempfile.TemporaryDirectory() as work:
                code=execute([args.probe,bundle],work,folder/'probe.log')
                row['probe']=code
                meta=Path(work)/'runs.csv'
                if meta.exists():
                    (folder/'runs.csv').write_bytes(meta.read_bytes())
                if code==0:
                    row['probe']='analysis error'
                    values=evaluate(Path(work))
                    row.update(values)
                    row['flags']=' '.join(observations(values))
                    row['probe']=0
        except Exception:
            (folder/'error.txt').write_text(traceback.format_exc(),encoding='utf-8')
        failed |= row['pluginval']!=0 or row['probe']!=0
        rows.append(row)
        print(name, 'pluginval',row['pluginval'],'measurement', row['probe'],row['flags'],flush=True)
        (out/'results.json').write_text(json.dumps(rows,indent=2,allow_nan=False),encoding='utf-8')
    with (out/'results.csv').open('w',newline='',encoding='utf-8-sig') as file:
        w=csv.DictWriter(file,fieldnames=list(dict.fromkeys(k for r in rows for k in r)))
        w.writeheader()
        w.writerows(rows)
    lines=['|Plugin|pluginval|Extra L10|Probe|Observations|','|---|---:|---:|---:|---|']
    for r in rows:
        lines.append('|{plugin}|{pluginval}|{level10}|{probe}|{flags}|'.format(**r))
    if os.getenv('GITHUB_STEP_SUMMARY'):
        with open(os.environ['GITHUB_STEP_SUMMARY'],'a',encoding='utf-8') as s:
            print('\n'.join(lines),file=s)
    return int(failed)


if __name__=='__main__':
    sys.exit(main())
