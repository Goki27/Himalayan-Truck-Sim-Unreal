"""Break tests of the roadside kit (Blender headless): blender -b --factory-startup --python-exit-code 1 --python break_env_gap_kit.py
Each case tries to make the builder do the wrong thing quietly; it must refuse loudly instead."""
import bpy, os, sys, tempfile, shutil
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_env_gap_kit as K
R = []


def check(name, ok, detail=''):
    R.append(ok); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail else ''))


# 1 shared textures missing: must raise, and must not generate textures into the folder
empty = tempfile.mkdtemp(prefix='hts_notex_'); real = K.TEX_DIR; K.TEX_DIR = empty
try:
    K.build_all(None, export=False); check('missing textures refused', False, 'built anyway')
except RuntimeError as ex:
    check('missing textures refused', True, str(ex)[:80])
check('nothing written into the texture folder', os.listdir(empty) == [], os.listdir(empty))
K.TEX_DIR = real; shutil.rmtree(empty, ignore_errors=True)

# 2 export to a folder that cannot be made (drive that does not exist)
try:
    K.build_all('Q:/no/such/drive/kit', export=True); check('bad output folder refused', False, 'reported success')
except Exception as ex:
    check('bad output folder refused', True, type(ex).__name__)

# 3 export over an old kit with a stale extra file: every piece rewritten, the stale file left for the human (not deleted silently)
out = tempfile.mkdtemp(prefix='hts_kit_'); open(os.path.join(out, 'SM_HTS_Rd_Old.fbx'), 'w').write('x')
man = K.build_all(out, export=True)
check('all pieces written over an old folder', all(os.path.getsize(os.path.join(out, p['folder'], n + '.fbx')) > 1000 for n, p in man['pieces'].items()))
check('stale file not deleted', os.path.exists(os.path.join(out, 'SM_HTS_Rd_Old.fbx')))
shutil.rmtree(out, ignore_errors=True)

# 4 path with spaces and non-ASCII characters
out = os.path.join(tempfile.gettempdir(), 'hts kit ä प')
shutil.rmtree(out, ignore_errors=True)
try:
    man = K.build_all(out, export=True)
    check('odd output path works', all(os.path.exists(os.path.join(out, p['folder'], n + '.fbx')) for n, p in man['pieces'].items()))
except Exception as ex:
    check('odd output path works', False, repr(ex)[:120])
shutil.rmtree(out, ignore_errors=True)

print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
