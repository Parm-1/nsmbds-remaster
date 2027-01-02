#!/usr/bin/env python3
"""Compare native course runs on the same Vulkan device."""
import argparse
from itertools import combinations
import math
from pathlib import Path
import statistics
import subprocess
import tempfile

# Starting course, destination world and replay length. The spare cannon
# uses the World 8 sign too, but starts on a lower floor.
WARP_ROUTES = {
    'warp-1': ('1-9', 5, 726), 'warp-2': ('2-10', 5, 726), 'warp-3': ('3-10', 6, 726),
    'warp-4': ('4-11', 7, 726), 'warp-5': ('5-11', 8, 726), 'warp-6': ('6-12', 8, 786),
}
ROUTE_TICKS = {
    'run': 450, 'mushroom': 450, 'idle': 450, 'hill': 1017,
    'damage': 1293, 'triple': 1293, 'pipe': 1932, 'finish': 2725, 'fire': 3040, 'stars': 3116,
    'relay': 6072, 'relay-secret': 6685, 'relay-stars': 7029, 'relay-bonus': 7674, 'opening-vine': 4060, 'canopy': 7873, 'summit': 8445, 'tower': 10176, 'ascent': 11226, 'vault': 11566, 'spire': 12985, 'duel': 14517,
    'ridge': 16553, 'mini-pipe': 4556, 'ridge-stars': 5701,
    'sky': 19161, 'sky-stars': 3506,
    'castle': 21149, 'castle-clear': 23384,
    'hall': 1988,
    'castle-stars': 3189, 'castle-stars-clear': 5423, 'bridge': 4223, 'desert': 2357, 'desert-stars': 2381, 'dunes': 25741, 'cloud': 1896, 'cloud-stars': 4353, 'cloud-run': 27637,
    'chute': 1007, 'chute-run': 28644, 'sewer': 2110, 'sewer-run': 29747, 'flood': 3424, 'flood-run': 31061,
    'drain': 5305, 'drain-secret': 4335, 'drain-run': 32942, 'oasis': 3382, 'oasis-stars': 5788, 'mini-oasis': 1783, 'oasis-run': 36324,
    'wheel-bonus': 5466, 'wheels': 4575, 'wheels-run': 40899,
    'blocks': 2247, 'blocks-run': 43146, 'drift': 8756, 'drift-run': 51902,
    'iron': 1601, 'iron-run': 53503, 'barrage': 2279, 'barrage-run': 54181, 'tomb': 3638, 'tomb-run': 55540,
    'mummy': 5268, 'mini-castle': 6151, 'mummy-run': 57170,
    'shore': 600, 'shore-run': 57770, 'shoal': 1800, 'shoal-run': 58970, 'jets': 3000, 'jets-run': 60170,
    'coast': 4828, 'coast-stars': 6558, 'coast-run': 61998,
    'treetops': 740, 'treetops-run': 62738,
    'fence': 600, 'fence-run': 65497, 'dodge': 700, 'dodge-run': 65597, 'doorway': 1600, 'doorway-run': 66497,
    'loft': 2240, 'loft-run': 67137, 'tower3': 3957, 'tower3-stars': 5812, 'tower3-run': 68854,
    'reef': 600, 'reef-run': 69454,
    'coral': 1760, 'coral-run': 70614,
    'surge': 2304, 'surge-run': 71158,
    'lagoon': 4767, 'lagoon-stars': 6875, 'lagoon-run': 73621,
    'foyer': 408, 'foyer-run': 74029, 'stairs': 1047, 'stairs-run': 74668, 'parlor': 2080, 'parlor-run': 75701, 'pumpkin': 3300, 'pumpkin-run': 76921,
    'gallery': 4300, 'gallery-run': 77921,
    'stairwell': 5900, 'stairwell-run': 79521,
    'haunt': 7426, 'haunt-run': 81047,
    'snow': 2073, 'snow-run': 88509,
    'manor': 4945, 'manor-secret': 5727, 'manor-stars': 7801, 'manor-run': 105504, 'caps': 8848, 'caps-run': 114351, 'petey': 5890, 'petey-run': 120259,
    'cliff': 2302, 'cliff-hang': 2382, 'mini-cliff': 3224, 'cliff-run': 122545, 'tide': 4641, 'tide-clouds': 8112, 'tide-run': 127212,
    'tower6': 4097, 'tower6-run': 131747,
    'forest': 4141, 'forest-run': 135394,
    'firebars': 5572, 'firebars-run': 140100,
    'lava-tower': 6744, 'lava-tower-run': 147201,
    'whirlpool': 8357, 'whirlpool-run': 155558,
    'spin-cliffs': 6157, 'spin-cliffs-run': 161715,
    'tank-castle': 5615, 'tank-castle-run': 167330,
    'pulse-caps-stars': 3445,
    'brick-run': 5120,
    'sand-spin': 2971,
    'sand-stars': 5313,
    'swing-path': 3771,
    'swing-stars': 4631,
    'swamp-ride': 3794, 'swamp-secret': 3193,
    'cloud-climb': 3450,
    'eel-crossing': 9034,
    'wiggler-trail': 2944,
    'bomb-bridges': 3095, 'bomb-passage': 5071, 'bomb-stars': 6128,
    'deep-swamp': 7014,
    'sky-vine': 4683,
    'sky-vine-secret': 3358,
    'vine-wheels': 4159,
    'bomb-battery': 2511, 'mini-battery': 3688, 'mega-battery': 4930,
    'bomb-battery-secret': 4145,
    'stone-tower': 6410,
    'turntable-house': 5488, 'ghost-return': 6244, 'ghost-switch': 6992, 'mini-haunt': 5475, 'ghost-stars': 7560,
    'frame-tower': 3867,
    'swing-castle': 5189,
    'thunder-castle': 9514,
    'finger-house': 3339, 'finger-dip': 4931, 'finger-stars': 7333,
    'finger-house-secret': 2896,
    'sky-pipes': 4985,
    'wave-ride': 6614,
    'steer': 10170, 'steer-stars': 10361,
    'cloud-rails': 6037,
    'cloud-rails-bonus': 5676,
    'sky-rails': 8499,
    'sky-spin': 4595, 'sky-bonus': 7967, 'mini-sky': 4188,
    'pulse-caps': 1901,
    'ice-fields': 3678,
    'spin-river': 2877,
    'spin-river-secret': 2943,
    'sharks': 5518, 'shark-shell': 6443,
    'striders': 3656, 'mini-striders': 5504,
    'jumping-fish': 3103,
    'pipe-maze': 1871, 'pipe-stars': 3475,
    **{name: ticks for name, (_, _, ticks) in WARP_ROUTES.items()},
    'mirror': 1450, 'burner': 5030, 'maze': 8150, 'rescue': 10827, 'castle-stairs': 10521, 'rescue-run': 227692, 'snake': 9086, 'snake-run': 216865,
    'eruption': 3360, 'mini-eruption': 5405, 'eruption-run': 207779,
    'brigade': 3618, 'brigade-run': 204419,
    'volcano': 3798, 'volcano-run': 200801,
    'balance': 2370, 'balance-toss': 2370, 'balance-run': 197003,
    'dry-stars': 5468, 'dry-castle': 4361, 'dry-castle-run': 194633,
    'scuttle': 2436, 'mini-scuttle': 4146, 'scuttle-run': 190272,
    'moray-stars': 7237, 'moray': 6854, 'moray-run': 187836,
    'crusher-stars': 6722, 'crusher-tower': 6178, 'crusher-tower-run': 180982,
    'cistern': 5492, 'mini-cistern': 6450, 'cistern-stars': 6747, 'cistern-run': 174804,
    'graveyard': 1982, 'graveyard-run': 169312,
    'graveyard-stars': 2566, 'graveyard-stars-run': 169896,
    'ice-gate': 1750, 'shaft': 2786,
    'tower5': 6627, 'tower5-run': 98231,
    'glide': 2312, 'mini-glide': 3811, 'glide-run': 100560,
    'frost': 3095, 'frost-secret': 3926, 'frost-run': 91604,
    'skipper': 5389, 'skipper-run': 86436,
    'castle-gate': 2085, 'castle-gate-run': 83132,
    'whomps': 1129, 'whomps-run': 82176,
    'skewers': 960, 'skewers-run': 82007,
    'shortcut': 6512, 'shortcut-run': 80133,
    'skyway': 2899, 'skyway-stars': 3440, 'skyway-secret': 2751, 'skyway-run': 64897,
    'walls': 4540, 'tower-passage': 5601, 'shell-passage': 4754, 'ice-shell': 4661,
}
WARP_STARTS = {name: start for name, (start, _, _) in WARP_ROUTES.items()}
STARTS = {'coast-stars': '3-1', 'tower3-stars': '3-8', 'skyway-stars': '3-2',
          'sky-stars': '1-5', 'ice-shell': '5-6', 'shell-passage': '1-7', 'mini-sky': '7-4', 'mini-haunt': '4-8', 'ghost-stars': '4-8', 'swamp-secret': '4-1', 'frost-secret': '5-2', 'mini-oasis': '2-4', 'oasis-stars': '2-4', 'wheel-bonus': '2-8', 'tower-passage': '1-7', 'drain-secret': '2-3', 'skyway-secret': '3-2', 'manor-stars': '5-8', 'manor-secret': '5-8', 'mini-pipe': '1-4', 'ridge-stars': '1-4',
          'pulse-caps-stars': '5-5', 'brick-run': '5-7', 'sand-spin': '6-7', 'sand-stars': '6-7', 'swing-path': '6-8', 'swing-stars': '6-8', 'swamp-ride': '4-1', 'cloud-climb': '4-2', 'eel-crossing': '4-3', 'wiggler-trail': '4-4', 'bomb-bridges': '4-5', 'bomb-passage': '4-5', 'bomb-stars': '4-5', 'deep-swamp': '4-6', 'sky-vine': '7-6', 'sky-vine-secret': '7-6', 'vine-wheels': '4-7', 'bomb-battery': '7-5', 'mini-battery': '7-5', 'mega-battery': '7-5', 'bomb-battery-secret': '7-5', 'stone-tower': '7-10', 'turntable-house': '4-8', 'ghost-return': '4-8', 'ghost-switch': '4-8', 'frame-tower': '4-9', 'swing-castle': '4-10', 'thunder-castle': '7-11', 'finger-house': '7-9', 'finger-dip': '7-9', 'finger-stars': '7-9', 'finger-house-secret': '7-9', 'sky-pipes': '7-8', 'wave-ride': '7-3', 'steer': '7-2', 'steer-stars': '7-2', 'cloud-rails': '7-1', 'cloud-rails-bonus': '7-1', 'sky-rails': '7-7', 'sky-spin': '7-4', 'sky-bonus': '7-4', 'pulse-caps': '5-5', 'ice-fields': '5-6', 'spin-river': '2-7', 'spin-river-secret': '2-7', 'sharks': '1-6', 'shark-shell': '1-6', 'striders': '3-4', 'mini-striders': '3-4', 'jumping-fish': '3-6', 'pipe-maze': '3-5', 'pipe-stars': '3-5', **WARP_STARTS, 'mirror': '8-12', 'burner': '8-12', 'maze': '8-12', 'rescue': '8-12', 'castle-stairs': '8-12', 'snake': '8-10', 'eruption': '8-8', 'mini-eruption': '8-8', 'brigade': '8-7', 'volcano': '8-6', 'balance': '8-5', 'balance-toss': '8-5', 'dry-stars': '8-11', 'dry-castle': '8-11', 'scuttle': '8-4', 'mini-scuttle': '8-4', 'moray-stars': '8-3', 'moray': '8-3', 'crusher-stars': '8-9', 'crusher-tower': '8-9', 'cistern': '8-2', 'mini-cistern': '8-2', 'cistern-stars': '8-2', 'graveyard-stars': '8-1', 'graveyard': '8-1', 'tank-castle': '6-11', 'spin-cliffs': '6-6', 'whirlpool': '6-5', 'lava-tower': '6-10', 'firebars': '6-4', 'forest': '6-3', 'tower6': '6-9', 'tide': '6-2', 'tide-clouds': '6-2', 'cliff': '6-1', 'cliff-hang': '6-1', 'mini-cliff': '6-1', 'petey': '5-10', 'ice-gate': '5-10', 'caps': '5-4', 'manor': '5-8', 'shaft': '5-8-2', 'tower5': '5-9', 'glide': '5-3', 'mini-glide': '5-3', 'frost': '5-2', 'snow': '5-1', 'skipper': '3-9', 'castle-gate': '3-9', 'whomps': '3-9', 'skewers': '3-9', 'hall': '1-8', 'castle-stars': '1-8', 'castle-stars-clear': '1-8', 'bridge': '1-8', 'walls': '1-7', 'desert': '2-1', 'desert-stars': '2-1', 'cloud': '2-2', 'cloud-stars': '2-2', 'chute': '2-3', 'sewer': '2-3', 'flood': '2-3', 'drain': '2-3', 'oasis': '2-4', 'wheels': '2-8', 'blocks': '2-5', 'drift': '2-6', 'iron': '2-9', 'barrage': '2-9', 'tomb': '2-9', 'mummy': '2-9', 'mini-castle': '2-9', 'shore': '3-1', 'shoal': '3-1', 'jets': '3-1', 'coast': '3-1', 'treetops': '3-2', 'skyway': '3-2', 'fence': '3-8', 'dodge': '3-8', 'doorway': '3-8', 'loft': '3-8', 'tower3': '3-8', 'reef': '3-3', 'coral': '3-3', 'surge': '3-3', 'lagoon': '3-3', 'lagoon-stars': '3-3', 'foyer': '3-7', 'stairs': '3-7', 'parlor': '3-7', 'pumpkin': '3-7', 'gallery': '3-7', 'stairwell': '3-7', 'haunt': '3-7', 'shortcut': '3-7'}


RECTANGLE_CLEARS = ('rectangles', 'retained-rectangles')
RETAINED_CLEARS = ('retained', 'retained-rectangles')
CLEAR_MODES = ('bounds', 'rows', 'spans', 'retained', *RECTANGLE_CLEARS)


