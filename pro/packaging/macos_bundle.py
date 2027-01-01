#!/usr/bin/env python3
"""Bundle local non-system Mach-O dependencies. No downloads or source mutations."""
import argparse, json, os, re, shutil, subprocess, plistlib
from pathlib import Path

def run(*args):
    try:return subprocess.check_output([str(x) for x in args], text=True, stderr=subprocess.STDOUT)
    except subprocess.CalledProcessError as error:raise RuntimeError(error.output) from error

def dependencies(path):
    return [line.strip().split(' (compatibility version')[0] for line in run('otool','-L',path).splitlines()[1:] if ' (compatibility version' in line]

def rpaths(path):
    return re.findall(r'cmd LC_RPATH\n\s+cmdsize \d+\n\s+path (.*?) \(offset',run('otool','-l',path))

def system(dep):
    return dep.startswith(('/System/Library/','/usr/lib/'))

def main():
    parser=argparse.ArgumentParser();parser.add_argument('source',type=Path);parser.add_argument('destination',type=Path);args=parser.parse_args()
    src=args.source.resolve();dst=args.destination.absolute()
    if dst.exists():raise SystemExit('Destination already exists; choose a fresh staging path.')
    if not (src/'Contents/MacOS/js8call-pro').is_file():raise SystemExit('Source is not a JS8call Pro bundle.')
    dst.parent.mkdir(parents=True,exist_ok=True);shutil.copytree(src,dst,symlinks=True)
    frameworkdir=dst/'Contents/Frameworks';frameworkdir.mkdir(exist_ok=True)
    original_exe=src/'Contents/MacOS/js8call-pro';exe=dst/'Contents/MacOS/js8call-pro'
    pending=[(original_exe,exe)];copied={original_exe.resolve():exe};names={};manifest=[]
    def expand(value,owner):return value.replace('@loader_path',str(owner.parent)).replace('@executable_path',str(original_exe.parent))
    def resolve(dep,owner):
        candidates=[Path(expand(dep,owner))]
        if dep.startswith('@rpath/'):
            candidates=[Path(expand(base,owner))/dep[len('@rpath/'):] for base in rpaths(owner)+rpaths(original_exe)]
        for candidate in candidates:
            if candidate.is_file():return candidate.resolve()
        raise RuntimeError(f'Cannot resolve {dep} required by {owner}')
    def add(original):
        if original in copied:return copied[original]
        parts=original.parts;frame=next((i for i,p in enumerate(parts) if p.endswith('.framework')),None)
        if frame is not None:
            root=Path(*parts[:frame+1]);target=frameworkdir/root.name
            if root.name in names and names[root.name]!=root:raise RuntimeError('Framework name collision')
            if not target.exists():shutil.copytree(root,target,symlinks=True);names[root.name]=root
            dest=target/Path(*parts[frame+1:])
        else:
            dest=frameworkdir/original.name
            if dest.name in names and names[dest.name]!=original:raise RuntimeError('Library name collision')
            shutil.copy2(original,dest);names[dest.name]=original
        copied[original]=dest;pending.append((original,dest));return dest
    index=0
    while index<len(pending):
        original,target=pending[index];index+=1
        if original.name=='QtNetwork' and 'QtNetwork.framework' in original.parts:
            frame=original.parts.index('QtNetwork.framework')
            prefix=Path(*original.parts[:frame]).parent
            plugin=(prefix/'share/qt/plugins/tls/libqsecuretransportbackend.dylib').resolve()
            if not plugin.is_file():raise RuntimeError('Qt native macOS TLS backend is missing; refusing to package a Pro build without HTTPS.')
            if plugin not in copied:
                destination=dst/'Contents/PlugIns/tls'/plugin.name
                destination.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(plugin,destination);copied[plugin]=destination;pending.append((plugin,destination))
        changes=[]
        for dep in dependencies(original):
            if system(dep):continue
            resolved=resolve(dep,original)
            if resolved==original:continue # LC_ID_DYLIB, rewritten below
            bundled=add(resolved)
            relative=os.path.relpath(bundled,target.parent)
            changes.extend(['-change',dep,'@loader_path/'+relative])
        os.chmod(target,0o755)
        if target!=exe:
            base=frameworkdir if target.is_relative_to(frameworkdir) else dst/'Contents/PlugIns'
            changes.extend(['-id','@rpath/'+str(target.relative_to(base))])
        if changes:run('install_name_tool',*changes,target)
        # Remove absolute Homebrew rpaths as well as rewriting actual dependencies.
        for value in rpaths(target):
            if value.startswith(('/opt/homebrew/','/usr/local/')):run('install_name_tool','-delete_rpath',value,target)
        manifest.append({'original':str(original),'bundled':str(target.relative_to(dst))})
    for original,target in pending:
        for dep in dependencies(target):
            if dep.startswith(('/opt/homebrew/','/usr/local/')):raise RuntimeError(f'Unbundled dependency {dep}')
        if target!=exe:run('codesign','--force','--sign','-',target)
    # Sign frameworks as bundles after their nested binaries.
    for frame in frameworkdir.glob('*.framework'):run('codesign','--force','--sign','-',frame)
    resources=dst/'Contents/Resources'
    (resources/'qt.conf').write_text('[Paths]\nPlugins = PlugIns\n')
    # macOS already carries these assets in Resources. Data files under MacOS
    # acquire detached extended-attribute signatures that ordinary ZIP tools lose.
    duplicate_assets=dst/'Contents/MacOS/assets'
    if duplicate_assets.is_dir():
        for candidate in duplicate_assets.rglob('*'):
            if candidate.is_file():
                resource=resources/candidate.relative_to(duplicate_assets)
                if not resource.is_file() or candidate.read_bytes()!=resource.read_bytes():
                    raise RuntimeError(f'Missing or different Resources asset: {candidate.name}')
        shutil.rmtree(duplicate_assets)
    notices=resources/'ThirdPartyNotices';notices.mkdir(exist_ok=True)
    roots=set()
    for original,target in pending:
        parts=original.parts
        if 'Cellar' in parts:
            at=parts.index('Cellar');roots.add(Path(*parts[:at+3]))
    for root in roots:
        folder=notices/(root.parent.name+'-'+root.name);folder.mkdir(exist_ok=True)
        for candidate in root.iterdir():
            if candidate.is_file() and candidate.name.lower().startswith(('license','licence','copying','notice','authors','copyright')):shutil.copy2(candidate,folder/candidate.name)
        for metadata in (root/'.brew').glob('*.rb'):
            shutil.copy2(metadata,folder/metadata.name)
        for docs in [root/'share/doc',root/'share/licenses']:
            if docs.is_dir():
                for candidate in docs.rglob('*'):
                    if candidate.is_file() and candidate.name.lower().startswith(('license','licence','copying','notice','copyright')):
                        target=folder/candidate.relative_to(root);target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(candidate,target)
    (resources/'bundled-libraries.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (resources/'DISTRIBUTION.txt').write_text('JS8call Pro local macOS development distribution.\nDependencies bundled from this workstation; see bundled-libraries.json.\nDerived from JS8Call/WSJT-X under GPL-3.0-or-later; source and original notices accompany the project.\nAd-hoc signature; no notarization or Developer ID identity is implied.\n')
    versions=[v for _,target in pending for v in re.findall(r'\bminos (\d+(?:\.\d+)+)',run('otool','-l',target))]
    if not versions:raise RuntimeError('Cannot determine the bundled minimum macOS version.')
    plist=dst/'Contents/Info.plist';info=plistlib.loads(plist.read_bytes());info['LSMinimumSystemVersion']=max(versions,key=lambda v:tuple(map(int,v.split('.'))));plist.write_bytes(plistlib.dumps(info))
    run('codesign','--force','--deep','--sign','-',dst);run('codesign','--verify','--deep','--strict',dst)
    # This branch exits before profiles, rigs or audio initialization and makes
    # no network request. Refuse bundles that cannot initialize HTTPS.
    run(exe,'--check-tls')
    print(f'Bundled {len(pending)-1} non-system libraries/framework binaries in {dst}')
if __name__=='__main__':main()
