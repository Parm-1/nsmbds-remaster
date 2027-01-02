"""Check controller masks and paired timing summaries for native replays."""
from pathlib import Path
import subprocess
import sys

from benchmark import (ROUTE_TICKS, check_actor_mesh, check_atlas, check_clear_draws, check_course_result, check_overlay_runs,
                       check_overlay_upload, check_replay_inputs, check_submissions, check_terrain_dispatches, check_terrain_view,
                       check_window_snapshot, paired_times)
from benchmark_cpu import parse_replay

player = sys.argv[1:]

# The Tower passage returns to the normal boss through a ceiling pipe.
passage = dict(player='353,496', coins='29', stomps='4', deaths='0', form='small', bonus_lives='0',
               cleared='1', final_course='1-7', final_area='2', final_view='0', pipes='1', doors='2',
               side_exits='1', total_star_coins='2', star_mask='3', goal_points='0', goal_one_up='0',
               checkpoint='1', seconds='0', time_bonus='20200')
assert check_course_result('tower-passage', passage)[-2:] == ('0', '20200')
for field in ('doors', 'side_exits', 'checkpoint', 'pipes', 'time_bonus'):
    try:
        check_course_result('tower-passage', dict(passage, **{field: '0'}))
    except SystemExit:
        pass
    else:
        raise AssertionError(f'Accepted the wrong {field} on the Tower passage')

# Both World 1-2 flags are in area 2, in different views.
secret = dict(player='1560,240', coins='49', stomps='0', deaths='0', form='small', bonus_lives='1',
              cleared='1', final_course='1-2', final_area='2', final_view='1', pipes='1',
              total_star_coins='5', star_mask='5', goal_points='200', goal_one_up='0',
              seconds='0', time_bonus='16800')
assert check_course_result('relay-secret', secret)[-2:] == ('0', '16800')
try:
    check_course_result('relay-secret', dict(secret, final_view='0'))
except SystemExit as error:
    assert 'Unexpected final room' in str(error)
else:
    raise AssertionError('Accepted the ordinary World 1-2 flag room')

# All four views belong to one area. The bonus pipe returns to the
# lift room, then both routes leave through the ceiling pipe to view 2.
for name, coins, form, lives, pipes, stars, mask, bonus in (
        ('firebars', '15', 'small', '0', '4', '1', '4', '10250'),
        ('firebars-run', '52', 'super', '7', '2', '22', '0', '10750')):
    result = dict(player='3880,480', coins=coins, stomps='0', deaths='0', form=form, bonus_lives=lives,
                  cleared='1', final_course='6-4', final_area='1', final_view='2', pipes=pipes,
                  total_star_coins=stars, star_mask=mask, goal_points='400', goal_one_up='0',
                  checkpoint='1', seconds='0', time_bonus=bonus, doors='0', side_exits='0')
    assert check_course_result(name, result)[-2:] == ('0', bonus)
    try:
        check_course_result(name, dict(result, final_view='0'))
    except SystemExit as error:
        assert 'Unexpected final room' in str(error)
    else:
        raise AssertionError('Accepted the starting view as the flag room')


# Only the coin and life counters carry over to the tank's local result.
for name, coins, lives, stars in [('tank-castle', '26', '0', '1'), ('tank-castle-run', '53', '8', '29')]:
    result = dict(player='941,496', coins=coins, stomps='11', deaths='0', form='small', bonus_lives=lives,
                  cleared='1', final_course='6-11', final_area='2', final_view='0', pipes='0',
                  total_star_coins=stars, star_mask='2', goal_points='0', goal_one_up='0',
                  checkpoint='1', seconds='0', time_bonus='20400', doors='2', side_exits='0')
    assert check_course_result(name, result)[-2:] == ('0', '20400')
    try:
        check_course_result(name, dict(result, stomps='1'))
    except SystemExit as error:
        assert 'Unexpected' in str(error)
    else:
        raise AssertionError('Accepted an incomplete castle stomp count')


# The burner replay stops at the first Star Coin, after two stomps.
castle = dict(player='40,1744', coins='6', stomps='2', deaths='0', form='super', bonus_lives='0',
              cleared='0', final_course='8-12', final_area='1', final_view='5', doors='5',
              star_mask='1', seconds='723', time_bonus='0')
assert check_course_result('burner', castle)[-2:] == ('723', '0')
for changed in (dict(stomps='0'), dict(star_mask='0'), dict(cleared='1')):
    try:
        check_course_result('burner', dict(castle, **changed))
    except SystemExit as error:
        assert 'Unexpected' in str(error)
    else:
        raise AssertionError('Accepted an incorrect burner replay result')


# The maze replay stops outside the last door with all three Star Coins.
maze_result = dict(castle, player='2624,416', stomps='3', final_area='2', final_view='0', doors='8',
                   star_mask='7', checkpoint='1', seconds='664')
assert check_course_result('maze', maze_result)[-2:] == ('664', '0')
for changed in (dict(star_mask='3'), dict(checkpoint='0'), dict(cleared='1')):
    try:
        check_course_result('maze', dict(maze_result, **changed))
    except SystemExit as error:
        assert 'Unexpected' in str(error)
    else:
        raise AssertionError('Accepted an incorrect maze result')

rescue_result = dict(maze_result, player='864,416', final_area='3', doors='9', cleared='1',
                     seconds='0', time_bonus='32700', total_star_coins='3')
stairs_result = dict(rescue_result, star_mask='5', total_star_coins='2', time_bonus='33050')
assert check_course_result('castle-stairs', stairs_result)[-2:] == ('0', '33050')
try:
    check_course_result('castle-stairs', rescue_result)
except SystemExit:
    pass
else:
    raise AssertionError('Accepted a three-coin result for the staircase bypass')

for name, result in [('rescue', rescue_result),
                     ('rescue-run', dict(rescue_result, coins='39', form='fire', bonus_lives='10',
                                         total_star_coins='52'))]:
    assert check_course_result(name, result)[-2:] == ('0', '32700')
    for changed in (dict(total_star_coins='2'), dict(cleared='0'), dict(doors='8'), dict(deaths='1')):
        try:
            check_course_result(name, dict(result, **changed))
        except SystemExit as error:
            assert 'Unexpected' in str(error)
        else:
            raise AssertionError('Accepted an incorrect rescue result')


# A ratio of medians would show a decrease here, even though most
# pairs took longer. Keep the original pairings and exclude ties from wins.
assert paired_times([1, 8, 16], [2, 12, 4]) == (0.5, 1)
assert paired_times([4, 2], [4, 1]) == (-0.25, 1)
assert paired_times([0, 1], [1, 2]) is None
assert paired_times([1, 2], [float('nan'), 2]) is None
assert paired_times([1, 2], [1]) is None

# Comparing older linked runs can be misleading even at identical lengths.
idle_mask = b'4095\n' * ROUTE_TICKS['idle']
check_replay_inputs('idle', idle_mask, idle_mask)
for changed, reason in ((idle_mask[:-5], 'ticks'), (b'4094\n' + idle_mask[5:], 'inputs differ')):
    try:
        check_replay_inputs('idle', changed, idle_mask)
    except SystemExit as error:
        assert reason in str(error)
    else:
        raise AssertionError('accepted different controller inputs')

# A shared upload saves space and leaves the local index stream intact.
direct = dict(actor_vertices='3', actor_table_bytes='0', actor_index_bytes='12', actor_mesh_bytes='120')
shared = dict(direct, actor_table_bytes='16', actor_mesh_bytes='88')
narrow = dict(direct, actor_table_bytes='20', actor_mesh_bytes='80')
check_actor_mesh(narrow, 'compact')
check_actor_mesh(direct, 'direct')
check_actor_mesh(shared, 'shared')
check_actor_mesh(direct, 'auto')
for mesh, mode in (({}, 'auto'), (direct, 'shared'), (shared, 'direct'),
                   (narrow, 'shared'), (shared, 'compact'), (direct, 'compact'),
                   (dict(narrow, actor_table_bytes='16', actor_mesh_bytes='76'), 'compact'),
                   (dict(narrow, actor_table_bytes='60', actor_mesh_bytes='120'), 'compact'),
                   (dict(shared, actor_mesh_bytes='120'), 'shared'),
                   (dict(shared, actor_table_bytes='17', actor_mesh_bytes='89'), 'shared'),
                   (dict(shared, actor_table_bytes='48', actor_mesh_bytes='120'), 'shared')):
    try:
        check_actor_mesh(mesh, mode)
    except SystemExit:
        pass
    else:
        raise AssertionError((mesh, mode))

# An entirely changing scene may need every frame even in skip mode.
check_submissions(dict(skip_unchanged='1', rendered_frames='3'), 3, True)
check_submissions(dict(skip_unchanged='1', rendered_frames='2'), 3, True)
check_submissions(dict(skip_unchanged='0', rendered_frames='3'), 3, False)
for mode, rendered, skip in [('0', '2', False), ('1', '4', True), ('1', '0', True), ('0', '3', True)]:
    try:
        check_submissions(dict(skip_unchanged=mode, rendered_frames=rendered), 3, skip)
    except SystemExit:
        pass
    else:
        raise AssertionError((mode, rendered, skip))

# A renderer predating dispatch counters can still be the baseline.
grid = dict(rendered_frames='3', terrain_groups='1536')
check_terrain_dispatches(grid)
check_terrain_view(grid)
for written in (0, 8, 16, 112, 328, 336):
    check_terrain_view(dict(grid, terrain_view_bytes=str(written), reused_view_bytes=str(336 - written)))
for fields in (dict(terrain_view_bytes='336'), dict(reused_view_bytes='336'),
               dict(terrain_view_bytes='332', reused_view_bytes='4'),
               dict(terrain_view_bytes='352', reused_view_bytes='-16'),
               dict(terrain_view_bytes='16', reused_view_bytes='304')):
    try:
        check_terrain_view({**grid, **fields})
    except SystemExit:
        pass
    else:
        raise AssertionError(fields)

for written in (0, 4, 12, 16, 24):
    check_terrain_dispatches(dict(grid, terrain_dispatches='2', terrain_dispatch_bytes=str(written)))
check_terrain_dispatches(dict(grid, terrain_groups='0', terrain_dispatches='0', terrain_dispatch_bytes='0'))
for count, written in [(1, 0), (4, 12), (2, -4), (2, 3), (2, 28)]:
    try:
        check_terrain_dispatches(dict(grid, terrain_dispatches=str(count), terrain_dispatch_bytes=str(written)))
    except SystemExit:
        pass
    else:
        raise AssertionError((count, written))

# Only seven of these eight tiles can read a previous background.
snapshot = dict(window_snapshot_bytes='98304', compared_windows='1', window_groups='1',
                window_snapshot_read_bytes='896', drawn_overlay_tiles='1')
check_window_snapshot({}, 4)
check_window_snapshot(snapshot, 4)
check_window_snapshot(dict(snapshot, window_snapshot_read_bytes='0'), 2)
check_window_snapshot(dict(snapshot, window_snapshot_bytes='196608', window_snapshot_read_bytes='1792'), 1)
check_window_snapshot(dict(window_snapshot_bytes='0', compared_windows='0'), 3)
for edit in [dict(window_snapshot_bytes='0'), dict(window_snapshot_bytes='196608'),
             dict(window_snapshot_read_bytes='1024'), dict(window_snapshot_read_bytes='127'),
             dict(window_snapshot_read_bytes='-128')]:
    try:
        check_window_snapshot(dict(snapshot, **edit), 3)
    except SystemExit:
        pass
    else:
        raise AssertionError(edit)

# A full overlay spans 96 workgroups but needs only 24 quads.
full = dict(drawn_overlay_tiles='768', overlay_runs='24', actor_only_groups='96',
            overlay_tiles='768', compared_windows='1', window_groups='96')
check_overlay_runs(full, 0)
check_overlay_runs(dict(full, overlay_runs='384'), 0)
check_overlay_upload(dict(overlay_upload_runs='24', overlay_upload_bytes='112'))
check_overlay_upload(dict(overlay_upload_runs='384', overlay_upload_bytes='1552'))
for edit in [dict(overlay_runs='23'), dict(actor_only_groups='97'),
             dict(overlay_runs='1', drawn_overlay_tiles='32', actor_only_groups='5')]:
    try:
        check_overlay_runs(dict(full, **edit), 0)
    except SystemExit:
        pass
    else:
        raise AssertionError(edit)
for runs, size in [(385, 1556), (1, 4), (1, 21), (24, 80)]:
    try:
        check_overlay_upload(dict(overlay_upload_runs=runs, overlay_upload_bytes=size))
    except SystemExit:
        pass
    else:
        raise AssertionError((runs, size))

# Two fresh draws upload 16 bytes plus one word per rectangle. A third
# pass reuses a list from its own slot.
rects = dict(row_clears='3', clear_spans_per_row='0', clear_instances='8',
             clear_upload_bytes='52', reused_clear_lists='1')
check_clear_draws(rects, 'rectangles', 12)
# Two changed lists, only one of which needs a new indirect count.
compact = dict(rects, clear_count_writes='1', clear_upload_bytes='24')
check_clear_draws(compact, 'retained-rectangles', 12)
check_clear_draws(dict(compact, clear_count_writes='0', clear_upload_bytes='20'), 'rectangles', 12)
for edit in [dict(clear_count_writes='-1'), dict(clear_count_writes='3'), dict(clear_upload_bytes='8'),
             dict(clear_upload_bytes='36'), dict(clear_upload_bytes='23')]:
    try:
        check_clear_draws(dict(compact, **edit), 'retained-rectangles', 12)
    except SystemExit:
        pass
    else:
        raise AssertionError(edit)
