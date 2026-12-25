import ctypes
import ctypes.wintypes as wt
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32
kernel32 = ctypes.windll.kernel32
WM_CLOSE, WM_NULL, GW_OWNER = 0x0010, 0x0000, 4
CB = ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)

user32.SetProcessDpiAwarenessContext.argtypes = [ctypes.c_void_p]
user32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
user32.GetWindowTextW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.GetClassNameW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.GetWindow.argtypes = [wt.HWND, wt.UINT]; user32.GetWindow.restype = wt.HWND
user32.SendMessageTimeoutW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM, wt.UINT, wt.UINT, ctypes.POINTER(ctypes.c_size_t)]
user32.SendMessageTimeoutW.restype = ctypes.c_size_t
user32.GetDC.argtypes = [wt.HWND]; user32.GetDC.restype = wt.HDC
user32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
gdi32.CreateCompatibleDC.argtypes = [wt.HDC]; gdi32.CreateCompatibleDC.restype = wt.HDC
gdi32.CreateDIBSection.argtypes = [wt.HDC, ctypes.c_void_p, wt.UINT, ctypes.POINTER(ctypes.c_void_p), wt.HANDLE, wt.DWORD]
gdi32.CreateDIBSection.restype = wt.HBITMAP
gdi32.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]; gdi32.SelectObject.restype = wt.HGDIOBJ
gdi32.BitBlt.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wt.HDC, ctypes.c_int, ctypes.c_int, wt.DWORD]
gdi32.BitBlt.restype = wt.BOOL
gdi32.DeleteObject.argtypes = [wt.HGDIOBJ]; gdi32.DeleteDC.argtypes = [wt.HDC]


class BmiHeader(ctypes.Structure):
    _fields_ = [("size", wt.DWORD), ("width", wt.LONG), ("height", wt.LONG), ("planes", wt.WORD),
                ("bpp", wt.WORD), ("compression", wt.DWORD), ("imageSize", wt.DWORD),
                ("xPpm", wt.LONG), ("yPpm", wt.LONG), ("clrUsed", wt.DWORD), ("clrImportant", wt.DWORD)]


class Bmi(ctypes.Structure):
    _fields_ = [("header", BmiHeader), ("colors", wt.DWORD * 3)]


def win_text(hwnd, class_name=False):
    buf = ctypes.create_unicode_buffer(256)
    (user32.GetClassNameW if class_name else user32.GetWindowTextW)(hwnd, buf, 256)
    return buf.value


def enum_windows(cb):
    keep = CB(cb)
    user32.EnumWindows(keep, 0)


def pid_windows(pid):
    out = []
    def cb(h, _):
        p = wt.DWORD()
        user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid:
            out.append(h)
        return True
    enum_windows(cb)
    return out


def child_texts(dlg):
    texts = []
    def cb(h, _):
        t = win_text(h)
        if t.strip():
            texts.append(t)
        return True
    keep = CB(cb)
    user32.EnumChildWindows(dlg, keep, 0)
    return texts


def folder_dialogs(pid, main_hwnd, visible_only):
    out = []
    for h in pid_windows(pid):
        if win_text(h, True) == "#32770" and int(user32.GetWindow(h, GW_OWNER) or 0) == int(main_hwnd):
            if not visible_only or user32.IsWindowVisible(h):
                out.append(h)
    return out


def client_origin(hwnd):
    p = wt.POINT(0, 0)
    user32.ClientToScreen(hwnd, ctypes.byref(p))
    return p.x, p.y


def client_size(hwnd):
    r = wt.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(r))
    return r.right - r.left, r.bottom - r.top


