"""Compare two native course builds on the same CPU without a Vulkan driver."""
import argparse
import csv
import math
from pathlib import Path
import statistics
import subprocess

from benchmark import ROUTE_TICKS, paired_times


SECTIONS = ('1-1', '1-2', '1-3', 'tower', '1-4', '1-5', 'castle')
CHECKPOINTS = ('stars', 'relay', 'summit', 'duel', 'ridge', 'sky', 'castle')
ROUTES = {
    # The original --benchmark command reports one total for all four courses.
    'duel': ((), (), '--benchmark'),
    'castle': (SECTIONS, CHECKPOINTS, '--benchmark-castle'),
    'drift-run': (SECTIONS + ('2-1', '2-2', '2-3', '2-4', 'wheels', 'blocks', 'drift'),
                  CHECKPOINTS[:-1] + ('castle-clear', 'dunes', 'cloud-run', 'drain-run', 'oasis-run', 'wheels-run',
                                       'blocks-run', 'drift-run'),
                  '--benchmark-drift'),
    'blocks-run': (SECTIONS + ('2-1', '2-2', '2-3', '2-4', 'wheels', 'blocks'),
                   CHECKPOINTS[:-1] + ('castle-clear', 'dunes', 'cloud-run', 'drain-run', 'oasis-run', 'wheels-run',
                                        'blocks-run'),
                   '--benchmark-blocks'),
    'wheels-run': (SECTIONS + ('2-1', '2-2', '2-3', '2-4', 'wheels'),
                   CHECKPOINTS[:-1] + ('castle-clear', 'dunes', 'cloud-run', 'drain-run', 'oasis-run', 'wheels-run'),
                   '--benchmark-wheels'),
}
# Each castle checkpoint extends the same 14-course replay.
for name in ('iron', 'barrage', 'tomb', 'mummy'):
    sections, checkpoints, _ = ROUTES['drift-run']
    ROUTES[name + '-run'] = (sections + (name,), checkpoints + (name + '-run',), '--benchmark-' + name)

sections, checkpoints, _ = ROUTES['mummy-run']
for name in ('shore', 'shoal', 'jets', 'coast'):
    ROUTES[name + '-run'] = (sections + (name,), checkpoints + (name + '-run',), '--benchmark-' + name)

ROUTES['skyway-run'] = (sections + ('coast', 'skyway'), checkpoints + ('coast-run', 'skyway-run'),
                       '--benchmark-skyway')
skyway_sections, skyway_checkpoints, _ = ROUTES['skyway-run']
for name in ('fence', 'dodge', 'doorway', 'loft', 'tower3'):
    ROUTES[name + '-run'] = (skyway_sections + (name,), skyway_checkpoints + (name + '-run',),
                            '--benchmark-' + name)
for name in ('reef', 'coral', 'surge', 'lagoon'):
    ROUTES[name + '-run'] = (skyway_sections + ('tower3', name), skyway_checkpoints + ('tower3-run', name + '-run'),
                            '--benchmark-' + name)
lagoon_sections, lagoon_checkpoints, _ = ROUTES['lagoon-run']
ROUTES['foyer-run'] = (lagoon_sections + ('foyer',), lagoon_checkpoints + ('foyer-run',), '--benchmark-foyer')
ROUTES['pumpkin-run'] = (lagoon_sections + ('pumpkin',), lagoon_checkpoints + ('pumpkin-run',), '--benchmark-pumpkin')
ROUTES['gallery-run'] = (lagoon_sections + ('gallery',), lagoon_checkpoints + ('gallery-run',), '--benchmark-gallery')
ROUTES['stairwell-run'] = (lagoon_sections + ('stairwell',), lagoon_checkpoints + ('stairwell-run',), '--benchmark-stairwell')
ROUTES['haunt-run'] = (lagoon_sections + ('haunt',), lagoon_checkpoints + ('haunt-run',), '--benchmark-haunt')
ROUTES['shortcut-run'] = (lagoon_sections + ('shortcut',), lagoon_checkpoints + ('shortcut-run',), '--benchmark-shortcut')
ROUTES['parlor-run'] = (lagoon_sections + ('parlor',), lagoon_checkpoints + ('parlor-run',), '--benchmark-parlor')
ROUTES['stairs-run'] = (lagoon_sections + ('stairs',), lagoon_checkpoints + ('stairs-run',), '--benchmark-stairs')
ROUTES['treetops-run'] = (sections + ('coast', 'treetops'), checkpoints + ('coast-run', 'treetops-run'),
                          '--benchmark-treetops')

