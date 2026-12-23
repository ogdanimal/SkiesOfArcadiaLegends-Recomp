#!/usr/bin/env python3
"""Test RecompLauncher setup locally. All imports and simulated profiles stay inside build/."""
from pathlib import Path
import argparse,hashlib,json,os,shutil,subprocess,sys,tempfile
repo=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def check(cmd,root,env,code=0,expect=''):
 result=subprocess.run(cmd,cwd=root,env=env,capture_output=True,text=True,timeout=20 if '--play' in cmd else 300)
 if result.returncode!=code or expect not in result.stdout+result.stderr:
  raise RuntimeError(f"unexpected code {result.returncode}, expected {code} and {expect!r}\n{result.stdout[-600:]}\n{result.stderr[-600:]}")
 return result
def main():
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('launcher',type=Path)
 parser.add_argument('discs',nargs=3,type=Path,metavar='US_EU_JP')
 parser.add_argument('--keep',action='store_true',help='Keep this test profile locally for a Play smoke test')
 args=parser.parse_args()
 manifest=json.loads((repo/'recomplauncher.json').read_text())
 assert manifest['saves']==['{data}/GC','{data}/StateSaves','{data}/Config','{data}/config.ini']
 assert manifest['folders']['logs']==[{'path':'{data}/Logs/Skies'}]
 assert manifest['prepare']['done']==['{data}/default-game.txt']
 assert manifest['start']['args']==['--play']
 assert {x['id']for x in manifest['settings']}=={'frame_rate','battle_speed','encounters','hold_b'},[x['id']for x in manifest['settings']]
 tmp=tempfile.mkdtemp(prefix='rl-test-',dir=repo/'build')
 root=Path(tmp)
 print(root,flush=True)
 try:
  binary=root/'package'/args.launcher.name
  patches=binary.parent/'patches';patches.mkdir(parents=True)
  shutil.copy2(args.launcher,binary)
  (binary.parent/'portable.txt').touch()
  (binary.parent/'data-folder.txt').write_text(str(root/'do not touch'))
  profile=root/'managed profile'/'recompdata'
  env=dict(os.environ,RECOMPLAUNCHER_DATA=str(profile),HOME=str(root/'home'),XDG_DATA_HOME=str(root/'data'),XDG_CACHE_HOME=str(root/'cache'),XDG_CONFIG_HOME=str(root/'config'))
  def run(*opts,code=0,want='progress 1 '):
   return check([binary,*opts],root,env,code,want)
  def missing():run('--prepare',code=1,want='wrong-input game ')
  missing()
  run('--play',code=1,want='no game is set up')
  expected={}
  for region,suffix in [('GEAE8P',''),('GEAP8P','-eu'),('GEAJ8P','-jp')]:
   p=repo/'release'/f'skies-widescreen{suffix}.dolpatch'
   shutil.copy2(p,patches)
   expected[region]=next(line.split()[1]for line in p.read_text().splitlines()if line.startswith('output-sha256 '))
  marker=profile/'default-game.txt'
  for name in ('GC/test.gci','StateSaves/fixture.sav','Config/Dolphin.ini','config.ini'):
   p=profile/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('[Skies]\nFrameMode = 1\n')
  for i in (1,2,0):
   region=list(expected)[i];disc=args.discs[i].resolve(strict=True)
   opt=['--game',disc,'--prepare'] if i==1 else ['--prepare','--game='+str(disc)]
   r=run(*opt)
   assert marker.exists() and region in marker.read_text()
   assert 'progress 0 ' in r.stdout
   dol=profile/'games'/region/'sys/main.dol'
   assert sha(dol)==expected[region]
   run('--prepare',want='progress 1 Already built')
   print(region,'import, patch and re-prepare OK',flush=True)
  old=marker.read_bytes()
  # The synthetic config above lacks a resolution. Headless Play must return
  # a failure without a modal error dialog.
  run('--play',code=2,want='Invalid config.ini')
  run('--prepare','--game',code=1,want='wrong-input game ')
  run('--prepare','--game=',code=1,want='wrong-input game ')
  moved=root/'other managed profile'/'recompdata'
  moved.mkdir(parents=True)
  (moved/'default-game.txt').write_bytes(old)
  check([binary,'--prepare'],root,dict(env,RECOMPLAUNCHER_DATA=str(moved)),1,'wrong-input game ')
  assert not (moved/'games/GEAE8P').exists()
  for disc_id,msg in ((b'GBAD01','unsupported disc ID'),(b'GBA\x0101','invalid disc ID'),(None,'rejected')):
   bad=root/'test.iso';raw=bytearray(0x50000)
   if disc_id:
    raw[:6]=disc_id;raw[0x1c:0x20]=bytes.fromhex('c2339f3d')
   bad.write_bytes(raw)
   r=run('--prepare','--game='+str(bad),code=1,want='wrong-input game ')
   assert msg in r.stdout and marker.read_bytes()==old
  for region,h in expected.items():assert sha(profile/'games'/region/'sys/main.dol')==h
  for name in ('GC/test.gci','StateSaves/fixture.sav','Config/Dolphin.ini','config.ini'):
   assert (profile/name).read_text()=='[Skies]\nFrameMode = 1\n'
  assert not (root/'do not touch').exists() and not (binary.parent/'games').exists()
  # Hide only this test import and verify the setup retry signal.
  src=profile/'games/GEAE8P'
  src.rename(profile/'hidden')
  try:missing()
  finally:(profile/'hidden').rename(src)
  run('--prepare',want='progress 1 Already built')
  (profile/'config.ini').write_text('resolution=640x528\nfullscreen=false\n')
  stub=binary.parent/'skies-run'
  stub.write_text('#!/bin/sh\nexit 17\n')
  stub.chmod(0o755)
  try:run('--play',code=17,want='')
  finally:stub.unlink()
  print('Bad images, relocation, config errors, user data and Play exit status OK',flush=True)
 finally:
  if not args.keep:shutil.rmtree(root)
if __name__=='__main__':main()
