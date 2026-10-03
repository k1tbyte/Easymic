# Live actions-menu probe against the MinSizeRel build: .\tests\WindowTools\ContextMenuProbe.ps1
# Stop any running EasyLauncher first (single instance). F13 opens the menu over a window of its own;
# the probe picks entries by keyboard and reads the window's styles, opacity and display affinity back, so
# it needs an idle desktop and the foreground. Excluding from capture injects into this PowerShell: x64 only.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
$dir = Join-Path $PSScriptRoot '..\..\cmake-build-minsizerel'
$exe = Join-Path $dir 'EasyLauncher.exe'
$cfg = Join-Path $dir 'config.json'
$backup = Join-Path $dir 'config.json.probe-backup'
if (Test-Path $backup) { throw "Backup already exists: $backup" }

Add-Type -TypeDefinition @'
using System; using System.Diagnostics; using System.Runtime.InteropServices; using System.Text; using System.Collections.Generic;
public static class Menu {
  [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Explicit, Size = 40)] struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
  [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr hwnd; public uint message; public IntPtr w, l; public uint time; public int x, y; }
  delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern uint SendInput(uint n, INPUT[] inputs, int size);
  [DllImport("user32.dll")] static extern bool PeekMessage(out MSG msg, IntPtr hwnd, uint min, uint max, uint remove);
  [DllImport("user32.dll")] static extern bool TranslateMessage(ref MSG msg);
  [DllImport("user32.dll")] static extern IntPtr DispatchMessage(ref MSG msg);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern int GetMenuItemCount(IntPtr menu);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetMenuString(IntPtr menu, uint item, StringBuilder s, int n, uint flags);
  [DllImport("user32.dll")] static extern bool GetWindowDisplayAffinity(IntPtr h, out uint affinity);
  [DllImport("user32.dll")] static extern bool GetLayeredWindowAttributes(IntPtr h, out uint key, out byte alpha, out uint flags);
  [DllImport("user32.dll", EntryPoint = "GetWindowLongPtrW")] static extern IntPtr GetWindowLongPtr(IntPtr h, int index);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);

  public static void Pump(int ms) {
    var sw = Stopwatch.StartNew(); MSG msg;
    while (sw.ElapsedMilliseconds < ms) {
      while (PeekMessage(out msg, IntPtr.Zero, 0, 0, 1)) { TranslateMessage(ref msg); DispatchMessage(ref msg); }
      System.Threading.Thread.Sleep(1);
    }
  }
  public static void Tap(ushort vk) {
    var i = new INPUT[2]; i[0].type = 1; i[0].ki.wVk = vk; i[1].type = 1; i[1].ki.wVk = vk; i[1].ki.dwFlags = 2;
    if (SendInput(2, i, Marshal.SizeOf(typeof(INPUT))) != 2) throw new Exception("SendInput failed");
    Pump(60);
  }
  public static IntPtr Foreground() { return GetForegroundWindow(); }
  public static IntPtr Find(string cls) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => {
      var s = new StringBuilder(64); GetClassName(h, s, 64);
      if (s.ToString() == cls && IsWindowVisible(h)) { found = h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
  public static string[] Items(IntPtr menuWindow) {
    IntPtr menu = SendMessage(menuWindow, 0x1E1, IntPtr.Zero, IntPtr.Zero);
    var items = new List<string>();
    for (int i = 0, n = GetMenuItemCount(menu); i < n; i++) { var s = new StringBuilder(64); GetMenuString(menu, (uint)i, s, 64, 0x400); items.Add(s.ToString()); }
    return items.ToArray();
  }
  public static uint Affinity(IntPtr h) { uint a; GetWindowDisplayAffinity(h, out a); return a; }
  public static long ExStyle(IntPtr h) { return (long)GetWindowLongPtr(h, -20); }
  public static bool Has(IntPtr h, long bit) { return (ExStyle(h) & bit) != 0; }
  public static bool Visible(IntPtr h) { return IsWindowVisible(h); }
  public static int Alpha(IntPtr h) { uint k, f; byte a; return GetLayeredWindowAttributes(h, out k, out a, out f) ? a : -1; }
  public static bool Exit(int pid) {
    bool posted = false;
    EnumWindows((h, l) => {
      uint p; GetWindowThreadProcessId(h, out p); var s = new StringBuilder(64); GetClassName(h, s, 64);
      if (p == pid && s.ToString() == "MainWindowClass") { PostMessage(h, 0x111, (IntPtr)40009, IntPtr.Zero); posted = true; }
      return true;
    }, IntPtr.Zero);
    return posted;
  }
}
'@

$TOPMOST = 0x8; $TRANSPARENT = 0x20; $TOOLWINDOW = 0x80; $LAYERED = 0x80000
$KEY_HOME = 0x24; $KEY_END = 0x23

$form = New-Object System.Windows.Forms.Form -Property @{ Text = "EasyLauncher menu probe $PID"; Width = 400; Height = 200 }
$form.Show()
$shell = New-Object -ComObject WScript.Shell
foreach ($try in 1..30) {
    $form.Activate(); $shell.AppActivate($form.Text) | Out-Null; [Menu]::Pump(100)
    if ([Menu]::Foreground() -eq $form.Handle) { break }
}
if ([Menu]::Foreground() -ne $form.Handle) { $form.Close(); 'PROBE FAILED: the probe window never took the foreground'; exit 1 }

# Opens the menu, returns its entries, then walks `down` rows and presses Enter (down < 0: Escape).
# `keys` drive the slider popup that an Enter on a slider entry opens, and end with Enter.
function Use-Menu([int]$down, [uint16[]]$keys = @()) {
    if ([Menu]::Foreground() -ne $form.Handle) { throw "the probe window lost the foreground - rerun on an idle machine" }
    [Menu]::Tap(0x7C)
    $menu = [IntPtr]::Zero
    foreach ($try in 1..40) { [Menu]::Pump(50); $menu = [Menu]::Find('#32768'); if ($menu -ne [IntPtr]::Zero) { break } }
    if ($menu -eq [IntPtr]::Zero) { return $null }
    $items = [Menu]::Items($menu) -join '|'
    if ([Menu]::Foreground() -eq $form.Handle) { throw 'the menu did not take the foreground' }
    if ($down -lt 0) { [Menu]::Tap(0x1B) } else { 1..$down | ForEach-Object { [Menu]::Tap(0x28) }; [Menu]::Tap(0x0D) }
    if ($keys.Count) {
        foreach ($try in 1..40) { [Menu]::Pump(50); if ([Menu]::Find('EasyLauncher.SliderPopup') -ne [IntPtr]::Zero) { break } }
        if ([Menu]::Find('EasyLauncher.SliderPopup') -eq [IntPtr]::Zero) { throw 'the slider popup did not open' }
        $keys | ForEach-Object { [Menu]::Tap($_) }
        [Menu]::Tap(0x0D)
    }
    [Menu]::Pump(1500)
    return $items
}

function Start-App($config) {
    [IO.File]::WriteAllText($cfg, ($config | ConvertTo-Json -Depth 6))
    $script:p = Start-Process $exe -PassThru
    [Menu]::Pump(2500)
}
function Stop-App {
    [Menu]::Exit($script:p.Id) | Out-Null
    if (-not $script:p.WaitForExit(8000)) { throw 'EasyLauncher did not exit' }
}

$menuAction = @{ Id = 'menu'; Name = 'menu'; Verb = 'ctx.menu' }
$hotkey = @{ Action = 'menu'; Trigger = @{ Keys = 'F13' } }
$results = @()
$p = $null
if (Test-Path $cfg) { Copy-Item $cfg $backup }
try {
    Start-App @{ Core = @{ Updates = $false }; Actions = @($menuAction); Bindings = @($hotkey) }
    $h = $form.Handle
    $results += "menu=$(Use-Menu -1)"
    $results += "escape: fg=$([Menu]::Foreground() -eq $h)"
    $results += "pin: $(Use-Menu 1) top=$([Menu]::Has($h, $TOPMOST))"
    $results += "unpin: $(Use-Menu 1) top=$([Menu]::Has($h, $TOPMOST))"
    $results += "exclude: $(Use-Menu 2) affinity=$([Menu]::Affinity($h))"
    $results += "include: $(Use-Menu 2) affinity=$([Menu]::Affinity($h))"
    $results += "fade: $(Use-Menu 3 @($KEY_HOME)) alpha=$([Menu]::Alpha($h)) layered=$([Menu]::Has($h, $LAYERED))"
    $results += "restore: $(Use-Menu 3 @($KEY_END)) layered=$([Menu]::Has($h, $LAYERED))"
    $results += "through: $(Use-Menu 4) transparent=$([Menu]::Has($h, $TRANSPARENT)) layered=$([Menu]::Has($h, $LAYERED))"
    $results += "clickable: $(Use-Menu 4) transparent=$([Menu]::Has($h, $TRANSPARENT)) layered=$([Menu]::Has($h, $LAYERED))"
    $results += "hide: $(Use-Menu 5) tool=$([Menu]::Has($h, $TOOLWINDOW)) visible=$([Menu]::Visible($h)) fg=$([Menu]::Foreground() -eq $h)"
    $results += "show: $(Use-Menu 5) tool=$([Menu]::Has($h, $TOOLWINDOW)) visible=$([Menu]::Visible($h)) fg=$([Menu]::Foreground() -eq $h)"
    $results += "after: $(Use-Menu -1) fg=$([Menu]::Foreground() -eq $h)"
    Stop-App

    Start-App @{ Core = @{ Updates = $false }; SeededVerbs = @('window.pin'); Actions = @($menuAction, @{ Id = 'window.pin'; Name = 'Pin on top'; Verb = 'window.pin'; InMenu = $false }); Bindings = @($hotkey) }
    $results += "hidden=$(Use-Menu -1)"
    Stop-App

    Start-App @{ Core = @{ Updates = $false }; SeededVerbs = @('window.capture', 'window.pin'); Actions = @($menuAction, @{ Id = 'window.capture'; Name = 'Exclude from capture'; Verb = 'window.capture'; InMenu = $true }, @{ Id = 'window.pin'; Name = 'Pin on top'; Verb = 'window.pin'; InMenu = $true }); Bindings = @($hotkey) }
    $results += "ordered=$(Use-Menu -1)"
    Stop-App
} finally {
    $results
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force; 'killed' }
    $h = $form.Handle
    if ([Menu]::Affinity($h) -ne 0) { 'warning: the probe window is still excluded from capture' }
    $form.Close()
    if (Test-Path $backup) { Move-Item $backup $cfg -Force } else { Remove-Item $cfg -ErrorAction SilentlyContinue }
}

