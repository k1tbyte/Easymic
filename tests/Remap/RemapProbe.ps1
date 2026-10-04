# Live remap probe against the MinSizeRel build: .\tests\Remap\RemapProbe.ps1
# Stop any running EasyLauncher first (single instance). Types into a text box of its own; the probe's
# LL hook sits behind ours, so it sees what the remap let through and sent: physical keys that were
# remapped never reach it.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
$dir = Join-Path $PSScriptRoot '..\..\cmake-build-minsizerel'
$exe = Join-Path $dir 'EasyLauncher.exe'
$cfg = Join-Path $dir 'config.json'
$backup = Join-Path $dir 'config.json.probe-backup'
if (Test-Path $backup) { throw "Backup already exists: $backup" }

Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.Runtime.InteropServices; using System.Text;
public static class RemapProbe {
  [StructLayout(LayoutKind.Sequential)] struct KBDLLHOOKSTRUCT { public uint vk, scan, flags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Explicit, Size = 40)] struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
  [StructLayout(LayoutKind.Sequential)] struct MSLLHOOKSTRUCT { public int x, y; public uint mouseData, flags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Sequential)] struct MOUSEINPUT { public int dx, dy; public uint mouseData, dwFlags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Explicit, Size = 40)] struct MINPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public MOUSEINPUT mi; }
  [DllImport("user32.dll")] static extern uint SendInput(uint n, MINPUT[] inputs, int size);
  [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr hwnd; public uint message; public IntPtr w, l; public uint time; public int x, y; }
  delegate IntPtr HookProc(int code, IntPtr w, IntPtr l);
  delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern IntPtr SetWindowsHookEx(int id, HookProc proc, IntPtr mod, uint thread);
  [DllImport("user32.dll")] static extern bool UnhookWindowsHookEx(IntPtr h);
  [DllImport("user32.dll")] static extern IntPtr CallNextHookEx(IntPtr h, int code, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern uint SendInput(uint n, INPUT[] inputs, int size);
  [DllImport("user32.dll")] static extern bool PeekMessage(out MSG msg, IntPtr hwnd, uint min, uint max, uint remove);
  [DllImport("user32.dll")] static extern bool TranslateMessage(ref MSG msg);
  [DllImport("user32.dll")] static extern IntPtr DispatchMessage(ref MSG msg);
  [DllImport("kernel32.dll")] static extern IntPtr GetModuleHandle(string name);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint thread);
  [DllImport("user32.dll")] static extern IntPtr LoadKeyboardLayout(string klid, uint flags);
  [DllImport("user32.dll")] static extern IntPtr ActivateKeyboardLayout(IntPtr hkl, uint flags);

  static HookProc _proc = Hook; static IntPtr _hook;
  public static List<string> Seen = new List<string>();
  static IntPtr Hook(int code, IntPtr w, IntPtr l) {
    if (code == 0) {
      var k = (KBDLLHOOKSTRUCT)Marshal.PtrToStructure(l, typeof(KBDLLHOOKSTRUCT));
      int m = w.ToInt32();
      Seen.Add(((m == 0x100 || m == 0x104) ? "+" : "-") + k.vk.ToString("X2"));
    }
    return CallNextHookEx(IntPtr.Zero, code, w, l);
  }
  static HookProc _mouseProc = MouseHook; static IntPtr _mouseHook;
  static IntPtr MouseHook(int code, IntPtr w, IntPtr l) {
    if (code == 0) {
      var m = (MSLLHOOKSTRUCT)Marshal.PtrToStructure(l, typeof(MSLLHOOKSTRUCT));
      int msg = w.ToInt32();
      string name = msg == 0x201 || msg == 0x202 ? "L" : msg == 0x204 || msg == 0x205 ? "R" : msg == 0x207 || msg == 0x208 ? "M"
                  : msg == 0x20B || msg == 0x20C ? "X" + (m.mouseData >> 16) : null;
      if (name != null) Seen.Add((msg == 0x201 || msg == 0x204 || msg == 0x207 || msg == 0x20B ? "+" : "-") + name);
    }
    return CallNextHookEx(IntPtr.Zero, code, w, l);
  }
  public static void Install() {
    _hook = SetWindowsHookEx(13, _proc, GetModuleHandle(null), 0);
    _mouseHook = SetWindowsHookEx(14, _mouseProc, GetModuleHandle(null), 0);
    if (_hook == IntPtr.Zero || _mouseHook == IntPtr.Zero) throw new Exception("hook failed");
  }
  public static void Remove() { UnhookWindowsHookEx(_hook); UnhookWindowsHookEx(_mouseHook); }
  public static void MouseX(uint button, bool down) {
    var i = new MINPUT[1]; i[0].type = 0; i[0].mi.mouseData = button; i[0].mi.dwFlags = down ? 0x80u : 0x100u;
    if (SendInput(1, i, Marshal.SizeOf(typeof(MINPUT))) != 1) throw new Exception("SendInput failed");
    Pump(30);
  }
  public static void Pump(int ms) {
    var sw = Stopwatch.StartNew(); MSG msg;
    while (sw.ElapsedMilliseconds < ms) {
      while (PeekMessage(out msg, IntPtr.Zero, 0, 0, 1)) { TranslateMessage(ref msg); DispatchMessage(ref msg); }
      System.Threading.Thread.Sleep(1);
    }
  }
  public static void Key(ushort vk, bool down) {
    var i = new INPUT[1]; i[0].type = 1; i[0].ki.wVk = vk; i[0].ki.dwFlags = down ? 0u : 2u;
    if (SendInput(1, i, Marshal.SizeOf(typeof(INPUT))) != 1) throw new Exception("SendInput failed");
    Pump(30);
  }
  public static void Tap(ushort vk) { Key(vk, true); Key(vk, false); }
  public static IntPtr CurrentLayout() { return GetKeyboardLayout(0); }
  public static void UseLayout(string klid) { ActivateKeyboardLayout(LoadKeyboardLayout(klid, 0), 0); }
  public static void RestoreLayout(IntPtr hkl) { ActivateKeyboardLayout(hkl, 0); }
  public static bool IsDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
  public static string ForegroundExe() { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return Process.GetProcessById((int)pid).ProcessName.ToLowerInvariant() + ".exe"; }
  public static IntPtr ForegroundHwnd() { return GetForegroundWindow(); }
  public static int Post(int pid, string cls, uint message, int w) {
    int posted = 0;
    EnumWindows((h, l) => {
      uint p; GetWindowThreadProcessId(h, out p); var s = new StringBuilder(64); GetClassName(h, s, 64);
      if (p == pid && s.ToString() == cls) { PostMessage(h, message, (IntPtr)w, IntPtr.Zero); posted++; }
      return true;
    }, IntPtr.Zero);
    return posted;
  }
  public static int Exit(int pid) { return Post(pid, "MainWindowClass", 0x111, 40009); }
}
'@

