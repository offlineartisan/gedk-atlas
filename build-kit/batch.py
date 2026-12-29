#!/usr/bin/env python3
"""Link all single-device CLAPs from a shared Atlas 0.4 source checkout."""
import concurrent.futures as futures
import hashlib
import json
import os
from pathlib import Path
import platform
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile

kit = Path(__file__).resolve().parent
src, work = [Path(v).resolve() for v in sys.argv[1:3]]
work.mkdir(exist_ok=True, parents=True)
version = '0.4.0'
darwin = platform.system() == 'Darwin'
arch = ('macos-arm64' if darwin else 'linux-x86_64')
if (platform.system(), platform.machine()) not in [('Darwin', 'arm64'), ('Linux', 'x86_64')]:
    raise SystemExit('Expected a native Apple Silicon or Linux x86-64 build host')
gedk = Path(os.environ.get('ATLAS_GEDK', work/'gedk')).resolve()
target = Path(os.environ.get('CARGO_TARGET_DIR', work/'target')).resolve()
run = subprocess.check_call
if not (gedk/'.atlas-gedk').exists():
    run(['bash', kit/'prepare-gedk.sh', gedk])
source = work/'core'
source.mkdir(exist_ok=True)
for folder in ['authoring', 'src']:
    shutil.copytree(src/folder, source/folder, dirs_exist_ok=True)
manifest = (src/'Cargo.toml').read_text()
assert 'version = "'+version+'"' in manifest
manifest = re.sub('^name = .*', 'name = "atlas_core"', manifest, flags=re.M)
manifest = manifest.replace('["cdylib", "rlib"]', '["rlib"]')
for dep in ['gedk-fx-audio', 'gedk']:
    options = ', default-features = false' if dep == 'gedk' else ''
    line = dep+' = { path = '+json.dumps(str(gedk/'crates'/dep))+options+' }'
    manifest = re.sub('^'+dep+' = .*', lambda _:line, manifest, flags=re.M)
(source/'Cargo.toml').write_text(manifest)
lock = (kit/'Cargo.lock.in').read_text().replace('@NAME@','atlas_core').replace('@VERSION@',version)
(source/'Cargo.lock').write_text(lock)
# All 150 repositories ship the same DSP and panel code. Only the factory's
# single device selector varies. Instantiate it in each library's CLAP entry.
entry = source/'src/clap.rs'
code = entry.read_text()
code,n = re.subn(r'const SINGLE_DEVICE: Option<usize> = Some\(\d+\);',
    'static SINGLE_DEVICE: OnceLock<usize> = OnceLock::new();',code)
assert n==1
code = code.replace('match SINGLE_DEVICE {','match SINGLE_DEVICE.get().copied() {')
code = code.replace('fn entry_init(_path: *const c_char) -> bool {',
    'fn entry_init<const ID:usize>(_path: *const c_char) -> bool { SINGLE_DEVICE.get_or_init(||ID);')
code = code.replace('#[unsafe(no_mangle)]\npub static clap_entry: clap_plugin_entry = clap_plugin_entry {',
    'pub const fn entry<const ID:usize>() -> clap_plugin_entry { clap_plugin_entry {')
code = code.replace('init: Some(entry_init),','init: Some(entry_init::<ID>),')
assert code.rstrip().endswith('};')
entry.write_text(code.rstrip()[:-1]+'}\n')
run(['cargo','build','--manifest-path',source/'Cargo.toml','--lib','--locked','--release',
    '--target-dir',target,'--no-default-features','--features','clap'])
run(['cc','-std=c11','-O2',kit/'probe.c','-o',work/'probe','-lm']+([] if darwin else ['-ldl']))
packages = re.findall(r'"(atlas-[0-9]{3}-[a-z0-9-]+)"',(source/'src/packages.rs').read_text())
assert len(set(packages))==len(packages)==150
release = target/'release'
# Support Cargo's flat deps directory as well as per-crate artifacts.
paths = set(f.parent for ext in ['*.rlib','*.so','*.dylib','*.a'] for f in release.rglob(ext) if f.parent != release)
links = [arg for path in sorted(paths) for arg in ['-L','dependency='+str(path)]]
def build(item):
    i,name = item
    assert name.startswith('atlas-%03d-'%i)
    out = work/name
    out.mkdir(exist_ok=True)
    stub = out/'entry.rs'
    stub.write_text('#[unsafe(no_mangle)]\npub static clap_entry: atlas_core::clap::clap_plugin_entry = atlas_core::clap::entry::<%d>();\n'%i)
    bundle = out/(name+'.clap')
    binary = bundle/'Contents/MacOS'/name if darwin else bundle
    binary.parent.mkdir(parents=True,exist_ok=True)
    run(['rustc','--edition=2024','--crate-name','atlas_%03d'%i,'--crate-type=cdylib',
        '--extern','atlas_core='+str(release/'libatlas_core.rlib'),*links,
        '-C','opt-level=3','-C','strip=debuginfo',stub,'-o',binary])
    if darwin:
        plist = dict(CFBundleExecutable=name,CFBundleIdentifier='com.offlineartisan.'+name,
            CFBundleName=name,CFBundlePackageType='BNDL',CFBundleShortVersionString=version,CFBundleVersion=version)
        (bundle/'Contents/Info.plist').write_bytes(plistlib.dumps(plist))
        run(['codesign','--force','--sign','-','--timestamp=none',bundle])
        run(['codesign','--verify','--strict',bundle])
    result = subprocess.check_output([work/'probe',binary,str(i),version],timeout=40)
    (out/'qa.txt').write_bytes(result)
    archive = work/(name+'-'+arch+'.clap.tar.gz')
    with tarfile.open(archive,'w:gz',compresslevel=6) as tar:
        tar.add(bundle,arcname=bundle.name)
        for f in [src/'LICENSE',src/'NOTICES.md',kit/'FONT-LICENSES.txt',gedk/'LICENSE',
                  gedk/'crates/gedk-fx-audio/src/atlas/NOTICES.md']:
            sub = 'GEDK-' if gedk in f.parents else ''
            tar.add(f,arcname=name+'-licenses/'+sub+f.name)
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive.name, flush=True)

with futures.ThreadPoolExecutor(max_workers=int(os.environ.get('ATLAS_JOBS','4'))) as pool:
    list(pool.map(build,list(enumerate(packages,1))[:int(os.environ.get('ATLAS_LIMIT','150'))]))
