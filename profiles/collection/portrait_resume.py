"""Rerender a posed portrait scene with its authored camera and materials."""
import argparse
from pathlib import Path
import sys

import bpy


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scene', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--silhouette', type=Path)
    parser.add_argument('--resolution', type=int)
    parser.add_argument('--samples', type=int)
    parser.add_argument('--body-material', action='append', default=[])
    parser.add_argument('--silhouette-material', action='append', default=[])
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    if any(value is not None and value <= 0 for value in (args.resolution, args.samples)):
        parser.error('--resolution and --samples must be positive')

    bpy.ops.wm.open_mainfile(filepath=str(args.scene.resolve()), load_ui=False, use_scripts=False)
    scene = bpy.context.scene
    if not scene.camera:
        parser.error('The Blender scene must have an active portrait camera')
    if args.resolution:
        scene.render.resolution_x = scene.render.resolution_y = args.resolution
        scene.render.resolution_percentage = 100
    if args.samples and scene.render.engine == 'CYCLES':
        scene.cycles.samples = args.samples
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.image_settings.color_depth = '8'
    scene.render.filepath = str(args.output.resolve())
    bpy.ops.render.render(write_still=True)
    if args.silhouette:
        import portrait_beachwear
        meshes = [obj.name for obj in scene.objects if obj.type == 'MESH' and not obj.hide_render]
        switches = ['--portrait', str(args.output), '--output', str(args.silhouette)]
        for flag, values in (('--mesh', meshes), ('--body-material', args.body_material),
                             ('--silhouette-material', args.silhouette_material)):
            for value in values:
                switches.extend([flag, value])
        if not meshes:
            parser.error('The scene needs a visible mesh to render a silhouette')
        portrait_beachwear.main(switches)


if __name__ == '__main__':
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    main()
