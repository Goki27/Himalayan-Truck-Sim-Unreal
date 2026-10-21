import unreal
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
zones = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'WaterZone']
print('WDIAG water zones', len(zones), [(z.get_actor_label(), str(z.get_actor_location())[:60]) for z in zones][:3])
n = 0
grid = {'lake': 0, 'river': 0}; tot = {'lake': 0, 'river': 0}
shown = 0
for a in eas.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls not in ('WaterBodyRiver', 'WaterBodyLake'): continue
    k = 'lake' if cls == 'WaterBodyLake' else 'river'
    tot[k] += 1
    comp = a.get_water_body_component()
    mats = []
    for c in a.get_components_by_class(unreal.MeshComponent):
        for i in range(c.get_num_materials()):
            m = c.get_material(i)
            mats.append(m.get_name() if m else 'NONE')
    if any(m in ('WorldGridMaterial', 'NONE') for m in mats): grid[k] += 1
    if shown < 3 and ('Naini' in a.get_actor_label() or shown < 1):
        shown += 1
        print('WDIAG', cls, a.get_actor_label(), 'loc', a.get_actor_location(), 'mats', mats[:6], 'water mat', comp.get_water_material().get_name() if comp.get_water_material() else None,
              'collision', comp.get_collision_enabled() if hasattr(comp, 'get_collision_enabled') else '?', 'visible', comp.is_visible() if hasattr(comp, 'is_visible') else '?')
print('WDIAG totals', tot, 'with grid/none material', grid)
