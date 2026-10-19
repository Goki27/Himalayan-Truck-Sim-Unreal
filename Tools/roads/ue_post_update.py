"""Run last in an editor update (python Tools/kumaon/ue_run.py Tools/roads/ue_post_update.py): the housekeeping that keeps the viewport free of warnings.
  - the water bodies are hidden while the water plugin cannot render them (D14: a script-spawned lake shows the default checker material); our own baked water replaces them
  - the landscape's physical materials are rebuilt (the "256 Landscape actors with physical materials need to be rebuilt" bar after a landscape replace)
  - ray tracing geometry budget CVars for this session (the project config carries them too)"""
import unreal

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
n = 0
for a in eas.get_all_level_actors():
    if a.get_class().get_name().startswith('WaterBody'):
        a.set_is_temporarily_hidden_in_editor(True); a.set_actor_hidden_in_game(True); n += 1
print('water bodies hidden:', n)
for cmd in ('r.RayTracing.ResidentGeometryMemoryPoolSizeInMB 1200',
            'r.RayTracing.Debug.GeometryMemoryPool.AlwaysResidentWarningPercentage 60',
            'landscape.RebuildPhysicalMaterial'):
    unreal.SystemLibrary.execute_console_command(world, cmd)
    print('console:', cmd)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