def check_atlas(fields, compare, full):
    if not compare and not any(k in fields for k in ('atlas_dispatches', 'atlas_groups', 'full_atlas')):
        return  # Earlier players report only the number of builds.
    builds = int(fields.get('atlas_builds', -1))
    dispatches = int(fields.get('atlas_dispatches', -1))
    groups = int(fields.get('atlas_groups', -1))
    if (fields.get('full_atlas') != str(int(full)) or not 0 <= builds <= int(fields['rendered_frames'])
            or groups % 16 or not builds <= dispatches <= groups // 16 <= 224 * builds
            or (full and (dispatches != builds or groups != 3584 * builds))):
        raise SystemExit('Inconsistent terrain atlas update counts or mode')
    if compare and full and not builds:
        raise SystemExit('No atlas refresh after warmup. Try --route sky or --route mummy-run.')


def check_terrain_view(fields):
    # Every submission accounts for the camera and six coverage vectors.
    # Eight-byte blocks also accept older players that wrote whole vectors.
    if 'terrain_view_bytes' not in fields and 'reused_view_bytes' not in fields:
        return
    uploaded = int(fields.get('terrain_view_bytes', -1))
    reused = int(fields.get('reused_view_bytes', -1))
    if (min(uploaded, reused) < 0 or uploaded % 8 or reused % 8
            or uploaded + reused != 112 * int(fields['rendered_frames'])):
        raise SystemExit('Inconsistent terrain view bytes')


def check_terrain_dispatches(fields):
    # Older players only report workgroups. A cached command still runs,
    # but the host may write none of its three 32-bit words.
    if 'terrain_dispatches' not in fields and 'terrain_dispatch_bytes' not in fields:
        return
    count = int(fields.get('terrain_dispatches', -1))
    uploaded = int(fields.get('terrain_dispatch_bytes', -1))
    groups = int(fields['terrain_groups'])
    if not 0 <= count <= int(fields['rendered_frames']) or not count <= groups <= 768 * count:
        raise SystemExit('Inconsistent terrain dispatch count')
    if uploaded % 4 or not 0 <= uploaded <= 12 * count:
        raise SystemExit('Inconsistent terrain dispatch bytes')


def check_clear_draws(fields, actor_clears, tiles):
    if 'clear_instances' in fields or actor_clears in RECTANGLE_CLEARS:
        rows = int(fields.get('row_clears', 0))
        spans = int(fields.get('clear_spans_per_row', 0))
        instances = int(fields.get('clear_instances', -1))
        reused = int(fields.get('reused_clear_lists', -1))
        uploaded = int(fields.get('clear_upload_bytes', -1))
        counts = int(fields.get('clear_count_writes', 0))
        if rows and not spans:
            # Each changed list stores one word per rectangle. Older
            # players rewrote the entire indirect draw with every list.
            fresh = rows - reused
            header = 4 * counts if 'clear_count_writes' in fields else 16 * fresh
            written = (uploaded - header) // 4
            if (not 0 <= counts <= fresh or not 0 <= reused <= rows or instances > tiles or uploaded % 4
                    or not fresh <= written <= 384 * fresh
                    or not reused <= instances - written <= 384 * reused):
                raise SystemExit('Inconsistent actor clear rectangle list')
        elif instances != rows * spans * 24 or uploaded or reused or counts:
            raise SystemExit('Inconsistent fixed actor clear count')


def check_submissions(fields, ticks, skip):
    if fields.get('skip_unchanged') != str(int(skip)):
        raise SystemExit('Player did not report the requested submission mode')
    rendered = int(fields.get('rendered_frames', -1))
    if not 0 < rendered <= ticks or (not skip and rendered != ticks):
        raise SystemExit('Unexpected number of submitted frames')


def check_window_snapshot(fields, scale):
    # Older players do not report snapshot storage or reads.
    if 'window_snapshot_bytes' not in fields:
        if 'window_snapshot_read_bytes' in fields:
            raise SystemExit('Missing window snapshot size')
        return
    size = int(fields['window_snapshot_bytes'])
    tile = 64 * (4 if scale == 1 else 2)
    if size not in (0, 768 * tile) or (not size and int(fields['compared_windows'])):
        raise SystemExit('Inconsistent window snapshot size')
    if 'window_snapshot_read_bytes' in fields:
        # Seeding a snapshot reads nothing. Each comparison group can
        # read at most eight tiles, excluding the current actor overlay.
        reads = int(fields['window_snapshot_read_bytes'])
        limit = 8 * int(fields['window_groups']) - int(fields['drawn_overlay_tiles'])
        if reads % tile or not 0 <= reads <= limit * tile:
            raise SystemExit('Inconsistent window snapshot reads')


def check_overlay_runs(fields, background):
    if 'drawn_overlay_tiles' not in fields:
        return
    drawn, quads = int(fields['drawn_overlay_tiles']), int(fields['overlay_runs'])
    actor_only = int(fields.get('actor_only_groups', 0))
    # One quad may span all four comparison groups on the same row.
    if (not 0 <= quads <= drawn <= 32 * quads or drawn > int(fields['overlay_tiles'])
            or not 0 <= actor_only <= min(drawn, 4 * quads, int(fields.get('window_groups', drawn)))
            or background + drawn > 768 * int(fields['compared_windows'])
            or ('window_groups' in fields and background + drawn > 8 * int(fields['window_groups']))):
        raise SystemExit('Inconsistent actor tile or run count')


