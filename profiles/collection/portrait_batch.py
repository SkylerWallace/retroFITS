"""Batch-render Collection portraits in Blender and stage cooked portrait sidecars."""

import argparse
import json
import math
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
WIDTH, HEIGHT = 1920, 1080


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    temporary.replace(path)


def outfit_key(outfit):
    character = re.sub(r"[^a-z0-9]", "", outfit["character"].lower())
    return f"{outfit['nexusModId']}-{character}"


def safe_child(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f"Path escapes the source profile: {relative}")
    return path


def apply_pose(scene, job, objects, presets):
    if "frame" not in job and "pose" not in job:
        raise ValueError("Set a posed animation frame or name a reusable pose preset.")
    scene.frame_set(job.get("frame", scene.frame_current))
    if "pose" not in job:
        return

    preset = presets[job["pose"]]
    rigs = [obj for obj in objects if obj.type == "ARMATURE"]
    rig_name = job.get("armature", preset.get("armature"))
    if rig_name:
        rigs = [rig for rig in rigs if rig.name == rig_name]
    if len(rigs) != 1:
        raise ValueError("Pose preset needs exactly one matching armature.")
    if not preset["rotations"]:
        raise ValueError("Pose preset has no bone rotations.")
    for name, degrees in preset["rotations"].items():
        bone = rigs[0].pose.bones.get(name)
        if bone is None:
            raise ValueError(f"Pose bone not found: {name}")
        bone.rotation_mode = "XYZ"
        bone.rotation_euler = tuple(math.radians(value) for value in degrees)


