// Pasywny logger Raw Input dla S-0a. Zero hooków i wstrzyknięć: tylko WM_INPUT
// z RIDEV_INPUTSINK do ukrytego okna, zapis (qpc, dev, buttons, dx, dy).
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class RnLogger
{
    const int WM_INPUT = 0x00FF;
    const uint RID_INPUT = 0x10000003;
    const uint RIDI_DEVICENAME = 0x20000007;
    const uint RIDEV_INPUTSINK = 0x00000100;
    const uint RIM_TYPEMOUSE = 0;
    const uint MOUSE_MOVE_RELATIVE = 0x01;

    [StructLayout(LayoutKind.Sequential)]
    struct RAWINPUTDEVICE { public ushort UsagePage; public ushort Usage; public uint Flags; public IntPtr Target; }
    [StructLayout(LayoutKind.Sequential)]
    struct RAWINPUTHEADER { public uint Type; public uint Size; public IntPtr Device; public IntPtr WParam; }
    [StructLayout(LayoutKind.Sequential)]
    struct RAWMOUSE { public ushort Flags; public ushort Pad; public uint Buttons; public uint RawButtons; public int LastX; public int LastY; public uint Extra; }
    [StructLayout(LayoutKind.Sequential)]
    struct MSG { public IntPtr hwnd; public uint msg; public IntPtr wParam; public IntPtr lParam; public uint time; public int x; public int y; }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct WNDCLASS
    {
        public uint style; public WndProc proc; public int clsExtra; public int wndExtra;
        public IntPtr instance; public IntPtr icon; public IntPtr cursor; public IntPtr background;
        public string menuName; public string className;
    }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateWindowExW(uint ex, string cls, string name, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr param);
    [DllImport("user32.dll", SetLastError = true)]
    static extern bool RegisterRawInputDevices(RAWINPUTDEVICE[] devs, uint count, uint size);
    [DllImport("user32.dll")]
    static extern uint GetRawInputData(IntPtr hRawInput, uint cmd, IntPtr buf, ref uint size, uint headerSize);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern uint GetRawInputDeviceInfoW(IntPtr dev, uint cmd, StringBuilder buf, ref uint size);
    [DllImport("user32.dll", SetLastError = true)]
    static extern uint GetRawInputDeviceList(IntPtr list, ref uint count, uint size);
    [StructLayout(LayoutKind.Sequential)]
    struct RAWINPUTDEVICELIST { public IntPtr Device; public uint Type; }
    [DllImport("user32.dll")]
    static extern bool GetMessageW(out MSG msg, IntPtr hwnd, uint min, uint max);
    [DllImport("user32.dll")]
    static extern bool PostThreadMessageW(uint id, uint msg, IntPtr w, IntPtr l);
    [DllImport("kernel32.dll")]
    static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")]
    static extern bool TranslateMessage(ref MSG msg);
    [DllImport("user32.dll")]
    static extern IntPtr DispatchMessageW(ref MSG msg);
    [DllImport("user32.dll")]
    static extern IntPtr DefWindowProcW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")]
    static extern ushort RegisterClassW(ref WNDCLASS wc);
    [DllImport("user32.dll", SetLastError = true)]
    static extern IntPtr SetWindowLongPtrW(IntPtr h, int index, IntPtr value);
    [DllImport("user32.dll")]
    static extern void PostQuitMessage(int code);
    [DllImport("kernel32.dll")]
    static extern IntPtr GetModuleHandleW(string name);
    [DllImport("kernel32.dll")]
    static extern bool QueryPerformanceCounter(out long v);
    [DllImport("kernel32.dll")]
    static extern bool QueryPerformanceFrequency(out long v);

    delegate IntPtr WndProc(IntPtr h, uint m, IntPtr w, IntPtr l);

    sealed class Sink
    {
        public StreamWriter Csv;
        public StreamWriter Devs;
        public StreamWriter Dbg;
        public int MsgCount;
        public string StopFile;
        public DateTime Deadline;
        public uint MainThreadId;
        public Dictionary<IntPtr, int> DevIds = new Dictionary<IntPtr, int>();
        public int NextId = 1;
        public volatile bool Stopping;

        public int DevId(IntPtr h)
        {
            int id;
            if (DevIds.TryGetValue(h, out id)) return id;
            id = NextId++;
            DevIds[h] = id;
            string name = NameOf(h);
            string type = TypeOf(h);
            Devs.WriteLine(id + "\t" + h.ToInt64() + "\t" + type + "\t" + (name.Length > 0 ? name : "unknown"));
            Devs.Flush();
            return id;
        }

        // nazwa urzadzenia z surowego uchwytu; RDP_MOU i urzadzenia root-enumerated
        // czesto zwracaja pusty string, wiec szukamy tez na liscie urzadzen
        static string NameOf(IntPtr h)
        {
            const uint RIDI_NAME_LOCAL = 0x20000007;
            try
            {
                uint size = 1024;
                var sb = new StringBuilder(1024);
                if (GetRawInputDeviceInfoW(h, RIDI_NAME_LOCAL, sb, ref size) > 0 && sb.Length > 0) return sb.ToString();
            }
            catch { }
            try
            {
                uint count = 0;
                GetRawInputDeviceList(IntPtr.Zero, ref count, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICELIST)));
                if (count == 0 || count > 64) return "";
                IntPtr arr = Marshal.AllocHGlobal((int)(count * Marshal.SizeOf(typeof(RAWINPUTDEVICELIST))));
                try
                {
                    if (GetRawInputDeviceList(arr, ref count, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICELIST))) == uint.MaxValue) return "";
                    int stride = Marshal.SizeOf(typeof(RAWINPUTDEVICELIST));
                    for (int i = 0; i < count; i++)
                    {
                        var entry = (RAWINPUTDEVICELIST)Marshal.PtrToStructure(new IntPtr(arr.ToInt64() + i * stride), typeof(RAWINPUTDEVICELIST));
                        if (entry.Device != h) continue;
                        uint size = 1024;
                        var sb = new StringBuilder(1024);
                        if (GetRawInputDeviceInfoW(entry.Device, RIDI_NAME_LOCAL, sb, ref size) > 0) return sb.ToString();
                    }
                }
                finally { Marshal.FreeHGlobal(arr); }
            }
            catch { }
            return "";
        }

        static string TypeOf(IntPtr h)
        {
            try
            {
                uint count = 0;
                GetRawInputDeviceList(IntPtr.Zero, ref count, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICELIST)));
                if (count == 0 || count > 64) return "?";
                IntPtr arr = Marshal.AllocHGlobal((int)(count * Marshal.SizeOf(typeof(RAWINPUTDEVICELIST))));
                try
                {
                    if (GetRawInputDeviceList(arr, ref count, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICELIST))) == uint.MaxValue) return "?";
                    int stride = Marshal.SizeOf(typeof(RAWINPUTDEVICELIST));
                    for (int i = 0; i < count; i++)
                    {
                        var entry = (RAWINPUTDEVICELIST)Marshal.PtrToStructure(new IntPtr(arr.ToInt64() + i * stride), typeof(RAWINPUTDEVICELIST));
                        if (entry.Device != h) continue;
                        return entry.Type == 0 ? "mouse" : entry.Type == 1 ? "keyboard" : "hid";
                    }
                }
                finally { Marshal.FreeHGlobal(arr); }
            }
            catch { }
            return "?";
        }
    }

    static Sink g_sink;
    static WndProc g_proc;

    static IntPtr Hook(IntPtr h, uint m, IntPtr w, IntPtr l)
    {
        if (g_sink.Dbg != null && g_sink.MsgCount < 200)
        {
            g_sink.MsgCount++;
            g_sink.Dbg.WriteLine(m + " " + l.ToInt64());
            g_sink.Dbg.Flush();
        }
        if (m == WM_INPUT)
        {
            uint size = 0;
            GetRawInputData(l, RID_INPUT, IntPtr.Zero, ref size, (uint)Marshal.SizeOf(typeof(RAWINPUTHEADER)));
            if (size > 0)
            {
                IntPtr buf = Marshal.AllocHGlobal((int)size);
                try
                {
                    if (GetRawInputData(l, RID_INPUT, buf, ref size, (uint)Marshal.SizeOf(typeof(RAWINPUTHEADER))) == size)
                    {
                        var hdr = (RAWINPUTHEADER)Marshal.PtrToStructure(buf, typeof(RAWINPUTHEADER));
                        if (g_sink.Dbg != null && g_sink.MsgCount < 400)
                        {
                            g_sink.MsgCount++;
                            string extra = "";
                            if (hdr.Type == RIM_TYPEMOUSE)
                            {
                                var mm = (RAWMOUSE)Marshal.PtrToStructure(
                                    new IntPtr(buf.ToInt64() + Marshal.SizeOf(typeof(RAWINPUTHEADER))), typeof(RAWMOUSE));
                                extra = " f=" + mm.Flags + " dx=" + mm.LastX + " dy=" + mm.LastY;
                            }
                            g_sink.Dbg.WriteLine("type=" + hdr.Type + extra);
                            g_sink.Dbg.Flush();
                        }
                        if (hdr.Type == RIM_TYPEMOUSE)
                        {
                            var mouse = (RAWMOUSE)Marshal.PtrToStructure(
                                new IntPtr(buf.ToInt64() + Marshal.SizeOf(typeof(RAWINPUTHEADER))), typeof(RAWMOUSE));
                            // Uwaga: niektore urzadzenia i iniekcje nie ustawiaja
                            // MOUSE_MOVE_RELATIVE (Flags=0), a dx/dy sa poprawne -
                            // decyduje ruch, nie flaga.
                            if ((mouse.LastX != 0 || mouse.LastY != 0 || mouse.Buttons != 0))
                            {
                                long qpc = 0;
                                QueryPerformanceCounter(out qpc);
                                int dev = g_sink.DevId(hdr.Device);
                                g_sink.Csv.WriteLine(qpc + "," + dev + "," + mouse.Buttons + "," + mouse.LastX + "," + mouse.LastY);
                            }
                        }
                    }
                }
                finally { Marshal.FreeHGlobal(buf); }
            }
        }
        return DefWindowProcW(h, m, w, l);
    }

    static void Watchdog()
    {
        while (!g_sink.Stopping)
        {
            Thread.Sleep(500);
            if (File.Exists(g_sink.StopFile) || DateTime.UtcNow > g_sink.Deadline)
            {
                g_sink.Stopping = true;
                g_sink.Csv.Flush();
                PostThreadMessageW(g_sink.MainThreadId, 0x0012 /* WM_QUIT */, IntPtr.Zero, IntPtr.Zero);
                return;
            }
            g_sink.Csv.Flush();
        }
    }

    public static void Run(string csvPath, string devPath, string stopPath, int minutes)
    {
        g_sink = new Sink();
        g_sink.Csv = new StreamWriter(csvPath, false, Encoding.ASCII, 1 << 16);
        g_sink.Devs = new StreamWriter(devPath, false, Encoding.UTF8);
        g_sink.StopFile = stopPath;
        g_sink.Deadline = DateTime.UtcNow.AddMinutes(minutes);
        g_sink.MainThreadId = GetCurrentThreadId();
        g_sink.Csv.WriteLine("qpc,dev,buttons,dx,dy");
        g_sink.Csv.Flush();
        if (Environment.GetEnvironmentVariable("HKRNDEBUG") != null)
        {
            g_sink.Dbg = new StreamWriter(csvPath + ".dbg.txt", false);
            g_sink.Dbg.WriteLine("start " + csvPath);
            g_sink.Dbg.Flush();
        }

        g_proc = Hook;
        // Klasa systemowa STATIC + podmiana procedury okna (GWLP_WNDPROC = -4):
        // brak rejestracji wlasnej klasy, zero okien widocznych dla gracza.
        IntPtr hwnd = CreateWindowExW(0, "STATIC", "RnLogger", 0, 0, 0, 0, 0,
            IntPtr.Zero, IntPtr.Zero, GetModuleHandleW(null), IntPtr.Zero);
        if (hwnd == IntPtr.Zero)
            throw new InvalidOperationException("CreateWindowExW failed: " + Marshal.GetLastWin32Error());
        if (SetWindowLongPtrW(hwnd, -4, Marshal.GetFunctionPointerForDelegate(g_proc)) == IntPtr.Zero &&
            Marshal.GetLastWin32Error() != 0)
            throw new InvalidOperationException("SetWindowLongPtrW failed: " + Marshal.GetLastWin32Error());

        var devs = new RAWINPUTDEVICE[1];
        devs[0].UsagePage = 0x01;
        devs[0].Usage = 0x02;
        devs[0].Flags = RIDEV_INPUTSINK;
        devs[0].Target = hwnd;
        if (!RegisterRawInputDevices(devs, 1, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICE))))
            throw new InvalidOperationException("RegisterRawInputDevices failed: " + Marshal.GetLastWin32Error());

        var t = new Thread(Watchdog);
        t.IsBackground = true;
        t.Start();

        MSG msg;
        while (GetMessageW(out msg, IntPtr.Zero, 0, 0))
        {
            TranslateMessage(ref msg);
            DispatchMessageW(ref msg);
        }
        g_sink.Csv.Flush();
        g_sink.Csv.Dispose();
        g_sink.Devs.Flush();
        g_sink.Devs.Dispose();
    }
}
