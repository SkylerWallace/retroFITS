param(
    [Parameter(Mandatory=$true)][string]$ScriptDirectory,
    [Parameter(Mandatory=$true)][string]$LogPath,
    [Parameter(Mandatory=$true)][string]$ScreenshotDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateSet("soft", "key", "rig", "ambient")][string]$Lighting = "soft",
    [ValidateSet(2, 4)][int]$Scale = 4,
    [ValidateRange(10, 75)][int]$FieldOfView = 23,
    [switch]$Depth,
    [string]$DepthDirectory
)
$ErrorActionPreference = 'Stop'
if ($Depth -and ($Scale -ne 2 -or !$DepthDirectory)) {
    throw 'Use -Scale 2 and supply -DepthDirectory for the matched depth pass.'
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type -ReferencedAssemblies System.Windows.Forms,System.Drawing -TypeDefinition @"
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

public sealed class PortraitCover : Form {
    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    private struct Point { public int X, Y; }

    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] private static extern bool SetWindowPos(
        IntPtr window, IntPtr insertAfter, int x, int y, int width, int height, uint flags);

    public void ShowCover(Rectangle bounds) {
        // HWND_TOPMOST, SWP_NOACTIVATE | SWP_SHOWWINDOW.
        if (!SetWindowPos(Handle, new IntPtr(-1), bounds.X, bounds.Y, bounds.Width, bounds.Height, 0x50))
            throw new InvalidOperationException("Could not show the title cover.");
    }

    public static int ChangedSamples(Bitmap expected, Bitmap observed) {
        int changes = 0;
        for (int y = 16; y < expected.Height; y += 32)
            for (int x = 16; x < expected.Width; x += 32)
                if (expected.GetPixel(x, y) != observed.GetPixel(x, y)) changes++;
        return changes;
    }
    [DllImport("user32.dll")] private static extern bool GetClientRect(IntPtr h, out Rect rect);
    [DllImport("user32.dll")] private static extern bool ClientToScreen(IntPtr h, ref Point point);

    protected override bool ShowWithoutActivation { get { return true; } }
    protected override CreateParams CreateParams {
        get {
            var options = base.CreateParams;
            options.ExStyle |= 0x08000080; // No activation or taskbar entry.
            return options;
        }
    }

    public static Rectangle ClientBounds(IntPtr window) {
        Rect rect;
        var origin = new Point();
        if (!GetClientRect(window, out rect) || !ClientToScreen(window, ref origin))
            throw new InvalidOperationException("Could not read the game viewport bounds.");
        return new Rectangle(origin.X, origin.Y, rect.Right - rect.Left, rect.Bottom - rect.Top);
    }

    public static Bitmap Snapshot(Rectangle area) {
        var image = new Bitmap(area.Width, area.Height);
        using (var graphics = Graphics.FromImage(image)) {
            graphics.CopyFromScreen(area.Location, System.Drawing.Point.Empty, area.Size);
        }
        return image;
    }
}
"@
[PortraitCover]::SetProcessDPIAware() | Out-Null
$game = Get-Process -Name ff7rebirth_
$window = $game.MainWindowHandle
if (!$window) { throw 'Rebirth has no visible window.' }
$activate = New-Object -ComObject WScript.Shell
if (!$activate.AppActivate($game.Id)) { throw 'Could not focus Rebirth.' }
Start-Sleep -Milliseconds 500
if ([PortraitCover]::GetForegroundWindow() -ne $window) { throw 'Rebirth is not in the foreground.' }
$bounds = [PortraitCover]::ClientBounds($window)
if ($bounds.Width -lt 640 -or $bounds.Height -lt 480) { throw 'Unexpected game viewport size.' }
$command = Join-Path $ScriptDirectory 'portrait-command.txt'
if (Test-Path -LiteralPath $command) { throw 'Another portrait command is still pending.' }

$previousLogLines = @(Get-Content -LiteralPath $LogPath).Count
$started = Get-Date
$plate = [PortraitCover]::Snapshot($bounds)
$cover = New-Object PortraitCover
$cover.StartPosition = [Windows.Forms.FormStartPosition]::Manual
$cover.FormBorderStyle = [Windows.Forms.FormBorderStyle]::None
$cover.ShowInTaskbar = $false
$cover.TopMost = $true
$cover.Bounds = $bounds
$cover.BackgroundImage = $plate
$cover.BackgroundImageLayout = [Windows.Forms.ImageLayout]::None

try {
    $plate.Save((Join-Path $OutputDirectory 'cover-before.png'), [Drawing.Imaging.ImageFormat]::Png)
    $cover.ShowCover($bounds)
    [Windows.Forms.Application]::DoEvents()
    Start-Sleep -Milliseconds 250
    if ([PortraitCover]::GetForegroundWindow() -ne $window) {
        Write-Warning 'Rebirth lost foreground focus while the cover was present.'
    }

    $pending = Join-Path $ScriptDirectory 'portrait-command.tmp'

    $request = "rfportrait_main_capture $FieldOfView 2 $Scale $Lighting 1"
    if ($Depth) { $request += ' depth' }
    Set-Content -LiteralPath $pending -Value $request -Encoding ASCII
    Rename-Item -LiteralPath $pending -NewName 'portrait-command.txt'
    $sampled = $false
    $samples = @()
    $finished = $false
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 15) {
        [Windows.Forms.Application]::DoEvents()
        $newLog = Get-Content -LiteralPath $LogPath | Select-Object -Skip $previousLogLines
        if ($newLog -match "Main-view exposure limits set to" -and !($newLog -match 'Main-camera test finished')) {
            $during = [PortraitCover]::Snapshot($bounds)
            try {
                $samples += [PortraitCover]::ChangedSamples($plate, $during)
                if (!$sampled -or $samples[-1] -ne 0) {
                    $during.Save((Join-Path $OutputDirectory 'cover-during.png'), [Drawing.Imaging.ImageFormat]::Png)
                }
            } finally { $during.Dispose() }
            $sampled = $true
        }
        if ($newLog -match 'Main-camera test finished') {
            $finished = $true
            break
        }
        Start-Sleep -Milliseconds 100
    }
    if (!$finished -or !$sampled) { throw 'The capture did not finish under the cover.' }
    if (!($newLog -match 'Main-camera screenshot requested')) { throw 'The main-camera shot was not requested.' }
    $portrait = Get-ChildItem -LiteralPath $ScreenshotDirectory -Filter 'HighresScreenshot*.png' |
        Where-Object LastWriteTime -GE $started | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (!$portrait) { throw 'No new high-resolution portrait was written.' }
    Copy-Item -LiteralPath $portrait.FullName -Destination (Join-Path $OutputDirectory 'cover-portrait.png') -Force
    if ($Depth) {
        if (!($newLog -match 'Depth HDR export requested')) { throw 'Rebirth did not export the depth pass.' }
        $depthFile = Get-Item -LiteralPath (Join-Path $DepthDirectory 'beachbabes-depth.hdr')
        if ($depthFile.LastWriteTime -lt $started) { throw 'The depth file was not refreshed for this capture.' }
        Copy-Item -LiteralPath $depthFile.FullName -Destination $OutputDirectory -Force
    }
    "Screen samples: $($samples.Count); maximum changed points: $(($samples | Measure-Object -Maximum).Maximum)"
    $newLog | Set-Content -LiteralPath (Join-Path $OutputDirectory 'cover-test.log')
} finally {
    $cover.Close()
    $cover.Dispose()
    $plate.Dispose()
}


