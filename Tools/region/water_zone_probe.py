import unreal
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
z = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'WaterZone'][0]
print('WZ actor', z.get_actor_label(), z.get_actor_location(), z.get_actor_scale3d())
print('WZ methods', [m for m in dir(z) if 'water' in m.lower() or 'zone' in m.lower() or 'rebuild' in m.lower() or 'update' in m.lower()][:40])
for k in ('zone_extent', 'render_target_resolution', 'capture_z_offset', 'far_distance_material', 'overlap_priority', 'local_tessellation_extent', 'tile_extent'):
    try:
        print('WZ prop', k, z.get_editor_property(k))
    except Exception as e:
        print('WZ prop', k, 'n/a')