# A window of our own in the foreground, so the per-app rule does not depend on what the user has focused
$form = New-Object System.Windows.Forms.Form -Property @{ Text = "EasyLauncher remap probe $PID"; Width = 400; Height = 200; TopMost = $true }
$box = New-Object System.Windows.Forms.TextBox -Property @{ Multiline = $true; Dock = 'Fill' }
$form.Controls.Add($box)
$form.Show()
$shell = New-Object -ComObject WScript.Shell
$probeExe = (Get-Process -Id $PID).ProcessName.ToLowerInvariant() + '.exe'
$fg = $null
foreach ($try in 1..30) {
    $form.Activate()
    $form.BringToFront()
    $shell.AppActivate($form.Text) | Out-Null
    [RemapProbe]::Pump(100)
    $fg = [RemapProbe]::ForegroundExe()
    if ($fg -eq $probeExe) { break }
}
if ($fg -ne $probeExe) { $form.Close(); "PROBE FAILED: the probe window never took the foreground (foreground=$fg)"; exit 1 }
foreach ($try in 1..20) {
    $form.Activate()
    [RemapProbe]::Pump(100)
    if ($box.Focused -or $box.Focus()) { break }
}
if (-not $box.Focused) { $form.Close(); 'PROBE FAILED: the text box never took focus'; exit 1 }

