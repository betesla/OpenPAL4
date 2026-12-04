import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_event_crossing import crossing_start, grounded_crossing, grounded_input, NoEventCrossing


def walls(points):
    vertices = [[x, 0., z] for x, z in points] + [[x, 50., z] for x, z in points]
    count = len(points)
    triangles = []
    for i in range(count):
        j = (i+1) % count
        triangles.extend([[i, i+count, j], [i+count, j+count, j]])
    return dict(vertices=vertices, triangles=triangles)


class CrossingTests(unittest.TestCase):
    def test_door_above_foot_plane_uses_body_probe_and_short_grounded_path(self):
        # N02Y exit: the wall base is about 4e-6 above its navigation plane;
        # the mesh continues only five units beyond the doorway.
        y = 6.085612658460903
        p = [[-220., y, 70.], [-80., y, 70.], [-80., y, 107.805], [-220., y, 107.805]]
        floors = [dict(address=i+1, vertices=[p[j] for j in face])
                  for i, face in enumerate(((0,1,2),(0,2,3)))]
        event = walls([[-180.4,102.56],[-109.1,102.73]])
        for vertex in event['vertices']: vertex[1] += 6.0856170654296875
        direction = [-.86602548,-.49999987]
        with self.assertRaises(NoEventCrossing):
            grounded_crossing(event, floors, direction)
        result = grounded_input(event, floors, direction, 29.436485)
        self.assertEqual(result['crossing']['margin'], 10.)
        self.assertEqual(result['crossing']['probe_height_offset'], 29.436485)
        self.assertTrue(all(abs(sample['position'][1]-y)<1e-7
                            for sample in result['crossing']['ground_samples']))
        self.assertGreater(result['crossing']['boundary'][1], 30.)

    def test_body_probe_rejects_wall_above_actual_actor_and_nonfinite_height(self):
        event = walls([[10.,-50.],[10.,50.]])
        for vertex in event['vertices']: vertex[1] += 100.
        with self.assertRaises(NoEventCrossing):
            grounded_input(event, self.ground(), [1.,0.], 20.)
        for height in (-1., float('nan'), float('inf')):
            with self.assertRaises(ValueError):
                grounded_crossing(event, self.ground(), [1.,0.], height_offset=height)

    def ground(self, slope=0.):
        p=[[-500.,-500.*slope,-500.],[500.,500.*slope,-500.],
           [500.,500.*slope,500.],[-500.,-500.*slope,500.]]
        return [dict(address=1,vertices=[p[i] for i in (0,1,2)]),
                dict(address=2,vertices=[p[i] for i in (0,2,3)])]

    def test_grounded_crossing_uses_floor_height_instead_of_low_wall_bottom(self):
        event=walls([[10.,-50.],[10.,50.]])
        for v in event['vertices']:v[1]-=20.
        result=grounded_crossing(event,self.ground(),[1.,0.])
        self.assertAlmostEqual(result['start'][0],-15.)
        self.assertAlmostEqual(result['start'][1],0.)
        self.assertAlmostEqual(result['boundary'][0],10.)
        self.assertEqual(len(result['ground_samples']),5)

    def test_grounded_crossing_interpolates_sloped_terrain(self):
        event=walls([[10.,-50.],[10.,50.]])
        result=grounded_crossing(event,self.ground(.1),[1.,0.])
        self.assertAlmostEqual(result['start'][1],-1.5)
        self.assertAlmostEqual(result['boundary'][1],1.)
        self.assertAlmostEqual(result['ground_samples'][-1]['position'][1],3.5)

    def test_grounded_crossing_requires_ground_on_both_sides_and_nonparallel_motion(self):
        event=walls([[10.,-50.],[10.,50.]])
        with self.assertRaises(NoEventCrossing):grounded_crossing(event,[],[1.,0.])
        with self.assertRaises(NoEventCrossing):grounded_crossing(event,self.ground(),[0.,1.])
        short=[dict(address=1,vertices=[[-1.,0.,-100.],[11.,0.,-100.],[11.,0.,100.]])]
        with self.assertRaises(NoEventCrossing):grounded_crossing(event,short,[1.,0.])

    def test_grounded_closed_volume_prefers_upstream_wall(self):
        event=walls([[-100.,-200.],[100.,-200.],[100.,200.],[-100.,200.]])
        result=grounded_crossing(event,self.ground(),[1.,0.])
        self.assertAlmostEqual(result['boundary'][0],-100.)
        self.assertAlmostEqual(result['start'][0],-125.)

    def test_actual_q08_ground_crossing_avoids_the_empty_lower_wall_slice(self):
        event=dict(vertices=[[-132.005615234375,-25.1541748046875,-100.41426086425781],
            [97.22050476074219,-19.79833984375,-72.42350769042969],
            [-134.79437255859375,66.245849609375,-106.51441955566406],
            [97.22050476074219,70.6016845703125,-72.42350769042969]],
            triangles=[[0,2,1],[2,3,1],[1,3,0],[3,2,0]])
        ground=[dict(address=1,vertices=[
            [19.79962158203125,2.98907470703125,-122.93865966796875],
            [-54.611083984375,.3349609375,-132.7366943359375],
            [-62.71380615234375,-21.005203247070312,-10.66552734375]])]
        result=grounded_crossing(event,ground,[.694658837827865,-.7193393490054885])
        self.assertAlmostEqual(result['start'][1],-9.87259081977078)
        self.assertAlmostEqual(result['boundary'][0],-32.223269206375306)
        self.assertTrue(all(p['face']==1 for p in result['ground_samples']))

    def test_closed_volume_starts_outside_not_near_centroid(self):
        event = walls([[-100., -200.], [100., -200.], [100., 200.], [-100., 200.]])
        result = crossing_start(event, [1., 0.])
        self.assertEqual(result['start'], [-125., 0., 0.])
        self.assertEqual(result['boundary'], [-100., 1., 0.])
        self.assertEqual(result['upstream_distance'], 100.)

    def test_oblique_ray_hits_actual_segment(self):
        event = walls([[-100., -200.], [100., -200.], [100., 200.], [-100., 200.]])
        result = crossing_start(event, [1., 1.])
        self.assertAlmostEqual(result['boundary'][0], -100.)
        self.assertAlmostEqual(result['boundary'][2], -100.)
        self.assertAlmostEqual(result['start'][0], -117.67766952966369)

    def test_planar_trigger_preserves_short_crossing(self):
        event = walls([[10., -50.], [10., 50.]])
        result = crossing_start(event, [1., 0.])
        self.assertEqual(result['start'], [-15., 0., 0.])
        with self.assertRaises(NoEventCrossing):
            crossing_start(event, [0., 1.])

    def test_invalid_indices_fail_before_navigation(self):
        event = walls([[10., -50.], [10., 50.]])
        event['triangles'][0][0] = 99
        with self.assertRaises(ValueError):
            crossing_start(event, [1., 0.])

    def test_sloped_wall_uses_actual_triangle_section(self):
        event = walls([[-100., -200.], [100., -200.], [100., 200.], [-100., 200.]])
        for vertex in event['vertices'][4:]:
            vertex[0] += 20.
            vertex[2] += 10.
        result = crossing_start(event, [1., 0.])
        self.assertAlmostEqual(result['boundary'][0], -99.6)
        self.assertAlmostEqual(result['start'][0], -124.6)
        self.assertEqual(result['section_y'], 1.)

    def test_thin_q13_wall_centers_ray_on_section_not_upper_vertices(self):
        # Actual Q13 func2002 geometry: upper vertices lean to one side of a
        # very thin wall. The full 3D centroid projects outside the low slice.
        event = dict(vertices=[
            [2153.111083984375, -186.9278564453125, 3035.1376953125],
            [1508.8746337890625, -186.92779541015625, 3043.654052734375],
            [2153.470703125, -49.527862548828125, 3039.708740234375],
            [1513.006103515625, -49.527801513671875, 3045.16845703125]],
            triangles=[[0, 2, 1], [2, 3, 1], [1, 3, 0], [3, 2, 0]])
        for forward in [[0., -1.], [0., 1.]]:
            with self.subTest(forward=forward):
                result = crossing_start(event, forward)
                self.assertTrue(1508. < result['boundary'][0] < 2154.)
                self.assertTrue(3035. < result['boundary'][2] < 3046.)
                a, b = result['wall']
                point = [result['boundary'][0], result['boundary'][2]]
                self.assertAlmostEqual((point[0]-a[0])*(b[1]-a[1]) -
                                       (point[1]-a[1])*(b[0]-a[0]), 0., places=6)
                self.assertAlmostEqual(result['start'][2],
                                       result['boundary'][2] - 25 * forward[1])


if __name__ == '__main__':
    unittest.main()