def capture_client(hwnd, x, y, w, h):
    ox, oy = client_origin(hwnd)
    sdc, mdc = user32.GetDC(None), 0
    mdc = gdi32.CreateCompatibleDC(sdc)
    bmi = Bmi()
    bmi.header.size = ctypes.sizeof(BmiHeader)
    bmi.header.width, bmi.header.height, bmi.header.planes, bmi.header.bpp = w, -h, 1, 32
    bits = ctypes.c_void_p()
    bmp = gdi32.CreateDIBSection(sdc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    old = gdi32.SelectObject(mdc, bmp)
    ok = gdi32.BitBlt(mdc, 0, 0, w, h, sdc, ox + x, oy + y, 0x00CC0020 | 0x40000000)
    raw = ctypes.string_at(bits.value, w * h * 4) if ok else b""
    gdi32.SelectObject(mdc, old); gdi32.DeleteObject(bmp); gdi32.DeleteDC(mdc); user32.ReleaseDC(None, sdc)
    if not ok:
        raise RuntimeError("GDI BitBlt screenshot failed")
    return raw


def pixel_at(raw, w, x, y):
    i = (y * w + x) * 4
    return (raw[i + 2], raw[i + 1], raw[i])


def button_rows(raw, w, h, panel_left, panel_right):
    row_map = {}
    for y in range(35, h - 30):
        segs, s = [], None
        for x in range(panel_left + 4, panel_right):
            if pixel_at(raw, w, x, y) != (22, 26, 31):
                if s is None:
                    s = x
            else:
                if s is not None and x - s >= 30:
                    segs.append((s, x))
                s = None
        if s is not None and panel_right - s >= 30:
            segs.append((s, panel_right))
        if segs:
            row_map[y] = tuple(segs)
    groups = []
    for y in sorted(row_map):
        sig = row_map[y]
        if groups and groups[-1]["y1"] == y - 1 and groups[-1]["sig"] == sig:
            groups[-1]["y1"] = y
        else:
            groups.append({"y0": y, "y1": y, "sig": sig})
    return [g for g in groups if g["y1"] - g["y0"] >= 18]


def click_client(hwnd, x, y):
    ox, oy = client_origin(hwnd)
    user32.SetCursorPos(ox + x, oy + y); time.sleep(0.05)
    user32.mouse_event(0x0002, 0, 0, 0, 0); time.sleep(0.04)
    user32.mouse_event(0x0004, 0, 0, 0, 0); time.sleep(0.08)


def wheel_over_panel(hwnd, up_notches):
    cw, ch = client_size(hwnd)
    ox, oy = client_origin(hwnd)
    user32.SetCursorPos(ox + cw - 230, oy + ch // 2); time.sleep(0.03)
    for _ in range(up_notches):
        user32.mouse_event(0x0800, 0, 0, 120, 0); time.sleep(0.025)


def foreground(hwnd):
    cur, fg = kernel32.GetCurrentThreadId(), user32.GetForegroundWindow()
    fg_tid = user32.GetWindowThreadProcessId(fg, None) if fg else 0
    user32.AttachThreadInput(cur, fg_tid, True)
    user32.ShowWindow(hwnd, 9)
    user32.SetWindowPos(hwnd, wt.HWND(-1), 40, 40, 0, 0, 0x0001 | 0x0040)
    user32.BringWindowToTop(hwnd); user32.SetForegroundWindow(hwnd); user32.SetActiveWindow(hwnd)
    user32.AttachThreadInput(cur, fg_tid, False); time.sleep(0.2)


def main_responsive(hwnd, timeout_ms=2000):
    result = ctypes.c_size_t(0)
    return bool(user32.SendMessageTimeoutW(hwnd, WM_NULL, 0, 0, 0x0003, timeout_ms, ctypes.byref(result)))


def all_native_diag(pid):
    return [{"hwnd": int(h), "visible": bool(user32.IsWindowVisible(h)),
             "owner": int(user32.GetWindow(h, GW_OWNER) or 0)}
            for h in pid_windows(pid) if win_text(h, True) == "#32770"]


def exercise_dialog(entry_name, expected_prompt, main_hwnd, pid, click_xy):
    click_client(main_hwnd, click_xy[0], click_xy[1])
    t0 = time.perf_counter()
    vis = []
    early_snapshot = None
    while (time.perf_counter() - t0) < 2.5:
        vis = folder_dialogs(pid, main_hwnd, True)
        if vis:
            break
        if early_snapshot is None and (time.perf_counter() - t0) >= 1.2:
            early_snapshot = all_native_diag(pid)
        time.sleep(0.03)
    diag = {"entry": entry_name, "click_xy": list(click_xy), "visible_dialog_count": len(vis),
            "time_to_visible_ms": round((time.perf_counter() - t0) * 1000.0, 2)}
    if len(vis) != 1:
        diag["native_snapshot_at_1p2s"] = early_snapshot
        diag["native_hash32770_details_at_failure"] = all_native_diag(pid)
        raise RuntimeError("visible folder dialog check failed: " + json.dumps(diag))
    dlg = vis[0]
    diag["caption"] = win_text(dlg)
    diag["expected_prompt"] = expected_prompt
    diag["child_texts"] = child_texts(dlg)
    if not diag["caption"] or expected_prompt not in diag["child_texts"]:
        raise RuntimeError("dialog prompt/caption check failed: " + json.dumps(diag))
    diag["main_responsive_during_dialog"] = main_responsive(main_hwnd, 2000)
    diag["main_enabled_during_dialog"] = bool(user32.IsWindowEnabled(main_hwnd))
    if not diag["main_responsive_during_dialog"]:
        raise RuntimeError("main window unresponsive while dialog open: " + json.dumps(diag))

    tc = time.perf_counter()
    user32.PostMessageW(dlg, WM_CLOSE, 0, 0)
    closed = False
    while (time.perf_counter() - tc) < 5.0:
        if not user32.IsWindow(dlg) or not user32.IsWindowVisible(dlg):
            closed = True
            break
        time.sleep(0.04)
    diag["dialog_closed_after_wm_close"] = closed
    diag["dialog_close_ms"] = round((time.perf_counter() - tc) * 1000.0, 2)
    enabled_after = False
    ta = time.perf_counter()
    while (time.perf_counter() - ta) < 3.0:
        if user32.IsWindowEnabled(main_hwnd):
            enabled_after = True
            break
        time.sleep(0.04)
    diag["main_enabled_after_cancel"] = enabled_after
    diag["main_responsive_after_cancel"] = main_responsive(main_hwnd, 2000)
    diag["remaining_visible_dialogs_after_cancel"] = len(folder_dialogs(pid, main_hwnd, True))
    if not (closed and enabled_after and diag["main_responsive_after_cancel"] and diag["remaining_visible_dialogs_after_cancel"] == 0):
        raise RuntimeError("quiet cancel / responsive return failed: " + json.dumps(diag))
    return diag


def main():
    if len(sys.argv) != 2 or not sys.argv[1].strip():
        sys.stderr.write("Usage: FolderDialogSmoke.py <TheStarsGenerator.exe path>\n")
        return 2
    exe = Path(sys.argv[1]).resolve()
    if not exe.is_file():
        sys.stderr.write(f"Generator executable not found: {exe}\n")
        return 2

    user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    default_exports = Path(os.path.expanduser("~")) / "Documents" / "TheStars" / "Exports"
    default_exports_before = default_exports.exists()
    orig_cursor = wt.POINT()
    user32.GetCursorPos(ctypes.byref(orig_cursor))
    evidence, proc, hwnd = {}, None, 0
    root = Path(tempfile.mkdtemp(prefix="thestars_folder_smoke_"))
    cleaned = False

    def cleanup():
        nonlocal cleaned
        if cleaned:
            return
        cleaned = True
        if proc is not None and proc.poll() is None:
            for h in pid_windows(proc.pid):
                if h == hwnd or user32.GetWindow(h, GW_OWNER) == hwnd:
                    user32.PostMessageW(h, WM_CLOSE, 0, 0)
            try:
                proc.wait(timeout=2.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=10.0)
        shutil.rmtree(root, ignore_errors=True)
        user32.SetCursorPos(orig_cursor.x, orig_cursor.y)

    try:
        appdata, cwd = root / "appdata", root / "cwd"
        appdata.mkdir(); cwd.mkdir()
        child_env = {k: v for k, v in os.environ.items() if not k.startswith("THESTARS_")}
        child_env["APPDATA"] = str(appdata)
        proc = subprocess.Popen([str(exe)], cwd=str(cwd), env=child_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

        t_start = time.perf_counter()
        while (time.perf_counter() - t_start) < 20.0:
            hwnd_list = [h for h in pid_windows(proc.pid) if win_text(h) == "TheStars Generator" and user32.IsWindowVisible(h)]
            if hwnd_list:
                hwnd = hwnd_list[0]
                break
            if proc.poll() is not None:
                raise RuntimeError(f"generator exited before window appeared: rc={proc.returncode}")
            time.sleep(0.1)
        if not hwnd:
            raise RuntimeError("main window not found within 20s")

        foreground(hwnd)
        cw, ch = client_size(hwnd)
        panel_left, panel_right = cw - 380, cw - 16
        evidence["window"] = {"client": [cw, ch], "foreground": user32.GetForegroundWindow() == hwnd,
                              "initial_main_responsive": main_responsive(hwnd, 2000)}
        if not (cw == 1600 and ch == 900 and evidence["window"]["foreground"] and evidence["window"]["initial_main_responsive"]):
            raise RuntimeError("initial window state mismatch: " + json.dumps(evidence["window"]))

        wheel_over_panel(hwnd, 60)
        time.sleep(0.4)
        ox, oy = client_origin(hwnd)
        user32.SetCursorPos(ox + 200, oy + 200); time.sleep(0.2)
        rows_sf = button_rows(capture_client(hwnd, 0, 0, cw, ch), cw, ch, panel_left, panel_right)
        singles = [g for g in rows_sf if len(g["sig"]) == 1 and g["sig"][0][0] <= panel_left + 9 and (g["y1"] - g["y0"]) <= 30]
        max_gap, gi = max((singles[i + 1]["y0"] - singles[i]["y1"], i) for i in range(len(singles) - 1))
        if max_gap < 120:
            raise RuntimeError(f"Starfield Open Folder locator gap check failed: gap={max_gap}")
        sf_seg = singles[gi]["sig"][0]
        evidence["starfield_open_folder"] = exercise_dialog(
            "starfield", "Open Folder", hwnd, proc.pid, ((sf_seg[0] + sf_seg[1]) // 2, (singles[gi]["y0"] + singles[gi]["y1"]) // 2))

        raw_before_tab = capture_client(hwnd, 0, 0, cw, ch)
        tab_row = min([g for g in button_rows(raw_before_tab, cw, ch, panel_left, panel_right) if len(g["sig"]) == 3 and g["y0"] < 80],
                      key=lambda g: g["y0"])

        def tab_fill(raw, seg):
            vals = [pixel_at(raw, cw, x, y) for y in range(tab_row["y1"] - 5, tab_row["y1"] - 2) for x in range(seg[0] + 6, seg[0] + 12)]
            return tuple(sum(v[i] for v in vals) // len(vals) for i in range(3))

        t0_seg, t1_seg = tab_row["sig"][0], tab_row["sig"][1]
        b0, b1 = tab_fill(raw_before_tab, t0_seg), tab_fill(raw_before_tab, t1_seg)
        click_client(hwnd, (t1_seg[0] + t1_seg[1]) // 2, (tab_row["y0"] + tab_row["y1"]) // 2)
        time.sleep(0.35)
        user32.SetCursorPos(ox + 200, oy + 200); time.sleep(0.25)
        raw_after_tab = capture_client(hwnd, 0, 0, cw, ch)
        a0, a1 = tab_fill(raw_after_tab, t0_seg), tab_fill(raw_after_tab, t1_seg)
        tab_swapped = (b0 != b1 and a0 == b1 and a1 == b0)
        evidence["export_tab_selected_pixel_swap"] = {"before": [b0, b1], "after": [a0, a1], "swapped": tab_swapped}
        if not tab_swapped:
            raise RuntimeError("Export tab visual selection check failed: " + json.dumps(evidence["export_tab_selected_pixel_swap"]))

        wheel_over_panel(hwnd, 60)
        time.sleep(0.35)
        user32.SetCursorPos(ox + 200, oy + 200); time.sleep(0.2)
        exp_buttons = [g for g in button_rows(capture_client(hwnd, 0, 0, cw, ch), cw, ch, panel_left, panel_right)
                       if len(g["sig"]) == 1 and g["sig"][0][0] <= panel_left + 9
                       and (g["sig"][0][1] - g["sig"][0][0]) < 120 and g["y0"] > tab_row["y1"]]
        if not exp_buttons:
            raise RuntimeError("Export Open Folder button not found on Export tab")
        ex_row = min(exp_buttons, key=lambda g: g["y0"])
        ex_seg = ex_row["sig"][0]
        evidence["export_open_folder"] = exercise_dialog(
            "export", "Output Folder", hwnd, proc.pid, ((ex_seg[0] + ex_seg[1]) // 2, (ex_row["y0"] + ex_row["y1"]) // 2))

        user32.PostMessageW(hwnd, WM_CLOSE, 0, 0)
        out_s, err_s = proc.communicate(timeout=20)
        evidence["exit"] = {"returncode": proc.returncode, "stdout": out_s, "stderr": err_s,
                            "window_destroyed": not bool(user32.IsWindow(hwnd))}
        settings_file, session_file = appdata / "TheStars" / "settings.json", appdata / "TheStars" / "session.json"
        if not settings_file.exists() or not session_file.exists():
            raise RuntimeError("isolated APPDATA settings.json or session.json missing after clean exit")
        export_out = json.loads(settings_file.read_text(encoding="utf-8")).get("export.outputFolder")
        default_exports_after = default_exports.exists()
        export_shape_ok = isinstance(export_out, str) and Path(export_out).name == "Exports" and Path(export_out).parent.name == "TheStars"
        default_untouched = (default_exports_after == default_exports_before)
        evidence["isolated_appdata_and_folder"] = {
            "settings_export_outputFolder": export_out, "default_exports_before": default_exports_before,
            "default_exports_after": default_exports_after, "default_exports_untouched": default_untouched,
            "export_shape_ok": export_shape_ok, "cwd_leftovers": [p.name for p in cwd.iterdir()]}
        if not (export_shape_ok and default_untouched and not evidence["isolated_appdata_and_folder"]["cwd_leftovers"]
                and evidence["exit"]["returncode"] == 0 and out_s == "" and err_s == "" and evidence["exit"]["window_destroyed"]):
            raise RuntimeError("clean exit / no-folder-write assertions failed: " + json.dumps(evidence))

        cleanup()
        evidence["temp_dir_removed"] = not root.exists()
        if not evidence["temp_dir_removed"]:
            raise RuntimeError("temporary folder smoke directory was not removed")
        print("FolderDialogSmoke passed " + json.dumps(evidence, separators=(",", ":")))
        return 0
    except Exception as exc:
        evidence["exception"] = str(exc)
        evidence["child_returncode_before_failure_cleanup"] = proc.poll() if proc is not None else None
        cleanup()
        evidence["child_returncode_after_failure_cleanup"] = proc.returncode if proc is not None else None
        evidence["temp_dir_removed"] = not root.exists()
        sys.stderr.write(f"FolderDialogSmoke FAILED: {exc}\n{json.dumps(evidence, separators=(',', ':'))}\n")
        return 1
    finally:
        cleanup()


if __name__ == "__main__":
    sys.exit(main())
