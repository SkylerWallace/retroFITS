"""Export an installed outfit, prepare its Blender model, and render a captured UUU pose."""
import argparse
import copy
import json
import os
from pathlib import Path
import re
import subprocess
from datetime import datetime

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DEFAULT_GAME = Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / (
    'Steam/steamapps/common/FINAL FANTASY VII REBIRTH/End'
)
DEFAULT_BLENDER = Path(r'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe')
DEFAULT_EXPORTER = ROOT / 'build/pose-research/umodel/umodel_FFVII_rebirth_v5.exe'


def run(command, log):
    with log.open('w', encoding='utf-8') as out:
        completed = subprocess.run([str(x) for x in command], stdout=out, stderr=subprocess.STDOUT,
                                   timeout=600, cwd=ROOT)
    if completed.returncode:
        raise RuntimeError(f'Command failed ({completed.returncode}): {log}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--outfit', required=True, help='Collection key, e.g. 459-tifa')
    parser.add_argument('--pose', type=Path, required=True, help='A .uuupose file or a directory of outfit-specific captures')
    parser.add_argument('--package', help='Exact UModel package path if registration is not a skeletal mesh')
    parser.add_argument('--game', type=Path, default=DEFAULT_GAME)
    parser.add_argument('--blender', type=Path, default=DEFAULT_BLENDER)
    parser.add_argument('--exporter', type=Path, default=DEFAULT_EXPORTER)
    parser.add_argument('--studio-config', type=Path, default=ROOT/'build/portrait-studio-test.json')
    parser.add_argument('--plan', type=Path, default=ROOT/'private/profiles/collection/ReleasePlan.json',
                        help='Collection plan for resolving registered outfit meshes')
    parser.add_argument('--export-cache', type=Path, help='Optional previously verified export directory')
    parser.add_argument('--draft', action='store_true')
    parser.add_argument('--beachwear', action='store_true', help='Also render a translucent silhouette with visible clothing')
    args = parser.parse_args()
    if not re.fullmatch(r'\d+-[a-z0-9]+', args.outfit): parser.error('Invalid outfit key')
    poses = ([args.pose] if args.pose.is_file() else
             sorted(args.pose.glob('*.uuupose')) if args.pose.is_dir() else [])
    if not poses or any(p.suffix.lower() != '.uuupose' for p in poses):
        parser.error('Provide a .uuupose file or a directory containing captures')
    if not args.plan.is_file():
        parser.error('Provide a Collection outfit plan with --plan.')
    plan = json.loads(args.plan.read_text(encoding='utf-8-sig'))
    row = next((item for item in plan['outfits']
                if f"{item['nexusModId']}-{item['character'].lower()}" == args.outfit), None)
    if not row: parser.error('Unknown outfit key')
    registration = row.get('match') or {}
    asset = registration.get('asset', '')
    if args.package:
        package = args.package
    else:
        match = re.fullmatch(r'/([^/]+)/(.+)\.([^/.]+)', asset)
        if not match or re.search(r'/metadata/', asset, re.I):
            parser.error('Registration does not identify a direct mesh; specify its exact --package')
        plugin, relative, obj = match.groups()
        if Path(relative).name != obj: parser.error('Asset object does not match package')
        package = f'/End/Mods/{plugin}/Content/{relative}'
    object_name = package.rsplit('/', 1)[-1].removesuffix('.uasset')
    if not object_name: parser.error('Invalid package')
    config = json.loads(args.studio_config.read_text(encoding='utf-8-sig'))
    template_job = config['outfits'].get(args.outfit)
    automatic = False
    if not template_job:
        if row['character'].lower() != 'tifa' or '459-tifa' not in config['outfits']:
            parser.error('This character needs a compatible studio recipe before rendering')
        template_job = copy.deepcopy(config['outfits']['459-tifa'])
        template_job['studio'].pop('skinWeightRepair',None)
        template_job['studio']['materials'] = {}
        template_job.pop('sidecar',None)
        automatic = True
    work = ROOT/'build/portrait-generation'/args.outfit/datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    work.mkdir(parents=True)
    exports = args.export_cache.resolve() if args.export_cache else work/'exports'
    print(f'Exporting {package}', flush=True)
    if not args.export_cache:
        run([args.exporter, '-export', '-game=ue4.26', f'-path={args.game}', f'-out={exports}',
             '-png', '-psk', '-noanim', package, object_name, 'SkeletalMesh'], work/'export.log')
    meshes = [p for p in exports.rglob('*') if p.suffix.lower() in ('.psk','.pskx') and p.stem == object_name]
    if len(meshes) != 1: raise RuntimeError(f'Expected exactly one exported skeletal mesh named {object_name}; found {meshes}')
    model = work/'outfit.blend'; metadata = work/'materials.json'
    print('Preparing mesh and textures in Blender', flush=True)
    run([args.blender, '-b', '--factory-startup', '--python-exit-code', '1', '--python', HERE/'portrait_prepare.py', '--',
         '--export', exports, '--mesh', meshes[0], '--output', model, '--recipe', metadata], work/'prepare.log')
    details = json.loads(metadata.read_text())
    studio = template_job['studio']
    if args.beachwear:
        studio['saveBlend'] = True
    studio['template'] = str((args.studio_config.resolve().parent/Path(studio['template'])).resolve())
    studio.update(targetRig=details['rig'], targetMesh=details['mesh'],
                  minimumPoseCoverage=.90)
    if automatic:
        for slot in details['slots']:
            name = slot['name']; lower = name.lower(); maps = slot['maps']
            rule = None
            if 'eyelash' in lower: rule = {'kind':'reuse','template':'PC0002_09_Eyelash'}
            elif 'eyebrow' in lower: rule = {'kind':'reuse','template':'PC0002_00_Eyebrow'}
            elif 'mouth' in lower: rule = {'kind':'reuse','template':'Common_Mouth_Light'}
            elif 'eye' in lower: rule = {'kind':'reuse','template':'PC0002_00_Eye'}
            elif 'head' in lower: rule = {'kind':'reuse','template':'Tifa_Head_nude'}
            elif 'hair' in lower: rule = {'kind':'hair','template':'PC0002_00_Hair'}
            elif 'skin' in lower and any('_N.png' in m for m in maps):
                rule = {'kind':'skin','normalGroup':'UE to Blender Normals.003'}
                if 'Common_Detail_Skin_N.png' in maps and not any(m.endswith('_N.png') and m != 'Common_Detail_Skin_N.png' for m in maps):
                    # The micro-detail normal is not a full-strength body normal.
                    rule['normalStrength'] = .03
            elif any('_C.png' in m for m in maps) and any('_N.png' in m for m in maps):
                rule = {'kind':'standard','template':'PC0002_00_Tops'}
            if rule:
                # Source material names may collide when appended into master.
                if name in {'Common_Mouth_Light','PC0002_00_Eye','PC0002_00_Hair','PC0002_00_Eyebrow','PC0002_09_Eyelash','PC0002_00_Tops','PC0002_00_Skirt','PC0002_00_Legs','PC0002_00_Jewelry'}:
                    name += '.001'
                if rule['kind'] == 'reuse': rule['allowUvFallback'] = True
                studio['materials'][name] = rule
    # Blender's source preparation has no duplicate mouth material yet;
    # appending it into the studio adds the .001 suffix automatically.
    template_job['model'] = str(model)
    config['outfits'] = {args.outfit: template_job}
    config['profileRoot'] = str((args.studio_config.resolve().parent/config.get('profileRoot','.')).resolve())
    for index, pose in enumerate(poses, 1):
        destination = work if len(poses) == 1 else work / f'{index:02d}-{re.sub(r"[^a-zA-Z0-9_-]+", "-", pose.stem).strip("-")}'
        destination.mkdir(exist_ok=True)
        studio['uuuPose'] = str(pose.resolve())
        generated = destination/'job.json'; generated.write_text(json.dumps(config,indent=2),encoding='utf-8')
        command = [args.blender,'-b','--factory-startup','--python-exit-code','1','--python', HERE/'portrait_batch.py','--',
                   'render','--config',generated,'--output',destination,'--outfit',args.outfit,'--plan',args.plan.resolve()]
        if args.draft: command.append('--draft')
        print(f'Rendering {index}/{len(poses)}: {pose.name}',flush=True)
        run(command,destination/'render.log')
        if args.beachwear:
            stem = 'T_FITS_' + args.outfit.replace('-', '_')
            portrait = destination/('drafts' if args.draft else 'png')/(stem+'.png')
            beachwear = destination/'beachwear'/(stem+'_beachwear.png')
            print(f'Rendering beachwear silhouette {index}/{len(poses)}', flush=True)
            run([args.blender, '-b', portrait.with_suffix('.blend'), '--python-exit-code', '1',
                 '--python', HERE/'portrait_beachwear.py', '--', '--portrait', portrait,
                 '--output', beachwear], destination/'beachwear.log')
    print(f'Finished: {work}',flush=True)


if __name__ == '__main__':
    main()