$userLayout = [RemapProbe]::CurrentLayout()
# The text is compared as typed, so it must come out in one known layout
[RemapProbe]::UseLayout('00000409'); [RemapProbe]::Pump(100)

function Assert-Idle {
    if ([RemapProbe]::ForegroundHwnd() -ne $form.Handle) {
        throw "the probe window lost the foreground to '$([RemapProbe]::ForegroundExe())' - rerun on an idle machine"
    }
}

$rules = @(
    @{ From = 'Q'; To = 'W' },
    @{ From = 'E'; To = 'R'; App = $fg },
    @{ From = 'T'; To = 'Y'; App = 'nonexistent.exe' },
    @{ From = 'Z'; To = 'X' },
    @{ From = 'Z'; To = 'Z'; App = $fg },
    @{ From = 'F13'; To = 'SHIFT' },
    @{ From = 'SHIFT + F15'; To = 'C' },
    @{ From = 'F14'; To = 'SHIFT + B' },
    @{ From = 'CTRL + ALT + H'; To = 'D' },
    @{ From = 'MouseX1'; To = 'SHIFT + C' },
    @{ From = 'CTRL + MouseX2'; To = 'D' },
    @{ From = 'F16'; To = 'MouseMiddle' }
)
$json = @{ Core = @{ Updates = $false }; Remap = @{ Rules = $rules } } | ConvertTo-Json -Depth 6
$p = $null
if (Test-Path $cfg) { Copy-Item $cfg $backup }
try {
    [IO.File]::WriteAllText($cfg, $json)
    [RemapProbe]::Install()
    [RemapProbe]::Seen.Clear()
    $p = Start-Process $exe -PassThru
    [RemapProbe]::Pump(2500)

    Assert-Idle
    [RemapProbe]::Tap(0x51)                                                          # Q -> W everywhere
    [RemapProbe]::Tap(0x45)                                                          # E -> R in this app
    [RemapProbe]::Tap(0x54)                                                          # T -> Y in another app only
    [RemapProbe]::Tap(0x5A)                                                          # Z -> X, switched off in this app
    [RemapProbe]::Key(0x7C, $true); [RemapProbe]::Tap(0x41); [RemapProbe]::Key(0x7C, $false)   # F13 held as Shift over A
    [RemapProbe]::Key(0x51, $true); [RemapProbe]::Key(0x51, $true); [RemapProbe]::Key(0x51, $false)  # Q autorepeat
    [RemapProbe]::Key(0xA0, $true); [RemapProbe]::Tap(0x51); [RemapProbe]::Key(0xA0, $false)   # Shift goes along with Q -> W
    [RemapProbe]::Key(0xA0, $true); [RemapProbe]::Key(0x7E, $true); [RemapProbe]::Key(0x7E, $true)   # Shift+F15 -> C, held: Shift lifted
    [RemapProbe]::Key(0x7E, $false); [RemapProbe]::Key(0xA0, $false)                                 # then given back
    [RemapProbe]::Key(0xA2, $true); [RemapProbe]::Key(0xA0, $true); [RemapProbe]::Tap(0x7E)          # Ctrl+Shift+F15: not exactly it
    [RemapProbe]::Key(0xA0, $false); [RemapProbe]::Key(0xA2, $false)
    [RemapProbe]::Tap(0x7D)                                                                          # F14 -> Shift+B
    [RemapProbe]::Key(0xA2, $true); [RemapProbe]::Key(0xA4, $true); [RemapProbe]::Tap(0x48)          # Ctrl+Alt+H -> D
    [RemapProbe]::Key(0xA4, $false); [RemapProbe]::Key(0xA2, $false)
    # A sent click lands under the cursor: on the probe's own text box
    $cursor = [System.Windows.Forms.Cursor]::Position
    [System.Windows.Forms.Cursor]::Position = $box.PointToScreen((New-Object System.Drawing.Point 20, 20))
    [RemapProbe]::MouseX(1, $true); [RemapProbe]::MouseX(1, $false)                                  # X1 -> Shift+C
    [RemapProbe]::Key(0xA2, $true); [RemapProbe]::MouseX(2, $true); [RemapProbe]::MouseX(2, $false)   # Ctrl+X2 -> D
    [RemapProbe]::Key(0xA2, $false)
    [RemapProbe]::MouseX(2, $true); [RemapProbe]::MouseX(2, $false)                                  # X2 alone: not it
    [RemapProbe]::Tap(0x7F)                                                                          # F16 -> middle click
    [System.Windows.Forms.Cursor]::Position = $cursor
    [RemapProbe]::Pump(300)
    $typed = $box.Text
    $stuck = (0x04, 0x05, 0x06, 0x57, 0x52, 0x10, 0x11, 0x12, 0xA0, 0xA2, 0xA4, 0x7C, 0x7D, 0x7E, 0x7F, 0x42, 0x43, 0x44 |
        Where-Object { [RemapProbe]::IsDown($_) }) -join ','

    # Settings open: remapping is suspended, then back on close
    [RemapProbe]::Seen.Add('|settings')
    [RemapProbe]::Post($p.Id, 'MainWindowClass', 0x111, 40010) | Out-Null
    [RemapProbe]::Pump(1500)
    [RemapProbe]::Tap(0x51); [RemapProbe]::Pump(300)
    [RemapProbe]::Post($p.Id, '#32770', 0x10, 0) | Out-Null
    [RemapProbe]::Pump(1500)
    [RemapProbe]::Seen.Add('|closed')
    [RemapProbe]::Tap(0x51); [RemapProbe]::Pump(300)

    $exited = [RemapProbe]::Exit($p.Id) -gt 0 -and $p.WaitForExit(8000)
    $seen = [RemapProbe]::Seen -join ' '
} finally {
    [RemapProbe]::Remove()
    [RemapProbe]::RestoreLayout($userLayout)
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force; 'killed' }
    $form.Close()
    if (Test-Path $backup) { Move-Item $backup $cfg -Force } else { Remove-Item $cfg -ErrorAction SilentlyContinue }
}

"foreground=$fg"
"typed: $typed"
"stuck: $stuck"
"probe saw: $seen"
$expectSeen = '+57 -57 +52 -52 +54 -54 +5A -5A +A0 +41 -41 -A0 +57 +57 -57 ' +
    '+A0 +57 -57 -A0 ' +
    '+A0 +E8 -E8 -A0 +43 +43 -43 +A0 +E8 -E8 -A0 ' +
    '+A2 +A0 +7E -7E -A0 -A2 ' +
    '+A0 +42 -42 -A0 ' +
    '+A2 +A4 +E8 -E8 -A2 -A4 +44 -44 +A2 +A4 +E8 -E8 -A4 -A2 ' +
    '+A0 +43 -43 -A0 ' +
    '+A2 +E8 -E8 -A2 +44 -44 +A2 +E8 -E8 -A2 ' +
    '+X2 -X2 ' +
    '+M -M ' +
    '|settings +51 -51 |closed +57 -57'
if ($typed -ne 'wrtzAwwWccBdCd' -or $stuck -ne '' -or $seen -ne $expectSeen -or -not $exited) { 'PROBE FAILED'; exit 1 }
'probe passed'
