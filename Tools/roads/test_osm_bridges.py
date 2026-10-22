"""Tests of the data step of the OpenStreetMap bridges (osm_bridges.py): which ways are kept, the class, the length, the game space, the odd data.
usage: python -I Tools/roads/test_osm_bridges.py        (no data needed: the ways are made up around the map centre)"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
import osm_bridges as ob


def way(wid, hw, d_east=(0.0, 40.0), d_north=(0.0, 0.0), **tags):
    """A way of the given highway type whose points lie d_east / d_north real metres from the map centre."""
    pts = [dict(lat=geo.LAT0 + n / geo.M_PER_DEG_LAT, lon=geo.LON0 + e / geo.M_PER_DEG_LON) for e, n in zip(d_east, d_north)]
    t = dict(highway=hw)
    t.update(tags)
    return dict(type='way', id=wid, tags=t, geometry=pts)


def main():
    els = [
        way(10, 'tertiary', bridge='yes', **{'name': 'Kali bridge', 'name:en': 'Kali Bridge', 'ref': 'ODR 12', 'layer': '-1'}),
        way(11, 'footway', bridge='yes'),                                          # not a road of the game
        way(12, 'tertiary', bridge='no'),                                          # not a bridge
        way(13, 'motorway_link', d_east=(0.0, 100.0, 200.0), d_north=(0.0, 30.0, 0.0), bridge='viaduct'),
        way(14, 'secondary', d_east=(0.0,), d_north=(0.0,), bridge='yes'),         # one point
        way(10, 'tertiary', bridge='yes'),                                         # the same id again
        way(15, 'primary', d_east=(0.0, 40.0), d_north=(300000.0, 300000.0), bridge='yes'),    # 300 km north of the centre: outside the landscape
        way(16, 'residential', d_east=(0.0, 0.0), d_north=(0.0, 0.0), bridge='yes'),           # length zero
        way(17, 'track', bridge='yes', layer='x'),                                 # layer that is not a number
        dict(type='node', id=18, tags=dict(bridge='yes', highway='tertiary'), lat=geo.LAT0, lon=geo.LON0),   # a node
        way(9, 'living_street', d_east=(0.0, 25.0), bridge='aqueduct'),            # any bridge value but "no"
    ]
    out, skipped = ob.bridges_of(els)
    ids = [b['id'] for b in out]
    assert ids == sorted(ids), 'the entries are sorted by id'
    assert ids == [9, 10, 13, 17], 'kept: %s' % ids
    by = {b['id']: b for b in out}
    assert by[10]['cls'] == 3 and abs(by[10]['real'] - 40.0) < 0.2, by[10]
    assert by[10]['name'] == 'Kali Bridge' and by[10]['ref'] == 'ODR 12' and by[10]['layer'] == -1 and by[10]['kind'] == 'yes', by[10]
    length = sum(((by[10]['pts'][i + 1][0] - by[10]['pts'][i][0]) ** 2 + (by[10]['pts'][i + 1][1] - by[10]['pts'][i][1]) ** 2) ** 0.5 for i in range(len(by[10]['pts']) - 1))
    assert abs(length - 40.0 / 19.0) < 0.05, 'game length %.3f m (40 real metres at 1:19)' % length
    assert by[13]['cls'] == 0 and by[13]['kind'] == 'viaduct' and by[13]['hw'] == 'motorway_link', by[13]       # a link counts as its road
    assert by[17]['cls'] == 5 and by[17]['layer'] == 0, by[17]
    assert by[9]['cls'] == 4 and by[9]['kind'] == 'aqueduct', by[9]
    assert skipped['not a road of the game'] == 1 and skipped['outside the landscape'] == 1 and skipped['shorter than 1 m'] == 1 and skipped['no geometry or a repeat'] == 2, dict(skipped)
    # the game axes: x east, y south: a way 100 real metres east and 100 real metres north of the centre
    b = ob.bridges_of([way(20, 'secondary', d_east=(0.0, 100.0), d_north=(0.0, 100.0), bridge='yes')])[0][0]
    assert b['pts'][1][0] > 0 > b['pts'][1][1] and abs(b['pts'][1][0] - 100.0 / 19.0) < 0.05 and abs(b['pts'][1][1] + 100.0 / 19.0) < 0.05, b['pts']
    print('osm_bridges data step: all tests passed')


if __name__ == '__main__':
    main()
