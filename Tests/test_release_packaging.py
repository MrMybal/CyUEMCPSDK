"""Exercise the release installer on disposable projects, including refusal paths."""
from pathlib import Path
import hashlib,json,os,subprocess
import pytest
ROOT=Path(__file__).resolve().parents[1]
pytestmark=pytest.mark.skipif(os.name!='nt',reason='Windows release installer')

def fixture(tmp_path):
    package=tmp_path/'release package';package.mkdir()
    files={'Common/Plugins/CyUEMCPSDK/Source/test.txt':b'source','Common/Plugins/CyUEMCP/LICENCES/test.txt':b'notice',
           'Binaries/UE4.27/Plugins/CyUEMCPSDK/Binaries/Win64/test.dll':b'4.27',
           'Binaries/UE4.27/Plugins/CyUEMCP/Binaries/Win64/test.dll':b'4.27'}
    for name,data in files.items():
        p=package/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
    info={'version':'test','binaryVersions':['4.27'],'files':{n:hashlib.sha256(b).hexdigest() for n,b in files.items()}}
    (package/'release.json').write_text(json.dumps(info))
    (package/'Install.ps1').write_bytes((ROOT/'Scripts/InstallRelease.ps1').read_bytes())
    project=tmp_path/'user project/Test.uproject';project.parent.mkdir();project.write_text(json.dumps({'FileVersion':3,'EngineAssociation':'4.27'}))
    return package,project,info

def run(package,project,*args):
    return subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',str(package/'Install.ps1'),'-Project',str(project),*args],capture_output=True,text=True,timeout=30)

def test_selects_binary_and_refuses_existing_plugin(tmp_path):
    package,project,_=fixture(tmp_path)
    result=run(package,project);assert result.returncode==0,result.stderr
    sdk=project.parent/'Plugins/CyUEMCPSDK'
    assert (sdk/'Binaries/Win64/test.dll').read_bytes()==b'4.27'
    (sdk/'Source/test.txt').write_text('user work')
    assert run(package,project).returncode!=0
    assert (sdk/'Source/test.txt').read_text()=='user work'
    assert not list((project.parent/'Plugins').glob('.cyue-install-*'))

def test_corrupt_payload_is_refused_before_install(tmp_path):
    package,project,_=fixture(tmp_path)
    (package/'Common/Plugins/CyUEMCPSDK/Source/test.txt').write_bytes(b'corrupt')
    assert run(package,project).returncode!=0
    assert not (project.parent/'Plugins').exists()

def test_traversal_inventory_is_refused(tmp_path):
    package,project,info=fixture(tmp_path)
    info['files']['Common/../../outside']='0'*64
    (package/'release.json').write_text(json.dumps(info))
    assert run(package,project).returncode!=0
    assert not (project.parent/'Plugins').exists()

def test_source_only_engine_cannot_use_other_binaries(tmp_path):
    package,project,_=fixture(tmp_path)
    assert run(package,project,'-Version','5.1').returncode!=0
    assert not (project.parent/'Plugins').exists()


def test_unlisted_payload_is_refused(tmp_path):
    package,project,_=fixture(tmp_path)
    (package/'Common/Plugins/CyUEMCPSDK/Source/unlisted.txt').write_text('not inventoried')
    assert run(package,project).returncode!=0
    assert not (project.parent/'Plugins').exists()
