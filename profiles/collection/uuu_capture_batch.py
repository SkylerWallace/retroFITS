"""Batch UUU pose captures through the visible, user-operated game overlay.

No game memory access, injection, or UUU modification. Windows only.
Use --plan to validate the preset list without sending input.
"""
import argparse
import csv
import ctypes as C
import json
import math
import re
import shutil
import sys
import time
from datetime import datetime
from pathlib import Path
from ctypes import wintypes as W

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DEFAULT_LIST = HERE / 'uuu_capture_tifa.json'


def pose_rows(path):
    with path.open(encoding='utf-8-sig', newline='') as f:
        reader = csv.DictReader(f)
        if not reader.fieldnames or not {'Bone name', 'x', 'y', 'z', 'qX', 'qY', 'qZ', 'qW'} <= set(reader.fieldnames):
            raise ValueError(f'Unexpected UUU header: {path.name}')
        result = {}
        for row in reader:
            name = (row.get('Bone name') or '').strip()
            if not name.startswith('0:'):
                continue
            result[name[2:]] = tuple(float(row[k]) for k in ('qX','qY','qZ','qW'))
        if not result:
            raise ValueError(f'No tree-0 bone data: {path.name}')
        return result


def validate_capture(source, captured, min_bones):
    a, b = pose_rows(source), pose_rows(captured)
    common = set(a) & set(b)
    if len(b) < min_bones or len(common) < min(100, len(a)):
        raise ValueError(f'Unexpected capture skeleton: {len(b)} bones, {len(common)}/{len(a)} matching')
    # Compare main body rotations, ignoring quaternion sign and root offset.
    core = [n for n in common if re.fullmatch(r'(C_(Hip|Spine_[a-d]|Neck|Head)_?a?|[LR]_(UpperArm|Forearm|Thigh|Calf|Hand)_a)', n)]
    angles = []
    for name in core:
        x,y = a[name],b[name]
        norm = math.sqrt(sum(v*v for v in x)*sum(v*v for v in y))
        if norm:
            dot = min(1.0, abs(sum(i*j for i,j in zip(x,y))/norm))
            angles.append(math.degrees(2*math.acos(dot)))
    if len(angles) >= 4 and sum(v > 12 for v in angles) > len(angles)//2:
        raise ValueError('Captured body rotations do not match the requested preset; check UUU load options')
    return {'sourceBones':len(a), 'capturedBones':len(b), 'matchedBones':len(common),
            'comparedCoreBones':len(angles), 'maxCoreAngleError':max(angles,default=None)}


def make_jobs(config, pose_dir, limit):
    names = config.get('poses')
    if names == 'all':
        names = sorted((p.name for p in pose_dir.iterdir() if p.is_file()
                        and p.suffix.lower() == '.uuupose'
                        and not p.name.startswith('retroFITS_capture_')), key=str.casefold)
    names = names[:limit] if limit else names
    if not names or len(set(names)) != len(names):
        raise ValueError('Pose list must be nonempty with unique filenames')
    available = [p.name for p in pose_dir.iterdir() if p.is_file()]
    jobs = []
    for name in names:
        if Path(name).name != name or not name.lower().endswith('.uuupose'):
            raise ValueError(f'Invalid preset filename: {name}')
        matches = [x for x in available if name.casefold() in x.casefold()]
        if len(matches) != 1 or matches[0].casefold() != name.casefold():
            raise ValueError(f'UUU filter must have exactly one match: {name} ({matches})')
        p = pose_dir / name
        pose_rows(p)
        jobs.append(p)
    return jobs