# Only the normal house exit continues through the castle and the snowfields.
sections, checkpoints, _ = ROUTES['haunt-run']
for name in ('skipper', 'snow', 'frost', 'tower5', 'glide', 'manor', 'caps', 'petey', 'cliff', 'tide', 'tower6', 'forest', 'firebars', 'lava-tower', 'whirlpool', 'spin-cliffs', 'tank-castle', 'graveyard', 'cistern', 'crusher-tower', 'moray', 'scuttle', 'dry-castle', 'balance', 'volcano', 'brigade', 'eruption', 'snake', 'rescue'):
    sections += (name,)
    checkpoints += (name + '-run',)
    ROUTES[name + '-run'] = (sections, checkpoints, '--benchmark-' + name)

METRICS = ('median_simulation_ns', 'median_simulation_and_scene_ns')


def parse_replay(output, route='castle'):
    """Require every course section and the separately measured total."""
    sections, checkpoints, _ = ROUTES[route]
    lines = output.splitlines()
    if len(lines) != len(sections) + 1:
        raise ValueError(f'Expected {len(sections)} course sections and a total')
    start = 0
    samples = {}
    for section, checkpoint, line in zip((*sections, 'total'), (*checkpoints, route), lines):
        fields = dict(token.split('=', 1) for token in line.split())
        end = ROUTE_TICKS[checkpoint]
        ticks = end if section == 'total' else end - start
        if (fields.get('route') != route or fields.get('section', 'total') != section
                or fields.get('ticks') != str(ticks) or fields.get('runs') != '11'):
            raise ValueError(f'Unexpected {route} benchmark workload for {section}')
        values = {key: float(fields.get(key, 'nan')) for key in METRICS}
        if not all(0 < value < math.inf for value in values.values()):
            raise ValueError(f'Invalid CPU timing for {section}')
        samples[section] = dict(ticks=ticks, **values)
        start = end
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--route', choices=ROUTES, default='castle')
    parser.add_argument('--player', type=Path, default=Path('build/linux/course/g3_course_core_tests'))
    parser.add_argument('--previous', type=Path, required=True, help='previous g3_course_core_tests executable')
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--pairs', type=int, default=8, help='number of pairs, reversing execution order each pair')
    parser.add_argument('--csv', type=Path, help='new file for every run and section')
    args = parser.parse_args()
    if args.pairs < 1:
        parser.error('--pairs must be positive')
    if args.csv and args.csv.exists():
        parser.error('--csv must name a new file')

    sections, _, option = ROUTES[args.route]
    programs = {'previous': args.previous.resolve(), 'current': args.player.resolve()}
    runs = {name: [] for name in programs}
    rows = []
    for i in range(args.pairs):
        for order, name in enumerate(reversed(programs) if i % 2 else programs, 1):
            result = subprocess.check_output([programs[name], option, args.rom], text=True)
            try:
                samples = parse_replay(result, args.route)
            except ValueError as error:
                parser.error(f'{name} pair {i + 1} failed validation. {error}')
            runs[name].append(samples)
            for section, sample in samples.items():
                rows.append(dict(pair=i + 1, order=order, build=name, section=section, **sample))
    if args.csv:
        with args.csv.open('x', newline='') as output:
            writer = csv.DictWriter(output, fieldnames=rows[0])
            writer.writeheader()
            writer.writerows(rows)

    print('Process CPU nanoseconds per tick. Negative paired changes mean less CPU time.')
    for section in (*sections, 'total'):
        for key in METRICS:
            previous, current = ([run[section][key] for run in group] for group in runs.values())
            delta, lower = paired_times(previous, current)
            print(f'{section:6} {key:31}  previous {statistics.median(previous):8.2f}'
                  f'  current {statistics.median(current):8.2f}  paired {delta:+.2%}  lower {lower}/{args.pairs}')


if __name__ == '__main__':
    main()
