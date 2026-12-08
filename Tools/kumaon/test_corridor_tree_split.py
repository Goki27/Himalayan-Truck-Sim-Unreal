"""python -m unittest test_corridor_tree_split (from Tools/kumaon)"""
import unittest
import corridor_tree_split as s

# one straight road along x at y_north = 0, 3 m half width: samples [s, x, y_north, z, half, camber, left, right]
ROAD = {'roads': [{'samples': [[0, 0.0, 0.0, 10.0, 3.0, 0, 3.0, 3.0], [100, 100.0, 0.0, 10.0, 3.0, 0, 3.0, 3.0]]}]}


def row(x, y):
    return [x, y, 10.0, 0.0, 1.0, 1.0, 1.0]


class SplitTests(unittest.TestCase):
    def test_near_trees_are_solid_far_ones_are_not(self):
        near, far = s.split({'BL_01': [row(50, 8.0), row(50, 40.0)]}, s.Roads(ROAD), 12.0)
        self.assertEqual(near, {'BL_01': [row(50, 8.0)]})
        self.assertEqual(far, {'BL_01': [row(50, 40.0)]})

    def test_distance_is_from_the_road_edge_on_both_sides(self):
        near, far = s.split({'BL_01': [row(50, -14.9), row(50, 15.1)]}, s.Roads(ROAD), 12.0)
        self.assertEqual(near['BL_01'], [row(50, -14.9)])
        self.assertEqual(far['BL_01'], [row(50, 15.1)])

    def test_game_y_is_minus_north(self):
        road = {'roads': [{'samples': [[0, 0.0, 500.0, 10.0, 3.0, 0, 3.0, 3.0], [100, 100.0, 500.0, 10.0, 3.0, 0, 3.0, 3.0]]}]}
        near, far = s.split({'BL_01': [row(50, -495.0), row(50, 495.0)]}, s.Roads(road), 12.0)
        self.assertEqual(near['BL_01'], [row(50, -495.0)])

    def test_old_pine_names_become_chir(self):
        near, far = s.split({'CO_Pine_03': [row(50, 8.0)], 'CO_Deodar_01': [row(50, 40.0)]}, s.Roads(ROAD), 12.0)
        self.assertEqual(list(near), ['CHIR_03'])
        self.assertEqual(list(far), ['CO_Deodar_01'])

    def test_empty_and_roadless(self):
        self.assertEqual(s.split({}, s.Roads(ROAD), 12.0), ({}, {}))
        near, far = s.split({'BL_01': [row(5000, 5000)]}, s.Roads({'roads': []}), 12.0)
        self.assertEqual((near, far), ({}, {'BL_01': [row(5000, 5000)]}))

    def test_bad_row_is_refused(self):
        with self.assertRaises(ValueError):
            s.split({'BL_01': [[1.0]]}, s.Roads(ROAD), 12.0)

    def test_end_of_road_is_round_not_endless(self):
        near, far = s.split({'BL_01': [row(130, 0.0)]}, s.Roads(ROAD), 12.0)
        self.assertEqual(far['BL_01'], [row(130, 0.0)])


class ThinTests(unittest.TestCase):
    def grid(self, y0, n=4000):
        return {'BL_01': [row(5 + (i % 90) + i * 0.0007, y0 + (i // 90) * 0.37) for i in range(n)]}

    def kept(self, y0):
        return sum(map(len, s.thin(self.grid(y0), s.Bands(ROAD, 150.0, 600.0), []).values()))

    def test_all_near_a_road_a_quarter_further_an_eighth_far(self):
        self.assertEqual(self.kept(20.0), 4000)
        self.assertAlmostEqual(self.kept(300.0) / 4000, 0.25, delta=0.04)
        self.assertAlmostEqual(self.kept(900.0) / 4000, 0.125, delta=0.03)

    def test_the_same_trees_every_run(self):
        b = s.Bands(ROAD, 150.0, 600.0)
        self.assertEqual(s.thin(self.grid(300.0), b, []), s.thin(self.grid(300.0), b, []))

    def test_no_tree_inside_a_keep_out_circle(self):
        out = s.thin({'BL_01': [row(50, 10), row(58, 10), row(70, 10)]}, s.Bands(ROAD, 150.0, 600.0), [(50.0, 10.0, 9.0)])
        self.assertEqual(out, {'BL_01': [row(70, 10)]})

    def test_a_circle_reaches_across_grid_cells(self):
        keep = [(s.CELL - 0.5, 10.0, 8.0)]
        self.assertEqual(s.thin({'BL_01': [row(s.CELL + 6.0, 10)]}, s.Bands(ROAD, 150.0, 600.0), keep), {})

    def test_plaza_circles_from_the_toll_pieces(self):
        self.assertEqual(s.plaza_keep_out({'SM_x': [[1.0, 2.0, 3.0, 0, 1, 1, 1]], 'SM_y': [[4.0, 5.0, 0, 0, 1, 1, 1]]}, 12.0), [(1.0, 2.0, 12.0), (4.0, 5.0, 12.0)])


if __name__ == '__main__':
    unittest.main()