def render_portrait(model, job, outfit, presets, destination, draft):
    if "studio" in job:
        if str(HERE) not in sys.path:
            sys.path.insert(0, str(HERE))
        from portrait_studio import render_studio
        return render_studio(model, job, destination, draft)
    import bpy
    from mathutils import Vector

    if model.suffix.lower() == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(model), load_ui=False, use_scripts=False)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        if model.suffix.lower() in {".glb", ".gltf"}:
            bpy.ops.import_scene.gltf(filepath=str(model))
        elif model.suffix.lower() == ".fbx":
            bpy.ops.import_scene.fbx(filepath=str(model))
        else:
            raise ValueError(f"Unsupported model format: {model.suffix}")

    scene = bpy.context.scene
    view_layer = bpy.context.view_layer
    objects = list(view_layer.objects)
    meshes = [
        obj for obj in objects
        if obj.type == "MESH" and obj.visible_get() and not obj.hide_render
    ]
    if not meshes:
        raise ValueError("The active view layer has no visible model meshes.")
    apply_pose(scene, job, objects, presets)
    view_layer.update()

    depsgraph = bpy.context.evaluated_depsgraph_get()
    camera_offset = Vector(job.get("view", [0, -1, 0.03])).normalized()
    if not camera_offset.length or abs(camera_offset.z) > 0.99:
        raise ValueError("view must point from the subject toward a near-horizontal camera.")
    rotation = (-camera_offset).to_track_quat("-Z", "Y")
    right, up, toward_camera = rotation.to_matrix().transposed()
    points = [
        evaluated.matrix_world @ Vector(corner)
        for obj in meshes
        for evaluated in [obj.evaluated_get(depsgraph)]
        for corner in evaluated.bound_box
    ]
    x_min, x_max = bounds(point.dot(right) for point in points)
    y_min, y_max = bounds(point.dot(up) for point in points)
    z_min, z_max = bounds(point.dot(toward_camera) for point in points)
    height = y_max - y_min
    if height <= 0:
        raise ValueError("The posed meshes have no vertical extent.")
    full_body = outfit["character"].lower() in {"red xiii", "cait sith"}
    crop = job.get("crop", 0.0 if full_body else 0.42)
    if not 0 <= crop < 1:
        raise ValueError("crop must be a fraction from 0 up to 1.")
    bottom = y_min + height * (crop if crop else -0.035)
    top = y_max + (y_max - bottom) * 0.035
    aspect = WIDTH / HEIGHT
    frame_height = max(top - bottom, (x_max - x_min) * 1.12 / aspect)
    center = (right * ((x_min + x_max) / 2) + up * (bottom + frame_height / 2)
              + toward_camera * ((z_min + z_max) / 2))
    distance = max(height, x_max - x_min, z_max - z_min)

    for layer in scene.view_layers:
        layer.use = layer == view_layer
    for obj in scene.objects:
        if obj.type == "LIGHT" or (obj.type == "MESH" and obj not in meshes):
            obj.hide_render = True
    scene.world = bpy.data.worlds.new("Portrait studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes.get("Background").inputs["Strength"].default_value = 0.18
    camera = bpy.data.objects.new("Portrait camera", bpy.data.cameras.new("Portrait camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.location = center + toward_camera * (distance * 2.6)
    camera.rotation_euler = rotation.to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = frame_height * aspect
    camera.data.clip_start = distance * 0.01
    camera.data.clip_end = distance * 10

    for name, offset, power, size, color in [
        ("Key", (-0.8, 0.75, 1.05), 320, 0.9, (1.0, 0.91, 0.82)),
        ("Fill", (0.85, 0.25, 0.95), 135, 1.2, (0.83, 0.91, 1.0)),
        ("Rim", (0.55, 0.65, -0.75), 230, 0.75, (0.9, 0.95, 1.0)),
    ]:
        light = bpy.data.lights.new(name, "AREA")
        light.energy = power * distance ** 2
        light.size = size * distance
        light.color = color
        obj = bpy.data.objects.new(name, light)
        scene.collection.objects.link(obj)
        x, y, z = offset
        obj.location = center + distance * (right * x + up * y + toward_camera * z)
        obj.rotation_euler = (center - obj.location).to_track_quat("-Z", "Y").to_euler()

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 8 if draft else 96
    scene.cycles.use_denoising = True
    scene.render.film_transparent = True
    scene.render.use_compositing = False
    scene.render.use_sequencer = False
    scene.render.use_border = False
    scene.render.resolution_x = WIDTH
    scene.render.resolution_y = HEIGHT
    scene.render.resolution_percentage = 25 if draft else 100
    scene.render.pixel_aspect_x = scene.render.pixel_aspect_y = 1
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = job.get("exposure", 0)
    scene.view_settings.gamma = 1
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_suffix(".tmp.png")
    scene.render.filepath = str(temporary)
    bpy.ops.render.render(write_still=True)
    temporary.replace(destination)


def bounds(values):
    coordinates = list(values)
    return min(coordinates), max(coordinates)


def stage_portrait(profile, staged, spec, outfit, portrait, field="portrait"):
    if field not in ("portrait", "shopPortrait"):
        raise ValueError("Unrecognized portrait field")
    source = safe_child(profile, spec["file"])
    selector = spec.get("entry", outfit.get("match") or outfit.get("registration"))
    if not selector or not {"character", "name"} <= selector.keys() or not any(
        selector.get(field) for field in ("asset", "mesh", "actor")
    ):
        raise ValueError("Sidecar staging needs an exact character, name, and registered asset.")
    filename = source.relative_to(profile)
    sidecar = staged.setdefault(filename, read_json(source))
    matches = []
    for entry in sidecar["outfits"]:
        identity = entry.get("match") or entry.get("registration") or {}
        if all(identity.get(field) == value for field, value in selector.items()):
            matches.append(entry)
    if len(matches) != 1:
        raise ValueError(f"Expected one exact outfit entry in {filename}, found {len(matches)}.")
    matches[0][field] = portrait


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["plan", "render", "stage"])
    parser.add_argument("--config", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--plan", type=Path,
                        default=HERE.parents[1] / "private/profiles/collection/ReleasePlan.json")
    parser.add_argument("--outfit", action="append", help="Collection key, repeat to select multiple")
    parser.add_argument("--draft", action="store_true", help="Render 480x270 previews into drafts/")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else None)
    if args.command == "stage" and (args.outfit or args.draft):
        parser.error("Stage all configured portraits together to preserve shared sidecars.")

    outfits = {}
    for outfit in read_json(args.plan)["outfits"]:
        key = outfit_key(outfit)
        if key in outfits:
            raise ValueError(f"Collection key is ambiguous: {key}")
        outfits[key] = outfit

    config = read_json(args.config) if args.config else {}
    config_dir = args.config.resolve().parent if args.config else HERE
    profile = (config_dir / config.get("profileRoot", ".")).resolve()
    jobs = config.get("outfits", {})
    unknown = (set(jobs) | set(args.outfit or [])) - outfits.keys()
    if unknown:
        parser.error("Unknown Collection key(s): " + ", ".join(sorted(unknown)))
    if args.outfit:
        outfits = {key: outfits[key] for key in args.outfit}
    output = args.output.resolve()
    results, staged = {}, {}
    for key, outfit in outfits.items():
        job = jobs.get(key, {})
        row = {
            "character": outfit["character"],
            "outfit": outfit["outfit"],
            "plugin": outfit.get("plugin"),
            "entry": outfit.get("match") or outfit.get("registration"),
        }
        results[key] = row
        image = output / ("drafts" if args.draft else "png") / f"T_FITS_{key.replace('-', '_')}.png"
        try:
            if args.command == "stage":
                portrait = job.get("cookedPortrait")
                shop = job.get("cookedShopPortrait")
                if not portrait and not shop:
                    row["status"] = "awaiting cooked portrait"
                    continue
                pending = []
                for field, asset, png in (("portrait", portrait, image),
                    ("shopPortrait", shop, output / "beachwear" / (image.stem + "_beachwear.png"))):
                    if not asset:
                        continue
                    if not png.is_file():
                        raise ValueError(f"Render a production PNG before staging {field}: {png}")
                    if not re.fullmatch(r"/(?:[A-Za-z0-9_]+/)+([A-Za-z0-9_]+)\.\1", asset):
                        raise ValueError(f"{field} must be a full Unreal object path.")
                    pending.append((field, asset))
                for field, asset in pending:
                    stage_portrait(profile, staged, job["sidecar"], outfit, asset, field)
                    row[field] = asset
                row["status"] = "staged"
                continue

            model = (config_dir / job["model"]).resolve() if job.get("model") else None
            if not model or not model.is_file():
                row["status"] = "awaiting model export"
                continue
            if "frame" not in job and "pose" not in job and "studio" not in job:
                row["status"] = "awaiting pose"
                continue
            if args.command == "render":
                if "studio" in job:
                    studio = dict(job["studio"])
                    for field in ("template", "uuuPose"):
                        if studio.get(field):
                            studio[field] = str((config_dir / studio[field]).resolve())
                    job = dict(job, studio=studio)
                details = render_portrait(model, job, outfit, config.get("poses", {}), image, args.draft)
                if details:
                    row["studioReport"] = details
            row.update(status="rendered" if args.command == "render" else "ready",
                       png=image.relative_to(output).as_posix())
        except Exception as error:
            row.update(status="error", error=str(error))
            print(f"{key}: {error}", file=sys.stderr, flush=True)

    for relative, sidecar in staged.items():
        write_json(output / "sidecars" / relative, sidecar)
    report = output / f"{args.command}{'-draft' if args.draft else ''}-report.json"
    write_json(report, results)
    print(f"{report}: {len(results)} outfit(s)", flush=True)
    if any(row["status"] == "error" or
           (args.command == "render" and row["status"] != "rendered")
           for row in results.values()):
        raise RuntimeError("Some portrait jobs are incomplete. See the report.")


if __name__ == "__main__":
    main()