$all = 'Pin on top|Exclude from capture|Opacity (100%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place'
$expect = @(
    "menu=$all"
    'escape: fg=True'
    "pin: $all top=True"
    "unpin: Unpin from top|Exclude from capture|Opacity (100%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place top=False"
    "exclude: $all affinity=17"
    "include: Pin on top|Include in capture|Opacity (100%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place affinity=0"
    "fade: $all alpha=26 layered=True"
    "restore: Pin on top|Exclude from capture|Opacity (10%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place layered=False"
    "through: $all transparent=True layered=True"
    "clickable: Pin on top|Exclude from capture|Opacity (100%)...|Make clickable|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place transparent=False layered=False"
    "hide: $all tool=True visible=True fg=True"
    "show: Pin on top|Exclude from capture|Opacity (100%)...|Make click-through|Show in Alt+Tab and taskbar|Show window on all desktops|Remember window place tool=False visible=True fg=True"
    "after: $all fg=True"
    'hidden=Exclude from capture|Opacity (100%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place'
    'ordered=Exclude from capture|Pin on top|Opacity (100%)...|Make click-through|Hide from Alt+Tab and taskbar|Show window on all desktops|Remember window place'
)
if (($results -join "`n") -ne ($expect -join "`n")) { 'PROBE FAILED'; exit 1 }
'probe passed'
