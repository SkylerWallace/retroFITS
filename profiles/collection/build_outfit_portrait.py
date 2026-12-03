"""Build a deployable retroFITS portrait pack from a supported Nexus archive."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import struct
import subprocess
import sys
from uuid import uuid4
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
CONTAINERS = {'.pak', '.utoc', '.ucas'}
STOCK_MODELS = {
    'cloud': 'PC0000_00_Cloud_Standard', 'barret': 'PC0001_00_Barret_Standard',
    'tifa': 'PC0002_00_Tifa_Standard', 'aerith': 'PC0003_00_Aerith_Standard',
    'red': 'PC0004_00_RedXIII_Standard', 'yuffie': 'PC0005_00_Yuffie_Standard',
    'cait-sith': 'PC0007_00_CaitSith_Standard',
}


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')


def run(args, log, env=None):
    with log.open('w', encoding='utf-8') as handle:
        command = args if isinstance(args, str) else [str(arg) for arg in args]
        subprocess.run(command, stdout=handle, stderr=subprocess.STDOUT,
                       env=env, check=True, timeout=1800)


def container_name(member):
    name = PurePosixPath(member.replace('\\', '/')).name
    if Path(name).suffix.lower() in CONTAINERS and re.fullmatch(r'[\w .()-]+', name):
        return name
    return None


def extract_containers(archive, directory, seven_zip):
    directory.mkdir()
    seen = set()

    def target(member):
        name = container_name(member)
        if not name:
            return None
        if name.casefold() in seen or name.casefold().startswith('global.'):
            raise ValueError(f'Ambiguous or reserved container name: {name}')
        seen.add(name.casefold())
        return directory / name

    if archive.suffix.lower() == '.zip':
        with ZipFile(archive) as source:
            for entry in source.infolist():
                destination = target(entry.filename) if not entry.is_dir() else None
                if destination:
                    with source.open(entry) as data, destination.open('xb') as output:
                        shutil.copyfileobj(data, output)
    elif archive.suffix.lower() in {'.7z', '.rar'} and seven_zip:
        listing = subprocess.check_output([str(seven_zip), 'l', '-slt', '-ba', '-sccUTF-8', '--', str(archive)],
                                          encoding='utf-8-sig', timeout=120)
        for block in re.split(r'\r?\n\s*\r?\n', listing):
            fields = dict(line.split(' = ', 1) for line in block.splitlines() if ' = ' in line)
            member = fields.get('Path', '')
            if fields.get('Folder') == '+' or any(fields.get(key) for key in ('Symbolic Link', 'Hard Link')):
                continue
            destination = target(member)
            if destination:
                with destination.open('xb') as output:
                    subprocess.run([str(seven_zip), 'x', '-so', '-spd', '--', str(archive), member],
                                   stdout=output, check=True, timeout=300)
    else:
        raise ValueError('Provide a ZIP, or configure sevenZip for a .7z or .rar archive')
    for name in seen:
        if name.endswith('.utoc') and name[:-5] + '.ucas' not in seen:
            raise ValueError(f'Missing matching .ucas for {name}')
        if name.endswith('.ucas') and name[:-5] + '.utoc' not in seen:
            raise ValueError(f'Missing matching .utoc for {name}')
    packs = {Path(name).stem for name in seen}
    if len(packs) != 1:
        raise ValueError('Expected one container set. Select the intended archive variant and repackage it as a ZIP.')
    if not any(name.endswith('.utoc') for name in seen):
        raise ValueError('The supported archive must contain an IoStore .utoc/.ucas pair')


def outfit_identity(archive, key, digest, plan_path):
    if not plan_path.is_file():
        raise ValueError('Provide a Collection outfit plan with --plan.')
    plan = read_json(plan_path)['outfits']
    stock = read_json(HERE / 'StockArchives.json')
    known = next((record for record in stock if record['sha256'] == digest), None)
    if known and key is None:
        key = str(known['modId'])
    if key is None:
        candidates = [row for row in plan if re.search(
            rf'(?<!\d){row.get("portraitArchiveModId", row["nexusModId"])}(?!\d)', archive.stem)]
    else:
        candidates = [row for row in plan if key in {
            str(row['nexusModId']), f'{row["nexusModId"]}-{row["character"].lower()}'}]
    if len(candidates) != 1:
        raise ValueError('Could not select one Collection outfit. Supply --outfit with its Nexus ID and character.')
    row = candidates[0]
    number = row['nexusModId']
    if known and known['modId'] != number:
        raise ValueError('The archive hash belongs to a different stock outfit')
    if any(record['modId'] == number for record in stock):
        if not known:
            raise ValueError('Stock replacement archive does not match the verified SHA-256')
        plugin = f'RetroFITS_{number}'
        template = plan_path.parent / 'PrivateTest/StockSources' / plugin
        if not (template / 'stockfit.rfmap').is_file():
            raise ValueError(f'No stock replacement recipe for {plugin}')
        registration = read_json(template / 'retroFITS.json')['outfits'][0]['registration']
        mesh = registration['mesh'].removeprefix(f'/Game/RetroFITS/{plugin}/')
        match = {field: registration[field] for field in ('character', 'name')}
        return plugin, match, '/End/Content/' + mesh.rsplit('.', 1)[0], True
    match = row.get('match') or {}
    plugin = row.get('plugin')
    asset = match.get('asset', '')
    prefix = f'/{plugin}/'
    if not plugin or not asset.startswith(prefix):
        raise ValueError('No verified direct additive outfit registration for the selected Collection entry')
    return plugin, match, '/End/Mods/' + plugin + '/Content/' + asset[len(prefix):].rsplit('.', 1)[0], False


def blender_command(blender, script, *args):
    return [blender, '-b', '--factory-startup', '--python-exit-code', '1', '-P', HERE / script, '--', *args]


def mesh_geometry(mesh):
    """Identify a PSK mesh independently of its resolved material names."""
    geometry = hashlib.sha256()
    with mesh.open('rb') as source:
        while header := source.read(32):
            name, _, size, count = struct.unpack('<20s3i', header)
            if size < 0 or count < 0:
                raise ValueError(f'Invalid PSK chunk in {mesh}')
            if name.startswith((b'PNTS', b'VTXW', b'FACE', b'REFSKELT', b'RAWWEIGHTS')):
                geometry.update(header)
                geometry.update(source.read(size * count))
            else:
                source.seek(size * count, 1)
    return geometry.digest()


def export_mesh(exporter, source, destination, package, log):
    stem = PurePosixPath(package).name
    run([exporter, '-export', '-game=ue4.26', f'-path={source}', f'-out={destination}', '-png', '-psk',
         '-noanim', package, stem, 'SkeletalMesh'], log)
    meshes = [path for path in destination.rglob(f'{stem}.psk*') if path.suffix.lower() in {'.psk', '.pskx'}]
    if len(meshes) != 1:
        raise ValueError(f'Expected exactly one mesh for {package}. See {log}')
    return meshes[0]


def stage_sidecar(game, deploy, plugin, match, assets, replacement):
    filename = plugin + '.json'
    live = game / 'Mods/.retroprofiles' / filename
    profile = read_json(live) if live.is_file() else {'schemaVersion': 1, 'outfits': []}
    found = [entry for entry in profile['outfits'] if entry.get('match') == match]
    if not found:
        found = [entry for entry in profile['outfits']
                 if all(entry.get('match', {}).get(key) == match[key] for key in ('character', 'name'))
                 and (replacement or not entry.get('match', {}).get('asset'))]
    if len(found) > 1:
        raise ValueError('The existing sidecar has ambiguous entries for the selected outfit')
    if not found:
        found = [{'match': match}]
        profile['outfits'].extend(found)
    found[0].update(assets)
    write_json(deploy / 'Mods/.retroprofiles' / filename, profile)


def material_flags(body, silhouette):
    return [arg for flag, materials in (('--body-material', body), ('--silhouette-material', silhouette))
            for material in materials for arg in (flag, material)]


def build(args, config):
    base = args.tools.resolve().parent

    def configured(key):
        return (base / config[key]).resolve()

    game = configured('gameEnd')
    blender = configured('blender')
    exporter = configured('exporter')
    base_paks = game / 'Content/Paks'
    if not base_paks.is_dir() or not (base_paks / 'global.utoc').is_file():
        raise ValueError('gameEnd must point to a Rebirth End directory with Content/Paks/global.utoc')
    required = ['blender', 'exporter']
    if not args.preview_only:
        required += ['editor', 'runUat', 'project']
    missing = [f'{key} ({configured(key)})' for key in required if not configured(key).is_file()]
    if missing:
        raise ValueError('Missing configured tools: ' + ', '.join(missing))
    importer_paths = [(base / path).resolve() for path in config['pskImporterPaths']]
    if not importer_paths or any(not path.is_dir() for path in importer_paths):
        raise ValueError('Configure existing PSK importer and reader directories in pskImporterPaths')
    archive = args.archive.resolve(strict=True)
    with archive.open('rb') as source:
        digest = hashlib.file_digest(source, 'sha256').hexdigest()
    plugin, match, package, replacement = outfit_identity(archive, args.outfit, digest, args.plan)
    if replacement and args.package and args.package != package:
        raise ValueError('The verified stock replacement uses the mesh identified by its recipe')
    package = args.package or package
    if not package.startswith('/End/') or not re.fullmatch(r'/[A-Za-z0-9_ /.-]+', package):
        raise ValueError('Expected an exact /End/… mesh package')
    character = args.character or match['character'].lower()
    character = {'redxiii': 'red', 'caitsith': 'cait-sith'}.get(character, character)
    work = args.output.resolve()
    work.mkdir(parents=True, exist_ok=True)
    job = work / f'{plugin}-{uuid4().hex[:12]}'
    job.mkdir()
    print(f'Building {match["name"]} from {archive.name}\n{job}', flush=True)
    packs = job / 'source-paks'
    extract_containers(archive, packs, configured('sevenZip') if config.get('sevenZip') else None)
    for dependency in base_paks.glob('global.*'):
        if dependency.is_file():
            shutil.copyfile(dependency, packs / dependency.name)
    exports = job / 'exports'
    mesh = export_mesh(exporter, packs, exports, package, job / 'export.log')
    # UModel can return anonymous material slots when base imports are absent.
    # Load their names with the game packs available, and verify geometry
    # against the isolated export before accepting the resolved mesh.
    if re.search(rb'material_\d+\x00', mesh.read_bytes()):
        game_link = packs / 'base'
        paths = (str(game_link), str(base_paks))
        if any(re.search(r'["%\r\n]', path) for path in paths):
            raise ValueError('Game and output paths may not contain quotes, percent signs, or line breaks')
        run(f'cmd.exe /d /v:off /c mklink /J "{paths[0]}" "{paths[1]}"', job / 'link.log')
        try:
            resolved = job / 'resolved-exports'
            candidate = export_mesh(exporter, packs, resolved, package, job / 'resolved-export.log')
        finally:
            game_link.rmdir()
        if mesh_geometry(candidate) != mesh_geometry(mesh):
            raise ValueError('Base-assisted export selected different geometry from the archive')
        # Keep copies of textures from the outfit archive ahead of dependencies.
        for source in exports.rglob('*'):
            if source.is_file() and source.suffix.lower() in {'.png', '.hdr', '.mat', '.txt'}:
                target = resolved / source.relative_to(exports)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, target)
        exports, mesh = resolved, candidate
    standard = STOCK_MODELS.get(character)
    if not standard:
        raise ValueError(f'Unrecognized portrait character: {character}')
    dependencies = job / 'base-dependencies'
    native_mesh = standard[:9]
    run([exporter, '-export', '-game=ue4.26', f'-path={base_paks}', f'-out={dependencies}', '-png', '-psk',
         '-noanim', f'/End/Content/Character/Player/{standard}/Model/{native_mesh}',
         native_mesh, 'SkeletalMesh'], job / 'base-dependencies.log')
    # Preserve the source archive's copies. Import metadata and textures from
    # the stock export only after the mod mesh has been selected in isolation.
    existing = {file.name.casefold() for file in exports.rglob('*') if file.is_file()}
    for file in sorted(dependencies.rglob('*')):
        if file.is_file() and file.suffix.lower() in {'.png', '.hdr', '.mat', '.txt'} and file.name.casefold() not in existing:
            target = exports / 'base-dependencies' / file.relative_to(dependencies)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(file, target)
            existing.add(file.name.casefold())
    model = job / 'outfit.blend'
    prepare = ['--export', exports, '--mesh', mesh, '--output', model, '--recipe', job / 'materials.json']
    for path in importer_paths:
        prepare.extend(['--importer-path', path])
    run(blender_command(blender, 'portrait_prepare.py', *prepare), job / 'prepare.log')
    portrait_name = 'T_FITS_' + re.sub(r'[^A-Za-z0-9_]', '_', plugin)
    render_dir = job / 'renders'
    render = ['--model', model, '--character', character, '--texture-dir', exports, '--output', render_dir,
              '--name', portrait_name, '--resolution', args.resolution, '--samples', args.samples]
    if args.pose:
        render.extend(['--pose', args.pose.resolve()])
    if args.save_blend:
        render.append('--save-blend')
    if args.silhouette:
        render.append('--silhouette')
        render.extend(material_flags(args.body_material, args.silhouette_material))
    state = {'schemaVersion': 1, 'plugin': plugin, 'outfit': match, 'sourceSha256': digest,
             'mesh': package, 'stockReplacement': replacement, 'portraitName': portrait_name,
             'silhouette': bool(args.silhouette), 'bodyMaterials': args.body_material,
             'silhouetteMaterials': args.silhouette_material}
    run(blender_command(blender, 'portrait_render.py', *render), job / 'render.log')
    write_json(job / 'resume.json', state)
    if args.preview_only:
        return job
    return cook_portraits(job, state, game, configured)


def cook_portraits(job, state, game, configured):
    portrait_name = state['portraitName']
    render_dir = job / 'renders'
    editor = configured('editor')
    project = configured('project')
    uat = configured('runUat')
    dlc = 'RetroFITSPortraits_' + uuid4().hex[:12]
    descriptor = project.parent / 'Mods' / dlc / (dlc + '.uplugin')
    write_json(descriptor, {'FileVersion': 3, 'Version': 1, 'FriendlyName': dlc, 'CanContainContent': True})
    descriptor.parent.joinpath('Content').mkdir()
    asset_root = f'/{dlc}/Portraits'
    names = {'portrait': portrait_name}
    if state['silhouette']:
        names['shopPortrait'] = portrait_name + '_shop'
    assets = {field: f'{asset_root}/{name}.{name}' for field, name in names.items()}
    manifest = job / 'imports.json'
    write_json(manifest, {assets[field]: str(render_dir / (name + '.png')) for field, name in names.items()})
    env = dict(os.environ, RETROFITS_PORTRAIT_IMPORTS=str(manifest))
    run([editor, project, '-ddc=NoShared', f'-EnablePlugins={dlc}', '-run=pythonscript',
         f'-script={HERE / "import_portrait_textures.py"}', '-unattended', '-nullrhi', '-nosplash'],
        job / 'import.log', env)
    if not manifest.with_suffix('.done').is_file():
        raise ValueError(f'Unreal did not confirm the texture imports. See {job / "import.log"}')
    cook = [str(uat), f'-ScriptsForProject={project}', 'PackagePlugin', f'-Project={project}',
            f'-DLCName={dlc}', '-clientconfig=Shipping', '-LaunchGame_WindowsNoEditor=None',
            '-nocompileeditor', '-installed', '-utf8output', '-AdditionalCookerOptions=-ddc=NoShared']
    if any(re.search(r'["%\r\n]', arg) for arg in cook):
        raise ValueError('The editor and project paths may not contain quotes, percent signs, or line breaks')
    quoted = ' '.join(f'"{arg}"' for arg in cook)
    run(f'cmd.exe /d /v:off /s /c "{quoted}"', job / 'cook.log')
    archive_path = project.parent / 'Saved/ArchivedPlugins' / dlc / f'{dlc}-WindowsNoEditor.zip'
    if not archive_path.is_file():
        raise ValueError(f'The cooker did not produce {archive_path}')
    deploy = job / 'deploy/End'
    with ZipFile(archive_path) as cooked:
        for member in cooked.infolist():
            relative = PurePosixPath(member.filename)
            if relative.is_absolute() or any(':' in part or '\\' in part or part == '..' for part in relative.parts):
                raise ValueError(f'Unexpected cooker output path: {member.filename}')
            if not member.is_dir():
                target = deploy / 'Mods' / dlc / Path(*relative.parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with cooked.open(member) as source, target.open('xb') as output:
                    shutil.copyfileobj(source, output)
    output_plugin = deploy / 'Mods' / dlc
    if not (output_plugin / (dlc + '.uplugin')).is_file() or not any(output_plugin.rglob('*.utoc')):
        raise ValueError('Cooked output is missing its plugin descriptor or IoStore data')
    stage_sidecar(game, deploy, state['plugin'], state['outfit'], assets, state['stockReplacement'])
    write_json(job / 'report.json', {**state, 'assets': assets})
    return job


def resume(args, config):
    base = args.tools.resolve().parent

    def configured(key):
        return (base / config[key]).resolve()

    manifest = args.resume.resolve(strict=True)
    state = read_json(manifest)
    if state.get('schemaVersion') != 1 or not all(re.fullmatch(r'[A-Za-z0-9_-]+', state[key])
                                                 for key in ('plugin', 'portraitName')):
        raise ValueError('Invalid portrait resume manifest')
    scene = args.scene or (Path(state['scene']) if state.get('scene') else
                           manifest.parent / 'renders' / (state['portraitName'] + '.blend'))
    scene = scene.resolve(strict=True)
    if scene.suffix.lower() != '.blend':
        raise ValueError('--scene must be a Blender .blend file')
    required = ['blender'] + ([] if args.preview_only else ['editor', 'runUat', 'project'])
    for key in required:
        if not configured(key).is_file():
            raise ValueError(f'Missing configured tool: {key} ({configured(key)})')
    game = configured('gameEnd')
    if not (game / 'Content/Paks/global.utoc').is_file():
        raise ValueError('gameEnd must point to a Rebirth End directory')
    output = args.output.resolve() if args.output else manifest.parent
    job = output / f'resume-{uuid4().hex[:12]}'
    render_dir = job / 'renders'
    render_dir.mkdir(parents=True)
    if args.silhouette is not None:
        state['silhouette'] = args.silhouette
    state['bodyMaterials'] = list(dict.fromkeys(state['bodyMaterials'] + args.body_material))
    state['silhouetteMaterials'] = list(dict.fromkeys(state['silhouetteMaterials'] + args.silhouette_material))
    state['scene'] = str(scene)
    name = state['portraitName']
    render = ['--scene', scene, '--output', render_dir / (name + '.png')]
    if args.resolution is not None:
        render.extend(['--resolution', args.resolution])
    if args.samples is not None:
        render.extend(['--samples', args.samples])
    if state['silhouette']:
        render.extend(['--silhouette', render_dir / (name + '_shop.png')])
        render.extend(material_flags(state['bodyMaterials'], state['silhouetteMaterials']))
    run(blender_command(configured('blender'), 'portrait_resume.py', *render), job / 'render.log')
    write_json(job / 'resume.json', state)
    return job if args.preview_only else cook_portraits(job, state, game, configured)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--archive', type=Path)
    mode.add_argument('--resume', type=Path, help='resume.json from a previous archive build')
    parser.add_argument('--scene', type=Path, help='Corrected posed Blender scene for --resume')
    parser.add_argument('--tools', required=True, type=Path, help='One-time local dependency configuration')
    parser.add_argument('--outfit', help='Collection key, e.g. 459-tifa')
    parser.add_argument('--plan', type=Path,
                        default=HERE.parents[1] / 'private/profiles/collection/ReleasePlan.json')
    parser.add_argument('--package', help='Exact skeletal mesh package for an actor or variant')
    parser.add_argument('--character', help='Override the character used for rendering')
    parser.add_argument('--pose', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--silhouette', action=argparse.BooleanOptionalAction)
    parser.add_argument('--body-material', action='append', default=[], help='Additional skin material for the silhouette pass')
    parser.add_argument('--silhouette-material', action='append', default=[], help='Additional hair material for the silhouette pass')
    parser.add_argument('--preview-only', action='store_true')
    parser.add_argument('--save-blend', action='store_true', help='Save the posed Blender scene for finishing work')
    parser.add_argument('--resolution', type=int)
    parser.add_argument('--samples', type=int)
    args = parser.parse_args()
    if args.resume and (args.outfit or args.package or args.character or args.pose or args.save_blend):
        parser.error('The resume manifest and posed scene already specify the outfit, pose, and model')
    if args.scene and not args.resume:
        parser.error('--scene requires --resume')
    if not args.resume:
        args.output = args.output or Path('portrait-builds')
        args.resolution = args.resolution if args.resolution is not None else 1024
        args.samples = args.samples if args.samples is not None else 24
    try:
        destination = (resume if args.resume else build)(args, read_json(args.tools))
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f'Portrait build failed: {error}\n')
    print(f'Finished: {destination}')


if __name__ == '__main__':
    main()
