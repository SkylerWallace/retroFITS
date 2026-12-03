"""Prepare a UModel PSK export and its material dependencies in Blender."""
import argparse
import json
from pathlib import Path
import re
import sys

import bpy


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--export', type=Path, required=True)
    parser.add_argument('--mesh', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--recipe', type=Path, required=True)
    parser.add_argument('--importer-path', type=Path, action='append', default=[])
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    research = Path(__file__).resolve().parents[2] / 'build' / 'pose-research'
    sys.path[:0] = [str(path.resolve()) for path in args.importer_path] or [
        str(research / 'io_scene_psk_psa-master'), str(research / 'psk-reader')]
    from io_scene_psk_psa.psk.importer import import_psk, PskImportOptions
    from psk_psa_py.psk.reader import read_psk_from_file

    bpy.ops.wm.read_factory_settings(use_empty=True)
    psk = read_psk_from_file(str(args.mesh))
    for name in {p.name.decode('utf-8') for p in psk.materials}:
        bpy.data.materials.new(name)
    imported = import_psk(psk, bpy.context, args.mesh.stem, PskImportOptions())
    rig, mesh = imported.armature_object, imported.mesh_object
    rig.name, mesh.name = 'Portrait Rig', 'Portrait Mesh'
    # Prefer textures/materials close to the exported mesh's own pack.
    def index(extension):
        files = sorted(args.export.rglob(extension), key=lambda p: (
            -len(set(p.parts) & set(args.mesh.parts)), str(p)))
        result = {}
        for p in files:
            result.setdefault(p.stem, p)
        return result
    images, materials = index('*.png'), index('*.mat')
    notes = []
    slots = []
    for mat in mesh.data.materials:
        if not mat: continue
        mat.use_nodes = True
        tree = mat.node_tree
        shader = tree.nodes.get('Principled BSDF')
        spec = materials.get(mat.name)
        if not spec:
            notes.append(f'{mat.name}: material metadata missing')
            slots.append({'name':mat.name,'maps':[]})
            continue
        params = dict(line.split('=', 1) for line in spec.read_text(errors='replace').splitlines() if '=' in line)
        values = list(params.values())
        # UModel's generic Diffuse field can actually point to a grayscale
        # diffusion/shading-layer mask. Read the explicit UE texture parameter
        # names when available, rather than treating that field as albedo.
        props = spec.with_suffix('.props.txt')
        roles = {}
        if props.is_file():
            for role, asset in re.findall(
                    r"ParameterInfo\s*=\s*\{\s*Name=([^}\r\n]+?)\s*\}\s*ParameterValue\s*=\s*Texture2D'([^']+)'",
                    props.read_text(errors='replace')):
                roles[role.strip()] = asset.rsplit('.', 1)[-1]
        def role_texture(role):
            name = roles.get(role)
            return name if name in images else None
        def texture(name, non_color=False):
            if not name or name not in images: return None
            node = tree.nodes.new('ShaderNodeTexImage')
            node.image = bpy.data.images.load(str(images[name]), check_existing=True)
            if non_color: node.image.colorspace_settings.name = 'Non-Color'
            return node
        def by_suffix(suffix):
            return next((v for v in values if v.endswith('_' + suffix) and v in images), None)
        diffuse = params.get('Diffuse')
        if diffuse and diffuse.endswith(('_Br', '_Bg')):
            diffuse = by_suffix('C') or diffuse
        color = texture(role_texture('Color') or role_texture('BaseColor') or
                        diffuse or by_suffix('C'))
        if color: tree.links.new(color.outputs['Color'], shader.inputs['Base Color'])
        normal = texture(role_texture('Normal') or params.get('Normal') or by_suffix('N'), True)
        if normal:
            n = tree.nodes.new('ShaderNodeNormalMap')
            tree.links.new(normal.outputs['Color'], n.inputs['Color'])
            tree.links.new(n.outputs['Normal'], shader.inputs['Normal'])
        for suffix, socket in [('Mg', 'Roughness'), ('Mr', 'Metallic')]:
            if tex := texture(role_texture(socket) or by_suffix(suffix), True):
                tree.links.new(tex.outputs['Color'], shader.inputs[socket])
        hair_cards = any(role in mat.name.lower() for role in ('hair', 'brow', 'lash', 'sideburn'))
        coverage_name = role_texture('Coverage') or role_texture('Opacity')
        if coverage := texture((coverage_name or by_suffix('A')) if hair_cards else None, True):
            coverage['retrofitsCoverage'] = True
            tree.links.new(coverage.outputs['Color'], shader.inputs['Alpha'])
        elif hair_cards:
            if occlusion := texture(role_texture('WideOcclusion') or by_suffix('O'), True):
                tree.links.new(occlusion.outputs['Color'], shader.inputs['Alpha'])
            elif color:
                tree.links.new(color.outputs['Alpha'], shader.inputs['Alpha'])
        notes.append(f'{mat.name}: {len([n for n in tree.nodes if n.type == "TEX_IMAGE"])} maps')
        slots.append({'name':mat.name,'maps':[n.image.name for n in tree.nodes if n.type == 'TEX_IMAGE' and n.image]})
    bpy.ops.file.pack_all()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output))
    args.recipe.write_text(json.dumps({'rig': rig.name, 'mesh': mesh.name,
        'materials': [m.name for m in mesh.data.materials if m], 'slots':slots,'notes': notes}, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
