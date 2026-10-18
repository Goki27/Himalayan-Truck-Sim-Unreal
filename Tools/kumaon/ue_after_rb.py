"""Editor half of Tools/kumaon/after_roadbuilder.sh in one background run (python Tools/kumaon/ue_batch.py
Tools/kumaon/ue_after_rb.py): new landscape from the carved heightmap, Indian lane markings, furniture + bridges,
rivers + lakes. Each step is its own script; one failing step is reported and the next still runs."""
import time, traceback, unreal
K = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/'
t0 = time.time()
for step in ('ue_replace_landscape.py', 'ue_markings.py', 'ue_import_furniture.py', 'ue_build_rivers.py'):
    print('== step %s at %.0f s' % (step, time.time() - t0))
    try:
        exec(open(K + step).read(), {'__name__': '__main__'})
    except Exception:
        print('STEP FAILED %s\n%s' % (step, traceback.format_exc()))
print('== all steps done %.0f s' % (time.time() - t0))
