"""Small development helper: find app windows, send clicks/keys, and capture windows off-screen.

Usage:
  python tools/win_capture.py list
  python tools/win_capture.py capture <pid> <title-substring> <out.png>
  python tools/win_capture.py click <pid> <title-substring> <x> <y>
  python tools/win_capture.py key <pid> <title-substring> <vk>
Coordinates for click/key are client coordinates in physical pixels.
"""
import ctypes
import ctypes.wintypes as wt
import sys
import time

from PIL import Image

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)

EnumWindowsProc = ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)


def windows():
    out = []

    def cb(hwnd, lparam):
        pid = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        title = ctypes.create_unicode_buffer(512)
        user32.GetWindowTextW(hwnd, title, 512)
        cls = ctypes.create_unicode_buffer(256)
        user32.GetClassNameW(hwnd, cls, 256)
        if user32.IsWindowVisible(hwnd):
            out.append((int(hwnd), int(pid.value), title.value, cls.value))
        return True

    user32.EnumWindows(EnumWindowsProc(cb), 0)
    return out


def find_window(pid, part):
    by_class = part.startswith("class:")
    cls_part = part[6:] if by_class else ""
    for hwnd, wpid, title, cls in windows():
        if wpid != pid:
            continue
        if by_class and cls == cls_part:
            return hwnd, title
        if not by_class and part in title:
            return hwnd, title
    return None, None


def capture(hwnd, path):
    rect = wt.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    w = rect.right - rect.left
    h = rect.bottom - rect.top
    hdc = user32.GetWindowDC(hwnd)
    memdc = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(memdc, bmp)
    ok = user32.PrintWindow(hwnd, memdc, 2)
    class BMIH(ctypes.Structure):
        _fields_ = [("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG), ("biPlanes", wt.WORD),
                    ("biBitCount", wt.WORD), ("biCompression", wt.DWORD), ("biSizeImage", wt.DWORD),
                    ("biXPelsPerMeter", wt.LONG), ("biYPelsPerMeter", wt.LONG), ("biClrUsed", wt.DWORD),
                    ("biClrImportant", wt.DWORD)]
    bi = BMIH()
    bi.biSize = ctypes.sizeof(BMIH)
    bi.biWidth = w
    bi.biHeight = -h
    bi.biPlanes = 1
    bi.biBitCount = 32
    bi.biCompression = 0
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(memdc, bmp, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(memdc)
    user32.ReleaseDC(hwnd, hdc)
    img = Image.frombuffer("RGBA", (w, h), buf, "raw", "BGRA", 0, 1).convert("RGB")
    img.save(path)
    return ok, w, h


def click(hwnd, x, y):
    lp = (int(y) << 16) | (int(x) & 0xFFFF)
    user32.PostMessageW(hwnd, 0x0200, 0, lp)  # WM_MOUSEMOVE
    time.sleep(0.05)
    user32.PostMessageW(hwnd, 0x0201, 0x0001, lp)  # WM_LBUTTONDOWN
    user32.PostMessageW(hwnd, 0x0202, 0, lp)  # WM_LBUTTONUP


def key(hwnd, vk):
    user32.PostMessageW(hwnd, 0x0100, int(vk), 0)
    user32.PostMessageW(hwnd, 0x0101, int(vk), 0)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return
    cmd = sys.argv[1]
    if cmd == "list":
        for row in windows():
            print(row)
    elif cmd == "capture":
        pid, part, out = int(sys.argv[2]), sys.argv[3], sys.argv[4]
        hwnd, title = find_window(pid, part)
        if not hwnd:
            print("window not found")
            return 1
        print("capture", hwnd, title, capture(hwnd, out))
    elif cmd == "click":
        pid, part, x, y = int(sys.argv[2]), sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
        hwnd, title = find_window(pid, part)
        if not hwnd:
            print("window not found")
            return 1
        click(hwnd, x, y)
        print("clicked", hwnd, title, x, y)
    elif cmd == "key":
        pid, part, vk = int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
        hwnd, title = find_window(pid, part)
        if not hwnd:
            print("window not found")
            return 1
        key(hwnd, vk)
        print("key", hwnd, title, vk)
    elif cmd == "close":
        pid, part = int(sys.argv[2]), sys.argv[3]
        hwnd, title = find_window(pid, part)
        if not hwnd:
            print("window not found")
            return 1
        user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
        print("closed", hwnd, title)


if __name__ == "__main__":
    sys.exit(main() or 0)
