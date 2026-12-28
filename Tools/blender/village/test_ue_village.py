"""The imported house, read back from the saved assets (run headless after ue_import_village.py, on a COPY of the project):
HTS_PROP_DIR=<out folder> UnrealEditor-Cmd <copy>.uproject -run=pythonscript -script=<this file> -unattended -nullrhi -nosound"""
import os, sys, unittest
import unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ue_village_common import *

unreal.load_module('StaticMeshEditor')
SME = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MEL = unreal.MaterialEditingLibrary


def mesh(name):
    p = FOLDER + '/' + name
    return unreal.load_asset(p) if unreal.EditorAssetLibrary.does_asset_exist(p) else None


def box(m):
    b = m.get_bounding_box()
    return [b.min.x, b.min.y, b.min.z], [b.max.x, b.max.y, b.max.z]


class Village(unittest.TestCase):
    def test_real_size_and_on_the_ground(self):
        m = mesh(ID + '_intact'); self.assertIsNotNone(m)
        lo, hi = box(m)
        for i in range(3): self.assertAlmostEqual((hi[i] - lo[i]) / 100, MAN['size_m'][i], delta=0.02)
        self.assertAlmostEqual(lo[2], 0.0, delta=1.0)

    def test_collision_is_the_one_from_blender(self):
        m = mesh(ID + '_intact'); self.assertIsNotNone(m)
        self.assertEqual(SME.get_convex_collision_count(m) + SME.get_simple_collision_count(m), MAN['collision_boxes'])

    def test_nanite_and_no_material_left_out(self):
        for name in [ID + '_intact'] + PIECES['pieces']:
            m = mesh(name); self.assertIsNotNone(m, name)
            self.assertTrue(SME.get_nanite_settings(m).enabled, name)
            for s in m.static_materials:
                self.assertIsNotNone(s.material_interface, name)
                self.assertEqual(s.material_interface.get_path_name().split('.')[0], material_of(str(s.material_slot_name)), name)
                self.assertNotEqual(s.material_interface.get_blend_mode(), unreal.BlendMode.BLEND_TRANSLUCENT, name)     # Nanite draws no glass

    def test_the_pieces_put_back_together_are_the_house(self):
        lo, hi = [1e9] * 3, [-1e9] * 3
        for name, off in zip(PIECES['pieces'], PIECES['offsets_cm']):
            m = mesh(name); self.assertIsNotNone(m, name)
            self.assertEqual(SME.get_convex_collision_count(m) + SME.get_simple_collision_count(m), 1, name)
            a, b = box(m)
            lo, hi = [min(lo[i], a[i] + off[i]) for i in range(3)], [max(hi[i], b[i] + off[i]) for i in range(3)]
        a, b = box(mesh(ID + '_intact'))
        for i in range(3):
            self.assertAlmostEqual(lo[i], a[i], delta=5.0); self.assertAlmostEqual(hi[i], b[i], delta=5.0)

    def test_rain_and_night_reach_the_materials(self):
        m = unreal.load_asset(SURFACE); self.assertIsNotNone(m)
        self.assertIn('MF_HTS_WeatherSurface', [f.get_name() for f in self.functions(m)])
        report = unreal.HtsWeatherAssets.hook_weather_surface_by_path(SURFACE, False, True)       # says so when the call is there but not connected
        self.assertIn('already', report)
        for prop in ('BASE_COLOR', 'ROUGHNESS', 'SPECULAR'):
            mix = MEL.get_material_property_input_node(m, getattr(unreal.MaterialProperty, 'MP_' + prop))       # dry under a roof, wet where the rain falls
            self.assertEqual(mix.get_class().get_name(), 'MaterialExpressionLinearInterpolate', prop)
            into = [n.get_class().get_name() for n in MEL.get_inputs_for_material_expression(m, mix) if n]
            self.assertIn('MaterialExpressionMaterialFunctionCall', into, prop); self.assertIn('MaterialExpressionVertexColor', into, prop)
        w = unreal.load_asset(WINDOW); self.assertIsNotNone(w)
        self.assertIsNotNone(MEL.get_material_property_input_node(w, unreal.MaterialProperty.MP_EMISSIVE_COLOR))

    def test_the_roof_is_dull_and_the_room_is_dimmer_than_its_lamp(self):
        body = unreal.load_asset(material_of('_Body')); value = MEL.get_material_instance_scalar_parameter_value
        self.assertAlmostEqual(value(body, 'RoughMore'), 0.27, places=3)      # 0: the noon sun turned the red roof white
        amber, white = (unreal.load_asset(material_of('M_HTS_Infra_Lamp_' + n)) for n in ('Amber', 'White'))
        self.assertAlmostEqual(value(amber, 'Nits'), 0.4, places=3); self.assertGreater(value(white, 'Nits'), value(amber, 'Nits'))

    def test_the_generated_picture_gets_a_grain_up_close(self):
        body, stone = unreal.load_asset(material_of('_Body')), unreal.load_asset(material_of('M_HTS_House_Stone'))
        self.assertTrue(MEL.get_material_instance_static_switch_parameter_value(body, 'Grain')); self.assertFalse(MEL.get_material_instance_static_switch_parameter_value(stone, 'Grain'))
        self.assertGreater(MEL.get_material_instance_scalar_parameter_value(body, 'GrainTile'), 5)

    def test_the_paint_of_the_shelter_came_through(self):
        """The open share (alpha) is in the mesh: some of the house lies dry, some wet."""
        m = mesh(ID + '_intact'); self.assertIsNotNone(m)
        d = unreal.DynamicMesh(); unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(m, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        found = next(r for r in unreal.GeometryScript_VertexColors.get_mesh_per_vertex_colors(d) if isinstance(r, unreal.GeometryScriptColorList))
        open_ = [c.a for c in unreal.GeometryScript_List.convert_color_list_to_array(found)]
        self.assertGreater(sum(a < 0.1 for a in open_), len(open_) * 0.05); self.assertGreater(sum(a > 0.9 for a in open_), len(open_) * 0.01)

    def test_picture_windows_are_lit_from_behind_and_the_walls_are_not(self):
        self.assertIsNotNone(MEL.get_material_property_input_node(unreal.load_asset(SURFACE), unreal.MaterialProperty.MP_EMISSIVE_COLOR))
        lit = lambda path: MEL.get_material_instance_static_switch_parameter_value(unreal.load_asset(path), 'Glow')
        self.assertFalse(lit(material_of('_Body')))
        if any(s.endswith('_Pane') for s in MAN['materials']): self.assertTrue(lit(material_of('_Pane')))

    def functions(self, m):
        ar = unreal.AssetRegistryHelpers.get_asset_registry()
        deps = ar.get_dependencies(m.get_outermost().get_name(), unreal.AssetRegistryDependencyOptions())
        return [unreal.load_asset(str(d)) for d in deps if str(d).startswith('/Game')]

    def test_textures_say_what_they_hold(self):
        for folder in (FOLDER, SHARED):
            names = [p for p in unreal.EditorAssetLibrary.list_assets(folder, False) if '/T_' in p]
            self.assertTrue(names, folder)
            for p in names:
                t = unreal.load_asset(p); n = t.get_name()
                self.assertEqual(t.srgb, n.endswith('_C'), n)
                want = {'C': unreal.TextureCompressionSettings.TC_DEFAULT, 'N': unreal.TextureCompressionSettings.TC_NORMALMAP, 'R': unreal.TextureCompressionSettings.TC_MASKS}[n[-1]]
                self.assertEqual(t.compression_settings, want, n)


r = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Village))
unreal.log('HTS_VILLAGE_TEST %s: %d run, %d failed' % ('OK' if r.wasSuccessful() and r.testsRun > 0 else 'FAILED', r.testsRun, len(r.failures) + len(r.errors)))
for _, t in r.failures + r.errors: unreal.log_error('HTS_VILLAGE_TEST ' + t.replace('\n', ' | ')[-700:])
