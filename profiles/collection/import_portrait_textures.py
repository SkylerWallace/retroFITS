"""Run inside Unreal Editor's Python environment to import the staged PNGs.

Pass the staging directory as an environment variable RETROFITS_PORTRAIT_STAGE,
or run this script from the staging directory. Cook/package in a Rebirth-
compatible project after importing; this script does not create cooked assets.
"""
import json
import os
from pathlib import Path

import unreal


def staged_assets(stage):
    jobs = json.loads((stage / 'jobs.json').read_text(encoding='utf-8-sig'))['outfits']
    for key, job in jobs.items():
        stem = 'T_FITS_' + key.replace('-', '_')
        for field, source in (('cookedPortrait', stage / 'png' / (stem + '.png')),
                              ('cookedShopPortrait', stage / 'beachwear' / (stem + '_beachwear.png'))):
            if field not in job:
                continue
            yield job[field], source


def main():
    manifest = os.environ.get('RETROFITS_PORTRAIT_IMPORTS')
    if manifest:
        assets = [(asset, Path(source)) for asset, source in json.loads(Path(manifest).read_text(encoding='utf-8')).items()]
    else:
        stage = Path(os.environ.get('RETROFITS_PORTRAIT_STAGE', os.getcwd())).resolve()
        assets = list(staged_assets(stage))
    for asset, source in assets:
        if not source.is_file():
            raise FileNotFoundError(str(source))
        package, object_name = asset.rsplit('.', 1)
        folder, name = package.rsplit('/', 1)
        if name != object_name:
            raise ValueError(asset)
        if unreal.EditorAssetLibrary.does_asset_exist(package):
            raise RuntimeError('Asset already exists: ' + package)
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', str(source))
        task.set_editor_property('destination_path', folder)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', False)
        task.set_editor_property('save', False)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.EditorAssetLibrary.load_asset(package)
        if not isinstance(texture, unreal.Texture2D):
            raise RuntimeError('Texture import failed: ' + package)
        texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property('srgb', True)
        texture.set_editor_property('never_stream', True)
        texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        if not unreal.EditorAssetLibrary.save_loaded_asset(texture):
            raise RuntimeError('Texture save failed: ' + package)
    unreal.log('Imported {} retroFITS portrait textures. Cook/package before deploying sidecars.'.format(len(assets)))
    if manifest:
        Path(manifest).with_suffix('.done').write_text(str(len(assets)), encoding='utf-8')


if __name__ == '__main__':
    main()
