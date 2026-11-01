"""Package two installable Windows releases: UE4.27 and UE5, with per-engine binaries."""
from pathlib import Path
import argparse, hashlib, json, os, shutil, socket, subprocess, tempfile, zipfile
ROOT = Path(__file__).resolve().parents[1]
TARGETS = ['4.27'] + ['5.' + str(n) for n in range(9)]
PLUGINS = ('CyUEMCPSDK', 'CyUEMCP')

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def files(root):
    return sorted(p for p in root.rglob('*') if p.is_file())

def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)

def package(versions, output, validation=None):
    version = json.loads((ROOT/'Plugins/CyUEMCPSDK/CyUEMCPSDK.uplugin').read_text())['VersionName']
    commit = subprocess.check_output(['git','-C',str(ROOT),'rev-parse','HEAD'],text=True).strip()
    tracked = subprocess.check_output(['git','-C',str(ROOT),'ls-files','--cached','--others','--exclude-standard'],text=True).splitlines()
    output.mkdir(parents=True,exist_ok=True)
    archives=[]
    for family, selected in [('UE4.27',[v for v in versions if v=='4.27']),('UE5',[v for v in versions if v.startswith('5.')])]:
        if not selected:continue
        with tempfile.TemporaryDirectory(prefix='cyue-package-') as temp:
            stage=Path(temp)
            for name in tracked:
                rel=Path(name)
                if rel.parts[0]=='Plugins':
                    if any(x in {'Binaries','Intermediate','Saved','__pycache__'} for x in rel.parts):continue
                    copy(ROOT/rel,stage/'Common'/rel)
                elif rel.parts[0]=='Docs':copy(ROOT/rel,stage/rel)
            for name in ['Build.ps1','PackageRelease.py','WriteMCPConfig.ps1']:
                copy(ROOT/'Scripts'/name,stage/'Scripts'/name)
            copy(ROOT/'Scripts/InstallRelease.ps1',stage/'Install.ps1')
            copy(ROOT/'LICENSE',stage/'LICENSE')
            (stage/'README.md').write_text('''# Cy Unreal MCP SDK VERSION — FAMILY

Close Unreal before installing. In PowerShell:

```powershell
./Install.ps1 -Project D:/MyProject/MyProject.uproject -Version ENGINE
```

The installer verifies files, chooses this engine's binaries and refuses to overwrite
existing plugins. Enable CyUEMCP in Unreal and restart. For existing commercial plugin
integrations, use Common/Plugins sources and follow Docs/UpdateExistingPlugin.md.
The optional assistant runtime is an offline ZIP installed with explicit consent.
External MCP setup: Docs/Compatibility.md. No global Assistant menu is enabled by default.

Read Docs/Compatibility.md for source-only targets and exact validation limits.
'''.replace('VERSION',version).replace('FAMILY',family).replace('ENGINE',selected[0]),encoding='utf-8')
            for v in selected:
                build=ROOT/'Builds'/('UE'+v)/'Plugins'
                for name in PLUGINS:
                    descriptor=json.loads((build/name/(name+'.uplugin')).read_text())
                    assert descriptor['VersionName']==version,'Stale descriptor: '+v
                    # Refuse mismatched source: binaries must be built with this source tree.
                    for p in files(ROOT/'Plugins'/name/'Source'):
                        rel=p.relative_to(ROOT/'Plugins'/name)
                        assert digest(p)==digest(build/name/rel),'Stale source: '+v+' '+str(rel)
                    bins=build/name/'Binaries/Win64'
                    manifests=list(bins.glob('*Editor.modules'));assert len(manifests)==1
                    modules=json.loads(manifests[0].read_text());assert modules['BuildId']
                    expected={m['Name'] for m in descriptor['Modules']}
                    assert set(modules['Modules'])==expected
                    for filename in list(modules['Modules'].values())+[manifests[0].name]:
                        assert Path(filename).name==filename
                        copy(bins/filename,stage/'Binaries'/('UE'+v)/'Plugins'/name/'Binaries/Win64'/filename)
            if validation:
                evidence=json.loads(validation.read_text(encoding='utf-8-sig'))
                assert evidence['version']==version
                assert all(v in evidence['engines'] and evidence['engines'][v]['nativeBuild'] for v in selected)
                (stage/'validation.json').write_text(json.dumps(evidence,indent=2)+'\n',encoding='utf-8')
            inventory={p.relative_to(stage).as_posix():digest(p) for p in files(stage)}
            info={'version':version,'commit':commit,'family':family,'platform':'Win64 Editor','binaryVersions':selected,
                  'sourceTargets':TARGETS,'sourceOnlyUnvalidated':['5.0','5.1'],'companionVersion':'0.1.8','coreVersion':'0.10.1','files':inventory}
            (stage/'release.json').write_text(json.dumps(info,indent=2)+'\n',encoding='utf-8')
            needles=set()
            for m in (str(Path.home()),str(ROOT),str(stage),socket.gethostname()):
                for text in (m,m.replace('\\','/'),m.replace('\\','\\\\')):
                    needles.add(text.lower().encode());needles.add(text.lower().encode('utf-16-le'))
            for p in files(stage):
                assert not any(n in p.read_bytes().lower() for n in needles),'Local machine data in '+str(p.relative_to(stage))
                assert p.suffix.lower() not in {'.pdb','.exp','.lib','.pyc','.gguf','.safetensors'}
            target=output/f'CyUEMCPSDK-{version}-{family}-Win64.zip'
            with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
                for p in files(stage):z.write(p,p.relative_to(stage).as_posix())
            with zipfile.ZipFile(target) as z:
                assert z.testzip() is None
                for name,sha in inventory.items():assert hashlib.sha256(z.read(name)).hexdigest()==sha
            archives.append(target)
            print(target.name,round(target.stat().st_size/1e6,1),'MB',flush=True)
    (output/'SHA256SUMS.txt').write_text(''.join(digest(p)+'  '+p.name+'\n' for p in archives),encoding='ascii')
    return archives

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--versions',nargs='+',choices=TARGETS,required=True)
    parser.add_argument('--output',type=Path,default=ROOT/'dist/releases')
    parser.add_argument('--validation',type=Path,help='Sanitized build/runtime evidence JSON')
    args=parser.parse_args();package(args.versions,args.output,args.validation)