def check_overlay_upload(fields):
    if 'overlay_upload_bytes' not in fields:
        return
    quads = int(fields['overlay_upload_runs'])
    # Four bytes per run plus a 16-byte indirect draw for each list.
    header_bytes = int(fields['overlay_upload_bytes']) - 4 * quads
    if header_bytes < 0 or header_bytes % 16 or not 0 <= quads <= (header_bytes // 16) * 384:
        raise SystemExit('Inconsistent direct overlay upload size')


def check_actor_mesh(fields, requested=None):
    """Check resident bank size separately from per-frame instance writes."""
    try:
        count, table, indices, size = (int(fields[k]) for k in
                                      ('actor_vertices', 'actor_table_bytes', 'actor_index_bytes', 'actor_mesh_bytes'))
    except (KeyError, ValueError):
        raise SystemExit('Missing actor mesh counters')
    points = size - indices - table
    if count <= 0 or indices <= 0 or indices % 2 or table < 0:
        raise SystemExit('Inconsistent actor mesh allocation')
    if not table and points == count * 36:
        layout = 'direct'
    elif table and points == count * 20 and table % 16 == 0 and table // 16 <= min(65536, count - 1):
        layout = 'shared'
    elif table and points == count * 16 and table % 20 == 0 and table // 20 <= min(65536, count - 1):
        layout = 'compact'
    else:
        raise SystemExit('Inconsistent actor mesh allocation')
    if requested in ('shared', 'direct', 'compact') and requested != layout:
        raise SystemExit(f'Player did not use {requested} actor vertices. Discarding timing.')


def measure(executable, args, route, full_redraw=False, window_tiles=None, actor_images=None, actor_batches=None,
            actor_vertices=None, terrain_threads=None, actor_clears=None, near_mask=None, full_atlas=False, skip=False):
    scale = args.scale
    ticks = str(ROUTE_TICKS[route])
    options = ['--full-redraw'] if full_redraw else []
    if full_atlas:
        options.append('--full-atlas')
    if actor_vertices:
        options.extend(['--actor-vertices', actor_vertices])
    if actor_images:
        options.extend(['--actor-images', actor_images])
    if actor_batches:
        options.extend(['--actor-batches', actor_batches])
    if actor_clears:
        options.extend(['--actor-clears', actor_clears])
    if terrain_threads:
        options.extend(['--terrain-threads', terrain_threads])
    if near_mask:
        options.extend(['--near-mask', near_mask])
    if window_tiles:
        options.extend(['--window-tiles', window_tiles])
    if args.window_height:
        options.extend(['--window-height', str(args.window_height)])
    elif args.fullscreen:
        options.append('--fullscreen')
    else:
        options.append('--headless')
    if args.realtime:
        options.append('--realtime')
    elif skip:
        options.append('--skip-unchanged')
    if args.timestamps:
        options.append('--timestamps')
    if args.gpu:
        options.extend(['--gpu', args.gpu])
    # g3_course takes the capture after the measured queue drain.
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / 'end.ppm'
        output = subprocess.check_output([
            executable, '--rom', args.rom, '--course', STARTS.get(route, '1-1'), '--play',
            '--route', route, '--frames', ticks, '--scale', str(scale), '--dump', path, *options,
        ], text=True)
        pixels = path.read_bytes()
    info = next(line for line in output.splitlines() if line.startswith('device='))
    fields = dict(token.split('=', 1) for token in output.splitlines()[-1].split())
    if (args.window_height or args.fullscreen) and ' drawable=' not in info:
        raise SystemExit('Missing window dimensions')
    if actor_vertices or 'actor_mesh_bytes' in fields:
        check_actor_mesh(fields, actor_vertices)
    if skip or args.compare_submissions:
        check_submissions(fields, int(ticks), skip)
    retained = int(fields.get('retained_actors', 0))
    partial = int(fields.get('partial_actor_passes', 0))
    retention = fields.get('actor_retention', '0')
    if (retention not in ('0', '1') or retained < 0 or not 0 <= partial <= int(fields.get('actor_passes', 0))
            or (retention == '0' and (retained or partial))
            or (actor_clears and (actor_clears in RETAINED_CLEARS) != (retention == '1'))):
        raise SystemExit('Inconsistent actor retention counters')
    if 'actor_draws' in fields:
        draws = int(fields['actor_draws'])
        instances = int(fields['actor_instances'])
        if (not 0 <= int(fields['actor_passes']) <= draws <= instances or int(fields['culled_actors']) < 0
                or (actor_batches in ('fixed', 'auto') and draws != instances)):
            raise SystemExit('Inconsistent actor instance counts')
        if 'actor_upload_bytes' in fields:
            uploaded = int(fields['actor_upload_bytes'])
            total = 20 * draws + 28 * instances + 4 * int(fields['counted_actor_passes'])
            if uploaded % 4 or not 0 <= uploaded <= total:
                raise SystemExit('Inconsistent actor upload bytes')
        if 'actor_projections' in fields:
            projected = int(fields['actor_projections'])
            reused = int(fields['reused_actor_bounds'])
            candidates = instances + int(fields['culled_actors']) + retained
            if min(projected, reused) < 0 or projected + reused != candidates:
                raise SystemExit('Inconsistent actor projection counts')
            if not 0 <= int(fields.get('actor_history_writes', 0)) <= candidates:
                raise SystemExit('Inconsistent actor history writes')
            if not 0 <= int(fields.get('reused_actor_masks', 0)) <= reused:
                raise SystemExit('Inconsistent actor mask reuse')
    if 'actor_batch_limit' in fields:
        limit = int(fields['actor_batch_limit'])
        counted = int(fields['counted_actor_passes'])
        if (limit not in (0, 4, 8, 16) or not 0 <= counted <= int(fields['actor_passes'])
                or (not limit and counted) or (actor_batches == 'fixed' and limit)):
            raise SystemExit('Inconsistent indirect draw counts')
    if 'reused_commands' in fields and 'rendered_frames' in fields:
        rendered = int(fields['rendered_frames'])
        reused = int(fields['reused_commands'])
        if not 0 <= reused <= rendered <= int(ticks):
            raise SystemExit('Inconsistent command buffer reuse count')
        fields['skipped_frames'] = str(int(ticks) - rendered)
        fields['recorded_commands'] = str(rendered - reused)
        if rendered:
            fields['recorded_pct'] = 100 * (rendered - reused) / rendered
    if actor_clears and ('row_clears' not in fields or 'actor_pixels' not in fields):
        raise SystemExit('Player does not report row clears')
    # Older players only reported row_clears. That counter alone cannot
    # distinguish a split row from one full-width strip.
    if actor_clears and ('clear_spans_per_row' in fields or actor_clears in ('spans', *RECTANGLE_CLEARS)):
        expected = {'rows': '1', 'spans': '4'}.get(actor_clears, '0')
        if fields.get('clear_spans_per_row') != expected:
            raise SystemExit('Player did not use the requested actor clears')
    if 'actor_pixels' in fields and 'actor_passes' in fields:
        passes = int(fields['actor_passes'])
        cleared = int(fields['actor_pixels'])
        if 'row_clears' in fields:
            rows = int(fields['row_clears'])
            if (not 0 <= rows <= passes or (actor_clears in ('bounds', 'retained') and rows)
                    or (actor_clears in ('rows', 'spans', *RECTANGLE_CLEARS) and rows != passes)):
                raise SystemExit('Inconsistent actor row clear count')
        # Both the bounding box and the row spans contain whole, scaled 8x8 tiles.
        tile = (8 * scale) ** 2
        full = 768 * tile * passes
        if not 0 <= passes <= int(ticks) or not passes * tile <= cleared <= full or cleared % tile:
            raise SystemExit('Inconsistent actor clear area')
        check_clear_draws(fields, actor_clears, cleared // tile)
        if passes:
            fields['actor_clear_pct'] = 100 * cleared / full
    if terrain_threads and fields.get('terrain_threads') != terrain_threads:
        raise SystemExit('Player did not use the requested terrain workgroup size')
    if near_mask and fields.get('near_mask') != ('1' if near_mask == 'on' else '0'):
        raise SystemExit('Player did not use the requested near background mask mode')
    if near_mask and args.timestamps and 'empty_near_groups' not in fields:
        raise SystemExit('Missing near background coverage')
    if 'terrain_threads' in fields:
        threads = int(fields['terrain_threads'])
        groups = int(fields['terrain_groups'])
        if threads not in (32, 64) or not 0 <= groups <= 768 * int(fields['rendered_frames']):
            raise SystemExit('Inconsistent terrain workload')
        check_terrain_dispatches(fields)
        check_terrain_view(fields)
        fields['terrain_invocations'] = str(groups * threads)
        if 'empty_foreground_groups' in fields:
            empty = int(fields['empty_foreground_groups'])
            if not args.timestamps or not 0 <= empty <= groups or (full_redraw and empty):
                raise SystemExit('Inconsistent foreground coverage')
        offsets = ('projected_distant_groups', 'projected_near_groups')
        if any(key in fields for key in offsets):
            if not args.timestamps or not all(key in fields and 0 <= int(fields[key]) <= groups for key in offsets):
                raise SystemExit('Inconsistent background projection counts')
            if full_redraw and any(int(fields[key]) for key in offsets):
                raise SystemExit('Full redraw used a cached scroll offset')
        if 'empty_near_groups' in fields:
            empty = int(fields['empty_near_groups'])
            if (not args.timestamps or not 0 <= empty <= int(fields.get('projected_near_groups', -1))
                    or (empty and fields.get('near_mask') != '1')):
                raise SystemExit('Inconsistent near background coverage')
    check_atlas(fields, args.compare_atlas, full_atlas)
    if 'atlas_frame_us' in fields:
        builds = int(fields['atlas_builds'])
        rendered = int(fields['rendered_frames'])
        atlas = float(fields['atlas_frame_us'])
        regular = float(fields.get('regular_frame_us', 0))
        total = float(fields['device_us']) * rendered
        if not (args.timestamps and 0 < builds <= rendered
                and ('regular_frame_us' in fields) == (builds < rendered)
                and atlas >= 0 and regular >= 0 and math.isfinite(total)
                and math.isclose(total, atlas * builds + regular * (rendered - builds), rel_tol=1e-5)):
            raise SystemExit('Inconsistent terrain atlas frame times')
    if 'window_groups' in fields:
        groups = int(fields['window_groups'])
        compared = int(fields['compared_windows'])
        if not 0 <= groups <= 96 * compared:
            raise SystemExit('Inconsistent window comparison group count')
        if not 0 <= int(fields.get('reused_window_plans', 0)) <= compared:
            raise SystemExit('Inconsistent window comparison plan reuse')
        if 'window_work_bytes' in fields:
            uploaded = int(fields['window_work_bytes'])
            if uploaded % 2 or not 0 <= uploaded <= min(206 * compared, 16 * compared + 2 * groups):
                raise SystemExit('Inconsistent window comparison upload size')
        half = int(fields.get('half_windows', 0))
        fine = int(fields.get('fine_windows', 0))
        if min(half, fine) < 0 or half + fine > compared:
            raise SystemExit('Inconsistent window grouping counts')
    check_window_snapshot(fields, scale)
    check_overlay_upload(fields)
    if 'late_ticks' in fields:
        late = int(fields['late_ticks'])
        worst = int(fields['worst_late_us'])
        recovered = int(fields['pacing_recovered_us'])
        pending = int(fields['pacing_pending_us'])
        dropped = int(fields['pacing_dropped_us'])
        if (not args.realtime or not 0 <= late <= int(ticks) or min(worst, recovered, pending, dropped) < 0
                or pending > 100_000 or recovered > (int(ticks) - late) * 1042
                or (not late and (worst or recovered or pending or dropped))):
            raise SystemExit('Inconsistent frame pacing counters')
    if 'present_regions' in fields:
        regions = int(fields['present_regions'])
        hinted = int(fields['present_region_pixels'])
        compared = int(fields['compared_windows'])
        direct = int(fields['batched_presents']) - compared
        if (direct < 0 or not 0 <= regions <= 48 * compared + 2 * direct
                or bool(regions) != bool(hinted) or not regions <= hinted <= int(fields['window_pixels'])):
            raise SystemExit('Inconsistent incremental presentation hints')
    if window_tiles:
        compared = int(fields['compared_windows'])
        if window_tiles == 'off' and compared:
            raise SystemExit('Disabled window comparison still dispatched')
        if window_tiles != 'off' and not compared:
            raise SystemExit('No eligible window frames. Try --window-height 1080 --route run.')
        if args.compare_window_runs or args.compare_window_splits:
            expected = 0 if window_tiles == 'joined' else compared
            grouped = int(fields.get('fine_windows', 0))
            if args.compare_window_runs:
                grouped += int(fields.get('half_windows', 0))
            if grouped != expected:
                minimum = 720 if args.compare_window_runs else 1080
                raise SystemExit(f'Comparison needs a supported player and an aligned {minimum}p or larger game view.')
    if args.timestamps and 'window_pixels' in fields:
        if 'device_to_window_us_per_tick' in fields:
            scene = float(fields['device_us_per_tick'])
            tail = float(fields['window_tail_us_per_tick'])
            total = float(fields['device_to_window_us_per_tick'])
            # The player prints six significant digits per value.
            if not (scene >= 0 and tail >= 0 and math.isfinite(total)
                    and math.isclose(total, scene + tail, rel_tol=1e-5)):
                raise SystemExit('Inconsistent window timestamp intervals')
        skipped = int(fields['skipped_window_pixels'])
        available = int(fields['window_pixels'])
        if skipped < 0 or skipped > available or (not int(fields['compared_windows']) and skipped):
            raise SystemExit('Inconsistent window pixel count')
        if 'background_tiles' in fields:
            tiles, runs = int(fields['background_tiles']), int(fields['background_runs'])
            splits = int(fields.get('background_splits', 0))
            if not (0 <= splits <= tiles <= 768 * int(fields['compared_windows'])
                    and (not splits or window_tiles == 'split')
                    and splits <= 768 * int(fields.get('fine_windows', 0))
                    and 0 <= runs <= tiles + splits <= 8 * runs):
                raise SystemExit('Inconsistent window tile, split or run count')
            check_overlay_runs(fields, tiles)
        fields['background_pixels'] = str(available - skipped)
    header = f'P6\n{256 * scale} {192 * scale}\n255\n'.encode()
    if (not pixels.startswith(header) or len(pixels) != len(header) + 256 * 192 * 3 * scale**2
            or fields['frames'] != ticks):
        raise SystemExit('Incomplete native run')
    return (info, check_course_result(route, fields), pixels), fields


def check_course_result(route, fields):
    """Validate gameplay independently of the renderer and capture format."""
    state = tuple(fields[k] for k in ('player', 'coins', 'stomps', 'deaths', 'form', 'bonus_lives'))
    contacts = {
        'hill': ('2047,480', '16', '1', '0', 'super'),
        'damage': ('2372,481', '17', '2', '0', 'small'),
        'triple': ('2372,481', '16', '1', '0', 'super'),
    }
    if route in ('lagoon-stars', 'bomb-passage', 'bomb-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'star_mask', 'total_star_coins', 'pipes', 'doors', 'side_exits',
                                           'goal_points', 'goal_one_up', 'seconds', 'time_bonus'))
        if route == 'lagoon-stars':
            expected = ('760,224', '50', '0', '0', 'small', '0', '3-3', '1', '1', '1', '1', '7', '3', '4',
                        '0', '0', '200', '0', '0', '18850')
        else:
            stomps, mask, count, bonus = (('5', '7', '3', '14650') if route == 'bomb-stars' else
                                          ('4', '4', '1', '15850'))
            expected = ('648,736', '1', stomps, '0', 'small', '0', '4-5', '1', '0', '1', '1', mask, count, '4',
                        '0', '0', '800', '0', '0', bonus)
        if state != expected:
            raise SystemExit(f'Unexpected Star Coin detour result for {route}')
        return state
    if route in ('mini-scuttle', 'mini-battery', 'mega-battery', 'mini-eruption', 'mini-striders',
                 'mini-cliff', 'cliff-hang', 'mini-glide', 'mini-cistern', 'cistern-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'star_mask', 'total_star_coins', 'pipes', 'doors', 'side_exits',
                                           'goal_points', 'goal_one_up', 'seconds', 'time_bonus'))
        expected = (('536,224', '12', '0', '0', 'mini', '0', '8-2', '1', '1', '1', '1', '7', '3', '6', '0',
                     '0', '200', '0', '0', '9400') if route == 'cistern-stars' else
                    ('4584,1008', '9', '5', '0', 'mini', '0', '5-3', '1', '0', '1', '0', '5', '2', '2', '0',
                     '0', '100', '0', '0', '11700') if route == 'mini-glide' else
                    ('536,224', '13', '0', '0', 'mini', '0', '8-2', '1', '1', '1', '1', '6', '2', '7', '0',
                     '0', '200', '0', '0', '9950') if route == 'mini-cistern' else
                    ('4296,480', '12', '2', '0', 'mini', '0', '6-1', '1', '0', '1', '1', '0', '0', '2', '0',
                     '0', '400', '0', '0', '12300') if route == 'mini-cliff' else
                    ('4296,480', '10', '3', '0', 'small', '0', '6-1', '1', '0', '1', '1', '4', '1', '0', '0',
                     '0', '100', '0', '0', '12850') if route == 'cliff-hang' else
                    ('792,224', '20', '9', '0', 'mini', '0', '3-4', '2', '0', '1', '1', '7', '3', '6', '0',
                     '0', '100', '0', '0', '15700') if route == 'mini-striders' else
                    ('3880,464', '21', '2', '0', 'mini', '0', '8-8', '1', '0', '1', '1', '7', '3', '2', '0',
                     '0', '800', '0', '0', '14900') if route == 'mini-eruption' else
                    ('5128,496', '21', '9', '0', 'small', '0', '7-5', '1', '0', '1', '0', '7', '3', '2', '0',
                     '0', '200', '0', '0', '15450') if route == 'mega-battery' else
                    ('5128,496', '18', '6', '0', 'mini', '0', '7-5', '1', '0', '1', '0', '5', '2', '2', '0',
                     '0', '100', '0', '0', '16850') if route == 'mini-battery' else
                    ('4472,752', '25', '4', '0', 'mini', '0', '8-4', '1', '0', '1', '1', '7', '3', '2', '0',
                     '0', '100', '0', '0', '11300'))
        if state != expected:
            raise SystemExit(f'Unexpected detour result for {route}')
        return state
    if route == 'tide-clouds':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'star_mask', 'total_star_coins', 'pipes', 'doors', 'side_exits',
                                           'goal_points', 'goal_one_up', 'seconds', 'time_bonus'))
        if state != ('2536,208', '30', '0', '0', 'small', '1', '6-2', '1', '2', '1', '1', '0', '0', '3', '0',
                     '1', '1000', '0', '0', '17350'):
            raise SystemExit('Unexpected World 6-2 cloud room result')
        return state
    if route in ('opening-vine', 'relay-bonus', 'relay-stars', 'castle-stars-clear'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'star_mask', 'total_star_coins', 'pipes', 'doors', 'goal_points',
                                           'goal_one_up', 'seconds', 'time_bonus'))
        expected = {
            'opening-vine': ('4248,480', '40', '5', '0', 'fire', '1', '1-1', '1', '0', '1', '0', '7', '3',
                             '2', '0', '0', '1', '0', '16750'),
            'relay-bonus': ('1560,240', '60', '1', '0', 'super', '1', '1-2', '2', '1', '1', '1', '7', '6',
                            '3', '0', '200', '0', '0', '16200'),
            'relay-stars': ('1560,240', '56', '1', '0', 'super', '1', '1-2', '2', '1', '1', '1', '7', '6',
                            '1', '0', '200', '0', '0', '16400'),
            'castle-stars-clear': ('1288,464', '20', '2', '0', 'small', '0', '1-8', '3', '0', '1', '1', '7', '3',
                                   '2', '1', '0', '0', '0', '21500'),
        }
        if route == 'opening-vine' and fields['side_exits'] != '2':
            raise SystemExit('Unexpected World 1 vine transfers')
        if state != expected[route]:
            raise SystemExit(f'Unexpected World 1 all-coin result for {route}')
        return state
    if route in ('shell-passage', 'sky-stars', 'ice-shell', 'shark-shell', 'mini-oasis', 'oasis-stars', 'mini-haunt', 'ghost-stars', 'mini-sky', 'frost-secret', 'swamp-secret'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'star_mask', 'pipes', 'doors', 'side_exits', 'goal_points', 'goal_one_up'))
        if route == 'mini-oasis':
            expected = ('1656,1504', '0', '1', '0', 'mini', '0', '2-4', '1', '1', '1', '0', '0', '1', '0', '0', '800', '0')
            name, bonus = 'World 2-4 Mini', '18750'
        elif route == 'oasis-stars':
            expected = ('4696,480', '4', '4', '0', 'small', '0', '2-4', '1', '0', '1', '1', '7', '2', '0', '0', '400', '0')
            name, bonus = 'World 2-4 three-coin', '14550'
        elif route == 'shark-shell':
            expected = ('744,224', '8', '0', '0', 'shell', '0', '1-6', '1', '1', '1', '1', '7', '4', '0', '0', '400', '0')
            name, bonus = 'World 1-A Blue Shell', '9350'
        elif route == 'sky-stars':
            expected = ('6376,752', '23', '4', '0', 'small', '0', '1-5', '1', '0', '1', '1', '7', '1', '0', '1', '1000', '0')
            name, bonus = 'World 1-5 bonus room', '16950'
        elif route == 'ice-shell':
            expected = ('1000,1008', '13', '7', '0', 'shell', '0', '5-6', '1', '1', '1', '1', '7', '1', '0', '0', '800', '0')
            name, bonus = 'World 5-B Blue Shell', '15550'
        elif route == 'shell-passage':
            expected = ('1000,496', '29', '1', '0', 'shell', '0', '1-7', '3', '0', '1', '1', '3', '1', '1', '1', '800', '0')
            name, bonus = 'World 1 Tower Blue Shell', '20700'
        elif route == 'mini-sky':
            expected = ('2088,2288', '6', '0', '0', 'mini', '0', '7-4', '1', '2', '1', '1', '7', '1', '0', '0', '1000', '0')
            name, bonus = 'World 7-4 Mini', '16050'
        elif route == 'mini-haunt':
            expected = ('744,224', '7', '0', '0', 'mini', '1', '4-8', '3', '1', '1', '0', '6', '1', '2', '0', '0', '1')
            name, bonus = 'World 4 Ghost House Mini', '15150'
        elif route == 'ghost-stars':
            expected = ('744,224', '15', '0', '0', 'mini', '1', '4-8', '3', '1', '1', '0', '7', '1', '4', '0', '0', '1')
            name, bonus = 'World 4 Ghost House three-coin clear', '13500'
        elif route == 'swamp-secret':
            expected = ('4392,240', '6', '5', '0', 'small', '0', '4-1', '1', '1', '1', '1', '3', '1', '0', '0', '800', '0')
            name, bonus = 'World 4-1 secret', '12200'
        else:
            expected = ('1656,992', '2', '2', '0', 'small', '0', '5-2', '1', '2', '1', '1', '6', '4', '0', '0', '800', '0')
            name, bonus = 'World 5-2 secret', '17150'
        if state != expected:
            raise SystemExit(f'Unexpected {name} exit')
        if (fields['seconds'], fields['time_bonus']) != ('0', bonus):
            raise SystemExit(f'Unexpected {name} clock')
    if route in ('mini-pipe', 'ridge-stars'):
        # The second bonus room leads past the checkpoint. The Mini-only
        # route returns before it and takes the checkpoint on foot.
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared',
                                           'checkpoint', 'star_mask', 'pipes', 'goal_points'))
        expected = {
            'mini-pipe': ('3816,480', '14', '1', '0', 'mini', '0', '1-4', '1', '0', '1', '1', '5', '2', '400'),
            'ridge-stars': ('3816,480', '19', '2', '0', 'super', '0', '1-4', '1', '0', '1', '0', '7', '4', '8000'),
        }
        bonus = '15900' if route == 'mini-pipe' else '15100'
        if state != expected[route] or (fields['seconds'], fields['time_bonus']) != ('0', bonus):
            raise SystemExit(f'Unexpected World 1-4 result for {route}')
    if route == 'pulse-caps-stars':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('3384,480', '22', '1', '0', 'small', '0', '5-5', '1', '0', '1', '1', '7', '0', '2'):
            raise SystemExit('Unexpected World 5-A bonus room result')
    if route == 'brick-run':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('1384,784', '5', '1', '0', 'small', '0', '5-7', '1', '1', '1', '1', '0', '2', '0'):
            raise SystemExit('Unexpected World 5-C bridge result')
    if route == 'sand-spin':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('792,1232', '20', '1', '0', 'small', '0', '6-7', '1', '1', '1', '1', '1', '1', '0'):
            raise SystemExit('Unexpected World 6-A tornado result')
    if route in ('drain-secret', 'skyway-secret'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                           'pipes', 'side_exits', 'star_mask', 'goal_points', 'time_bonus'))
        expected = (('1672,240', '22', '0', '0', 'small', '0', '2-3', '1', '2', '1', '1', '1', '2', '0', '800', '21200')
                    if route == 'drain-secret' else
                    ('5096,1248', '7', '2', '0', 'small', '0', '3-2', '1', '2', '1', '1', '2', '0', '2', '400', '17950'))
        if state != expected:
            raise SystemExit(f'Unexpected {route} result')
    if route in ('manor-secret', 'manor-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'doors',
                                           'star_mask', 'goal_points', 'time_bonus'))
        expected = (('712,240', '21', '5', '0', 'small', '0', '5-8', '3', '1', '1', '4', '7', '400', '13000')
                    if route == 'manor-stars' else
                    ('712,240', '22', '2', '0', 'small', '0', '5-8', '3', '1', '1', '2', '4', '400', '14650'))
        if state != expected:
            raise SystemExit('Unexpected World 5 Ghost House secret exit result')
    if route == 'cloud-stars':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('5048,944', '43', '0', '0', 'fire', '0', '2-2', '1', '0', '1', '1', '7', '2', '0'):
            raise SystemExit('Unexpected World 2-2 three-coin result')
    if route == 'sand-stars':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('792,1232', '22', '1', '0', 'small', '0', '6-7', '1', '1', '1', '1', '7', '4', '1'):
            raise SystemExit('Unexpected World 6-A three-coin result')
    if route == 'swing-path':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('7368,752', '59', '4', '0', 'small', '0', '6-8', '1', '0', '1', '1', '0', '0', '0'):
            raise SystemExit('Unexpected World 6-B pendulum result')
    if route == 'swing-stars':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('7368,752', '59', '5', '0', 'small', '0', '6-8', '1', '0', '1', '1', '7', '0', '0'):
            raise SystemExit('Unexpected World 6-B three-coin result')
    if route == 'swamp-ride':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('4584,736', '7', '7', '0', 'small', '0', '4-1', '1', '0', '1', '1', '7', '0', '0'):
            raise SystemExit('Unexpected World 4-1 swamp result')
    if route == 'cloud-climb':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('5096,736', '29', '0', '0', 'small', '0', '4-2', '1', '0', '1', '1', '7', '1', '1'):
            raise SystemExit('Unexpected World 4-2 cloud result')
    if route == 'eel-crossing':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('680,240', '26', '1', '0', 'small', '1', '4-3', '1', '1', '1', '1', '7', '4', '0'):
            raise SystemExit('Unexpected World 4-3 eel result')
    if route == 'wiggler-trail':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('4472,752', '21', '15', '0', 'small', '0', '4-4', '1', '1', '1', '1', '7', '1', '0'):
            raise SystemExit('Unexpected World 4-4 Wiggler result')
    if route == 'bomb-bridges':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('648,736', '1', '2', '0', 'small', '0', '4-5', '1', '0', '1', '1', '0', '2', '0'):
            raise SystemExit('Unexpected World 4-5 Bob-omb result')
    if route == 'deep-swamp':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('1560,240', '27', '4', '0', 'small', '0', '4-6', '2', '1', '1', '1', '7', '3', '0'):
            raise SystemExit('Unexpected World 4-6 Dorrie result')
    if route in ('sky-vine', 'sky-vine-secret'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        expected = (('5608,992', '0', '4', '0', 'small', '0', '7-6', '1', '3', '1', '1', '1', '1', '1')
                    if route == 'sky-vine-secret' else
                    ('4376,992', '0', '6', '0', 'small', '0', '7-6', '1', '0', '1', '1', '7', '2', '2'))
        if state != expected:
            raise SystemExit(f'Unexpected World 7-6 result for {route}')
    if route == 'vine-wheels':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('4328,1264', '34', '5', '0', 'small', '0', '4-7', '1', '2', '1', '1', '7', '5', '0'):
            raise SystemExit('Unexpected World 4-A vine result')
    if route in ('bomb-battery', 'bomb-battery-secret'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        expected = (('840,1008', '38', '15', '0', 'small', '0', '7-5', '1', '1', '1', '1', '5', '2', '0')
                    if route == 'bomb-battery-secret' else
                    ('5128,496', '23', '10', '0', 'small', '0', '7-5', '1', '0', '1', '1', '5', '0', '0'))
        if state != expected:
            raise SystemExit(f'Unexpected World 7-5 result for {route}')
    if route == 'stone-tower':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('416,464', '5', '3', '0', 'small', '0', '7-10', '2', '0', '1', '1', '7', '1', '3', '0', '19450'):
            raise SystemExit('Unexpected World 7 tower result')
    if route in ('turntable-house', 'ghost-return', 'ghost-switch'):
        detour = route != 'turntable-house'
        bonus = {'turntable-house': '15300', 'ghost-return': '15150', 'ghost-switch': '14350'}[route]
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('1576,224', '15', '0', '0', 'small', '0', '4-8', '3', '0', '1', '0', '2', '2',
                     '4' if detour else '2', '0', bonus):
            raise SystemExit('Unexpected World 4 Ghost House result')
    if route == 'frame-tower':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('445,432', '9', '4', '0', 'small', '0', '4-9', '2', '0', '1', '1', '1', '0', '2', '0', '21950'):
            raise SystemExit('Unexpected World 4 Tower result')
    if route == 'swing-castle':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('900,448', '9', '4', '0', 'small', '0', '4-10', '2', '0', '1', '1', '0', '0', '1', '0', '21300'):
            raise SystemExit('Unexpected World 4 Castle result')
    if route == 'thunder-castle':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('1173,224', '11', '3', '0', 'small', '0', '7-11', '2', '0', '1', '1', '7', '0', '1', '0', '16250'):
            raise SystemExit('Unexpected World 7 Castle result')
    if route in ('finger-house', 'finger-house-secret', 'finger-dip', 'finger-stars'):
        secret = route == 'finger-house-secret'
        coins, mask, doors, bonus = {
            'finger-house': ('8', '4', '3', '17550'),
            'finger-house-secret': ('1', '0', '3', '18050'),
            'finger-dip': ('14', '6', '5', '16150'),
            'finger-stars': ('22', '7', '11', '14700'),
        }[route]
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        expected = ('1992,224' if secret else '728,224', coins, '0', '0', 'small', '0', '7-9', '3',
                    '1' if secret else '0', '1', '0', mask, '0', doors, '0', bonus)
        if state != expected:
            raise SystemExit('Unexpected World 7 Ghost House result')
    if route == 'sky-pipes':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('1048,240', '21', '0', '0', 'small', '0', '7-8', '1', '1', '1', '1', '3', '10', '0', '0', '21800'):
            raise SystemExit('Unexpected World 7-A result')
    if route == 'wave-ride':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('1256,240', '10', '12', '0', 'small', '0', '7-3', '1', '1', '1', '0', '3', '2', '0', '0', '8600'):
            raise SystemExit('Unexpected World 7-3 result')
    if route in ('steer', 'steer-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if route == 'steer-stars':
            expected = ('1256,496', '15', '7', '0', 'shell', '0', '7-2', '1', '1', '1', '1', '7', '2', '0', '0', '9400')
        else:
            expected = ('1256,496', '9', '5', '0', 'small', '0', '7-2', '1', '1', '1', '1', '4', '2', '0', '0', '9600')
        if state != expected:
            raise SystemExit('Unexpected World 7-2 result')
    if route in ('cloud-rails', 'cloud-rails-bonus'):
        bonus = route == 'cloud-rails-bonus'
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('3064,1248', '10' if bonus else '8', '1', '0', 'small', '0', '7-1', '1', '2', '1',
                     '0' if bonus else '1', '3' if bonus else '5', '3' if bonus else '2', '0', '0',
                     '14900' if bonus else '14250'):
            raise SystemExit('Unexpected World 7-1 result')
    if route == 'sky-rails':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'time_bonus'))
        if state != ('2376,208', '28', '3', '0', 'small', '0', '7-7', '1', '0', '1', '1', '7', '0', '0', '0', '11000'):
            raise SystemExit('Unexpected World 7-7 result')
    if route in ('coast-stars', 'skyway-stars', 'tower3-stars', 'moray-stars', 'dry-stars', 'crusher-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'goal_points', 'time_bonus'))
        expected = {
            'coast-stars': ('488,224', '12', '0', '0', 'super', '0', '3-1', '1', '1', '1', '1',
                            '7', '4', '0', '0', '200', '9250'),
            'crusher-stars': ('424,432', '25', '7', '0', 'small', '0', '8-9', '2', '0', '1', '1',
                              '7', '0', '1', '0', '0', '18500'),
            'dry-stars': ('1288,464', '12', '0', '0', 'small', '0', '8-11', '2', '0', '1', '1',
                          '7', '0', '1', '0', '0', '20850'),
            'moray-stars': ('632,240', '15', '0', '0', 'small', '0', '8-3', '1', '1', '1', '1',
                            '7', '2', '0', '0', '2000', '12900'),
            'tower3-stars': ('385,448', '1', '3', '0', 'super', '0', '3-8', '2', '0', '1', '0',
                             '7', '0', '3', '0', '0', '19950'),
            'skyway-stars': ('5320,480', '10', '2', '0', 'small', '0', '3-2', '1', '0', '1', '1',
                             '7', '2', '0', '0', '800', '17200'),
        }
        if state != expected[route]:
            raise SystemExit(f'Unexpected {route} result')
    if route == 'sky-bonus':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint',
                                          'star_mask', 'pipes', 'doors', 'side_exits', 'goal_points', 'time_bonus'))
        if state != ('2136,560', '40', '0', '0', 'super', '2', '7-4', '1', '1', '1', '1',
                     '7', '3', '0', '0', '800', '12400'):
            raise SystemExit('Unexpected World 7-4 bonus shaft result')
    if route == 'sky-spin':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes', 'side_exits'))
        if state != ('2136,560', '17', '0', '0', 'small', '0', '7-4', '1', '1', '1', '1', '7', '1', '0'):
            raise SystemExit('Unexpected World 7-4 spin result')
    if route == 'pulse-caps':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        if state != ('3384,480', '10', '1', '0', 'small', '0', '5-5', '1', '0', '1', '1', '5', '0'):
            raise SystemExit('Unexpected World 5-A result')
    if route == 'ice-fields':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'final_view', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        if state != ('4328,448', '13', '7', '0', 'small', '0', '5-6', '1', '0', '1', '1', '7', '0'):
            raise SystemExit('Unexpected World 5-B result')
    if route in ('spin-river', 'spin-river-secret'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        normal = ('1448,480', '8', '1', '0', 'small', '0', '2-7', '2', '1', '1', '3', '1')
        secret = ('840,496', '8', '2', '0', 'small', '0', '2-7', '3', '1', '1', '7', '2')
        if state != (normal if route == 'spin-river' else secret):
            raise SystemExit(f'Unexpected World 2-A result for {route}')
    if route == 'sharks':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        if state != ('744,224', '9', '0', '0', 'small', '0', '1-6', '1', '1', '1', '7', '4'):
            raise SystemExit('Unexpected World 1-A result')
    if route == 'striders':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        if state != ('792,224', '15', '9', '0', 'small', '0', '3-4', '2', '1', '1', '2', '4'):
            raise SystemExit('Unexpected World 3-A result')
    if route == 'jumping-fish':
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        if state != ('1048,320', '16', '6', '0', 'small', '0', '3-6', '2', '1', '1', '7', '1'):
            raise SystemExit('Unexpected World 3-C result')
    if route in ('pipe-maze', 'pipe-stars'):
        state += tuple(fields[k] for k in ('final_course', 'final_area', 'cleared', 'checkpoint', 'star_mask', 'pipes'))
        pickups = ('7', '4') if route == 'pipe-stars' else ('0', '0')
        if state != ('3352,480', '3', '0', '0', 'small', '0', '3-5', '1', '1', '1', *pickups):
            raise SystemExit('Unexpected World 3-B result')
    if route in WARP_ROUTES:
        state += tuple(fields[k] for k in ('final_course', 'cleared', 'warp_world'))
        start, target, _ = WARP_ROUTES[route]
        if state != ('659,236', '0', '0', '0', 'small', '0', start, '1', str(target)):
            raise SystemExit('Unexpected world cannon result')
    if route in ('rescue', 'rescue-run', 'castle-stairs'):
        stairs = route == 'castle-stairs'
        linked = route == 'rescue-run'
        state += tuple(fields[k] for k in ('doors', 'final_course', 'final_area', 'final_view', 'cleared',
                                           'star_mask', 'checkpoint', 'total_star_coins', 'seconds', 'time_bonus'))
        if state != ('864,416', '39' if linked else '6', '3', '0', 'fire' if linked else 'super',
                     '10' if linked else '0', '9', '8-12', '3', '0', '1', '5' if stairs else '7', '1',
                     '52' if linked else '2' if stairs else '3', '0', '33050' if stairs else '32700'):
            raise SystemExit('Unexpected final castle rescue result')
    if route == 'maze':
        state += tuple(fields[k] for k in ('doors', 'final_course', 'final_area', 'final_view', 'cleared', 'star_mask',
                                            'checkpoint'))
        if state != ('2624,416', '6', '3', '0', 'super', '0', '8', '8-12', '2', '0', '0', '7', '1'):
            raise SystemExit('Unexpected final castle maze result')
    if route == 'burner':
        state += tuple(fields[k] for k in ('doors', 'final_course', 'final_area', 'final_view', 'cleared', 'star_mask'))
        if state != ('40,1744', '6', '2', '0', 'super', '0', '5', '8-12', '1', '5', '0', '1'):
            raise SystemExit('Unexpected final castle burner hall result')
    if route == 'mirror':
        state += tuple(fields[k] for k in ('doors', 'final_course', 'final_area', 'final_view', 'cleared'))
        if state != ('1344,240', '5', '0', '0', 'super', '0', '2', '8-12', '1', '2', '0'):
            raise SystemExit('Unexpected final castle mirror chamber result')
    if route in contacts:
        if state[:5] != contacts[route] or fields['star_mask'] != '1' or fields['pipes'] != '0':
            raise SystemExit(f'Unexpected World 1-1 {route} result')
    if route in ('pipe', 'finish', 'fire', 'stars'):
        state += tuple(fields[k] for k in ('pipes', 'final_area', 'final_view'))
        if fields['pipes'] != '2' or fields['final_area'] != '1' or fields['deaths'] != '0':
            raise SystemExit('The underground round trip did not complete')
        if 'star_mask' in fields:
            expected_mask = {'stars': '7', 'fire': '0'}.get(route, '1')
            if fields['star_mask'] != expected_mask:
                raise SystemExit('Unexpected Star Coin collection')
    if route == 'pipe' and state[:5] != ('3336,451', '26', '2', '0', 'super'):
        raise SystemExit('Unexpected World 1-1 pipe result')
    if route in ('finish', 'fire', 'stars'):
        coins, stomps = ('32', '5') if route == 'stars' else ('29', '2')
        state += tuple(fields[k] for k in ('cleared', 'goal_points', 'goal_one_up'))
        if (state[-3:] != ('1', '0', '1') or fields['coins'] != coins or fields['stomps'] != stomps
                or fields['form'] != ('fire' if route == 'fire' else 'super') or fields['player'] != '4248,480'):
            raise SystemExit('Unexpected World 1-1 goal result')
    if route == 'stars':
        if fields.get('star_coins') != '3' or fields.get('star_mask') != '7':
            raise SystemExit('The route requires all three Star Coins')
        state += (fields['star_mask'],)
    if route in ('relay', 'relay-secret', 'canopy', 'summit', 'tower', 'ascent', 'vault', 'spire', 'walls', 'tower-passage', 'duel', 'ridge', 'sky',
                 'castle', 'castle-clear', 'hall', 'castle-stars', 'bridge', 'desert', 'desert-stars', 'dunes', 'cloud', 'cloud-run',
                 'chute', 'chute-run', 'sewer', 'sewer-run', 'flood', 'flood-run', 'drain', 'drain-run', 'oasis', 'oasis-run', 'wheel-bonus', 'wheels', 'wheels-run', 'blocks', 'blocks-run', 'drift', 'drift-run', 'iron', 'iron-run', 'barrage', 'barrage-run', 'tomb', 'tomb-run', 'mummy', 'mini-castle', 'mummy-run', 'shore', 'shore-run', 'shoal', 'shoal-run', 'jets', 'jets-run', 'coast', 'coast-run', 'treetops', 'treetops-run', 'skyway', 'skyway-run', 'fence', 'fence-run', 'dodge', 'dodge-run', 'doorway', 'doorway-run', 'loft', 'loft-run', 'tower3', 'tower3-run', 'reef', 'reef-run', 'coral', 'coral-run', 'surge', 'surge-run', 'lagoon', 'lagoon-run', 'foyer', 'foyer-run', 'stairs', 'stairs-run', 'parlor', 'parlor-run', 'pumpkin', 'pumpkin-run', 'gallery', 'gallery-run', 'stairwell', 'stairwell-run', 'haunt', 'haunt-run', 'shortcut', 'shortcut-run', 'skewers', 'skewers-run', 'whomps', 'whomps-run', 'castle-gate', 'castle-gate-run', 'skipper', 'skipper-run', 'snow', 'snow-run', 'frost', 'frost-run', 'glide', 'glide-run', 'tower5', 'tower5-run', 'manor', 'manor-run', 'caps', 'caps-run', 'petey', 'petey-run', 'cliff', 'cliff-run', 'tide', 'tide-run', 'tower6', 'tower6-run', 'forest', 'forest-run', 'firebars', 'firebars-run', 'lava-tower', 'lava-tower-run', 'whirlpool', 'whirlpool-run', 'spin-cliffs', 'spin-cliffs-run', 'tank-castle', 'tank-castle-run', 'snake', 'snake-run', 'eruption', 'eruption-run', 'brigade', 'brigade-run', 'volcano', 'volcano-run', 'balance', 'balance-toss', 'balance-run', 'dry-castle', 'dry-castle-run', 'scuttle', 'scuttle-run', 'moray', 'moray-run', 'crusher-tower', 'crusher-tower-run', 'cistern', 'cistern-run', 'graveyard', 'graveyard-run', 'graveyard-stars', 'graveyard-stars-run', 'ice-gate', 'shaft'):
        state += tuple(fields[k] for k in ('cleared', 'final_course', 'final_area', 'pipes', 'total_star_coins',
                                           'star_mask', 'goal_points', 'goal_one_up'))
        target = {
            'relay': ('744,240', '54', '0', '0', 'small', '1', '1', '1-2', '2', '1', '4', '1', '200', '0'),
            'relay-secret': ('1560,240', '49', '0', '0', 'small', '1', '1', '1-2', '2', '1', '5', '5', '200', '0'),
            'canopy': ('4200,992', '64', '1', '0', 'small', '1', '1', '1-3', '1', '0', '4', '0', '400', '0'),
            'summit': ('4200,992', '78', '0', '0', 'small', '1', '1', '1-3', '1', '0', '7', '7', '4000', '0'),
            'ridge': ('3816,480', '27', '2', '0', 'small', '2', '1', '1-4', '1', '0', '10', '0', '8000', '0'),
            'sky': ('6376,752', '41', '4', '0', 'small', '2', '1', '1-5', '1', '0', '12', '3', '1000', '0'),
            'castle': ('4280,432', '57', '2', '0', 'small', '2', '0', '1-8', '1', '0', '13', '2', '0', '0'),
            'hall': ('4280,432', '16', '2', '0', 'small', '0', '0', '1-8', '1', '0', '1', '2', '0', '0'),
            'castle-clear': ('1288,464', '57', '2', '0', 'small', '2', '1', '1-8', '3', '0', '13', '2', '0', '0'),
            'desert-stars': ('1016,496', '21', '0', '0', 'small', '0', '1', '2-1', '2', '1', '3', '7', '800', '0'),
            'desert': ('1016,496', '24', '0', '0', 'small', '0', '1', '2-1', '2', '1', '1', '1', '800', '0'),
            'fence': ('1360,2248', '0', '0', '0', 'small', '0', '0', '3-8', '1', '0', '0', '0', '0', '0'),
            'dodge': ('1382,2088', '0', '0', '0', 'small', '0', '0', '3-8', '1', '0', '0', '0', '0', '0'),
            'doorway': ('49,1864', '0', '0', '0', 'small', '0', '0', '3-8', '1', '0', '0', '0', '0', '0'),
            'loft': ('1064,1120', '0', '0', '0', 'small', '0', '0', '3-8', '1', '0', '0', '0', '0', '0'),
            'reef': ('298,170', '1', '0', '0', 'small', '0', '0', '3-3', '2', '1', '0', '0', '0', '0'),
            'reef-run': ('298,170', '94', '0', '0', 'small', '3', '0', '3-3', '2', '1', '15', '0', '0', '0'),
            'coral': ('1224,496', '4', '0', '0', 'small', '0', '0', '3-3', '2', '1', '1', '1', '0', '0'),
            'surge': ('1712,34', '7', '0', '0', 'small', '0', '0', '3-3', '2', '1', '1', '1', '0', '0'),
            'lagoon': ('760,224', '16', '0', '0', 'small', '0', '1', '3-3', '1', '2', '1', '1', '200', '0'),
            'foyer': ('412,1216', '0', '0', '0', 'small', '0', '0', '3-7', '1', '0', '0', '0', '0', '0'),
            'stairs': ('1425,1200', '10', '0', '0', 'small', '0', '0', '3-7', '1', '0', '0', '0', '0', '0'),
            'parlor': ('1814,1264', '10', '0', '0', 'super', '0', '0', '3-7', '1', '0', '0', '0', '0', '0'),
            'pumpkin': ('1920,1264', '18', '4', '0', 'super', '0', '0', '3-7', '1', '0', '1', '1', '0', '0'),
            'gallery': ('1608,960', '18', '4', '0', 'super', '0', '0', '3-7', '1', '0', '2', '3', '0', '0'),
            'stairwell': ('216,960', '18', '4', '0', 'super', '0', '0', '3-7', '2', '0', '2', '3', '0', '0'),
            'haunt': ('1672,208', '18', '4', '0', 'super', '1', '1', '3-7', '3', '0', '2', '3', '0', '1'),
            'shortcut': ('744,224', '18', '4', '0', 'super', '0', '1', '3-7', '3', '0', '2', '3', '200', '0'),
            'coral-run': ('1224,496', '97', '0', '0', 'small', '3', '0', '3-3', '2', '1', '16', '1', '0', '0'),
            'surge-run': ('1712,34', '0', '0', '0', 'small', '4', '0', '3-3', '2', '1', '16', '1', '0', '0'),
            'lagoon-run': ('760,224', '9', '0', '0', 'small', '4', '1', '3-3', '1', '2', '16', '1', '200', '0'),
            'foyer-run': ('412,1216', '9', '0', '0', 'small', '4', '0', '3-7', '1', '0', '16', '0', '0', '0'),
            'stairs-run': ('1425,1200', '19', '0', '0', 'small', '4', '0', '3-7', '1', '0', '16', '0', '0', '0'),
            'parlor-run': ('1814,1264', '19', '0', '0', 'super', '4', '0', '3-7', '1', '0', '16', '0', '0', '0'),
            'pumpkin-run': ('1920,1264', '27', '4', '0', 'super', '4', '0', '3-7', '1', '0', '17', '1', '0', '0'),
            'gallery-run': ('1608,960', '27', '4', '0', 'super', '4', '0', '3-7', '1', '0', '18', '3', '0', '0'),
            'stairwell-run': ('216,960', '27', '4', '0', 'super', '4', '0', '3-7', '2', '0', '18', '3', '0', '0'),
            'manor': ('1992,224', '40', '0', '0', 'small', '0', '1', '5-8', '3', '0', '0', '0', '100', '0'),
            'manor-run': ('1992,224', '22', '1', '0', 'super', '6', '1', '5-8', '3', '0', '20', '0', '100', '0'),
            'caps': ('4120,480', '12', '6', '0', 'small', '0', '1', '5-4', '1', '0', '1', '4', '200', '0'),
            'caps-run': ('4120,480', '36', '6', '0', 'super', '6', '1', '5-4', '1', '0', '21', '4', '200', '0'),
            'petey': ('789,480', '21', '13', '0', 'small', '0', '1', '5-10', '2', '0', '1', '1', '0', '0'),
            'petey-run': ('789,480', '59', '13', '0', 'super', '6', '1', '5-10', '2', '0', '22', '1', '0', '0'),
            'cliff': ('4296,480', '10', '3', '0', 'small', '0', '1', '6-1', '1', '0', '0', '0', '200', '0'),
            'cliff-run': ('4296,480', '74', '3', '0', 'super', '6', '1', '6-1', '1', '0', '22', '0', '200', '0'),
            'tide': ('2536,208', '28', '0', '0', 'small', '0', '1', '6-2', '1', '2', '0', '0', '1000', '0'),
            'tide-run': ('2536,208', '90', '0', '0', 'super', '6', '1', '6-2', '1', '2', '22', '0', '800', '0'),
            'tower6': ('369,439', '12', '3', '0', 'small', '0', '1', '6-9', '2', '0', '0', '0', '0', '0'),
            'tower6-run': ('374,436', '5', '3', '0', 'super', '7', '1', '6-9', '2', '0', '22', '0', '0', '0'),
            'forest': ('3272,768', '23', '0', '0', 'small', '0', '1', '6-3', '1', '6', '1', '2', '800', '0'),
            'forest-run': ('3272,768', '34', '0', '0', 'super', '7', '1', '6-3', '1', '4', '22', '0', '100', '0'),
            'firebars': ('3880,480', '15', '0', '0', 'small', '0', '1', '6-4', '1', '4', '1', '4', '400', '0'),
            'firebars-run': ('3880,480', '52', '0', '0', 'super', '7', '1', '6-4', '1', '2', '22', '0', '400', '0'),
            'lava-tower': ('476,467', '8', '5', '0', 'small', '0', '1', '6-10', '2', '0', '0', '0', '0', '0'),
            'lava-tower-run': ('476,467', '61', '5', '0', 'small', '7', '1', '6-10', '2', '0', '22', '0', '0', '0'),
            'whirlpool': ('552,240', '18', '0', '0', 'small', '0', '1', '6-5', '1', '5', '3', '7', '400', '0'),
            'whirlpool-run': ('552,240', '79', '0', '0', 'small', '7', '1', '6-5', '1', '5', '25', '7', '400', '0'),
            'spin-cliffs': ('1704,672', '48', '1', '0', 'small', '0', '1', '6-6', '3', '2', '3', '7', '400', '0'),
            'spin-cliffs-run': ('1704,672', '27', '1', '0', 'small', '8', '1', '6-6', '3', '2', '28', '7', '400', '0'),
            'snake': ('387,464', '27', '3', '0', 'small', '0', '1', '8-10', '2', '0', '3', '7', '0', '0'),
            'snake-run': ('387,464', '33', '3', '0', 'super', '10', '1', '8-10', '2', '0', '49', '7', '0', '0'),
            'eruption': ('3880,464', '23', '6', '0', 'super', '0', '1', '8-8', '1', '0', '2', '5', '400', '0'),
            'eruption-run': ('3880,464', '3', '6', '0', 'super', '10', '1', '8-8', '1', '0', '46', '5', '400', '0'),
            'brigade': ('5096,608', '9', '10', '0', 'super', '0', '1', '8-7', '1', '0', '3', '7', '800', '0'),
            'brigade-run': ('5096,608', '79', '10', '0', 'super', '9', '1', '8-7', '1', '0', '44', '7', '800', '0'),
            'volcano': ('792,448', '5', '2', '0', 'super', '0', '1', '8-6', '2', '0', '3', '7', '800', '0'),
            'volcano-run': ('792,448', '70', '2', '0', 'super', '9', '1', '8-6', '2', '0', '41', '7', '800', '0'),
            'balance': ('408,496', '18', '4', '0', 'small', '0', '1', '8-5', '2', '1', '3', '7', '400', '0'),
            'balance-toss': ('408,496', '18', '4', '0', 'small', '0', '1', '8-5', '2', '1', '3', '7', '400', '0'),
            'balance-run': ('408,496', '65', '4', '0', 'small', '9', '1', '8-5', '2', '1', '38', '7', '400', '0'),
            'dry-castle': ('1288,464', '13', '0', '0', 'small', '0', '1', '8-11', '2', '0', '0', '0', '0', '0'),
            'dry-castle-run': ('1288,464', '47', '0', '0', 'small', '9', '1', '8-11', '2', '0', '35', '0', '0', '0'),
            'scuttle': ('4472,752', '26', '4', '0', 'small', '0', '1', '8-4', '1', '0', '2', '3', '800', '0'),
            'scuttle-run': ('4472,752', '34', '4', '0', 'small', '9', '1', '8-4', '1', '0', '35', '3', '800', '0'),
            'moray': ('632,240', '14', '0', '0', 'small', '0', '1', '8-3', '1', '2', '2', '5', '2000', '0'),
            'moray-run': ('632,240', '8', '0', '0', 'small', '9', '1', '8-3', '1', '2', '33', '5', '2000', '0'),
            'crusher-tower': ('424,432', '22', '8', '0', 'small', '0', '1', '8-9', '2', '0', '0', '0', '0', '0'),
            'crusher-tower-run': ('424,432', '94', '8', '0', 'small', '8', '1', '8-9', '2', '0', '31', '0', '0', '0'),
            'cistern': ('536,224', '12', '0', '0', 'small', '0', '1', '8-2', '1', '6', '0', '0', '200', '0'),
            'cistern-run': ('536,224', '72', '0', '0', 'small', '8', '1', '8-2', '1', '6', '31', '0', '200', '0'),
            'graveyard-stars': ('4136,736', '8', '9', '0', 'small', '0', '1', '8-1', '1', '0', '3', '7', '800', '0'),
            'graveyard-stars-run': ('4136,736', '61', '9', '0', 'small', '8', '1', '8-1', '1', '0', '32', '7', '800', '0'),
            'graveyard': ('4136,736', '7', '9', '0', 'small', '0', '1', '8-1', '1', '0', '2', '6', '2000', '0'),
            'graveyard-run': ('4136,736', '60', '9', '0', 'small', '8', '1', '8-1', '1', '0', '31', '6', '2000', '0'),
            'tank-castle': ('941,496', '26', '11', '0', 'small', '0', '1', '6-11', '2', '0', '1', '2', '0', '0'),
            'tank-castle-run': ('941,496', '53', '11', '0', 'small', '8', '1', '6-11', '2', '0', '29', '2', '0', '0'),
            'ice-gate': ('5040,384', '21', '10', '0', 'small', '0', '0', '5-10', '1', '0', '1', '1', '0', '0'),
            'shaft': ('712,240', '15', '0', '0', 'small', '0', '1', '5-8', '3', '0', '0', '0', '400', '0'),
            'tower5': ('353,464', '12', '3', '0', 'small', '0', '1', '5-9', '2', '0', '1', '2', '0', '0'),
            'tower5-run': ('353,464', '71', '3', '0', 'super', '5', '1', '5-9', '2', '0', '19', '2', '0', '0'),
            'glide': ('4584,1008', '7', '8', '0', 'small', '0', '1', '5-3', '1', '0', '1', '1', '100', '0'),
            'glide-run': ('4584,1008', '84', '8', '0', 'super', '5', '1', '5-3', '1', '0', '20', '1', '100', '0'),
            'frost': ('632,944', '2', '2', '0', 'small', '0', '1', '5-2', '1', '2', '0', '0', '100', '0'),
            'frost-run': ('632,944', '56', '2', '0', 'super', '5', '1', '5-2', '1', '2', '18', '0', '100', '0'),
            'snow': ('4792,480', '10', '8', '0', 'small', '0', '1', '5-1', '1', '0', '0', '0', '100', '0'),
            'snow-run': ('4792,480', '53', '8', '0', 'super', '5', '1', '5-1', '1', '0', '18', '0', '100', '0'),
            'skipper': ('1029,336', '13', '3', '0', 'small', '0', '1', '3-9', '2', '0', '0', '0', '0', '0'),
            'skipper-run': ('1029,336', '41', '3', '0', 'super', '5', '1', '3-9', '2', '0', '18', '0', '0', '0'),
            'castle-gate': ('3608,480', '13', '0', '0', 'small', '0', '0', '3-9', '1', '0', '0', '0', '0', '0'),
            'castle-gate-run': ('3608,480', '41', '0', '0', 'super', '5', '0', '3-9', '1', '0', '18', '0', '0', '0'),
            'whomps': ('1919,384', '6', '0', '0', 'small', '0', '0', '3-9', '1', '0', '0', '0', '0', '0'),
            'whomps-run': ('1919,384', '33', '0', '0', 'super', '5', '0', '3-9', '1', '0', '18', '0', '0', '0'),
            'skewers': ('1412,448', '6', '0', '0', 'small', '0', '0', '3-9', '1', '0', '0', '0', '0', '0'),
            'skewers-run': ('1412,448', '33', '0', '0', 'super', '5', '0', '3-9', '1', '0', '18', '0', '0', '0'),
            'haunt-run': ('1672,208', '27', '4', '0', 'super', '5', '1', '3-7', '3', '0', '18', '3', '0', '1'),
            'shortcut-run': ('744,224', '27', '4', '0', 'super', '4', '1', '3-7', '3', '0', '18', '3', '200', '0'),
            'tower3': ('385,448', '0', '2', '0', 'small', '0', '1', '3-8', '2', '0', '0', '0', '0', '0'),
            'fence-run': ('1360,2248', '93', '0', '0', 'small', '3', '0', '3-8', '1', '0', '15', '0', '0', '0'),
            'dodge-run': ('1382,2088', '93', '0', '0', 'small', '3', '0', '3-8', '1', '0', '15', '0', '0', '0'),
            'doorway-run': ('49,1864', '93', '0', '0', 'small', '3', '0', '3-8', '1', '0', '15', '0', '0', '0'),
            'loft-run': ('1064,1120', '93', '0', '0', 'small', '3', '0', '3-8', '1', '0', '15', '0', '0', '0'),
            'tower3-run': ('385,448', '93', '2', '0', 'small', '3', '1', '3-8', '2', '0', '15', '0', '0', '0'),
            'skyway': ('5320,480', '11', '2', '0', 'small', '0', '1', '3-2', '1', '0', '1', '2', '800', '0'),
            'skyway-run': ('5320,480', '93', '2', '0', 'small', '3', '1', '3-2', '1', '0', '15', '2', '800', '0'),
            'treetops': ('1892,480', '3', '1', '0', 'small', '0', '0', '3-2', '1', '0', '0', '0', '0', '0'),
            'treetops-run': ('1892,480', '85', '1', '0', 'small', '3', '0', '3-2', '1', '0', '14', '0', '0', '0'),
            'coast': ('488,224', '4', '0', '0', 'small', '0', '1', '3-1', '1', '2', '0', '0', '400', '0'),
            'coast-run': ('488,224', '82', '0', '0', 'small', '3', '1', '3-1', '1', '2', '14', '0', '400', '0'),
            'jets': ('2632,490', '2', '0', '0', 'small', '0', '0', '3-1', '2', '1', '0', '0', '0', '0'),
            'shoal': ('1320,392', '1', '0', '0', 'small', '0', '0', '3-1', '2', '1', '0', '0', '0', '0'),
            'jets-run': ('2632,490', '80', '0', '0', 'small', '3', '0', '3-1', '2', '1', '14', '0', '0', '0'),
            'shoal-run': ('1320,392', '79', '0', '0', 'small', '3', '0', '3-1', '2', '1', '14', '0', '0', '0'),
            'shore': ('328,440', '0', '0', '0', 'small', '0', '0', '3-1', '2', '1', '0', '0', '0', '0'),
            'shore-run': ('328,440', '78', '0', '0', 'small', '3', '0', '3-1', '2', '1', '14', '0', '0', '0'),
            'mini-castle': ('1013,464', '14', '1', '0', 'mini', '0', '1', '2-9', '3', '0', '0', '0', '0', '0'),
            'mummy': ('1012,464', '17', '2', '0', 'small', '0', '1', '2-9', '3', '0', '0', '0', '0', '0'),
            'mummy-run': ('1012,464', '78', '2', '0', 'small', '3', '1', '2-9', '3', '0', '14', '0', '0', '0'),
            'tomb': ('599,464', '17', '1', '0', 'small', '0', '0', '2-9', '3', '0', '0', '0', '0', '0'),
            'tomb-run': ('599,464', '78', '1', '0', 'small', '3', '0', '2-9', '3', '0', '14', '0', '0', '0'),
            'barrage': ('954,409', '14', '1', '0', 'small', '0', '0', '2-9', '2', '0', '0', '0', '0', '0'),
            'barrage-run': ('954,409', '75', '1', '0', 'small', '3', '0', '2-9', '2', '0', '14', '0', '0', '0'),
            'iron': ('64,384', '14', '0', '0', 'small', '0', '0', '2-9', '2', '0', '0', '0', '0', '0'),
            'iron-run': ('64,384', '75', '0', '0', 'small', '3', '0', '2-9', '2', '0', '14', '0', '0', '0'),
            'drift': ('1768,496', '13', '0', '0', 'small', '0', '1', '2-6', '1', '2', '0', '0', '200', '0'),
            'drift-run': ('1768,496', '61', '0', '0', 'small', '3', '1', '2-6', '1', '2', '14', '0', '200', '0'),
            'blocks': ('1256,480', '17', '0', '0', 'small', '0', '1', '2-5', '2', '1', '0', '0', '100', '0'),
            'blocks-run': ('1256,480', '48', '0', '0', 'small', '3', '1', '2-5', '2', '1', '14', '0', '100', '0'),
            'wheel-bonus': ('353,448', '20', '3', '0', 'small', '0', '1', '2-8', '3', '1', '1', '2', '0', '0'),
            'wheels': ('353,448', '23', '2', '0', 'small', '0', '1', '2-8', '3', '2', '0', '0', '0', '0'),
            'wheels-run': ('353,448', '31', '2', '0', 'small', '3', '1', '2-8', '3', '2', '14', '0', '0', '0'),
            'oasis': ('4696,480', '2', '5', '0', 'small', '0', '1', '2-4', '1', '0', '0', '0', '400', '0'),
            'oasis-run': ('4696,480', '8', '5', '0', 'small', '3', '1', '2-4', '1', '0', '14', '0', '400', '0'),
            'drain': ('936,240', '19', '0', '0', 'small', '0', '1', '2-3', '1', '1', '0', '0', '800', '0'),
            'drain-run': ('936,240', '6', '0', '0', 'small', '3', '1', '2-3', '1', '1', '14', '0', '800', '0'),
            'flood': ('1817,1744', '9', '0', '0', 'small', '0', '0', '2-3', '2', '1', '0', '0', '0', '0'),
            'sewer': ('1858,304', '0', '0', '0', 'small', '0', '0', '2-3', '2', '1', '0', '0', '0', '0'),
            'flood-run': ('1817,1744', '96', '0', '0', 'small', '2', '0', '2-3', '2', '1', '14', '0', '0', '0'),
            'sewer-run': ('1858,304', '87', '0', '0', 'small', '2', '0', '2-3', '2', '1', '14', '0', '0', '0'),
            'chute': ('692,928', '0', '0', '0', 'small', '0', '0', '2-3', '2', '1', '0', '0', '0', '0'),
            'chute-run': ('692,928', '87', '0', '0', 'small', '2', '0', '2-3', '2', '1', '14', '0', '0', '0'),
            'cloud': ('5048,944', '6', '1', '0', 'small', '0', '1', '2-2', '1', '0', '0', '0', '100', '0'),
            'cloud-run': ('5048,944', '87', '1', '0', 'small', '2', '1', '2-2', '1', '0', '14', '0', '100', '0'),
            'dunes': ('1016,496', '81', '0', '0', 'small', '2', '1', '2-1', '2', '1', '14', '1', '800', '0'),
            'bridge': ('1288,464', '16', '2', '0', 'small', '0', '1', '1-8', '3', '0', '1', '2', '0', '0'),
            'castle-stars': ('4278,432', '20', '2', '0', 'small', '0', '0', '1-8', '1', '2', '3', '7', '0', '0'),
            'duel': ('353,496', '17', '4', '0', 'small', '2', '1', '1-7', '2', '0', '10', '7', '0', '0'),
            'spire': ('327,224', '17', '1', '0', 'small', '2', '0', '1-7', '1', '0', '10', '7', '0', '0'),
            'tower-passage': ('353,496', '29', '4', '0', 'small', '0', '1', '1-7', '2', '1', '2', '3', '0', '0'),
            'walls': ('327,224', '39', '1', '0', 'small', '0', '0', '1-7', '1', '0', '3', '7', '0', '0'),
            'vault': ('472,1344', '7', '1', '0', 'small', '2', '0', '1-7', '1', '0', '9', '3', '0', '0'),
            'ascent': ('430,1040', '99', '1', '0', 'small', '1', '0', '1-7', '1', '0', '9', '5', '0', '0'),
            'tower': ('488,1632', '96', '1', '0', 'small', '1', '0', '1-7', '1', '0', '8', '1', '0', '0'),
        }[route]
        if state != target:
            raise SystemExit(f'Unexpected {route} result in World {target[7]}')
        if route == 'relay-secret' and fields.get('final_view') != '1':
            raise SystemExit('Unexpected final room for the World 1-2 secret flag')
    if route in ('chute', 'chute-run', 'sewer', 'sewer-run', 'flood', 'flood-run', 'drain', 'drain-run', 'oasis', 'oasis-run', 'wheel-bonus', 'wheels', 'wheels-run', 'blocks', 'blocks-run', 'drift', 'drift-run', 'iron', 'iron-run', 'barrage', 'barrage-run', 'tomb', 'tomb-run', 'mummy', 'mini-castle', 'mummy-run', 'shore', 'shore-run', 'shoal', 'shoal-run', 'jets', 'jets-run', 'coast', 'coast-run', 'treetops', 'treetops-run', 'skyway', 'skyway-run', 'fence', 'fence-run', 'dodge', 'dodge-run', 'doorway', 'doorway-run', 'loft', 'loft-run', 'tower3', 'tower3-run', 'reef', 'reef-run', 'coral', 'coral-run', 'surge', 'surge-run', 'lagoon', 'lagoon-run', 'foyer', 'foyer-run', 'stairs', 'stairs-run', 'parlor', 'parlor-run', 'pumpkin', 'pumpkin-run', 'gallery', 'gallery-run', 'stairwell', 'stairwell-run', 'haunt', 'haunt-run', 'shortcut', 'shortcut-run', 'skewers', 'skewers-run', 'whomps', 'whomps-run', 'castle-gate', 'castle-gate-run', 'skipper', 'skipper-run', 'snow', 'snow-run', 'frost', 'frost-run', 'glide', 'glide-run', 'tower5', 'tower5-run', 'manor', 'manor-run', 'caps', 'caps-run', 'petey', 'petey-run', 'cliff', 'cliff-run', 'tide', 'tide-run', 'tower6', 'tower6-run', 'forest', 'forest-run', 'firebars', 'firebars-run', 'lava-tower', 'lava-tower-run', 'whirlpool', 'whirlpool-run', 'spin-cliffs', 'spin-cliffs-run', 'tank-castle', 'tank-castle-run', 'snake', 'snake-run', 'eruption', 'eruption-run', 'brigade', 'brigade-run', 'volcano', 'volcano-run', 'balance', 'balance-toss', 'balance-run', 'dry-castle', 'dry-castle-run', 'scuttle', 'scuttle-run', 'moray', 'moray-run', 'crusher-tower', 'crusher-tower-run', 'cistern', 'cistern-run', 'graveyard', 'graveyard-run', 'graveyard-stars', 'graveyard-stars-run', 'ice-gate', 'shaft'):
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        status += (fields.get('side_exits', '0'),)
        target = (('1', '0', '15850', '1', '0', '0') if route.startswith('snake') else
                  ('1', '0', '16750', '0', '0', '0') if route.startswith('eruption') else
                  ('1', '0', '16450', '0', '0', '0') if route.startswith('brigade') else
                  ('1', '0', '16350', '0', '0', '1') if route.startswith('volcano') else
                  ('0', '0', '13100', '0', '0', '0') if route.startswith('balance') else
                  ('1', '0', '22100', '1', '0', '0') if route.startswith('dry-castle') else
                  ('1', '0', '12800', '0', '0', '0') if route.startswith('scuttle') else
                  ('1', '0', '13350', '0', '1', '0') if route.startswith('moray') else
                  ('1', '0', '19150', '1', '0', '0') if route.startswith('crusher-tower') else
                  ('1', '0', '10850', '0', '1', '0') if route.startswith('cistern') else
                  ('1', '0', '12850', '0', '0', '2') if route.startswith('graveyard-stars') else
                  ('1', '0', '13300', '0', '0', '0') if route.startswith('graveyard') else
                  ('1', '0', '20400', '2', '0', '0') if route.startswith('tank-castle') else
                  ('1', '0', '14150', '0', '0', '0') if route.startswith('spin-cliffs') else
                  ('1', '0', '12550', '0', '1', '1') if route.startswith('whirlpool') else
                  ('1', '0', '18500' if route == 'lava-tower' else '18100', '1', '0', '0') if route.startswith('lava-tower') else
                  ('1', '0', '10250' if route == 'firebars' else '10750', '0', '2', '0') if route.startswith('firebars') else
                  ('1', '0', '17450' if route == 'forest' else '17550', '0', '0', '0') if route.startswith('forest') else
                  ('1', '0', '21850' if route == 'tower6' else '21350', '3', '0', '0') if route.startswith('tower6') else
                  ('1', '0', '20800' if route == 'tide' else '20750', '0', '2', '0') if route.startswith('tide') else
                  ('1', '0', '12950', '0', '0', '0') if route.startswith('cliff') else
                  ('1', '0', '20150', '1', '0', '0') if route.startswith('petey') else
                  ('1', '0', '10600', '0', '0', '0') if route.startswith('caps') else
                  ('0', '0', '15350', '1', '0', '0') if route.startswith('manor') else
                  ('1', '461', '0', '0', '0', '0') if route == 'ice-gate' else
                  ('0', '0', '17750', '1', '1', '0') if route == 'shaft' else
                  ('0', '0', '18600', '1', '0', '0') if route.startswith('tower5') else
                  ('1', '0', '12950', '0', '0', '0') if route == 'glide' else
                  ('1', '0', '12900', '0', '0', '0') if route == 'glide-run' else
                  ('1', '0', '17550', '0', '0', '0') if route.startswith('frost') else
                  ('1', '0', '18200', '0', '0', '0') if route.startswith('snow') else
                  ('1', '0', '20500', '1', '0', '0') if route.startswith('skipper') else
                  ('1', '454', '0', '0', '0', '0') if route.startswith('castle-gate') else
                  ('1', '475', '0', '0', '0', '0') if route.startswith('whomps') else
                  ('1', '479', '0', '0', '0', '0') if route.startswith('skewers') else
                  ('0', '0', '14950', '5', '1', '0') if route.startswith('shortcut') else
                  ('0', '0', '14200', '6', '0', '0') if route.startswith('haunt') else
                  ('0', '301', '0', '5', '0', '0') if route.startswith('stairwell') else
                  ('0', '331', '0', '4', '0', '0') if route.startswith('gallery') else
                  ('0', '354', '0', '4', '0', '0') if route.startswith('pumpkin') else
                  ('0', '368', '0', '2', '0', '0') if route.startswith('parlor') else
                  ('0', '377', '0', '0', '0', '0') if route.startswith('stairs') else
                  ('0', '391', '0', '0', '0', '0') if route.startswith('foyer') else
                  ('1', '0', '20700', '0', '1', '0') if route.startswith('lagoon') else
                  ('1', '454', '0', '0', '0', '0') if route.startswith('surge') else
                  ('0', '466', '0', '0', '0', '0') if route.startswith('coral') else
                  ('0', '492', '0', '0', '0', '0') if route.startswith('reef') else
                  ('0', '0', '22050', '3', '0', '0') if route.startswith('tower3') else
                  ('0', '459', '0', '2', '3', '0') if route.startswith('loft') else
                  ('0', '470', '0', '1', '2', '0') if route.startswith('doorway') else
                  ('0', '485', '0', '0', '0', '0') if route.startswith('dodge') else
                  ('0', '487', '0', '0', '0', '0') if route.startswith('fence') else
                  ('1', '0', '17250', '0', '0', '0') if route.startswith('skyway') else
                  ('1', '384', '0', '0', '0', '0') if route.startswith('treetops') else
                  ('1', '0', '10650', '0', '1', '0') if route.startswith('coast') else
                  ('1', '239', '0', '0', '0', '0') if route.startswith('jets') else
                  ('1', '266', '0', '0', '0', '0') if route.startswith('shoal') else
                  ('0', '293', '0', '0', '0', '0') if route.startswith('shore') else
                  ('1', '0', '20350', '2', '0', '0') if route == 'mini-castle' else
                  ('1', '0', '21200', '2', '0', '0') if route.startswith('mummy') else
                  ('1', '430', '0', '2', '0', '0') if route.startswith('tomb') else
                  ('1', '455', '0', '1', '0', '0') if route.startswith('barrage') else
                  ('1', '470', '0', '1', '0', '0') if route.startswith('iron') else
                  ('0', '0', '6200', '0', '2', '0') if route.startswith('drift') else
                  ('1', '0', '18200', '0', '1', '0') if route.startswith('blocks') else
                  ('0', '0', '10650', '3', '0', '0') if route == 'wheel-bonus' else
                  ('1', '0', '11200', '1', '0', '0') if route.startswith('wheels') else
                  ('1', '0', '16750', '0', '0', '0') if route.startswith('oasis') else
                  ('1', '0', '20200', '0', '1', '3') if route.startswith('drain') else
                  ('1', '432', '0', '0', '2', '2') if route.startswith('flood') else
                  ('1', '460', '0', '0', '1', '1') if route.startswith('sewer') else ('0', '483', '0', '0', '0', '0'))
        if status != target:
            raise SystemExit('Unexpected final room or timer')
    if route in ('ridge', 'sky', 'desert', 'desert-stars', 'dunes', 'cloud', 'cloud-run'):
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        bonus = {'sky': '17600', 'ridge': '18250', 'cloud': '18400', 'cloud-run': '18400'}.get(route, '13100')
        if status != ('1', '0', bonus, '0', '0'):
            raise SystemExit(f'Unexpected World {target[7]} finish or time bonus')
    if route in ('castle', 'hall', 'castle-stars'):
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        clock = '438' if route == 'castle-stars' else '456'
        if status != ('1', clock, '0', '0', '0'):
            raise SystemExit('Unexpected first castle door result')
    if route in ('bridge', 'castle-clear'):
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        if status != ('1', '0', '22350', '1', '0'):
            raise SystemExit('Unexpected first castle clear or time bonus')
    if route == 'duel':
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        if status != ('1', '0', '19600', '3', '0'):
            raise SystemExit('Unexpected first tower clear or time bonus')
    if route == 'tower-passage':
        room = tuple(fields.get(k) for k in ('checkpoint', 'doors', 'side_exits', 'final_view', 'seconds', 'time_bonus'))
        if room != ('1', '2', '1', '0', '0', '20200'):
            raise SystemExit('Unexpected Tower passage, boss room or timer')
    if route in ('vault', 'spire', 'walls'):
        clock = '437' if route == 'vault' else '406'
        status = tuple(fields.get(k) for k in ('checkpoint', 'seconds', 'time_bonus', 'doors', 'final_view'))
        if status != ('1', clock, '0', '2', '0'):
            raise SystemExit('Unexpected side room return or clock')
    if route == 'ascent' and (fields.get('checkpoint'), fields.get('seconds'), fields.get('time_bonus')) != ('1', '438', '0'):
        raise SystemExit('Unexpected tower checkpoint or clock')
    if 'seconds' in fields:
        state += (fields['seconds'], fields['time_bonus'])
        if route == 'tower' and state[-2:] != ('462', '0'):
            raise SystemExit('Unexpected tower clock')
        if route in ('finish', 'fire', 'stars', 'relay', 'relay-secret', 'canopy', 'summit'):
            expected = {'stars': '17600', 'finish': '18050', 'fire': '17700', 'relay': '17450', 'relay-secret': '16800', 'canopy': '18500', 'summit': '17900'}[route]
            if state[-2:] != ('0', expected):
                raise SystemExit('Unexpected course time bonus')
    return state


def paired_times(first, second):
    """Compare each run with its partner before taking the median."""
    if not first or len(first) != len(second):
        return None
    if not all(0 < x < math.inf for x in first) or not all(0 <= x < math.inf for x in second):
        return None
    changes = [b / a - 1 for a, b in zip(first, second)]
    return statistics.median(changes), sum(b < a for a, b in zip(first, second))


def check_replay_inputs(route, previous, current):
    """Validate controller streams before spending GPU time on a paired comparison."""
    expected = ROUTE_TICKS[route]
    before, after = previous.count(b'\n'), current.count(b'\n')
    if before != expected or after != expected:
        raise SystemExit(f'{route} needs {expected} ticks. Previous player produced {before}, '
                         f'current player produced {after}. Choose a route shared by both revisions.')
    if previous != current:
        raise SystemExit(f'Controller inputs differ for {route}. Choose a route shared by both revisions.')


def compare(args, route):
    targets = {'current': args.player.resolve()}
    if args.previous:
        targets = {'previous': args.previous.resolve(), **targets}
        streams = []
        for name, executable in targets.items():
            result = subprocess.run([executable, '--print-inputs', '--route', route], capture_output=True)
            if result.returncode:
                raise SystemExit(f'The {name} player could not export {route} inputs. '
                                 'Check --print-inputs support and choose a shared route.')
            streams.append(result.stdout)
        check_replay_inputs(route, *streams)
    elif args.compare_submissions:
        targets = {'every': args.player.resolve(), 'changed': args.player.resolve()}
    elif args.compare_redraw:
        targets = {'full': args.player.resolve(), **targets}
    elif args.compare_atlas:
        targets = {'full-atlas': args.player.resolve(), 'changed-rows': args.player.resolve()}
    elif args.compare_window_tiles:
        targets = {'off': args.player.resolve(), 'on': args.player.resolve()}
    elif args.compare_window_runs:
        targets = {'joined': args.player.resolve(), 'on': args.player.resolve()}
    elif args.compare_window_splits:
        targets = {'on': args.player.resolve(), 'split': args.player.resolve()}
    elif args.compare_actor_vertices:
        layouts = ('shared', 'compact') if args.compare_actor_vertices == 'compact' else ('direct', 'shared')
        targets = {layout: args.player.resolve() for layout in layouts}
    elif args.compare_actor_images:
        targets = {'per-slot': args.player.resolve(), 'shared': args.player.resolve()}
    elif args.compare_actor_clears:
        targets = {mode: args.player.resolve() for mode in args.compare_actor_clears.split(',')}
    elif args.compare_actor_batches:
        targets = {'fixed': args.player.resolve(), 'auto': args.player.resolve()}
    elif args.compare_instancing:
        targets = {'auto': args.player.resolve(), 'instanced': args.player.resolve()}
    elif args.compare_terrain_threads:
        targets = {'single': args.player.resolve(), 'paired': args.player.resolve()}
    elif args.compare_near_mask:
        targets = {'direct': args.player.resolve(), 'masked': args.player.resolve()}
    compare_batches = args.compare_actor_batches or args.compare_instancing
    samples = {name: [] for name in targets}
    expected = None
    actor_workload = None
    terrain_workload = None
    color_size = None
    for run in range(args.runs):
        for name in (reversed(targets) if run % 2 else targets):
            count = {'per-slot': '3', 'shared': '1'}.get(name) if args.compare_actor_images else None
            tile_mode = name if args.compare_window_tiles or args.compare_window_runs or args.compare_window_splits else None
            result, fields = measure(targets[name], args, route, full_redraw=name == 'full',
                                     full_atlas=name == 'full-atlas', window_tiles=tile_mode, actor_images=count,
                                     actor_batches=name if compare_batches else args.actor_batches,
                                     terrain_threads={'single': '64', 'paired': '32'}.get(name, args.terrain_threads),
                                     actor_vertices=name if args.compare_actor_vertices else args.actor_vertices,
                                     near_mask=({'direct': 'off', 'masked': 'on'}[name]
                                                if args.compare_near_mask else args.near_mask),
                                     actor_clears=name if args.compare_actor_clears else args.actor_clears,
                                     skip=args.skip_unchanged or name == 'changed')
            if args.compare_actor_vertices:
                workload = tuple(fields[k] for k in ('actor_vertices', 'actor_index_bytes', 'actor_pixels',
                                                      'actor_draws', 'actor_instances', 'actor_passes',
                                                      'actor_upload_bytes', 'terrain_groups', 'near_mask',
                                                      'rendered_frames', 'recorded_commands'))
                if actor_workload is not None and workload != actor_workload:
                    raise SystemExit('Scene workloads differ between vertex layouts. Discarding timing.')
                actor_workload = workload
            if args.compare_atlas:
                workload = tuple(fields[k] for k in ('rendered_frames', 'terrain_groups', 'terrain_threads',
                                                     'terrain_id_bytes', 'actor_pixels', 'actor_draws', 'actor_instances'))
                if terrain_workload is not None and workload != terrain_workload:
                    raise SystemExit('Scene workloads differ between atlas modes. Discarding timing.')
                terrain_workload = workload
            if args.compare_terrain_threads or args.compare_actor_clears or args.compare_near_mask:
                workload = (fields['rendered_frames'], fields['terrain_groups'], fields['atlas_builds'],
                            fields.get('empty_foreground_groups'), fields.get('projected_distant_groups'),
                            fields.get('projected_near_groups'))
                if args.compare_near_mask:
                    workload += (fields['terrain_threads'], fields['actor_pixels'], fields['terrain_id_bytes'])
                else:
                    workload += (fields.get('near_mask'), fields.get('empty_near_groups'))
                if terrain_workload is not None and workload != terrain_workload:
                    raise SystemExit('Terrain workloads differ between runs. Discarding timing.')
                terrain_workload = workload
            if args.compare_actor_clears or args.compare_near_mask:
                if any(mode in targets for mode in RETAINED_CLEARS):
                    # The changed region controls which actors need drawing.
                    # Compare candidates and image updates before filtering.
                    workload = (int(fields['actor_passes']) + int(fields['actor_cache_hits']),
                                fields['actor_projections'], fields['reused_actor_bounds'])
                else:
                    workload = tuple(fields[k] for k in ('actor_passes', 'actor_draws', 'actor_instances',
                                                          'actor_cache_hits', 'culled_actors', 'counted_actor_passes'))
                    workload += (fields.get('actor_upload_bytes'),)
                if actor_workload is not None and workload != actor_workload:
                    raise SystemExit('Actor workloads differ between modes. Discarding timing.')
                actor_workload = workload
            if compare_batches and 'actor_batch_limit' not in fields:
                raise SystemExit('Player does not report actor batching support')
            if args.compare_instancing and 'actor_draws' not in fields:
                raise SystemExit('Player does not report actor draw counts')
            if compare_batches and 'actor_draws' in fields:
                workload = (int(fields['actor_passes']),
                            int(fields['actor_instances']) + int(fields['culled_actors'])
                            + int(fields.get('retained_actors', 0)))
                if actor_workload is None:
                    actor_workload = workload
                elif workload != actor_workload:
                    raise SystemExit('Actor passes or candidate instances differ between runs')
            if name == 'auto' and run == 0 and not int(fields['actor_batch_limit']):
                print('GPU draw counts unavailable. Using fixed draw counts.')
            if count:
                size = int(fields.get('color_bytes', 0))
                if color_size is None:
                    color_size = size // int(count)
                if not size or size != color_size * int(count):
                    raise SystemExit('Inconsistent actor image memory allocation')
            if name == 'full' and int(fields['terrain_groups']) != 768 * int(fields['rendered_frames']):
                raise SystemExit('Full redraw did not dispatch every terrain tile')
            if expected is None:
                expected = result
                print(result[0])
                if 'llvmpipe' in result[0].lower() or 'lavapipe' in result[0].lower():
                    print('Software Vulkan. Process CPU includes the graphics driver workers.')
            elif result != expected:
                raise SystemExit('Device, settings, final player state or final pixels differ. Discarding timing.')
            samples[name].append(fields)
            print(f'{route} {run+1}/{args.runs} {name}  {fields["fps"]} fps', flush=True)
    for key in ('rendered_frames', 'skipped_frames', 'reused_commands', 'recorded_commands',
                'actor_cache_hits', 'actor_passes', 'actor_draws', 'actor_instances', 'culled_actors',
                'retained_actors', 'partial_actor_passes', 'actor_upload_bytes', 'actor_history_writes',
                'actor_projections', 'reused_actor_bounds', 'reused_actor_masks',
                'actor_vertices', 'actor_table_bytes', 'actor_index_bytes', 'actor_mesh_bytes',
                'counted_actor_passes', 'actor_batch_limit', 'actor_pixels', 'row_clears',
                'clear_instances', 'clear_upload_bytes', 'clear_count_writes', 'reused_clear_lists',
                'color_bytes', 'atlas_builds', 'atlas_dispatches', 'atlas_groups',
                'terrain_groups', 'terrain_threads', 'terrain_invocations', 'vram_upload_bytes', 'vram_page_bytes',
                'terrain_dispatches', 'terrain_dispatch_bytes', 'terrain_id_bytes',
                'terrain_view_bytes', 'reused_view_bytes', 'projection_bytes', 'reused_projection_bytes',
                'near_mask', 'empty_foreground_groups', 'empty_near_groups',
                'projected_distant_groups', 'projected_near_groups',
                'batched_presents', 'partial_presents', 'present_regions', 'present_region_pixels',
                'window_pixels', 'compared_windows', 'half_windows', 'fine_windows', 'window_groups', 'window_work_bytes',
                'reused_window_plans', 'window_snapshot_bytes', 'window_snapshot_read_bytes',
                'skipped_window_pixels', 'background_pixels', 'background_tiles', 'background_splits', 'background_runs',
                'overlay_frames', 'overlay_tiles', 'overlay_upload_runs', 'overlay_upload_bytes',
                'drawn_overlay_tiles', 'overlay_runs', 'actor_only_groups',
                'late_ticks', 'worst_late_us', 'pacing_recovered_us', 'pacing_pending_us', 'pacing_dropped_us'):
        for name, group in samples.items():
            if key in group[0]:
                n = statistics.median(int(row[key]) for row in group)
                print(f'{route} {name} median {key}  {n:.0f} in {group[0]["frames"]} ticks')
    metrics = ['main_cpu_us', 'process_cpu_us', 'mean_us', 'fps']
    for key in ('recorded_pct', 'actor_clear_pct'):
        if all(key in row for group in samples.values() for row in group):
            metrics.append(key)
    if args.realtime:
        metrics += ['main_core_pct', 'process_core_pct']
    if args.timestamps:
        metrics.append('device_us_per_tick')
        for key in ('atlas_frame_us', 'regular_frame_us'):
            if all(key in row for group in samples.values() for row in group):
                metrics.append(key)
        if all('device_to_window_us_per_tick' in group[0] for group in samples.values()):
            metrics += ['window_tail_us_per_tick', 'device_to_window_us_per_tick']
    for key in metrics:
        # Each group keeps run order even when the second program runs first.
        groups = [[float(row[key]) for row in group] for group in samples.values()]
        values = [statistics.median(group) for group in groups]
        line = '  '.join(f'{name} {value:.2f}' for name, value in zip(samples, values))
        change = f'  change {values[1] / values[0] - 1:+.1%}' if len(values) > 1 and values[0] else ''
        print(f'{route} median {key}  {line}{change}')
        if len(groups) == 2 and args.runs > 1 and key.endswith(('_us', '_us_per_tick')):
            paired = paired_times(*groups)
            if paired is not None:
                delta, lower = paired
                print(f'{route} paired {key}  change {delta:+.1%}  lower {lower}/{args.runs}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/linux/course/g3_course'))
    comparison = parser.add_mutually_exclusive_group()
    comparison.add_argument('--previous', type=Path, help='optional previous g3_course executable')
    comparison.add_argument('--compare-terrain-threads', action='store_true',
                            help='alternate 64 and 32 threads per 8x8 terrain tile')
    comparison.add_argument('--compare-near-mask', action='store_true',
                            help='alternate direct and masked near background sampling in the same build')
    comparison.add_argument('--compare-submissions', action='store_true',
                            help='alternate every tick and changed images only, offscreen without pacing')
    comparison.add_argument('--compare-redraw', action='store_true',
                            help='alternate full redraws and incremental rendering in the same build')
    comparison.add_argument('--compare-atlas', action='store_true',
                            help='alternate full and partial terrain atlas updates on a route with changing graphics')
    comparison.add_argument('--compare-window-tiles', action='store_true',
                            help='alternate direct and GPU tile presentation in an aligned window')
    comparison.add_argument('--compare-window-splits', action='store_true',
                            help='alternate single and split background rectangles at 1080p or above')
    comparison.add_argument('--compare-window-runs', action='store_true',
                            help='alternate joined and tighter background rectangles at 720p or above')
    comparison.add_argument('--compare-actor-batches', action='store_true',
                            help='alternate fixed and automatic actor batching in the same build')
    comparison.add_argument('--compare-instancing', action='store_true',
                            help='alternate automatic single-instance draws and grouped instances in the same build')
    parser.add_argument('--actor-batches', choices=('fixed', 'auto', 'instanced'),
                        help='use the same actor batching mode in every run, including --previous')
    comparison.add_argument('--compare-actor-vertices', nargs='?', const='shared', choices=('shared', 'compact'),
                            help='compare direct with shared vertices, or pass compact for shared vs compact')
    parser.add_argument('--actor-vertices', choices=('auto', 'direct', 'shared', 'compact'),
                        help='choose the vertex layout for all runs')
    comparison.add_argument('--compare-actor-images', action='store_true',
                            help='alternate three independent actor images and one shared image')
    comparison.add_argument('--compare-actor-clears', nargs='?', const='bounds,rows',
                            choices=[','.join(pair) for pair in combinations(CLEAR_MODES, 2)],
                            help='alternate two clear modes on the same replay (default bounds,rows)')
    parser.add_argument('--actor-clears', choices=CLEAR_MODES,
                        help='use the same actor clear mode in every run, including --previous')
    parser.add_argument('--terrain-threads', choices=('32', '64'),
                        help='use the same terrain workgroup size in every run, including --previous')
    parser.add_argument('--near-mask', choices=('on', 'off'),
                        help='force near background masking in every run, including --previous')
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--scale', type=int, default=1, choices=range(1, 13))
    parser.add_argument('--gpu', choices=('low-power', 'performance'),
                        help='prefer an integrated or discrete GPU for all runs')
    parser.add_argument('--route', choices=tuple(ROUTE_TICKS),
                        help='default runs run and mushroom')
    display = parser.add_mutually_exclusive_group()
    display.add_argument('--window-height', type=int, choices=(720, 1080, 1440, 2160),
                         help='include Vulkan presentation in a paced 16:9 window')
    display.add_argument('--fullscreen', action='store_true', help='include paced fullscreen presentation')
    parser.add_argument('--skip-unchanged', action='store_true',
                        help='submit only changed images without adding a frame cap')
    parser.add_argument('--realtime', action='store_true', help='pace simulation at 60 Hz, skipping unchanged images')
    parser.add_argument('--timestamps', action='store_true', help='report Vulkan work per simulation tick')
    parser.add_argument('--runs', type=int, default=5)
    args = parser.parse_args()
    if args.actor_batches and (args.compare_actor_batches or args.compare_instancing):
        parser.error('--actor-batches cannot be combined with --compare-actor-batches or --compare-instancing')
    if args.compare_actor_vertices and args.actor_vertices:
        parser.error('--actor-vertices cannot be combined with --compare-actor-vertices')
    if args.compare_actor_clears and args.actor_clears:
        parser.error('--actor-clears cannot be combined with --compare-actor-clears')
    if args.compare_terrain_threads and args.terrain_threads:
        parser.error('--terrain-threads cannot be combined with --compare-terrain-threads')
    if args.compare_near_mask and args.near_mask:
        parser.error('--near-mask cannot be combined with --compare-near-mask')
    args.realtime = args.realtime or args.fullscreen or bool(args.window_height)
    if args.compare_submissions and (args.realtime or args.skip_unchanged):
        parser.error('--compare-submissions runs offscreen without --realtime or --skip-unchanged')
    if args.compare_window_tiles and not (args.fullscreen or args.window_height):
        parser.error('--compare-window-tiles requires --window-height or --fullscreen')
    if args.compare_window_splits and not (args.fullscreen or (args.window_height or 0) >= 1080):
        parser.error('--compare-window-splits requires --window-height 1080 or larger, or --fullscreen')
    if args.compare_window_runs and not (args.fullscreen or args.window_height):
        parser.error('--compare-window-runs requires --window-height or --fullscreen')
    if args.runs < 1:
        parser.error('--runs must be positive')
    start = STARTS.get(args.route, '1-1')
    print(f'Native course playtest starting in World {start}. ' +
          ('Includes presentation.' if args.window_height or args.fullscreen else 'Offscreen.'))
    for route in [args.route] if args.route else ['run', 'mushroom']:
        compare(args, route)


if __name__ == '__main__':
    main()
