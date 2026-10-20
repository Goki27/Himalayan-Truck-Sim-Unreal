"""HtsRoads: the road classes, one table shared by the network builder, the terrain carve and the mesh generator, so the
road surface and the ground under it can never disagree about a width.

Widths are carriageway widths in GAME metres (roads keep their real width, only distances compress 1:19). `shoulder` is the
paved / compacted strip each side; the carve keeps ground flat out to width/2 + shoulder + DRAIN. `lanes` drives the
markings in the road material. `cols` / `min_step` are the finest cross-section (columns across, metres between stations) a broken
stretch gets: wide trunk roads carry more detail than a village lane, which keeps the triangle budget per cell sane. `grade` is the steepest design grade, `sigma` the horizontal smoothing (game metres).
Real-world sources: IRC:73 / IRC:SP:48 (hill roads), PMGSY rural road manual (3.0-3.75 m village roads).
"""

CLASSES = {
    0: dict(name='NH',  osm=('trunk', 'motorway'),                   width=7.0,  shoulder=1.5, lanes=2, grade=0.10, sigma=6.0, crown=0.025, mat='NH',  cols=13, min_step=1.0),
    1: dict(name='SH',  osm=('primary',),                            width=5.5,  shoulder=1.5, lanes=2, grade=0.11, sigma=5.0, crown=0.025, mat='SH',  cols=13, min_step=1.0),
    2: dict(name='MDR', osm=('secondary',),                          width=3.75, shoulder=1.5, lanes=1, grade=0.12, sigma=4.0, crown=0.020, mat='MDR', cols=13, min_step=1.0),
    # classes below arrive with the all-roads network
    3: dict(name='ODR', osm=('tertiary',),                           width=3.75, shoulder=1.0, lanes=1, grade=0.13, sigma=3.5, crown=0.020, mat='ODR', cols=9,  min_step=1.2),
    4: dict(name='VIL', osm=('unclassified', 'residential', 'living_street', 'road'), width=3.0, shoulder=0.6, lanes=1, grade=0.15, sigma=3.0, crown=0.015, mat='VIL', cols=7,  min_step=1.5),
    5: dict(name='TRK', osm=('track', 'service'),                    width=2.6,  shoulder=0.0, lanes=1, grade=0.18, sigma=3.0, crown=0.000, mat='TRK', cols=7,  min_step=1.5),
}

CELL_M = 256.0            # road cells: one static mesh per 256 m square (streams with World Partition)
SKIRT_M = 0.6             # vertical apron under the outer edges, hides the gap to the ground