for edit in [dict(clear_instances='13'), dict(clear_instances='2'), dict(clear_upload_bytes='39'),
             dict(clear_upload_bytes='64'), dict(clear_upload_bytes='51'), dict(reused_clear_lists='4'),
             dict(clear_spans_per_row='4'), dict(reused_clear_lists='0', clear_upload_bytes='72')]:
    try:
        check_clear_draws(dict(rects, **edit), 'rectangles', 12)
    except SystemExit:
        pass
    else:
        raise AssertionError(edit)

# Count whole atlas rows, independently of the gameplay dispatch grid.
atlas = dict(atlas_builds='2', atlas_dispatches='3', atlas_groups='96', rendered_frames='10', full_atlas='0')
check_atlas(atlas, True, False)
check_atlas(dict(atlas, atlas_groups='7168', atlas_dispatches='2', full_atlas='1'), True, True)
check_atlas(dict(atlas_builds='1'), False, False)
for edit in [dict(atlas_groups='95'), dict(atlas_groups='32'), dict(atlas_groups='7184'),
             dict(atlas_dispatches='1'), dict(full_atlas='1'), dict(atlas_builds='-1')]:
    try:
        check_atlas(dict(atlas, **edit), True, False)
    except SystemExit:
        continue
    raise AssertionError(edit)

# The castle hall and the independently timed whole route have different
# tick counts. Reject partial or incompatible runs before pairing them.
timings = 'runs=11 median_simulation_ns=200 median_simulation_and_scene_ns=500'
sections = [('1-1', 3116), ('1-2', 2956), ('1-3', 2373), ('tower', 6072),
            ('1-4', 2036), ('1-5', 2608), ('castle', 1988)]
report = ''.join(f'route=castle section={name} ticks={n} {timings}\n' for name, n in sections)
report += f'route=castle ticks=21149 {timings}\n'
duel_report = f'route=duel ticks=14517 {timings}\n'
assert parse_replay(duel_report, 'duel')['total']['ticks'] == 14517
samples = parse_replay(report)
assert samples['castle']['ticks'] == 1988 and samples['total']['ticks'] == 21149
for invalid in (report.split('\n', 1)[1], report.replace('6072', '6071'), report.replace('runs=11', 'runs=1'),
                report.replace('=200', '=nan'), report.replace('=500', '=0'), report.replace('=500', '=inf')):
    try:
        parse_replay(invalid)
    except ValueError:
        continue
    raise AssertionError('Invalid CPU benchmark accepted')

# The longer workload includes the entire castle, then the desert
# courses and second tower. A hall-only timing is not interchangeable.
long_sections = sections[:-1] + [('castle', 4223), ('2-1', 2357), ('2-2', 1896), ('2-3', 5305),
                                 ('2-4', 3382), ('wheels', 4575)]
long_report = ''.join(f'route=wheels-run section={name} ticks={n} {timings}\n' for name, n in long_sections)
long_report += f'route=wheels-run ticks=40899 {timings}\n'
long_samples = parse_replay(long_report, 'wheels-run')
assert long_samples['wheels']['ticks'] == 4575 and long_samples['total']['ticks'] == 40899
block_sections = long_sections + [('blocks', 2247)]
block_report = ''.join(f'route=blocks-run section={name} ticks={n} {timings}\n' for name, n in block_sections)
block_report += f'route=blocks-run ticks=43146 {timings}\n'
block_samples = parse_replay(block_report, 'blocks-run')
assert block_samples['blocks']['ticks'] == 2247 and block_samples['total']['ticks'] == 43146
for invalid in (long_report, block_report.replace('2247', '2246'), block_report.replace('43146', '43145')):
    try:
        parse_replay(invalid, 'blocks-run')
    except ValueError:
        continue
    raise AssertionError('Invalid World 2-5 CPU benchmark accepted')

drift_sections = block_sections + [('drift', 8756)]
drift_report = ''.join(f'route=drift-run section={name} ticks={n} {timings}\n' for name, n in drift_sections)
drift_report += f'route=drift-run ticks=51902 {timings}\n'
drift_samples = parse_replay(drift_report, 'drift-run')
assert drift_samples['drift']['ticks'] == 8756 and drift_samples['total']['ticks'] == 51902
for checkpoint, length, total in (('iron', 1601, 53503), ('barrage', 2279, 54181),
                                  ('tomb', 3638, 55540), ('mummy', 5268, 57170)):
    sections = drift_sections + [(checkpoint, length)]
    report = ''.join(f'route={checkpoint}-run section={name} ticks={n} {timings}\n' for name, n in sections)
    report += f'route={checkpoint}-run ticks={total} {timings}\n'
    samples = parse_replay(report, checkpoint + '-run')
    assert samples[checkpoint]['ticks'] == length and samples['total']['ticks'] == total
for section, ticks in [('shore', 600), ('shoal', 1800), ('jets', 3000), ('coast', 4828)]:
    coast_sections = drift_sections + [('mummy', 5268), (section, ticks)]
    report = ''.join(f'route={section}-run section={name} ticks={n} {timings}\n' for name, n in coast_sections)
    report += f'route={section}-run ticks={57170 + ticks} {timings}\n'
    assert parse_replay(report, section + '-run')[section]['ticks'] == ticks
for section, ticks in [('treetops', 740), ('skyway', 2899)]:
    chain = drift_sections + [('mummy', 5268), ('coast', 4828), (section, ticks)]
    report = ''.join(f'route={section}-run section={name} ticks={n} {timings}\n' for name, n in chain)
    report += f'route={section}-run ticks={61998 + ticks} {timings}\n'
    assert parse_replay(report, section + '-run')[section]['ticks'] == ticks
tower_sections = drift_sections + [('mummy', 5268), ('coast', 4828), ('skyway', 2899)]
for last, length in (('fence', 600), ('dodge', 700), ('doorway', 1600), ('loft', 2240), ('tower3', 3957)):
    tower_report = ''.join(f'route={last}-run section={name} ticks={n} {timings}\n'
                           for name, n in tower_sections + [(last, length)])
    tower_report += f'route={last}-run ticks={64897 + length} {timings}\n'
    assert parse_replay(tower_report, last + '-run')[last]['ticks'] == length
for last, length in (('reef', 600), ('coral', 1760), ('surge', 2304), ('lagoon', 4767)):
    chain = tower_sections + [('tower3', 3957), (last, length)]
    report = ''.join(f'route={last}-run section={name} ticks={n} {timings}\n' for name, n in chain)
    report += f'route={last}-run ticks={68854 + length} {timings}\n'
    assert parse_replay(report, last + '-run')[last]['ticks'] == length
foyer_chain = tower_sections + [('tower3', 3957), ('lagoon', 4767), ('foyer', 408)]
foyer_report = ''.join(f'route=foyer-run section={name} ticks={n} {timings}\n' for name, n in foyer_chain)
foyer_report += f'route=foyer-run ticks=74029 {timings}\n'
assert parse_replay(foyer_report, 'foyer-run')['foyer']['ticks'] == 408
stairs_chain = foyer_chain[:-1] + [('stairs', 1047)]
stairs_report = ''.join(f'route=stairs-run section={name} ticks={n} {timings}\n' for name, n in stairs_chain)
stairs_report += f'route=stairs-run ticks=74668 {timings}\n'
assert parse_replay(stairs_report, 'stairs-run')['stairs']['ticks'] == 1047
parlor_chain = foyer_chain[:-1] + [('parlor', 2080)]
parlor_report = ''.join(f'route=parlor-run section={name} ticks={n} {timings}\n' for name, n in parlor_chain)
parlor_report += f'route=parlor-run ticks=75701 {timings}\n'
assert parse_replay(parlor_report, 'parlor-run')['parlor']['ticks'] == 2080
pumpkin_chain = foyer_chain[:-1] + [('pumpkin', 3300)]
pumpkin_report = ''.join(f'route=pumpkin-run section={name} ticks={n} {timings}\n' for name, n in pumpkin_chain)
pumpkin_report += f'route=pumpkin-run ticks=76921 {timings}\n'
assert parse_replay(pumpkin_report, 'pumpkin-run')['pumpkin']['ticks'] == 3300
gallery_chain = foyer_chain[:-1] + [('gallery', 4300)]
gallery_report = ''.join(f'route=gallery-run section={name} ticks={n} {timings}\n' for name, n in gallery_chain)
gallery_report += f'route=gallery-run ticks=77921 {timings}\n'
assert parse_replay(gallery_report, 'gallery-run')['gallery']['ticks'] == 4300
stairwell_chain = foyer_chain[:-1] + [('stairwell', 5900)]
stairwell_report = ''.join(f'route=stairwell-run section={name} ticks={n} {timings}\n' for name, n in stairwell_chain)
stairwell_report += f'route=stairwell-run ticks=79521 {timings}\n'
assert parse_replay(stairwell_report, 'stairwell-run')['stairwell']['ticks'] == 5900
haunt_chain = foyer_chain[:-1] + [('haunt', 7426)]
haunt_report = ''.join(f'route=haunt-run section={name} ticks={n} {timings}\n' for name, n in haunt_chain)
haunt_report += f'route=haunt-run ticks=81047 {timings}\n'
assert parse_replay(haunt_report, 'haunt-run')['haunt']['ticks'] == 7426
shortcut_chain = foyer_chain[:-1] + [('shortcut', 6512)]
shortcut_report = ''.join(f'route=shortcut-run section={name} ticks={n} {timings}\n' for name, n in shortcut_chain)
shortcut_report += f'route=shortcut-run ticks=80133 {timings}\n'
assert parse_replay(shortcut_report, 'shortcut-run')['shortcut']['ticks'] == 6512
normal_chain = haunt_chain.copy()
for section, ticks in [('skipper', 5389), ('snow', 2073), ('frost', 3095), ('tower5', 6627), ('glide', 2329), ('manor', 4944), ('caps', 8847), ('petey', 5908), ('cliff', 2286), ('tide', 4667), ('tower6', 4535), ('forest', 3647), ('firebars', 4706), ('lava-tower', 7101), ('whirlpool', 8357), ('spin-cliffs', 6157), ('tank-castle', 5615), ('graveyard', 1982), ('cistern', 5492), ('crusher-tower', 6178), ('moray', 6854), ('scuttle', 2436), ('dry-castle', 4361), ('balance', 2370), ('volcano', 3798), ('brigade', 3618), ('eruption', 3360), ('snake', 9086), ('rescue', 10827)]:
    normal_chain.append((section, ticks))
    key = section + '-run'
    report = ''.join(f'route={key} section={part} ticks={n} {timings}\n' for part, n in normal_chain)
    report += f'route={key} ticks={sum(n for _, n in normal_chain)} {timings}\n'
    assert parse_replay(report, key)[section]['ticks'] == ticks
try:
    parse_replay(report.replace('section=tower5', 'section=glide'), 'rescue-run')
except ValueError:
    pass
else:
    raise AssertionError('accepted the wrong World 5 section order')
for invalid in (block_report, drift_report.replace('8756', '8754'), drift_report.replace('51902', '51898')):
    try:
        parse_replay(invalid, 'drift-run')
    except ValueError:
        continue
    raise AssertionError('Invalid World 2-6 CPU benchmark accepted')
for invalid in (report, long_report.replace('4223', '1988'), long_report.replace('40899', '40898')):
    try:
        parse_replay(invalid, 'wheels-run')
    except ValueError:
        continue
    raise AssertionError('Mismatched full-castle workload accepted')

# A fixed option cannot also be the setting that alternates per pair.
for option, value, comparison in (
        ('actor-clears', 'rows', 'actor-clears'),
        ('terrain-threads', '32', 'terrain-threads'),
        ('near-mask', 'on', 'near-mask'),
        ('actor-batches', 'fixed', 'actor-batches'),
        ('actor-batches', 'instanced', 'instancing'),
        ('actor-vertices', 'compact', 'actor-vertices')):
    result = subprocess.run([sys.executable, str(Path(__file__).with_name('benchmark.py')), '--rom', 'unused.nds',
                             '--' + option, value, '--compare-' + comparison], capture_output=True, text=True)
    assert result.returncode == 2 and f'--{option} cannot be combined' in result.stderr


def route(name, *options):
    data = subprocess.check_output([*player, '--print-inputs', '--route', name, *options], text=True)
    inputs = [int(value) for value in data.splitlines()]
    if '--frames' not in options:
        assert len(inputs) == ROUTE_TICKS[name], name
    return inputs


run = route('run')
assert run == [2030 if i >= 35 and (i - 35) % 66 < 30 else 2031 for i in range(450)]
for mode in ('fixed', 'auto', 'instanced'):
    assert route('run', '--actor-batches', mode) == run
for mode in ('bounds', 'rows', 'spans', 'retained', 'rectangles', 'retained-rectangles'):
    assert route('run', '--actor-clears', mode) == run
result = subprocess.run([*player, '--print-inputs', '--route', 'run', '--actor-clears', 'unknown'],
                        capture_output=True, text=True)
assert result.returncode != 0 and '--actor-clears' in result.stderr
for count in ('auto', '32', '64'):
    assert route('run', '--terrain-threads', count) == run
result = subprocess.run([*player, '--print-inputs', '--route', 'run', '--terrain-threads', '16'],
                        capture_output=True, text=True)
