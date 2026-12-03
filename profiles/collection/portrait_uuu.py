"""Import UUU parent-relative bone transforms on a Rebirth-compatible rig.

The PSK and UEFormat rigs tested in retroFITS use centimetres and the
same Unreal-derived rest axes. UUU stores absolute parent-local transforms,
not Blender pose offsets. Reflect Unreal's Y axis and remove the rest
transform before assigning Blender's matrix_basis.
"""

import csv
import math
from pathlib import Path


def read_pose(path, tree=0):
    with Path(path).open(encoding='utf-8-sig', newline='') as stream:
        reader = csv.reader(stream)
        header = next(reader)
        fields = {name.strip(): i for i, name in enumerate(header)}
        required = ('x', 'y', 'z', 'qX', 'qY', 'qZ', 'qW', 'scaleX', 'scaleY', 'scaleZ')
        if not all(name in fields for name in required):
            raise ValueError('Unsupported UUU pose header')
        prefix = f'{tree}:'
        rows = {}
        for row in reader:
            if not row or not row[0].strip().startswith(prefix):
                continue
            name = row[0].strip()[len(prefix):]
            values = tuple(float(row[fields[field]]) for field in required)
            if not all(math.isfinite(v) for v in values):
                raise ValueError(f'Nonfinite transform for {name}')
            rows[name] = values
    if not rows:
        raise ValueError(f'No bone transforms in UUU tree {tree}')
    return rows


def local_matrix(values, unit_scale=1.0):
    from mathutils import Matrix, Quaternion, Vector
    x, y, z, qx, qy, qz, qw, sx, sy, sz = values
    q = Quaternion((qw, -qx, qy, -qz))
    if q.magnitude < 1e-8:
        raise ValueError('Zero quaternion in UUU pose')
    q.normalize()
    return Matrix.LocRotScale(Vector((x, -y, z)) * unit_scale, q, Vector((sx, sy, sz)))


def rest_local(bone):
    return (bone.parent.matrix_local.inverted() @ bone.matrix_local
            if bone.parent else bone.matrix_local.copy())


def apply_uuu_pose(rig, path, *, unit_scale=1.0, tree=0, reset=True):
    from mathutils import Matrix
    rows = read_pose(path, tree)
    aliases = {"Root": "root", "Pelvis": "pelvis", "Hand_L": "hand_l", "Hand_R": "hand_r"}
    mapped = {}
    for name, values in rows.items():
        target = rig.pose.bones.get(name) or rig.pose.bones.get(aliases.get(name, name))
        if target is not None:
            mapped[target.name] = values
    if not mapped:
        raise ValueError('No matching bones in target rig')
    rig.data.pose_position = 'POSE'
    for bone in rig.pose.bones:
        if reset:
            bone.matrix_basis = Matrix.Identity(4)
        if bone.name not in mapped:
            continue
        bone.rotation_mode = 'QUATERNION'
        bone.matrix_basis = rest_local(bone.bone).inverted() @ local_matrix(mapped[bone.name], unit_scale)
    return {'matched': len(mapped), 'unmapped': len(rows) - len(mapped),
            'targetOnly': len(rig.pose.bones) - len(mapped), 'names': sorted(mapped)}
