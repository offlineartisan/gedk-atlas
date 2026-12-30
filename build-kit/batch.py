#!/usr/bin/env python3
"""Build native Atlas CLAPs, individual VST3s and a multi-class VST3 suite."""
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
version = '0.5.0'
darwin = platform.system() == 'Darwin'
arch = ('macos-arm64' if darwin else 'linux-x86_64')
if (platform.system(), platform.machine()) not in [('Darwin', 'arm64'), ('Linux', 'x86_64')]:
    raise SystemExit('Expected a native Apple Silicon or Linux x86-64 build host')
gedk = Path(os.environ.get('ATLAS_GEDK', work/'gedk')).resolve()
target = Path(os.environ.get('CARGO_TARGET_DIR', work/'target')).resolve()
run = subprocess.check_call
if not (gedk/'.atlas-gedk').exists():
    run(['bash', kit/'prepare-gedk.sh', gedk])
fmt = sys.argv[3] if len(sys.argv)>3 else 'vst3'
if fmt not in ('clap','vst3'): raise SystemExit('Expected clap or vst3')
work = work/fmt
work.mkdir(exist_ok=True)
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
# Every distribution shares the same engine and catalog. Only the factory
# selector is linked separately for each module. Work on disposable copies.
if fmt == 'clap':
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
else:
    entry = source/'src/vst.rs'
    code = entry.read_text()
    # Keep the platform load/unload symbols. Export the factory in the stub.
    marker = '#[unsafe(no_mangle)]\npub extern "system" fn GetPluginFactory'
    assert code.count(marker)==1
    entry.write_text(code.replace(marker, 'pub extern "system" fn GetPluginFactory'))
run(['cargo','build','--manifest-path',source/'Cargo.toml','--lib','--locked','--release',
    '--target-dir',target,'--no-default-features','--features',fmt])
if fmt=='clap': run(['cc','-std=c11','-O2',kit/'probe.c','-o',work/'probe','-lm']+([] if darwin else ['-ldl']))
packages = re.findall(r'"(atlas-[0-9]{3}-[a-z0-9-]+)"',(source/'src/packages.rs').read_text())
assert len(set(packages))==len(packages)==150
release = target/'release'
# Support Cargo's flat deps directory as well as per-crate artifacts.
paths = set(f.parent for ext in ['*.rlib','*.so','*.dylib','*.a'] for f in release.rglob(ext) if f.parent != release)
links = [arg for path in sorted(paths) for arg in ['-L','dependency='+str(path)]]
if not darwin and os.environ.get('ATLAS_LINUX_LIB'):
    links += ['-L', 'native='+os.environ['ATLAS_LINUX_LIB']]
validator = os.environ.get('ATLAS_VALIDATOR')

def build(item):
    i, name = item
    if i: assert name.startswith('atlas-%03d-' % i)
    out = work/name
    out.mkdir(exist_ok=True)
    stub = out/'entry.rs'
    if fmt == 'clap':
        stub.write_text('#[unsafe(no_mangle)]\npub static clap_entry: atlas_core::clap::clap_plugin_entry = atlas_core::clap::entry::<%d>();\n'%i)
    else:
        stub.write_text('#[unsafe(no_mangle)]\npub extern "system" fn GetPluginFactory() -> *mut core::ffi::c_void { atlas_core::vst::factory_for(%d).cast() }\n'%i)
    bundle = out/(name+'.'+fmt)
    if darwin:
        binary = bundle/'Contents/MacOS'/name
    elif fmt == 'vst3':
        binary = bundle/'Contents/x86_64-linux'/(name+'.so')
    else:
        binary = bundle
    binary.parent.mkdir(parents=True, exist_ok=True)
    run(['rustc','--edition=2024','--crate-name','atlas_%03d'%i,'--crate-type=cdylib',
         '--extern','atlas_core='+str(release/'libatlas_core.rlib'),*links,
         '-C','opt-level=3','-C','strip=debuginfo',stub,'-o',binary])
    if darwin:
        bundle_id = 'com.offlineartisan.'+name+('.vst3' if fmt=='vst3' else '')
        plist = dict(CFBundleExecutable=name, CFBundleIdentifier=bundle_id,
            CFBundleName=name, CFBundlePackageType='BNDL', CFBundleShortVersionString=version,
            CFBundleVersion=version, CFBundleInfoDictionaryVersion='6.0')
        (bundle/'Contents/Info.plist').write_bytes(plistlib.dumps(plist))
        run(['codesign','--force','--sign','-','--timestamp=none',bundle])
        run(['codesign','--verify','--strict',bundle])
    if fmt=='clap':
        result = subprocess.check_output([work/'probe',binary,str(i),version],timeout=45)
        (out/'qa.txt').write_bytes(result)
    elif validator:
        with (out/'qa.txt').open('wb') as log:
            run([validator,'-q',bundle], stdout=log, stderr=subprocess.STDOUT, timeout=900)
    archive = work/(name+'-'+arch+'.'+fmt+'.tar.gz')
    with tarfile.open(archive,'w:gz',compresslevel=6) as tar:
        tar.add(bundle,arcname=bundle.name)
        for f in [src/'LICENSE',src/'NOTICES.md',kit/'FONT-LICENSES.txt',kit/'ADAPTER-NOTICES.md',
                  gedk/'LICENSE',gedk/'crates/gedk-fx-audio/src/atlas/NOTICES.md']:
            prefix = 'GEDK-' if gedk in f.parents else ''
            tar.add(f,arcname=name+'-licenses/'+prefix+f.name)
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive.name, flush=True)

jobs = list(enumerate(packages,1))[:int(os.environ.get('ATLAS_LIMIT','150'))]
if fmt=='vst3':
    jobs.insert(0,(0,'gedk-atlas'))
if os.environ.get('ATLAS_ONLY'):
    jobs = [j for j in jobs if j[0] == int(os.environ['ATLAS_ONLY'])]
    if not jobs: raise SystemExit('Device not found')
with futures.ThreadPoolExecutor(max_workers=int(os.environ.get('ATLAS_JOBS','4'))) as pool:
    list(pool.map(build,jobs))