assert result.returncode != 0 and '--terrain-threads' in result.stderr
result = subprocess.run([*player, '--print-inputs', '--route', 'run', '--actor-batches', 'unknown'],
                        capture_output=True, text=True)
assert result.returncode != 0 and '--actor-batches' in result.stderr
for count in ('1', '3'):
    assert route('run', '--actor-images', count) == run
result = subprocess.run([*player, '--print-inputs', '--route', 'run', '--actor-images', '2'],
                        capture_output=True, text=True)
assert result.returncode != 0 and '--actor-images' in result.stderr
# The window selection cannot change simulation inputs. Reject
# contradictory requests before reading a ROM or creating a window.
assert route('run', '--full-atlas') == run
for mode in ('auto', 'on', 'joined', 'split', 'off'):
    assert route('run', '--window-tiles', mode) == run
for options in (['--window-tiles', 'unknown'], ['--window-tiles', 'on', '--headless'],
                ['--window-tiles', 'on', '--full-redraw'], ['--window-tiles', 'joined', '--headless'],
                ['--window-tiles', 'joined', '--full-redraw'], ['--window-tiles', 'split', '--headless'],
                ['--window-tiles', 'split', '--full-redraw']):
    result = subprocess.run([*player, '--print-inputs', '--route', 'run', *options], capture_output=True, text=True)
    assert result.returncode != 0 and '--window-tiles' in result.stderr
assert route('idle', '--frames', '3') == [4095] * 3
for args in (['--print-inputs', '--route', 'run'], ['--rom', 'unused.nds', '--headless'],
             ['--rom', 'unused.nds', '--play']):
    result = subprocess.run([*player, *args, '--frame-times', 'unused.csv'], capture_output=True, text=True)
    assert result.returncode != 0 and '--frame-times' in result.stderr
# Timed and scripted runs must never load or modify personal progress.
for args in ([], ['--play', '--route', 'fire'], ['--play', '--headless'], ['--play', '--frames', '10'],
             ['--play', '--entrance', '0'], ['--play', '--course', '1-1-2'],
             ['--play', '--progress', 'second.g3progress'], ['--print-inputs', '--route', 'run']):
    result = subprocess.run([*player, '--rom', 'unused.nds', *args, '--progress', 'unused.g3progress'],
                            capture_output=True, text=True)
    assert result.returncode != 0 and '--progress' in result.stderr
hill = route('hill')
damage = route('damage')
triple = route('triple')
assert len(hill) == 1017 and len(damage) == len(triple) == 1293
assert hill == damage[:1017]
pipe = route('pipe')
finish = route('finish')
fire = route('fire')
assert len(fire) == 3040 and fire[:940] == pipe[:940] and fire[1250:] == finish[935:]
assert [i for i in range(1114, 1250) if not (fire[i] & 2048)] == [1215, 1240]
stars = route('stars')
relay = route('relay')
relay_secret = route('relay-secret')
canopy = route('canopy')
summit = route('summit')
tower = route('tower')
ascent = route('ascent')
tower_passage = route('tower-passage')
shell_passage = route('shell-passage')
assert shell_passage == route('shell-passage', '--course', '1-7')
assert shell_passage[:3070] == tower_passage[:3070]
shell_exit = dict(player='1000,496', coins='29', stomps='1', deaths='0', form='shell', bonus_lives='0',
                  final_course='1-7', final_area='3', final_view='0', cleared='1', checkpoint='1', star_mask='3',
                  pipes='1', doors='1', side_exits='1', goal_points='800', goal_one_up='0', seconds='0', time_bonus='20700')
