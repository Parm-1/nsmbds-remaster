"""Build an Illustrated pack only from the player's own Wii DATA/files."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from cloud import cloud
from hills import hills, exit_hills
from banks import banks
from wii_gold import convert as gold, star_reflection
from bones16 import convert as bones
from foliage import export
from grounded.pose import convert as koopa
from grounded.stride74 import convert as stride
from grounded.shell import convert as shell
from wii_castle import castle_image
from wii_goomba.convert import convert as goomba
from wii_power import import_powerups
from wii_tiles import import_tiles, import_cave, import_tower, import_regions, import_haunted, import_haunted_rock, read_u8


def build(files, output):
    obj = files / 'Object'
    tiles = files / 'Stage' / 'Texture'
    reader = Path(__file__).resolve().parent / 'reader'
    target = Path(os.getenv('CARGO_TARGET_DIR', reader / 'target')).resolve()
    subprocess.run(['cargo', 'build', '--locked', '--manifest-path', reader/'Cargo.toml',
                    '--target-dir', target, '--jobs', '4'], check=True)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        actors = [("kuribo", goomba), ("nokonokoA", koopa)]
        if (obj / "karon.arc").is_file():
            actors.append(("karon", bones))
        if (obj / "obj_coin.arc").is_file():
            actors.append(("obj_coin", gold))
        if (obj / "star_coin.arc").is_file():
            actors.append(("star_coin", star_reflection))
        for name, convert in actors:
            brres = Path(directory) / (name + '.brres')
            brres.write_bytes(read_u8(obj / (name + '.arc'))[brres.name])
            subprocess.run([target / 'debug/wii_scene', brres], check=True)
            archive = json.loads(Path(str(brres) + '.json').read_text())
            if name == "nokonokoA":
                koopa(archive, output/"grounded")
                stride(archive, output/"grounded")
                stride(archive, output/"grounded", lively=True)
                if any(model["name"] == "nokonoko_shell" for model in archive["models"]):
                    shell(archive, output/"grounded")
            else:
                convert(archive, output)
    import_powerups(obj, output, target / 'debug/wii_scene')
    import_tiles(tiles/'Pa1_nohara.arc', tiles/'Pa0_jyotyu.arc', output)
    import_cave(tiles, output)
    import_regions(tiles, output)
    import_haunted(tiles, output)
    import_haunted_rock(tiles, output)
    if (tiles / "Pa1_toride.arc").is_file():
        import_tower(tiles, output)
    sky = cloud(obj/'bgB_0102.arc')
    sky.save(output/'cloud.png')
    banks(sky).save(output/'wii-banks.png')
    if (obj / "bgA_0102.arc").is_file():
        export(obj / "bgA_0102.arc", {b"B_nohara_kusa_ita": ("bush", 128, 128)}, output)
    hills(obj/'bgB_0102.arc').save(output/'wii-hills.png')
    hills(obj/'bgB_0102.arc', distant=True).save(output/'wii-ridge.png')
    exit_hills(obj/"bgB_0102.arc").save(output/"wii-exit-hills.png")
    castle_image(read_u8(obj/'bgA_0104.arc')['bgA_0104.brres']).save(output/'wii-castle.png')
    export(files/'MovieDemo/DEMO_field_op.arc', {b'B_nohara_Phata': ('flag',64,32)}, output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    build(args.files, args.output)