class Overlay:
    def __init__(self, layout):
        if sys.platform != 'win32':
            raise RuntimeError('This tool requires Windows')
        self.u = C.WinDLL('user32', use_last_error=True)
        self.g = C.WinDLL('gdi32', use_last_error=True)
        self.u.SetProcessDPIAware()
        self.u.GetForegroundWindow.restype = W.HWND
        self.u.GetWindowTextW.argtypes = [W.HWND, W.LPWSTR, C.c_int]
        self.u.GetClientRect.argtypes = [W.HWND, C.POINTER(W.RECT)]
        self.u.ClientToScreen.argtypes = [W.HWND, C.POINTER(W.POINT)]
        self.u.GetDC.argtypes = [W.HWND]; self.u.GetDC.restype = W.HDC
        self.u.ReleaseDC.argtypes = [W.HWND, W.HDC]
        self.g.GetPixel.argtypes = [W.HDC, C.c_int, C.c_int]; self.g.GetPixel.restype = W.DWORD
        self.u.GetAsyncKeyState.argtypes = [C.c_int]; self.u.GetAsyncKeyState.restype = C.c_short
        self.layout = layout
        self.hwnd = self.u.GetForegroundWindow()
        self.guard()

    def guard(self):
        if self.u.GetAsyncKeyState(0x7B) & 0x8000:
            raise InterruptedError('F12 abort requested')
        hwnd = self.u.GetForegroundWindow()
        title = C.create_unicode_buffer(512)
        self.u.GetWindowTextW(hwnd, title, len(title))
        if hwnd != self.hwnd or title.value != 'FINAL FANTASY VII REBIRTH':
            raise InterruptedError('Game is not the foreground window; stopped before sending input')
        rect = W.RECT(); self.u.GetClientRect(hwnd, C.byref(rect))
        if [rect.right-rect.left, rect.bottom-rect.top] != self.layout['size']:
            raise RuntimeError(f'Game client size changed: {rect.right}x{rect.bottom}; recalibrate layout')
        point = W.POINT(0,0); self.u.ClientToScreen(hwnd,C.byref(point))
        return point.x,point.y

    def wait(self, seconds):
        until = time.monotonic()+seconds
        while time.monotonic()<until:
            self.guard(); time.sleep(min(.05, max(0,until-time.monotonic())))

    def check_button(self, key):
        ox,oy = self.guard(); x,y = self.layout[key]
        dc = self.u.GetDC(None)
        try:
            colors = [self.g.GetPixel(dc,ox+x+dx,oy+y+dy) for dx in (-8,-4,0,4,8) for dy in (-5,0,5)]
        finally:
            self.u.ReleaseDC(None,dc)
        def red(v):
            r,g,b = v&255,(v>>8)&255,(v>>16)&255
            return r>=65 and r>1.35*g and r>1.15*b and v != 0xffffffff
        if sum(red(v) for v in colors)<3:
            raise RuntimeError(f'Expected UUU red button not visible: {key}. Check overlay position.')

    def click(self, key, button=False):
        if button:self.check_button(key)
        ox,oy = self.guard();x,y=self.layout[key]
        if not self.u.SetCursorPos(ox+x,oy+y):raise RuntimeError('Cannot move pointer')
        self.u.mouse_event(2,0,0,0,0)
        try:
            self.wait(.075)
        finally:
            self.u.mouse_event(4,0,0,0,0)
        self.wait(.25)

    def text(self, value):
        # Send Unicode through the standard Windows keyboard input API.
        class KEYBDINPUT(C.Structure):
            _fields_=[('wVk',W.WORD),('wScan',W.WORD),('dwFlags',W.DWORD),('time',W.DWORD),('dwExtraInfo',C.c_size_t)]
        class MOUSEINPUT(C.Structure):
            _fields_=[('dx',W.LONG),('dy',W.LONG),('mouseData',W.DWORD),('dwFlags',W.DWORD),('time',W.DWORD),('dwExtraInfo',C.c_size_t)]
        class UNION(C.Union):
            _fields_=[('ki',KEYBDINPUT),('mi',MOUSEINPUT)]
        class INPUT(C.Structure):
            _fields_=[('type',W.DWORD),('u',UNION)]
        self.u.SendInput.argtypes=[W.UINT,C.POINTER(INPUT),C.c_int]
        def key(vk=0,scan=0,flags=0):
            event=INPUT(1,UNION(ki=KEYBDINPUT(vk,scan,flags,0,0)))
            if self.u.SendInput(1,C.byref(event),C.sizeof(event))!=1:
                raise RuntimeError('Windows rejected keyboard input')
        self.guard()
        key(0x11);key(0x41);key(0x41,flags=2);key(0x11,flags=2)
        self.wait(.1)
        for char in value:
            self.guard();key(scan=ord(char),flags=4);key(scan=ord(char),flags=6)
        self.wait(.35)

    def capture(self, source, temp_name, settle):
        self.click('load',True);self.check_button('ok')
        self.click('filter');self.text(source.name);self.click('firstResult')
        self.click('ok',True);self.wait(settle)
        self.click('save',True);self.check_button('ok')
        self.click('filename');self.text(temp_name);self.click('ok',True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--outfit', help='Outfit label, e.g. ExampleJacket')
    parser.add_argument('--pose-dir',type=Path,help='Override the preset directory in the configuration')
    parser.add_argument('--config',type=Path,default=DEFAULT_LIST)
    parser.add_argument('--output',type=Path,default=ROOT/'build'/'uuu-captures')
    parser.add_argument('--settle',type=float,default=2.0,help='Seconds after loading before saving')
    parser.add_argument('--min-bones',type=int,default=0,help='Optional minimum expected tree-0 bone count')
    parser.add_argument('--limit',type=int,help='Capture only first N presets for testing')
    parser.add_argument('--plan',action='store_true',help='Validate inputs; no interaction or files written')
    parser.add_argument('--editor-origin', nargs=2, type=int, metavar=('X','Y'),
                        help='Calibrate using the center of the visible Load pose button in game client pixels')
    args=parser.parse_args()
    if args.settle < 0 or args.min_bones < 0 or (args.limit is not None and args.limit<1):
        parser.error('Invalid timing, bone count, or limit')
    cfg=json.loads(args.config.read_text(encoding='utf-8-sig'))
    if args.editor_origin is not None:
        x, y = args.editor_origin
        old_x, old_y = cfg['layout']['load']
        for key in ('load', 'save'):
            px, py = cfg['layout'][key]
            cfg['layout'][key] = [px + x - old_x, py + y - old_y]
        width, height = cfg['layout']['size']
        if not all(0 <= cfg['layout'][key][0] < width and 0 <= cfg['layout'][key][1] < height
                   for key in ('load', 'save')):
            parser.error('Calibrated buttons lie outside the configured game client')
        print(f"Calibrated editor buttons: {cfg['layout']['load']} / {cfg['layout']['save']}", flush=True)
    if args.pose_dir is None:
        pose_directory = cfg.get('poseDirectory')
        if not pose_directory:
            parser.error('Set poseDirectory in the configuration or provide --pose-dir')
        args.pose_dir = args.config.resolve().parent / pose_directory
    jobs=make_jobs(cfg,args.pose_dir,args.limit)
    print(f'{len(jobs)} presets: '+', '.join(p.stem for p in jobs),flush=True)
    if args.plan:return
    label=args.outfit or input('Outfit name: ').strip()
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,79}',label):
        raise ValueError('Use an outfit label containing only letters, numbers, underscores, or hyphens')
    run=datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    output=args.output/label/run;output.mkdir(parents=True)
    report=[]
    print('Open UUU Pose editor for the equipped outfit. Confirm both dialogs use the preset directory. Switch to the game within 8 seconds. F12 or Alt+Tab aborts.',flush=True)
    time.sleep(8)
    overlay=Overlay(cfg['layout'])
    for i,src in enumerate(jobs,1):
        # Temporary unique name never contains the preset filename, avoiding filter collisions.
        temporary=f'retroFITS_capture_{run}_{i:03d}.uuupose'
        capture=args.pose_dir/temporary
        destination=output/src.name
        if capture.exists() or destination.exists():raise FileExistsError('Capture already exists; refusing overwrite')
        print(f'[{i}/{len(jobs)}] {src.name}',flush=True)
        overlay.capture(src,temporary,args.settle)
        deadline=time.monotonic()+10
        while not capture.exists() and time.monotonic()<deadline:overlay.wait(.2)
        if not capture.exists():raise RuntimeError(f'UUU did not create {capture}; check dialog location and typing')
        overlay.wait(.35)
        details=validate_capture(src,capture,args.min_bones)
        # Move only the uniquely named file this run just created. Original
        # presets are never touched; failed captures remain for diagnosis.
        shutil.move(str(capture),str(destination))
        report.append({'preset':src.name,'capture':destination.name,**details})
        (output/'capture-report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        print(f'  Saved {details["capturedBones"]} bones: {destination}',flush=True)
    print(f'Complete: {output}',flush=True)


if __name__=='__main__':
    try:main()
    except (ValueError,RuntimeError,InterruptedError,OSError) as error:
        print(f'Stopped: {error}',file=sys.stderr);sys.exit(1)