assert check_course_result('shell-passage', shell_exit)[-2:] == ('0', '20700')
for field in shell_exit:
    try:
        check_course_result('shell-passage', dict(shell_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 1 Tower Blue Shell' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for shell-passage')

vault = route('vault')
spire = route('spire')
duel = route('duel')
ridge = route('ridge')
mini_pipe = route('mini-pipe')
ridge_stars = route('ridge-stars')
assert mini_pipe[:2491] == ridge_stars[:2491]
for name, keys, coins, stomps, form, checkpoint, mask, pipes, points, bonus in (
        ('mini-pipe', mini_pipe, '14', '1', 'mini', '1', '5', '2', '400', '15900'),
        ('ridge-stars', ridge_stars, '19', '2', 'super', '0', '7', '4', '8000', '15100')):
    assert keys == route(name, '--course', '1-4')
    result = dict(player='3816,480', coins=coins, stomps=stomps, deaths='0', form=form, bonus_lives='0',
                  final_course='1-4', final_area='1', final_view='0', cleared='1', checkpoint=checkpoint,
                  star_mask=mask, pipes=pipes, goal_points=points, seconds='0', time_bonus=bonus)
    assert check_course_result(name, result)[-2:] == ('0', bonus)
    for key in ('form', 'star_mask', 'pipes', 'checkpoint', 'time_bonus'):
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit as error:
            assert 'World 1-4' in str(error)
        else:
            raise AssertionError(f'Accepted incorrect {key} for {name}')
sky = route('sky')
sky_stars = route('sky-stars')
assert sky_stars == route('sky-stars', '--course', '1-5')
assert sky_stars[:1032] == sky[len(ridge):len(ridge)+1032]
assert sky_stars[2389:] == sky[len(ridge)+1490:-1]
result = dict(player='6376,752', coins='23', stomps='4', deaths='0', form='small', bonus_lives='0',
              final_course='1-5', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7',
              pipes='1', doors='0', side_exits='1', goal_points='1000', goal_one_up='0', seconds='0', time_bonus='16950')
assert check_course_result('sky-stars', result)[-2:] == ('0', '16950')
for field in result:
    try:
        check_course_result('sky-stars', dict(result, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for sky-stars')

castle = route('castle')
castle_stars = route('castle-stars')
bridge = route('bridge')
relay_stars = route('relay-stars')
assert len(relay_stars) == 7029 and relay_stars[:4087] == relay_secret[:4087]
assert relay_stars[4895:] == relay_secret[4550:-1]
opening_vine = route('opening-vine')
assert len(opening_vine) == 4060 and opening_vine[:1044] == stars[:1044]
assert opening_vine[2195:] == stars[1251:]
relay_bonus = route('relay-bonus')
assert len(relay_bonus) == 7674 and relay_bonus[:4881] == relay_stars[:4881]
assert relay_bonus[5672:] == relay_stars[5027:]
castle_stars_clear = route('castle-stars-clear')
assert castle_stars_clear == castle_stars + bridge[1988:-1]
for name, fields in (
        ('opening-vine', dict(result, player='4248,480', coins='40', stomps='5', final_course='1-1',
                              checkpoint='0', bonus_lives='1', form='fire', total_star_coins='3', pipes='2',
                              side_exits='2', goal_points='0', goal_one_up='1', time_bonus='16750')),
        ('relay-bonus', dict(secret, coins='60', stomps='1', form='super', checkpoint='1', doors='0', pipes='3',
                             star_mask='7', total_star_coins='6', time_bonus='16200')),
        ('relay-stars', dict(secret, coins='56', stomps='1', form='super', checkpoint='1', doors='0',
                             star_mask='7', total_star_coins='6', time_bonus='16400')),
        ('castle-stars-clear', dict(result, player='1288,464', coins='20', stomps='2', final_course='1-8',
                                    final_area='3', total_star_coins='3', pipes='2', doors='1', goal_points='0',
                                    time_bonus='21500'))):
    assert check_course_result(name, fields)[-2:] == ('0', fields['time_bonus'])
    for key in ('form', 'final_view', 'star_mask', 'total_star_coins', 'cleared', 'time_bonus'):
        try:
            check_course_result(name, dict(fields, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')
castle_clear = route('castle-clear')
desert = route('desert')
desert_stars = route('desert-stars')
assert desert_stars[:649] == desert[:649] and desert_stars[1234:] == desert[1210:]
result = dict(player='1016,496', coins='21', stomps='0', deaths='0', form='small', bonus_lives='0',
              cleared='1', final_course='2-1', final_area='2', pipes='1', total_star_coins='3', star_mask='7',
              goal_points='800', goal_one_up='0', checkpoint='1', seconds='0', time_bonus='13100', doors='0', final_view='0')
check_course_result('desert-stars', result)
for key in result:
    try:
        check_course_result('desert-stars', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for desert-stars')

dunes = route('dunes')
cloud = route('cloud')
cloud_run = route('cloud-run')
assert cloud_run == dunes + cloud and len(cloud_run) == 27637
chute = route('chute')
chute_run = route('chute-run')
assert chute_run == cloud_run + chute and len(chute_run) == 28644
sewer = route('sewer')
sewer_run = route('sewer-run')
assert sewer[:len(chute)] == chute and sewer_run == cloud_run + sewer and len(sewer_run) == 29747
flood = route('flood')
flood_run = route('flood-run')
assert flood[:len(sewer)] == sewer and flood_run == cloud_run + flood and len(flood_run) == 31061
drain = route('drain')
drain_secret = route('drain-secret')
assert len(drain_secret) == 4335 and drain_secret[:3080] == drain[:3080]
assert route('drain-secret', '--course', '2-3') == drain_secret
drain_run = route('drain-run')
assert drain[:len(flood)] == flood and drain_run == cloud_run + drain and len(drain_run) == 32942
mini_oasis = route('mini-oasis')
assert mini_oasis == route('mini-oasis', '--course', '2-4')
secret = dict(player='1656,1504', coins='0', stomps='1', deaths='0', form='mini', bonus_lives='0',
              final_course='2-4', final_area='1', final_view='1', cleared='1', checkpoint='0', star_mask='0',
              pipes='1', doors='0', side_exits='0', goal_points='800', goal_one_up='0', seconds='0', time_bonus='18750')
assert check_course_result('mini-oasis', secret)[-2:] == ('0', '18750')
for field in secret:
    try:
        check_course_result('mini-oasis', dict(secret, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 2-4 Mini' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for mini-oasis')
oasis = route('oasis')
oasis_stars = route('oasis-stars')
assert oasis_stars[:381] == oasis[:381] and oasis_stars[5067:] == oasis[2661:]
oasis_exit = dict(secret, player='4696,480', coins='4', stomps='4', form='small', final_view='0',
                  checkpoint='1', star_mask='7', pipes='2', goal_points='400', time_bonus='14550')
assert check_course_result('oasis-stars', oasis_exit)[-2:] == ('0', '14550')
for field in oasis_exit:
    try:
        check_course_result('oasis-stars', dict(oasis_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 2-4 three-coin' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for oasis-stars')
oasis_run = route('oasis-run')
assert oasis_run == drain_run + oasis and len(oasis_run) == 36324
wheels = route('wheels')
wheel_bonus = route('wheel-bonus')
assert wheel_bonus[:1690] == wheels[:1690]
assert wheel_bonus[4047:] == wheels[3152:4571]
wheels_run = route('wheels-run')
assert wheels_run == oasis_run + wheels and len(wheels_run) == 40899
blocks = route('blocks')
blocks_run = route('blocks-run')
assert blocks_run == wheels_run + blocks and len(blocks_run) == 43146
drift = route('drift')
drift_run = route('drift-run')
assert drift_run == blocks_run + drift and len(drift_run) == 51902
iron = route('iron')
iron_run = route('iron-run')
assert iron_run == drift_run + iron and len(iron_run) == 53503
barrage = route('barrage')
barrage_run = route('barrage-run')
assert barrage[:len(iron)] == iron and barrage_run == drift_run + barrage and len(barrage_run) == 54181
tomb = route('tomb')
tomb_run = route('tomb-run')
assert tomb[:len(barrage)] == barrage and tomb_run == drift_run + tomb and len(tomb_run) == 55540
shore = route('shore')
shore_run = route('shore-run')
shoal = route('shoal')
shoal_run = route('shoal-run')
jets = route('jets')
jets_run = route('jets-run')
coast = route('coast')
coast_run = route('coast-run')
fence = route('fence')
fence_run = route('fence-run')
dodge = route('dodge')
dodge_run = route('dodge-run')
doorway = route('doorway')
doorway_run = route('doorway-run')
loft = route('loft')
loft_run = route('loft-run')
tower3 = route('tower3')
tower3_run = route('tower3-run')
reef = route('reef')
reef_run = route('reef-run')
coral = route('coral')
coral_run = route('coral-run')
surge = route('surge')
surge_run = route('surge-run')
lagoon = route('lagoon')
lagoon_run = route('lagoon-run')
foyer = route('foyer')
foyer_run = route('foyer-run')
stairs = route('stairs')
stairs_run = route('stairs-run')
parlor = route('parlor')
parlor_run = route('parlor-run')
pumpkin = route('pumpkin')
pumpkin_run = route('pumpkin-run')
gallery = route('gallery')
gallery_run = route('gallery-run')
stairwell = route('stairwell')
stairwell_run = route('stairwell-run')
haunt = route('haunt')
haunt_run = route('haunt-run')
snow = route('snow')
snow_run = route('snow-run')
ice_gate = route('ice-gate')
assert len(ice_gate) == 1750 and route('ice-gate', '--course', '5-10') == ice_gate
shaft = route('shaft')
assert len(shaft) == 2786 and route('shaft', '--course', '5-8-2') == shaft
for start in ('5-8', '5-8-3'):
    result = subprocess.run([*player, '--print-inputs', '--route', 'shaft', '--course', start],
                            capture_output=True, text=True)
    assert result.returncode != 0 and 'World 5-8-2' in result.stderr
tower5 = route('tower5')
tower5_run = route('tower5-run')
glide = route('glide')
mini_glide = route('mini-glide')
assert mini_glide[:726] == glide[:726]
glide_run = route('glide-run')
manor = route('manor')
manor_secret = route('manor-secret')
assert len(manor_secret) == 5727 and route('manor-secret', '--course', '5-8') == manor_secret
assert manor_secret[:1111] == manor[:1111] and manor_secret[2117:3797] == shaft[:1680]
manor_stars = route('manor-stars')
assert len(manor_stars) == 7801 and route('manor-stars', '--course', '5-8') == manor_stars
assert manor_stars[:520] == manor[:520] and manor_stars[1677:1913] == manor[520:756]
assert manor_stars[3262:] == manor_secret[1188:]
result = dict(player='712,240', coins='22', stomps='2', deaths='0', form='small', bonus_lives='0',
              final_course='5-8', final_area='3', final_view='1', cleared='1', doors='2', star_mask='4',
              goal_points='400', time_bonus='14650')
for name, expected in (
        ('drain-secret', dict(player='1672,240', coins='22', stomps='0', deaths='0', form='small', bonus_lives='0',
                              final_course='2-3', final_area='1', final_view='2', cleared='1', checkpoint='1',
                              pipes='1', side_exits='2', star_mask='0', goal_points='800', time_bonus='21200')),
        ('skyway-secret', dict(player='5096,1248', coins='7', stomps='2', deaths='0', form='small', bonus_lives='0',
                               final_course='3-2', final_area='1', final_view='2', cleared='1', checkpoint='1',
                               pipes='2', side_exits='0', star_mask='2', goal_points='400', time_bonus='17950')),
        ('manor-secret', result),
        ('manor-stars', dict(result, coins='21', stomps='5', doors='4', star_mask='7', time_bonus='13000'))):
    check_course_result(name, expected)
    for key in expected:
        try:
            check_course_result(name, dict(expected, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')
manor_run = route('manor-run')
caps = route('caps')
caps_run = route('caps-run')
assert len(caps_run) == 114351 and caps_run == manor_run + caps[:-1]
petey = route('petey')
petey_run = route('petey-run')
assert len(petey) == 5890 and petey[:1750] == ice_gate
assert len(petey_run) == 120259 and petey_run[:114351] == caps_run
assert petey_run[114351 + 1768:] == petey[1750:]
cliff = route('cliff')
cliff_hang = route('cliff-hang')
mini_cliff = route('mini-cliff')
assert cliff_hang[:1684] == cliff[:1684] and mini_cliff[:1300] == cliff[:1300]
cliff_run = route('cliff-run')
assert len(cliff) == 2302 and len(cliff_run) == 122545
assert cliff_run[:120259] == petey_run
tide = route('tide')
tide_clouds = route('tide-clouds')
assert len(tide_clouds) == 8112 and tide_clouds[:1780] == tide[:1780]
assert tide_clouds[7211:] == tide[3740:]
cloud_exit = dict(player='2536,208', coins='30', stomps='0', deaths='0', form='small', bonus_lives='1',
                  final_course='6-2', final_area='1', final_view='2', cleared='1', checkpoint='1', star_mask='0',
                  total_star_coins='0', pipes='3', doors='0', side_exits='1', goal_points='1000', goal_one_up='0',
                  seconds='0', time_bonus='17350')
assert check_course_result('tide-clouds', cloud_exit)[-2:] == ('0', '17350')
for field in cloud_exit:
    try:
        check_course_result('tide-clouds', dict(cloud_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for tide-clouds')
tide_run = route('tide-run')
assert len(tide) == 4641 and len(tide_run) == 127212
assert tide_run[:122545] == cliff_run
tower6 = route('tower6')
tower6_run = route('tower6-run')
assert len(tower6) == 4097 and len(tower6_run) == 131747
assert tower6_run[:127212] == tide_run
forest = route('forest')
forest_run = route('forest-run')
assert len(forest) == 4141 and len(forest_run) == 135394
assert forest_run[:131747] == tower6_run
firebars = route('firebars')
firebars_run = route('firebars-run')
assert len(firebars) == 5572 and len(firebars_run) == 140100
assert firebars_run[:135394] == forest_run
lava_tower = route('lava-tower')
lava_tower_run = route('lava-tower-run')
assert len(lava_tower) == 6744 and len(lava_tower_run) == 147201
assert lava_tower_run[:140100] == firebars_run
assert lava_tower_run[140738:] == lava_tower[278:-3]
whirlpool = route('whirlpool')
whirlpool_run = route('whirlpool-run')
assert len(whirlpool) == 8357 and whirlpool_run == lava_tower_run + whirlpool
spin_cliffs = route('spin-cliffs')
spin_cliffs_run = route('spin-cliffs-run')
assert len(spin_cliffs) == 6157 and spin_cliffs_run == whirlpool_run + spin_cliffs
tank_castle = route('tank-castle')
tank_castle_run = route('tank-castle-run')
assert len(tank_castle) == 5615 and tank_castle_run == spin_cliffs_run + tank_castle
graveyard = route('graveyard')
graveyard_run = route('graveyard-run')
assert len(graveyard) == 1982 and graveyard_run == tank_castle_run + graveyard
cistern = route('cistern')
mini_cistern = route('mini-cistern')
cistern_stars = route('cistern-stars')
assert cistern_stars[:2898] == cistern[:2898] and cistern_stars[3092:3308] == cistern[3086:3302]
assert cistern_stars[3725:4461] == mini_cistern[3429:4165] and cistern_stars[4461:] == mini_cistern[4164:]
assert mini_cistern[:1557] == cistern[:1557] and mini_cistern[3199:3429] == cistern[3302:3532]
cistern_run = route('cistern-run')
assert len(cistern) == 5492 and cistern_run == graveyard_run + cistern
crusher = route('crusher-tower')
crusher_stars = route('crusher-stars')
assert len(crusher_stars) == 6722 and crusher_stars == route('crusher-stars', '--course', '8-9')
assert crusher_stars[:194] == crusher[:194] and crusher_stars[4901:] == crusher[4353:-4]
crusher_run = route('crusher-tower-run')
assert len(crusher) == 6178 and crusher_run == cistern_run + crusher
moray = route('moray')
moray_stars = route('moray-stars')
assert moray_stars == route('moray-stars', '--course', '8-3')
assert moray_stars[:4138] == moray[:4138] and moray_stars[6390:] == moray[6007:]
moray_run = route('moray-run')
assert len(moray) == 6854 and moray_run == crusher_run + moray
scuttle = route('scuttle')
mini_scuttle = route('mini-scuttle')
assert len(mini_scuttle) == 4146 and mini_scuttle[:1810] == scuttle[:1810]
maze_exit = dict(player='4472,752', coins='25', stomps='4', deaths='0', form='mini', bonus_lives='0',
                 final_course='8-4', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7',
                 total_star_coins='3', pipes='2', doors='0', side_exits='0', goal_points='100', goal_one_up='0',
                 seconds='0', time_bonus='11300')
assert check_course_result('mini-scuttle', maze_exit)[-2:] == ('0', '11300')
for field in maze_exit:
    try:
        check_course_result('mini-scuttle', dict(maze_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for mini-scuttle')
for options in (['--mini-reserve', '--shell-reserve'], ['--mini-reserve', '--headless'],
                ['--mini-reserve', '--route', 'mini-scuttle']):
    result = subprocess.run([*player, '--rom', 'unused.nds', '--play', *options], capture_output=True, text=True)
    assert result.returncode and 'reserve' in result.stderr.lower(), options
scuttle_run = route('scuttle-run')
assert len(scuttle) == 2436 and scuttle_run == moray_run + scuttle
dry_castle = route('dry-castle')
dry_stars = route('dry-stars')
assert len(dry_stars) == 5468 and dry_stars == route('dry-stars', '--course', '8-11')
assert dry_stars[929:1673] == dry_castle[667:1411] and dry_stars[2932:] == dry_castle[1825:]
dry_castle_run = route('dry-castle-run')
assert len(dry_castle) == 4361 and dry_castle_run == scuttle_run + dry_castle
balance = route('balance')
balance_toss = route('balance-toss')
assert len(balance_toss) == len(balance)
assert [(i, a ^ b) for i, (a, b) in enumerate(zip(balance, balance_toss)) if a != b] == [
    (1059, 2048), (1076, 2048)]
balance_run = route('balance-run')
assert len(balance) == 2370 and balance_run == dry_castle_run + balance
volcano = route('volcano')
volcano_run = route('volcano-run')
assert len(volcano) == 3798 and volcano_run == balance_run + volcano
brigade = route('brigade')
brigade_run = route('brigade-run')
assert len(brigade) == 3618 and brigade_run[:-len(brigade)] == volcano_run
# The linked start reaches both shells earlier. Verify every Run
# change and the two Right corrections on the standalone landing.
assert [(i, a ^ b) for i, (a, b) in enumerate(zip(brigade, brigade_run[-len(brigade):])) if a != b] == [
    (318, 2048), (350, 2048), (628, 2048), (646, 2048), (647, 2048), (649, 16), (657, 16)]
eruption = route('eruption')
mini_eruption = route('mini-eruption')
assert mini_eruption[:1375] == eruption[:1375] and len(mini_eruption) == 5405
eruption_exit = dict(maze_exit, player='3880,464', coins='21', stomps='2', final_course='8-8',
                     time_bonus='14900', goal_points='800')
assert check_course_result('mini-eruption', eruption_exit)[-2:] == ('0', '14900')
for field in eruption_exit:
    try:
        check_course_result('mini-eruption', dict(eruption_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for mini-eruption')
eruption_run = route('eruption-run')
assert len(eruption) == 3360 and eruption_run == brigade_run + eruption
mirror = route('mirror')
burner = route('burner')
assert burner[:len(mirror)] == mirror
maze = route('maze')
assert maze[:len(burner)] == burner
snake = route('snake')
snake_run = route('snake-run')
assert len(snake) == 9086 and snake_run == eruption_run + snake
pulse_caps_stars = route('pulse-caps-stars')
assert pulse_caps_stars == route('pulse-caps-stars', '--course', '5-5')
result = dict(player='3384,480', coins='22', stomps='1', deaths='0', form='small', bonus_lives='0',
              final_course='5-5', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='0', side_exits='2')
check_course_result('pulse-caps-stars', result)
for key in result:
    try:
        check_course_result('pulse-caps-stars', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for pulse-caps-stars')

brick_run = route('brick-run')
assert brick_run == route('brick-run', '--course', '5-7')
result = dict(player='1384,784', coins='5', stomps='1', deaths='0', form='small', bonus_lives='0',
              final_course='5-7', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='0', pipes='2', side_exits='0')
check_course_result('brick-run', result)
for key in result:
    try:
        check_course_result('brick-run', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for brick-run')

sand_spin = route('sand-spin')
assert sand_spin == route('sand-spin', '--course', '6-7')
result = dict(player='792,1232', coins='20', stomps='1', deaths='0', form='small', bonus_lives='0',
              final_course='6-7', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='1', pipes='1', side_exits='0')
check_course_result('sand-spin', result)
for key in result:
    try:
        check_course_result('sand-spin', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sand-spin')

cloud_stars = route('cloud-stars')
assert cloud_stars == route('cloud-stars', '--course', '2-2')
result = dict(player='5048,944', coins='43', stomps='0', deaths='0', form='fire', bonus_lives='0',
              final_course='2-2', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='2', side_exits='0')
check_course_result('cloud-stars', result)
for key in result:
    try:
        check_course_result('cloud-stars', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for cloud-stars')

sand_stars = route('sand-stars')
assert sand_stars == route('sand-stars', '--course', '6-7')
result = dict(player='792,1232', coins='22', stomps='1', deaths='0', form='small', bonus_lives='0',
              final_course='6-7', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='7', pipes='4', side_exits='1')
check_course_result('sand-stars', result)
for key in result:
    try:
        check_course_result('sand-stars', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sand-stars')

swing_path = route('swing-path')
assert swing_path == route('swing-path', '--course', '6-8')
result = dict(player='7368,752', coins='59', stomps='4', deaths='0', form='small', bonus_lives='0',
              final_course='6-8', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='0', pipes='0', side_exits='0')
check_course_result('swing-path', result)
for key in result:
    try:
        check_course_result('swing-path', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for swing-path')

swing_stars = route('swing-stars')
assert swing_stars == route('swing-stars', '--course', '6-8')
assert swing_stars[:901] == swing_path[:901]
assert swing_stars[1176:1692] == swing_path[1001:1517]
assert swing_stars[2151:3290] == swing_path[1517:2656]
assert swing_stars[3920:] == swing_path[3060:]
result = dict(player='7368,752', coins='59', stomps='5', deaths='0', form='small', bonus_lives='0',
              final_course='6-8', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='0', side_exits='0')
check_course_result('swing-stars', result)
for key in result:
    try:
        check_course_result('swing-stars', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for swing-stars')

swamp_ride = route('swamp-ride')
assert swamp_ride == route('swamp-ride', '--course', '4-1')
result = dict(player='4584,736', coins='7', stomps='7', deaths='0', form='small', bonus_lives='0',
              final_course='4-1', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='0', side_exits='0')
check_course_result('swamp-ride', result)
for key in result:
    try:
        check_course_result('swamp-ride', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for swamp-ride')

swamp_secret = route('swamp-secret')
assert swamp_secret == route('swamp-secret', '--course', '4-1')
assert swamp_secret[:2038] == swamp_ride[:2038]
vine_exit = dict(player='4392,240', coins='6', stomps='5', deaths='0', form='small', bonus_lives='0',
                 final_course='4-1', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='3',
                 pipes='1', doors='0', side_exits='0', goal_points='800', goal_one_up='0', seconds='0', time_bonus='12200')
assert check_course_result('swamp-secret', vine_exit)[-2:] == ('0', '12200')
for field in vine_exit:
    try:
        check_course_result('swamp-secret', dict(vine_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 4-1 secret' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for swamp-secret')


cloud_climb = route('cloud-climb')
assert cloud_climb == route('cloud-climb', '--course', '4-2')
result = dict(player='5096,736', coins='29', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='4-2', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='1', side_exits='1')
check_course_result('cloud-climb', result)
for key in result:
    try:
        check_course_result('cloud-climb', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for cloud-climb')

eel_crossing = route('eel-crossing')
assert eel_crossing == route('eel-crossing', '--course', '4-3')
result = dict(player='680,240', coins='26', stomps='1', deaths='0', form='small', bonus_lives='1',
              final_course='4-3', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='7', pipes='4', side_exits='0')
check_course_result('eel-crossing', result)
for key in result:
    try:
        check_course_result('eel-crossing', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for eel-crossing')

wiggler_trail = route('wiggler-trail')
assert wiggler_trail == route('wiggler-trail', '--course', '4-4')
result = dict(player='4472,752', coins='21', stomps='15', deaths='0', form='small', bonus_lives='0',
              final_course='4-4', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='7', pipes='1', side_exits='0')
check_course_result('wiggler-trail', result)
for key in result:
    try:
        check_course_result('wiggler-trail', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for wiggler-trail')

bomb_bridges = route('bomb-bridges')
assert bomb_bridges == route('bomb-bridges', '--course', '4-5')
result = dict(player='648,736', coins='1', stomps='2', deaths='0', form='small', bonus_lives='0',
              final_course='4-5', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='0', pipes='2', side_exits='0')
check_course_result('bomb-bridges', result)
for key in result:
    try:
        check_course_result('bomb-bridges', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for bomb-bridges')

deep_swamp = route('deep-swamp')
assert deep_swamp == route('deep-swamp', '--course', '4-6')
result = dict(player='1560,240', coins='27', stomps='4', deaths='0', form='small', bonus_lives='0',
              final_course='4-6', final_area='2', final_view='1', cleared='1', checkpoint='1', star_mask='7', pipes='3', side_exits='0')
check_course_result('deep-swamp', result)
for key in result:
    try:
        check_course_result('deep-swamp', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for deep-swamp')

sky_vine = route('sky-vine')
sky_secret = route('sky-vine-secret')
for name, inputs, position, stomps, view, coin_mask, transfers in (
        ('sky-vine', sky_vine, '4376,992', '6', '0', '7', '2'),
        ('sky-vine-secret', sky_secret, '5608,992', '4', '3', '1', '1')):
    assert inputs == route(name, '--course', '7-6')
    result = dict(player=position, coins='0', stomps=stomps, deaths='0', form='small', bonus_lives='0',
                  final_course='7-6', final_area='1', final_view=view, cleared='1', checkpoint='1',
                  star_mask=coin_mask, pipes=transfers, side_exits=transfers)
    check_course_result(name, result)
    for key in result:
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

vine_wheels = route('vine-wheels')
assert vine_wheels == route('vine-wheels', '--course', '4-7')
result = dict(player='4328,1264', coins='34', stomps='5', deaths='0', form='small', bonus_lives='0',
              final_course='4-7', final_area='1', final_view='2', cleared='1', checkpoint='1', star_mask='7', pipes='5', side_exits='0')
check_course_result('vine-wheels', result)
for key in result:
    try:
        check_course_result('vine-wheels', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for vine-wheels')

bomb_battery = route('bomb-battery')
battery_secret = route('bomb-battery-secret')
mini_battery = route('mini-battery')
mega_battery = route('mega-battery')
assert mega_battery[:1800] == mini_battery[:1800] and len(mega_battery) == 4930
assert mega_battery == route('mega-battery', '--course', '7-5')
assert mega_battery[3439:] == bomb_battery[1060:1780] + bomb_battery[1740:]
assert mini_battery[:938] == bomb_battery[:938] and len(mini_battery) == 3688
assert mini_battery == route('mini-battery', '--course', '7-5')
mini_exit = dict(maze_exit, player='5128,496', coins='18', stomps='6', final_course='7-5',
                 checkpoint='0', star_mask='5', total_star_coins='2', time_bonus='16850')
assert check_course_result('mini-battery', mini_exit)[-2:] == ('0', '16850')
mega_exit = dict(mini_exit, coins='21', stomps='9', form='small', star_mask='7', total_star_coins='3',
                 goal_points='200', time_bonus='15450')
assert check_course_result('mega-battery', mega_exit)[-2:] == ('0', '15450')
for field in mega_exit:
    try:
        check_course_result('mega-battery', dict(mega_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for mega-battery')
for field in mini_exit:
    try:
        check_course_result('mini-battery', dict(mini_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for mini-battery')

for name, inputs, position, collected, stomps, view, transfers in (
        ('bomb-battery', bomb_battery, '5128,496', '23', '10', '0', '0'),
        ('bomb-battery-secret', battery_secret, '840,1008', '38', '15', '1', '2')):
    assert inputs == route(name, '--course', '7-5')
    result = dict(player=position, coins=collected, stomps=stomps, deaths='0', form='small', bonus_lives='0',
                  final_course='7-5', final_area='1', final_view=view, cleared='1', checkpoint='1',
                  star_mask='5', pipes=transfers, side_exits='0')
    check_course_result(name, result)
    for key in result:
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

lagoon_stars = route('lagoon-stars')
bomb_passage = route('bomb-passage')
bomb_stars = route('bomb-stars')
assert bomb_stars[:1250] == bomb_bridges[:1250] and bomb_stars[3298:] == bomb_passage[2241:]
assert lagoon_stars[:3450] == lagoon[:3450] and lagoon_stars[6303:] == lagoon[4195:]
assert bomb_passage[:1922] == bomb_bridges[:1922] and bomb_passage[4327:] == bomb_bridges[2351:]
for name, course, position, coins, stomps, view, mask, count, points, bonus in (
        ('lagoon-stars', '3-3', '760,224', '50', '0', '1', '7', '3', '200', '18850'),
        ('bomb-stars', '4-5', '648,736', '1', '5', '0', '7', '3', '800', '14650'),
        ('bomb-passage', '4-5', '648,736', '1', '4', '0', '4', '1', '800', '15850')):
    result = dict(player=position, coins=coins, stomps=stomps, deaths='0', form='small', bonus_lives='0',
                  final_course=course, final_area='1', final_view=view, cleared='1', checkpoint='1',
                  star_mask=mask, total_star_coins=count, pipes='4', doors='0', side_exits='0',
                  goal_points=points, goal_one_up='0', seconds='0', time_bonus=bonus)
    assert check_course_result(name, result)[-1] == bonus
    for field in result:
        try:
            check_course_result(name, dict(result, **{field: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {field} for {name}')

stone_tower = route('stone-tower')
assert stone_tower == route('stone-tower', '--course', '7-10')
result = dict(player='416,464', coins='5', stomps='3', deaths='0', form='small', bonus_lives='0',
              final_course='7-10', final_area='2', final_view='0', cleared='1', checkpoint='1',
              star_mask='7', pipes='1', doors='3', side_exits='0', time_bonus='19450')
check_course_result('stone-tower', result)
for key in result:
    try:
        check_course_result('stone-tower', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for stone-tower')

turntable_house = route('turntable-house')
assert turntable_house == route('turntable-house', '--course', '4-8')
result = dict(player='1576,224', coins='15', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='4-8', final_area='3', final_view='0', cleared='1', checkpoint='0',
              star_mask='2', pipes='2', doors='2', side_exits='0', time_bonus='15300')
ghost_return = route('ghost-return')
assert ghost_return == route('ghost-return', '--course', '4-8')
assert ghost_return[:288] == turntable_house[:288] and ghost_return[1112:] == turntable_house[356:]
check_course_result('ghost-return', dict(result, doors='4', time_bonus='15150'))
ghost_switch = route('ghost-switch')
assert ghost_switch == route('ghost-switch', '--course', '4-8')
assert ghost_switch[:636] == ghost_return[:636] and ghost_switch[1466:] == ghost_return[718:]
check_course_result('ghost-switch', dict(result, doors='4', time_bonus='14350'))
for wrong in (result, dict(result, doors='4', time_bonus='15150'), dict(result, time_bonus='14350')):
    try:
        check_course_result('ghost-switch', wrong)
    except SystemExit:
        continue
    raise AssertionError('Accepted an incorrect hanging block detour')
try:
    check_course_result('ghost-return', result)
except SystemExit:
    pass
else:
    raise AssertionError('Accepted an omitted Ghost House round trip')
check_course_result('turntable-house', result)
for key in result:
    try:
        check_course_result('turntable-house', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for turntable-house')

mini_haunt = route('mini-haunt')
assert mini_haunt == route('mini-haunt', '--course', '4-8')
haunt_exit = dict(player='744,224', coins='7', stomps='0', deaths='0', form='mini', bonus_lives='1',
                  final_course='4-8', final_area='3', final_view='1', cleared='1', checkpoint='0', star_mask='6',
                  pipes='1', doors='2', side_exits='0', goal_points='0', goal_one_up='1', seconds='0', time_bonus='15150')
assert check_course_result('mini-haunt', haunt_exit)[-2:] == ('0', '15150')
for field in haunt_exit:
    try:
        check_course_result('mini-haunt', dict(haunt_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 4 Ghost House Mini' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for mini-haunt')

ghost_stars = route('ghost-stars')
assert ghost_stars == route('ghost-stars', '--course', '4-8')
assert ghost_stars[:708] == ghost_switch[:708]
assert ghost_stars[1170:1682] == ghost_return[718:1230]
assert ghost_stars[2700:] == mini_haunt[615:]
star_exit = dict(haunt_exit, coins='15', doors='4', star_mask='7', time_bonus='13500')
assert check_course_result('ghost-stars', star_exit)[-2:] == ('0', '13500')
for field in star_exit:
    try:
        check_course_result('ghost-stars', dict(star_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 4 Ghost House three-coin clear' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for ghost-stars')


frame_tower = route('frame-tower')
assert frame_tower == route('frame-tower', '--course', '4-9')
result = dict(player='445,432', coins='9', stomps='4', deaths='0', form='small', bonus_lives='0',
              final_course='4-9', final_area='2', final_view='0', cleared='1', checkpoint='1',
              star_mask='1', pipes='0', doors='2', side_exits='0', time_bonus='21950')
check_course_result('frame-tower', result)
for key in result:
    try:
        check_course_result('frame-tower', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for frame-tower')

swing_castle = route('swing-castle')
assert swing_castle == route('swing-castle', '--course', '4-10')
result = dict(player='900,448', coins='9', stomps='4', deaths='0', form='small', bonus_lives='0',
              final_course='4-10', final_area='2', final_view='0', cleared='1', checkpoint='1',
              star_mask='0', pipes='0', doors='1', side_exits='0', time_bonus='21300')
check_course_result('swing-castle', result)
for key in result:
    try:
        check_course_result('swing-castle', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for swing-castle')

thunder_castle = route('thunder-castle')
assert thunder_castle == route('thunder-castle', '--course', '7-11')
result = dict(player='1173,224', coins='11', stomps='3', deaths='0', form='small', bonus_lives='0',
              final_course='7-11', final_area='2', final_view='0', cleared='1', checkpoint='1',
              star_mask='7', pipes='0', doors='1', side_exits='0', time_bonus='16250')
check_course_result('thunder-castle', result)
for key in result:
    try:
        check_course_result('thunder-castle', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for thunder-castle')

finger_house = route('finger-house')
finger_secret = route('finger-house-secret')
assert finger_house[:1493] == finger_secret[:1493]
finger_dip = route('finger-dip')
assert finger_dip[:226] == finger_house[:226] and finger_dip[2011:] == finger_house[419:]
finger_stars = route('finger-stars')
assert finger_stars[:1751] == finger_dip[:1751] and finger_stars[4413:] == finger_house[419:]
for name, replay, coins, mask, doors, bonus in [
        ('finger-house', finger_house, 8, 4, 3, 17550),
        ('finger-house-secret', finger_secret, 1, 0, 3, 18050),
        ('finger-dip', finger_dip, 14, 6, 5, 16150),
        ('finger-stars', finger_stars, 22, 7, 11, 14700)]:
    secret = name == 'finger-house-secret'
    assert replay == route(name, '--course', '7-9')
    result = dict(player='1992,224' if secret else '728,224', coins=str(coins), stomps='0', deaths='0',
                  form='small', bonus_lives='0', final_course='7-9', final_area='3', final_view='1' if secret else '0',
                  cleared='1', checkpoint='0', star_mask=str(mask), pipes='0', doors=str(doors), side_exits='0',
                  time_bonus=str(bonus))
    check_course_result(name, result)
    for key in result:
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

sky_pipes = route('sky-pipes')
assert sky_pipes == route('sky-pipes', '--course', '7-8')
result = dict(player='1048,240', coins='21', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='7-8', final_area='1', final_view='1', cleared='1', checkpoint='1',
              star_mask='3', pipes='10', doors='0', side_exits='0', time_bonus='21800')
check_course_result('sky-pipes', result)
for key in result:
    try:
        check_course_result('sky-pipes', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sky-pipes')

wave_ride = route('wave-ride')
assert wave_ride == route('wave-ride', '--course', '7-3')
result = dict(player='1256,240', coins='10', stomps='12', deaths='0', form='small', bonus_lives='0',
              final_course='7-3', final_area='1', final_view='1', cleared='1', checkpoint='0',
              star_mask='3', pipes='2', doors='0', side_exits='0', time_bonus='8600')
check_course_result('wave-ride', result)
for key in result:
    try:
        check_course_result('wave-ride', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for wave-ride')

steer = route('steer')
assert steer == route('steer', '--course', '7-2')
result = dict(player='1256,496', coins='9', stomps='5', deaths='0', form='small', bonus_lives='0',
              final_course='7-2', final_area='1', final_view='1', cleared='1', checkpoint='1',
              star_mask='4', pipes='2', doors='0', side_exits='0', time_bonus='9600')
check_course_result('steer', result)
for key in result:
    try:
        check_course_result('steer', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for steer')

steer_stars = route('steer-stars')
assert steer_stars == route('steer-stars', '--course', '7-2')
assert steer_stars[:2700] == steer[:2700] and steer_stars[9758:] == steer[9567:]
lift_exit = dict(result, coins='15', stomps='7', form='shell', star_mask='7', time_bonus='9400')
check_course_result('steer-stars', lift_exit)
for key in lift_exit:
    try:
        check_course_result('steer-stars', dict(lift_exit, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for steer-stars')

cloud_rails = route('cloud-rails')
cloud_bonus = route('cloud-rails-bonus')
for name, inputs, coins, checkpoint, mask, pipes, bonus in (
        ('cloud-rails', cloud_rails, '8', '1', '5', '2', '14250'),
        ('cloud-rails-bonus', cloud_bonus, '10', '0', '3', '3', '14900')):
    assert inputs == route(name, '--course', '7-1')
    result = dict(player='3064,1248', coins=coins, stomps='1', deaths='0', form='small', bonus_lives='0',
                  final_course='7-1', final_area='1', final_view='2', cleared='1', checkpoint=checkpoint,
                  star_mask=mask, pipes=pipes, doors='0', side_exits='0', time_bonus=bonus)
    check_course_result(name, result)
    for key in result:
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

sky_rails = route('sky-rails')
assert sky_rails == route('sky-rails', '--course', '7-7')
result = dict(player='2376,208', coins='28', stomps='3', deaths='0', form='small', bonus_lives='0',
              final_course='7-7', final_area='1', final_view='0', cleared='1', checkpoint='1',
              star_mask='7', pipes='0', doors='0', side_exits='0', time_bonus='11000')
check_course_result('sky-rails', result)
for key in result:
    try:
        check_course_result('sky-rails', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sky-rails')

mini_sky = route('mini-sky')
assert mini_sky == route('mini-sky', '--course', '7-4')
sky_exit = dict(player='2088,2288', coins='6', stomps='0', deaths='0', form='mini', bonus_lives='0',
                final_course='7-4', final_area='1', final_view='2', cleared='1', checkpoint='1', star_mask='7',
                pipes='1', doors='0', side_exits='0', goal_points='1000', goal_one_up='0', seconds='0', time_bonus='16050')
assert check_course_result('mini-sky', sky_exit)[-2:] == ('0', '16050')
for field in sky_exit:
    try:
        check_course_result('mini-sky', dict(sky_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 7-4 Mini' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for mini-sky')


sky_spin = route('sky-spin')
assert sky_spin == route('sky-spin', '--course', '7-4')
result = dict(player='2136,560', coins='17', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='7-4', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='7', pipes='1', side_exits='0')
check_course_result('sky-spin', result)
for key in result:
    try:
        check_course_result('sky-spin', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sky-spin')

sky_bonus = route('sky-bonus')
assert sky_bonus == route('sky-bonus', '--course', '7-4')
result.update(coins='40', form='super', bonus_lives='2', pipes='3', doors='0', goal_points='800', time_bonus='12400')
check_course_result('sky-bonus', result)
for key in result:
    try:
        check_course_result('sky-bonus', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sky-bonus')

pulse_caps = route('pulse-caps')
assert pulse_caps == route('pulse-caps', '--course', '5-5')
result = dict(player='3384,480', coins='10', stomps='1', deaths='0', form='small', bonus_lives='0',
              final_course='5-5', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='5', pipes='0')
check_course_result('pulse-caps', result)
for key in result:
    try:
        check_course_result('pulse-caps', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for pulse-caps')

ice_fields = route('ice-fields')
assert ice_fields == route('ice-fields', '--course', '5-6')
ice_shell = route('ice-shell')
assert ice_shell == route('ice-shell', '--course', '5-6')
assert ice_shell[:2938] == ice_fields[:2938]
ice_exit = dict(player='1000,1008', coins='13', stomps='7', deaths='0', form='shell', bonus_lives='0',
                final_course='5-6', final_area='1', final_view='1', cleared='1', checkpoint='1', star_mask='7',
                pipes='1', doors='0', side_exits='0', goal_points='800', goal_one_up='0', seconds='0', time_bonus='15550')
assert check_course_result('ice-shell', ice_exit)[-2:] == ('0', '15550')
for field in ice_exit:
    try:
        check_course_result('ice-shell', dict(ice_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 5-B Blue Shell' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for ice-shell')

result = dict(player='4328,448', coins='13', stomps='7', deaths='0', form='small', bonus_lives='0',
              final_course='5-6', final_area='1', final_view='0', cleared='1', checkpoint='1', star_mask='7', pipes='0')
check_course_result('ice-fields', result)
for key in result:
    try:
        check_course_result('ice-fields', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for ice-fields')

spin_river = route('spin-river')
spin_river_secret = route('spin-river-secret')
for name, replay, position, stomps, area, mask, pipes in (
        ('spin-river', spin_river, '1448,480', '1', '2', '3', '1'),
        ('spin-river-secret', spin_river_secret, '840,496', '2', '3', '7', '2')):
    assert replay == route(name, '--course', '2-7')
    result = dict(player=position, coins='8', stomps=stomps, deaths='0', form='small', bonus_lives='0',
                  final_course='2-7', final_area=area, cleared='1', checkpoint='1', star_mask=mask, pipes=pipes)
    check_course_result(name, result)
    for key in result:
        try:
            check_course_result(name, dict(result, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

sharks = route('sharks')
assert sharks == route('sharks', '--course', '1-6')
result = dict(player='744,224', coins='9', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='1-6', final_area='1', cleared='1', checkpoint='1', star_mask='7', pipes='4')
check_course_result('sharks', result)
for key in result:
    try:
        check_course_result('sharks', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for sharks')

shark_shell = route('shark-shell')
assert shark_shell == route('shark-shell', '--course', '1-6')
assert shark_shell[:2800] == sharks[:2800]
result.update(coins='8', form='shell', final_view='1', doors='0', side_exits='0',
              goal_points='400', goal_one_up='0', seconds='0', time_bonus='9350')
assert check_course_result('shark-shell', result)[-2:] == ('0', '9350')
for key in result:
    try:
        check_course_result('shark-shell', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for shark-shell')

striders = route('striders')
assert striders == route('striders', '--course', '3-4')
cliff_exit = dict(maze_exit, player='4296,480', final_course='6-1', coins='12', stomps='2', star_mask='0',
                  total_star_coins='0', goal_points='400', time_bonus='12300')
hang_exit = dict(cliff_exit, coins='10', stomps='3', form='small', star_mask='4', total_star_coins='1',
                 goal_points='100', pipes='0', time_bonus='12850')
glide_exit = dict(maze_exit, player='4584,1008', coins='9', stomps='5', final_course='5-3', checkpoint='0',
                  star_mask='5', total_star_coins='2', time_bonus='11700')
cistern_exit = dict(maze_exit, player='536,224', coins='13', stomps='0', final_course='8-2', final_view='1',
                    star_mask='6', total_star_coins='2', pipes='7', goal_points='200', time_bonus='9950')
cistern_star_exit = dict(cistern_exit, coins='12', star_mask='7', total_star_coins='3', pipes='6', time_bonus='9400')
for name, result in (('cistern-stars', cistern_star_exit), ('mini-cliff', cliff_exit), ('cliff-hang', hang_exit),
                     ('mini-glide', glide_exit), ('mini-cistern', cistern_exit)):
    assert check_course_result(name, result)[-2:] == ('0', result['time_bonus'])
    for field in result:
        try:
            check_course_result(name, dict(result, **{field: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {field} for {name}')

mini_striders = route('mini-striders')
assert mini_striders[:1060] == striders[:1060] and mini_striders[1883:2110] == striders[1413:1640]
strider_exit = dict(maze_exit, player='792,224', coins='20', stomps='9', final_course='3-4', final_area='2',
                    pipes='6', time_bonus='15700')
assert check_course_result('mini-striders', strider_exit)[-2:] == ('0', '15700')
for field in strider_exit:
    try:
        check_course_result('mini-striders', dict(strider_exit, **{field: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {field} for mini-striders')
result = dict(player='792,224', coins='15', stomps='9', deaths='0', form='small', bonus_lives='0',
              final_course='3-4', final_area='2', cleared='1', checkpoint='1', star_mask='2', pipes='4')
check_course_result('striders', result)
for key in result:
    try:
        check_course_result('striders', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for striders')

jumping_fish = route('jumping-fish')
assert jumping_fish == route('jumping-fish', '--course', '3-6')
result = dict(player='1048,320', coins='16', stomps='6', deaths='0', form='small', bonus_lives='0',
              final_course='3-6', final_area='2', cleared='1', checkpoint='1', star_mask='7', pipes='1')
check_course_result('jumping-fish', result)
for key in result:
    try:
        check_course_result('jumping-fish', dict(result, **{key: 'wrong'}))
    except SystemExit:
        continue
    raise AssertionError(f'Accepted incorrect {key} for jumping-fish')

pipe_maze = route('pipe-maze')
assert pipe_maze == route('pipe-maze', '--course', '3-5')
result = dict(player='3352,480', coins='3', stomps='0', deaths='0', form='small', bonus_lives='0',
              final_course='3-5', final_area='1', cleared='1', checkpoint='1', star_mask='0', pipes='0')
pipe_stars = route('pipe-stars')
assert pipe_stars == route('pipe-stars', '--course', '3-5')
assert pipe_stars[:792] == pipe_maze[:792]
for name, expected in [('pipe-maze', result), ('pipe-stars', dict(result, star_mask='7', pipes='4'))]:
    check_course_result(name, expected)
    for key in expected:
        try:
            check_course_result(name, dict(expected, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

warp = route('warp-1')
spare_warp = route('warp-6')
assert len(spare_warp) == 786 and spare_warp[225:228] == [1887] * 3
for world, slot, target in [(1, 9, 5), (2, 10, 5), (3, 10, 6), (4, 11, 7), (5, 11, 8), (6, 12, 8)]:
    name = f'warp-{world}'
    assert route(name, '--course', f'{world}-{slot}') == (spare_warp if world == 6 else warp)
    result = dict(player='659,236', coins='0', stomps='0', deaths='0', form='small', bonus_lives='0',
                  final_course=f'{world}-{slot}', cleared='1', warp_world=str(target))
    check_course_result(name, result)
    for key in ('cleared', 'warp_world', 'final_course'):
        try:
            check_course_result(name, dict(result, **{key: '0'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')

rescue = route('rescue')
castle_stairs = route('castle-stairs')
assert castle_stairs == route('castle-stairs', '--course', '8-12')
assert castle_stairs[:5722] == rescue[:5722] and castle_stairs[6188:] == rescue[6494:]
rescue_run = route('rescue-run')
assert rescue[:len(maze)] == maze and rescue_run == snake_run + rescue
yard_stars = route('graveyard-stars')
yard_stars_run = route('graveyard-stars-run')
assert yard_stars[:600] == graveyard[:600] and yard_stars_run == tank_castle_run + yard_stars
assert tower6_run[127212 + 3129:127212 + 3938] == tower6[2687:3496]
assert len(manor_run) == 105504 and manor_run[:len(glide_run)] == glide_run
assert manor_run[len(glide_run):len(glide_run) + 520] == manor[:520]
assert manor_run[len(glide_run) + 1780:] == manor[1780:-1]
frost = route('frost')
frost_secret = route('frost-secret')
assert frost_secret == route('frost-secret', '--course', '5-2')
assert frost_secret[:1213] == frost[:1213]
assert frost_secret[2575:2950] == frost[1597:1972]
ice_exit = dict(player='1656,992', coins='2', stomps='2', deaths='0', form='small', bonus_lives='0',
                final_course='5-2', final_area='1', final_view='2', cleared='1', checkpoint='1', star_mask='6',
                pipes='4', doors='0', side_exits='0', goal_points='800', goal_one_up='0', seconds='0', time_bonus='17150')
assert check_course_result('frost-secret', ice_exit)[-2:] == ('0', '17150')
for field in ice_exit:
    try:
        check_course_result('frost-secret', dict(ice_exit, **{field: 'wrong'}))
    except SystemExit as error:
        assert 'World 5-2 secret' in str(error)
    else:
        raise AssertionError(f'Accepted incorrect {field} for frost-secret')
frost_run = route('frost-run')
skipper = route('skipper')
skipper_run = route('skipper-run')
castle_gate = route('castle-gate')
castle_gate_run = route('castle-gate-run')
whomps = route('whomps')
whomps_run = route('whomps-run')
skewers = route('skewers')
skewer_run = route('skewers-run')
shortcut = route('shortcut')
shortcut_run = route('shortcut-run')
skyway = route('skyway')
tower_stars = route('tower3-stars')
assert tower_stars[:291] == tower3[:291] and tower_stars == route('tower3-stars', '--course', '3-8')
coast_stars = route('coast-stars')
skyway_stars = route('skyway-stars')
assert coast_stars[:2292] == coast[:2292] and coast_stars == route('coast-stars', '--course', '3-1')
assert skyway_stars[:750] == skyway[:750] and skyway_stars == route('skyway-stars', '--course', '3-2')
for name, fields in (
        ('crusher-stars', dict(player='424,432', coins='25', stomps='7', form='small', final_course='8-9',
                               final_view='0', pipes='0', goal_points='0', time_bonus='18500')),
        ('dry-stars', dict(player='1288,464', coins='12', stomps='0', form='small', final_course='8-11',
                           final_view='0', pipes='0', goal_points='0', time_bonus='20850')),
        ('moray-stars', dict(player='632,240', coins='15', stomps='0', form='small', final_course='8-3',
                             final_view='1', pipes='2', goal_points='2000', time_bonus='12900')),
        ('tower3-stars', dict(player='385,448', coins='1', stomps='3', form='super', final_course='3-8',
                              final_view='0', pipes='0', goal_points='0', time_bonus='19950')),
        ('coast-stars', dict(player='488,224', coins='12', stomps='0', form='super', final_course='3-1',
                             final_view='1', pipes='4', goal_points='200', time_bonus='9250')),
        ('skyway-stars', dict(player='5320,480', coins='10', stomps='2', form='small', final_course='3-2',
                              final_view='0', pipes='2', goal_points='800', time_bonus='17200'))):
    is_tower_stars = name == 'tower3-stars'
    doors = 3 if is_tower_stars else 1 if name in ('dry-stars', 'crusher-stars') else 0
    fields.update(deaths='0', bonus_lives='0', final_area='2' if doors else '1', cleared='1',
                  checkpoint='0' if is_tower_stars else '1', star_mask='7', side_exits='0', doors=str(doors))
    check_course_result(name, fields)
    for key in fields:
        try:
            check_course_result(name, dict(fields, **{key: 'wrong'}))
        except SystemExit:
            continue
        raise AssertionError(f'Accepted incorrect {key} for {name}')
skyway_secret = route('skyway-secret')
assert len(skyway_secret) == 2751 and skyway_secret[:1135] == skyway[:1135]
assert route('skyway-secret', '--course', '3-2') == skyway_secret
skyway_run = route('skyway-run')
treetops = route('treetops')
assert fence_run == skyway_run + fence and len(fence_run) == 65497
assert dodge == fence + [1982] * 28 + [1967] * 18 + [1983] * 54
assert dodge_run == skyway_run + dodge and len(dodge_run) == 65597
assert doorway[:700] == dodge and len(doorway) == 1600
assert doorway[1248:1490] == [4031] * 2 + [4095] * 240
assert doorway_run == skyway_run + doorway and len(doorway_run) == 66497
assert loft[:1600] == doorway and len(loft) == 2240
assert loft[2021:] == [4031] * 3 + [4095] * 216
assert loft_run == skyway_run + loft and len(loft_run) == 67137
assert tower3[:2240] == loft and len(tower3) == 3957
assert tower3[2587:2591] == [4031] * 4
assert tower3_run == skyway_run + tower3 and len(tower3_run) == 68854
assert reef[132:400] == [3967] * 268 and len(reef) == 600
assert reef[431:464] == [4078] * 4 + [4079] * 29
assert reef_run == tower3_run + reef and len(reef_run) == 69454
assert coral[:600] == reef and len(coral) == 1760
assert coral_run == tower3_run + coral and len(coral_run) == 70614
assert surge[:1760] == coral and len(surge) == 2304
assert surge_run == tower3_run + surge and len(surge_run) == 71158
assert lagoon[:2304] == surge and len(lagoon) == 4767
assert lagoon_run == tower3_run + lagoon and len(lagoon_run) == 73621
assert len(foyer) == 408 and foyer_run == lagoon_run + foyer and len(foyer_run) == 74029
assert stairs[:408] == foyer and len(stairs) == 1047
assert stairs_run == lagoon_run + stairs and len(stairs_run) == 74668
assert parlor[:1047] == stairs and len(parlor) == 2080
assert parlor_run == lagoon_run + parlor and len(parlor_run) == 75701
assert pumpkin[:2080] == parlor and len(pumpkin) == 3300
assert pumpkin_run == lagoon_run + pumpkin and len(pumpkin_run) == 76921
assert gallery[:3300] == pumpkin and len(gallery) == 4300
assert gallery_run == lagoon_run + gallery and len(gallery_run) == 77921
assert stairwell[:4300] == gallery and len(stairwell) == 5900
assert stairwell_run == lagoon_run + stairwell and len(stairwell_run) == 79521
assert haunt[:5900] == stairwell and len(haunt) == 7426
assert haunt_run == lagoon_run + haunt and len(haunt_run) == 81047
assert snow_run == skipper_run + snow and len(snow_run) == 88509
assert tower5_run == frost_run + tower5 and len(tower5_run) == 98231
assert len(glide) == 2312 and len(glide_run) == 100560
assert glide_run[:len(tower5_run)] == tower5_run
assert glide_run[len(tower5_run):len(tower5_run) + 1407] == glide[:1407]
assert frost_run == snow_run + frost and len(frost_run) == 91604
assert skipper[:2085] == castle_gate and skipper_run == haunt_run + skipper and len(skipper_run) == 86436
assert castle_gate[:1129] == whomps and castle_gate_run == haunt_run + castle_gate and len(castle_gate_run) == 83132
assert whomps[:960] == skewers and whomps_run == haunt_run + whomps and len(whomps_run) == 82176
assert skewer_run == haunt_run + skewers and len(skewer_run) == 82007
assert shortcut[:5119] == stairwell[:5119] and len(shortcut) == 6512
assert shortcut_run == lagoon_run + shortcut and len(shortcut_run) == 80133
assert skyway[:len(treetops)] == treetops and skyway_run == coast_run + skyway and len(skyway_run) == 64897
treetops_run = route('treetops-run')
assert treetops_run == coast_run + treetops and len(treetops_run) == 62738
mummy = route('mummy')
mini_castle = route('mini-castle')
assert len(mini_castle) == 6151 and mini_castle[:2648] == mummy[:2648]
assert mini_castle[2650:2800] != mummy[2650:2800]
assert mini_castle == route('mini-castle', '--course', '2-9')
mummy_run = route('mummy-run')
assert shore_run == mummy_run + shore and len(shore_run) == 57770
assert shoal[:len(shore)] == shore and shoal_run == mummy_run + shoal and len(shoal_run) == 58970
assert jets[:len(shoal)] == shoal and jets_run == mummy_run + jets and len(jets_run) == 60170
assert coast[:len(jets)] == jets and coast_run == mummy_run + coast and len(coast_run) == 61998
assert mummy[:len(tomb)] == tomb and mummy_run == drift_run + mummy and len(mummy_run) == 57170
assert dunes == castle_clear + desert and len(dunes) == 25741
assert castle_clear == sky + bridge and castle_clear[:len(castle)] == castle
assert bridge[:1988] == castle[len(sky):] and bridge[1988:2048] == [4095 ^ 64] * 60
assert len(castle) == 21149 and castle[:len(sky)] == sky
assert len(castle_stars) == 3189 and castle_stars[:1177] == castle[len(sky):len(sky)+1177]
for name, start, ticks, suffix in (('hall', '1-8', 1988, castle[len(sky):]),
                                    ('castle-stars', '1-8', 3189, castle_stars),
                                    ('castle-stars-clear', '1-8', 5423, castle_stars_clear),
                                    ('bridge', '1-8', 4223, bridge),
                                    ('desert', '2-1', 2357, desert),
                                    ('desert-stars', '2-1', 2381, desert_stars),
                                    ('cloud', '2-2', 1896, cloud),
                                    ('chute', '2-3', 1007, chute),
                                    ('sewer', '2-3', 2110, sewer),
                                    ('flood', '2-3', 3424, flood),
                                    ('drain', '2-3', 5305, drain),
                                    ('oasis', '2-4', 3382, oasis),
                                    ('oasis-stars', '2-4', 5788, oasis_stars),
                                    ('wheel-bonus', '2-8', 5466, wheel_bonus),
                                    ('wheels', '2-8', 4575, wheels),
                                    ('blocks', '2-5', 2247, blocks),
                                    ('drift', '2-6', 8756, drift),
                                    ('iron', '2-9', 1601, iron),
                                    ('barrage', '2-9', 2279, barrage),
                                    ('tomb', '2-9', 3638, tomb),
                                    ('mummy', '2-9', 5268, mummy),
                                    ('shore', '3-1', 600, shore),
                                    ('shoal', '3-1', 1800, shoal),
                                    ('jets', '3-1', 3000, jets),
                                    ('coast', '3-1', 4828, coast),
                                    ('treetops', '3-2', 740, treetops),
                                    ('fence', '3-8', 600, fence),
                                    ('dodge', '3-8', 700, dodge),
                                    ('doorway', '3-8', 1600, doorway),
                                    ('loft', '3-8', 2240, loft),
                                    ('tower3', '3-8', 3957, tower3),
                                    ('reef', '3-3', 600, reef),
                                    ('coral', '3-3', 1760, coral),
                                    ('surge', '3-3', 2304, surge),
                                    ('lagoon', '3-3', 4767, lagoon),
                                    ('lagoon-stars', '3-3', 6875, lagoon_stars),
                                    ('bomb-passage', '4-5', 5071, bomb_passage),
                                    ('bomb-stars', '4-5', 6128, bomb_stars),
                                    ('foyer', '3-7', 408, foyer),
                                    ('stairs', '3-7', 1047, stairs),
                                    ('parlor', '3-7', 2080, parlor),
                                    ('pumpkin', '3-7', 3300, pumpkin),
                                    ('gallery', '3-7', 4300, gallery),
                                    ('stairwell', '3-7', 5900, stairwell),
                                    ('snow', '5-1', 2073, snow),
                                    ('tower5', '5-9', 6627, tower5),
                                    ('glide', '5-3', 2312, glide),
                                    ('manor', '5-8', 4945, manor),
                                    ('caps', '5-4', 8848, caps),
                                    ('petey', '5-10', 5890, petey),
                                    ('cliff', '6-1', 2302, cliff),
                                    ('mini-glide', '5-3', 3811, mini_glide),
                                    ('mini-cistern', '8-2', 6450, mini_cistern),
                                    ('cistern-stars', '8-2', 6747, cistern_stars),
                                    ('mini-cliff', '6-1', 3224, mini_cliff),
                                    ('cliff-hang', '6-1', 2382, cliff_hang),
                                    ('tide', '6-2', 4641, tide),
                                    ('tide-clouds', '6-2', 8112, tide_clouds),
                                    ('tower6', '6-9', 4097, tower6),
                                    ('forest', '6-3', 4141, forest),
                                    ('firebars', '6-4', 5572, firebars),
                                    ('lava-tower', '6-10', 6744, lava_tower),
                                    ('whirlpool', '6-5', 8357, whirlpool),
                                    ('spin-cliffs', '6-6', 6157, spin_cliffs),
                                    ('tank-castle', '6-11', 5615, tank_castle),
                                    ('cistern', '8-2', 5492, cistern),
                                    ('crusher-tower', '8-9', 6178, crusher),
                                    ('moray', '8-3', 6854, moray),
                                    ('scuttle', '8-4', 2436, scuttle),
                                    ('mini-battery', '7-5', 3688, mini_battery),
                                    ('mini-scuttle', '8-4', 4146, mini_scuttle),
                                    ('dry-castle', '8-11', 4361, dry_castle),
                                    ('balance', '8-5', 2370, balance),
                                    ('balance-toss', '8-5', 2370, balance_toss),
                                    ('volcano', '8-6', 3798, volcano),
                                    ('brigade', '8-7', 3618, brigade),
                                    ('eruption', '8-8', 3360, eruption),
                                    ('mini-eruption', '8-8', 5405, mini_eruption),
                                    ('mini-striders', '3-4', 5504, mini_striders),
                                    ('mirror', '8-12', 1450, mirror),
                                    ('burner', '8-12', 5030, burner),
                                    ('maze', '8-12', 8150, maze),
                                    ('rescue', '8-12', 10827, rescue),
                                    ('snake', '8-10', 9086, snake),
                                    ('graveyard', '8-1', 1982, graveyard),
                                    ('graveyard-stars', '8-1', 2566, yard_stars),
                                    ('ice-gate', '5-10', 1750, ice_gate),
                                    ('frost', '5-2', 3095, frost),
                                    ('skipper', '3-9', 5389, skipper),
                                    ('castle-gate', '3-9', 2085, castle_gate),
                                    ('whomps', '3-9', 1129, whomps),
                                    ('skewers', '3-9', 960, skewers),
                                    ('haunt', '3-7', 7426, haunt),
                                    ('shortcut', '3-7', 6512, shortcut),
                                    ('skyway', '3-2', 2899, skyway),
                                    ('tower-passage', '1-7', 5601, tower_passage),
                                    ('walls', '1-7', 4540, spire[len(summit):])):
    assert len(suffix) == ticks and route(name) == suffix
    assert route(name, '--course', start + '-1') == suffix
    for options in (['--course', '1-1'], ['--course', start + '-2'], ['--entrance', '0']):
        result = subprocess.run([*player, '--route', name, '--print-inputs', *options], capture_output=True, text=True)
        # For single-area courses the address parser rejects area 2 before the route check.
        invalid_area = start in ('5-1', '5-4', '6-4', '8-7') and options == ['--course', start + '-2']
        expected = 'No such course area' if invalid_area else 'World ' + start
        assert result.returncode != 0 and expected in result.stderr
assert len(sky) == 19161 and sky[:len(ridge)] == ridge
assert len(ridge) == 16553 and ridge[:len(duel)] == duel
assert tower_passage[:2924] == spire[len(summit):len(summit)+2924]
assert tower_passage[2924] != spire[len(summit)+2924]
assert len(duel) == 14517 and duel[:len(spire)] == spire
assert len(spire) == 12985 and spire[:len(vault)] == vault
assert len(vault) == 11566 and vault[:10639] == ascent[:10639]
assert len(ascent) == 11226 and ascent[:len(tower)] == tower
assert len(tower) == 10176 and tower[:len(summit)] == summit
assert len(summit) == 8445 and summit[:len(relay)] == relay
assert len(canopy) == 7873 and canopy[:len(relay)] == relay
assert len(relay_secret) == 6685 and relay_secret[:5023] == relay[:5023]
assert relay_secret[5023] != relay[5023]
assert len(relay) == 6072 and relay[:len(stars)] == stars
assert len(pipe) == 1932 and len(finish) == 2725 and len(stars) == 3116
assert triple == pipe[:1293] == stars[:1293]
assert pipe == finish[:len(pipe)]
assert triple == [key & ~1 if 1012 <= i < 1028 else key for i, key in enumerate(damage)]
# Active-low masks from the input movies used to verify fixed-point player state.
for keys, expected in ((hill, 0x59484a37), (damage, 0xeb2361d5), (triple, 0x03ea2ea5),
                       (pipe, 0xb19166b4), (finish, 0x1287d6eb), (fire, 0x35a247f9), (stars, 0xc5ddbf76), (relay, 0x3be86af4),
                       (opening_vine, 0x8c9f8647), (relay_bonus, 0x6ffb549a),
                       (relay_secret, 0x4f722f22), (relay_stars, 0x281d1bf8), (castle_stars_clear, 0x03dcf78f),
                       (canopy, 0x547c28e8), (summit, 0x447a1a83), (tower, 0xdb8ae23e), (ascent, 0xe71b99fc),
                       (tower_passage, 0xa9db759b),
                       (vault, 0x8b7debf2), (spire, 0xa5bcf7fd), (duel, 0x20ed5f41), (ridge, 0x67989659),
                       (mini_pipe, 0x6fae5b0e), (ridge_stars, 0xb6b94521),
                       (sky, 0x837ca492), (sky_stars, 0xfb3c6e52), (castle, 0x4f32eabd), (castle_stars, 0x4f7f951e), (bridge, 0xe7e9d384),
                       (castle_clear, 0x1e8c7e6d), (desert, 0x9ba5e25d), (dunes, 0xe3830705),
                       (desert_stars, 0x94956cb0), (cloud_stars, 0xfe3adc1e),
                       (cloud, 0x4d9a89c2), (cloud_run, 0x9f5ebb02),
                       (chute, 0xbec3d3a0), (chute_run, 0x61fbdf41),
                       (sewer, 0xf55ae1a2), (sewer_run, 0xd9bddb81),
                       (flood, 0xf807cf66), (flood_run, 0x9ed04601),
                       (drain, 0x221f8463), (drain_secret, 0x401b57a3), (drain_run, 0xb4875442),
                       (mini_oasis, 0xc7c9b57e), (oasis, 0xdd1c386d), (oasis_stars, 0x452f6ca4), (oasis_run, 0xc66b9606),
                       (wheel_bonus, 0x1652a07c),
                       (wheels, 0x7dfa1d8e), (wheels_run, 0x16256707),
                       (blocks, 0x54002e02), (blocks_run, 0x6484ec4c),
                       (drift, 0x9ed2b4ae), (drift_run, 0x9bfc8aab),
                       (iron, 0x058a23ac), (iron_run, 0x7e2dcefa),
                       (barrage, 0xc36673ea), (barrage_run, 0x3e18a408),
                       (tomb, 0x6a38037c), (tomb_run, 0x10632c32),
                       (mummy, 0xd8d98dd0), (mummy_run, 0x710809f6),
                       (shore, 0x14fb1174), (shore_run, 0xe00911d7),
                       (shoal, 0xf77e118e), (shoal_run, 0x16780f1d),
                       (jets, 0xe4e29dd2), (jets_run, 0xc63f2979),
                       (coast, 0xb018c749), (coast_run, 0x95463f0a),
                       (coast_stars, 0x42eaf481), (skyway_stars, 0xf47710aa),
                       (treetops, 0x165d6395), (treetops_run, 0xcbe8a362),
                       (skyway, 0xd7557e10), (skyway_run, 0x01d44281),
                       (fence, 0x1094ca94), (fence_run, 0xb5a311d0),
                       (dodge, 0xf0c253d4), (dodge_run, 0xe475ed70),
                       (doorway, 0x7a88fc40), (doorway_run, 0x046dfc7c),
                       (loft, 0x1e458410), (loft_run, 0xae63488c),
                       (ghost_return, 0x2a164c81), (ghost_switch, 0x5ffe9a1f),
                       (castle_stairs, 0x8cb79078),
                       (tower_stars, 0xef58b065),
                       (tower3, 0x7f4f363b), (tower3_run, 0x6c9941e7),
                       (reef, 0x44f9ee69), (reef_run, 0x807b112b),
                       (coral, 0x7566bac8), (coral_run, 0x8b6a80aa),
                       (surge, 0x00802f68), (surge_run, 0x6530278a),
                       (lagoon_stars, 0x017ca884), (lagoon, 0x1d65b338), (lagoon_run, 0x7563ed82),
                       (foyer, 0x3ce0cae9), (foyer_run, 0x70c82dae),
                       (stairs, 0x02375861), (stairs_run, 0x58c0a070),
                       (parlor, 0xecc8979b), (parlor_run, 0xb93edf6c),
                       (pumpkin, 0x3f2e32b1), (pumpkin_run, 0xcc3870be),
                       (gallery, 0xddc4a033), (gallery_run, 0x32db8a4c),
                       (stairwell, 0xcde098ad), (stairwell_run, 0x53f4cc72),
                       (snow, 0x368a26ed), (snow_run, 0xe4084a72),
                       (shaft, 0x9a00ba38), (manor_secret, 0x635c7128), (manor_stars, 0x5f795122),
                       (tower5, 0xe5aecece), (tower5_run, 0x630beb76),
                       (glide, 0x89283c7d), (glide_run, 0xf1504b92),
                       (manor, 0x7d31d55f), (manor_run, 0x26db8e4c),
                       (caps, 0x28a73df5), (caps_run, 0x7d80afab), (ice_gate, 0xdd4e7d45),
                       (petey, 0xbf67e489), (petey_run, 0x8563558d),
                       (mini_glide, 0xa4fbf50a), (mini_cistern, 0x709b23b5), (cistern_stars, 0xdaca3367),
                       (mini_cliff, 0xbe90221d), (cliff_hang, 0x760e34a1),
                       (cliff, 0x55cba55a), (cliff_run, 0xfb9d80e2),
                       (tide_clouds, 0x31b1f468), (tide, 0x1db531c4), (tide_run, 0xe2ba8fc8),
                       (tower6, 0x2bab0628), (tower6_run, 0xd51ca04b),
                       (forest, 0x98281f82), (forest_run, 0x7adef0c8),
                       (firebars, 0x7cc85bf0), (firebars_run, 0xe66f21cf),
                       (lava_tower, 0x58f68f16), (lava_tower_run, 0x9af761c3),
                       (whirlpool, 0xe8dd5db1), (whirlpool_run, 0x8a7bbe37),
                       (spin_cliffs, 0x5ff34270), (spin_cliffs_run, 0xfacfea7a),
                       (tank_castle, 0x5a1e7105), (tank_castle_run, 0x7f9c6194),
                       (mirror, 0xd5eec401), (burner, 0x395bf2c9), (maze, 0x172ca276),
                       (rescue, 0xf3b88ac9), (rescue_run, 0x09b876d5), (pulse_caps_stars, 0xc4c45539),
                       (brick_run, 0xeb1b2762),
                       (sand_spin, 0xa1d9f3cc),
                       (sand_stars, 0xe4cb6ccb),
                       (swing_stars, 0x9d76b599),
                       (swing_path, 0xd966bacc),
                       (swamp_ride, 0xaf47acc1), (swamp_secret, 0x75ded93f),
                       (cloud_climb, 0xf5477cc6),
                       (eel_crossing, 0xac9f03bb),
                       (wiggler_trail, 0x81077888),
                       (bomb_bridges, 0x51f9a54f), (bomb_passage, 0x0089f7d2), (bomb_stars, 0xc770a5db),
                       (deep_swamp, 0xc25e612d),
                       (sky_vine, 0x9ac708b7),
                       (sky_secret, 0x336ec63),
                       (vine_wheels, 0xf9f4e4aa),
                       (bomb_battery, 0xd172bb1c),
                       (battery_secret, 0x7e08a5b9),
                       (stone_tower, 0x372f3b52),
                       (turntable_house, 0x2d609327), (mini_haunt, 0x7728d849),
                       (ghost_stars, 0xa32657a8),
                       (frame_tower, 0x16faf84d),
                       (swing_castle, 0xa0c664a9),
                       (thunder_castle, 0xa4da2fb5),
                       (finger_house, 0xf9d981b4), (finger_dip, 0xb4fe64e3), (finger_stars, 0xe6abbdc2),
                       (finger_secret, 0xbccfeffc),
                       (sky_pipes, 0x25dfb564),
                       (wave_ride, 0x25809b0c),
                       (steer, 0xe815f9cc), (steer_stars, 0x3c9cf082),
                       (cloud_rails, 0x1ec389b6),
                       (cloud_bonus, 0xb6c70b0c),
                       (sky_rails, 0x11a60e70),
                       (sky_spin, 0xb9a0d177),
                       (sky_bonus, 0xdd5c4871),
                       (pulse_caps, 0xaceac354),
                       (ice_fields, 0x286877cc),
                       (spin_river, 0x225814ec),
                       (spin_river_secret, 0xdd98d3ea), (sharks, 0xc9a49e57), (shark_shell, 0xc0a51fed),
                       (striders, 0xc0c02657), (mini_striders, 0xb6fcd9c0),
                       (jumping_fish, 0xb8529036),
                       (pipe_maze, 0x708a64e9), (pipe_stars, 0xf981b50a), (warp, 0xb6b6e9bb), (spare_warp, 0xbbb92a2e),
                       (snake, 0xa52fe3c2), (snake_run, 0xd8a0d3c1),
                       (eruption, 0xa43852bb), (eruption_run, 0xa2676342),
                       (brigade, 0x8584d095), (brigade_run, 0x3c24c3b8),
                       (volcano, 0xe71ddd86), (volcano_run, 0xa1505a54),
                       (balance, 0xa46c3a0c), (balance_toss, 0xff8a9a0c), (balance_run, 0x2e2b7d03),
                       (dry_stars, 0x7bc9323d),
                       (dry_castle, 0xb1acd89e), (dry_castle_run, 0x12cfe546),
                       (mini_battery, 0x77861a9e), (mini_scuttle, 0xce02be2c), (mini_eruption, 0x15277423), (scuttle, 0xfd9d243d), (scuttle_run, 0x3779e12d),
                       (moray_stars, 0xe9d2198a),
                       (moray, 0x84a35297), (moray_run, 0x88fe7d55),
                       (crusher_stars, 0xb60ab043),
                       (crusher, 0x8f0a6201), (crusher_run, 0x7e8d74f3),
                       (cistern, 0x171af910), (cistern_run, 0xb1522927),
                       (graveyard, 0x7c61f97b), (graveyard_run, 0x271e5aca),
                       (yard_stars, 0xe1da6827), (yard_stars_run, 0x4a5a238e),
                       (frost_secret, 0x8fc8f4c2), (frost, 0xb56302b4), (frost_run, 0x8d2eaccd),
                       (skipper, 0xc2ae66f8), (skipper_run, 0x313b28e4),
                       (castle_gate, 0xf03c448e), (castle_gate_run, 0x15de879a),
                       (whomps, 0x53831b53), (whomps_run, 0xa85e6c9f),
                       (skewers, 0xc2c4daa5), (skewer_run, 0x624ef201),
                       (haunt, 0x67ea282a), (haunt_run, 0x6b587f21),
                       (shortcut, 0xecbdb8cb), (shortcut_run, 0x8e19b41c)):
    checksum = 2166136261
    for mask in keys:
        checksum = ((checksum ^ mask) * 16777619) & 0xffffffff
    assert checksum == expected, f'{len(keys)} inputs, expected {expected:#010x}, got {checksum:#010x}'
