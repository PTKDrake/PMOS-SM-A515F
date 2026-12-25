//go:build windows

package main

import (
	"runtime"
	"strings"
	"time"
	"unicode/utf8"
	"unsafe"

	"golang.org/x/sys/windows"
)

var (
	user32   = windows.NewLazySystemDLL("user32.dll")
	kernel32 = windows.NewLazySystemDLL("kernel32.dll")
	dwmapi   = windows.NewLazySystemDLL("dwmapi.dll")
)

func call(d *windows.LazyDLL, name string, a ...uintptr) uintptr {
	r, _, _ := d.NewProc(name).Call(a...)
	return r
}

func wide(s string) uintptr {
	p, err := windows.UTF16PtrFromString(s)
	if err != nil {
		p, _ = windows.UTF16PtrFromString("?")
	}
	return uintptr(unsafe.Pointer(p))
}

func complain(s string) { call(user32, "MessageBoxW", 0, wide(s), wide(title), 0x10) }

// single is false when the program runs already; that window comes to the front
func single() bool {
	n, _ := windows.UTF16PtrFromString("Local\\a51-remote")
	if _, err := windows.CreateMutex(nil, false, n); err != windows.ERROR_ALREADY_EXISTS {
		return true
	}
	if h := call(user32, "FindWindowW", wide("webview"), 0); h != 0 {
		call(user32, "ShowWindow", h, 9)
		call(user32, "SetForegroundWindow", h)
	}
	return false
}

// --- the window -------------------------------------------------------------

type rect struct{ left, top, right, bottom int32 }

type window struct {
	hwnd  windows.HWND
	style uintptr
	old   rect
}

const gwlStyle = ^uintptr(15) // -16

func (w *window) h() uintptr { return uintptr(w.hwnd) }

func (w *window) dark() {
	on := int32(1)
	call(dwmapi, "DwmSetWindowAttribute", w.h(), 20, uintptr(unsafe.Pointer(&on)), 4)
}

func (w *window) area() rect {
	m := struct {
		size          uint32
		monitor, work rect
		flags         uint32
	}{size: 40}
	call(user32, "GetMonitorInfoW", call(user32, "MonitorFromWindow", w.h(), 2), uintptr(unsafe.Pointer(&m)))
	if w.style != 0 {
		return m.monitor
	}
	return m.work
}

// fit gives the page x by y pixels, less if the screen is smaller, in place
func (w *window) fit(x, y int) {
	if w.style != 0 || call(user32, "IsZoomed", w.h()) != 0 || x < 100 || y < 100 {
		return
	}
	var out, in rect
	call(user32, "GetWindowRect", w.h(), uintptr(unsafe.Pointer(&out)))
	call(user32, "GetClientRect", w.h(), uintptr(unsafe.Pointer(&in)))
	a := w.area()
	cx := min(int32(x)+(out.right-out.left)-in.right, a.right-a.left)
	cy := min(int32(y)+(out.bottom-out.top)-in.bottom, a.bottom-a.top)
	// around the same middle, and all of it on the screen
	l := max(a.left, min((out.left+out.right-cx)/2, a.right-cx))
	t := max(a.top, min((out.top+out.bottom-cy)/2, a.bottom-cy))
	call(user32, "SetWindowPos", w.h(), 0, uintptr(l), uintptr(t), uintptr(cx), uintptr(cy), 0x14)
}

func (w *window) top(on bool) {
	after := ^uintptr(1) // HWND_NOTOPMOST
	if on {
		after = ^uintptr(0)
	}
	call(user32, "SetWindowPos", w.h(), after, 0, 0, 0, 0, 0x13)
}

func (w *window) full(on bool) {
	if on == (w.style != 0) {
		return
	}
	if on {
		w.style = call(user32, "GetWindowLongPtrW", w.h(), gwlStyle)
		call(user32, "GetWindowRect", w.h(), uintptr(unsafe.Pointer(&w.old)))
		a := w.area()
		call(user32, "SetWindowLongPtrW", w.h(), gwlStyle, w.style&^0xcf0000)
		call(user32, "SetWindowPos", w.h(), 0, uintptr(a.left), uintptr(a.top), uintptr(a.right-a.left), uintptr(a.bottom-a.top), 0x24)
		return
	}
	o := w.old
	call(user32, "SetWindowLongPtrW", w.h(), gwlStyle, w.style)
	w.style = 0
	call(user32, "SetWindowPos", w.h(), 0, uintptr(o.left), uintptr(o.top), uintptr(o.right-o.left), uintptr(o.bottom-o.top), 0x24)
}

// --- the clipboard, text only -------------------------------------------------

// A page may use it only while its window has the focus, so this does it. The
// clipboard belongs to a thread, and one thread at a time does the work.
var (
	clipJobs = make(chan func())
	clipOwn  uintptr // the sequence number after our own last change
	private  uintptr
)

func init() {
	go func() {
		runtime.LockOSThread()
		// password managers mark what others should leave alone
		private = call(user32, "RegisterClipboardFormatW", wide("ExcludeClipboardContentFromMonitorProcessing"))
		for f := range clipJobs {
			f()
		}
	}()
}

func onClip(f func()) {
	done := make(chan struct{})
	clipJobs <- func() { f(); close(done) }
	<-done
}

func openClip() bool {
	for range 20 {
		if call(user32, "OpenClipboard", 0) != 0 {
			return true
		}
		time.Sleep(20 * time.Millisecond)
	}
	return false
}

func getClip() (s string) {
	if call(user32, "IsClipboardFormatAvailable", 13) == 0 || call(user32, "IsClipboardFormatAvailable", private) != 0 || !openClip() {
		return ""
	}
	defer call(user32, "CloseClipboard")
	h := call(user32, "GetClipboardData", 13)
	if h == 0 {
		return ""
	}
	n := call(kernel32, "GlobalSize", h) / 2
	p := call(kernel32, "GlobalLock", h)
	if p == 0 || n == 0 {
		return ""
	}
	defer call(kernel32, "GlobalUnlock", h)
	u := make([]uint16, n)
	call(kernel32, "RtlMoveMemory", uintptr(unsafe.Pointer(&u[0])), p, n*2)
	return strings.ReplaceAll(windows.UTF16ToString(u), "\r\n", "\n")
}

func setClipboard(s string) {
	if !utf8.ValidString(s) {
		return
	}
	s = strings.ReplaceAll(strings.ReplaceAll(s, "\x00", ""), "\r\n", "\n")
	u, err := windows.UTF16FromString(strings.ReplaceAll(s, "\n", "\r\n"))
	if err != nil {
		return
	}
	onClip(func() {
		if !openClip() {
			return
		}
		call(user32, "EmptyClipboard")
		n := uintptr(len(u) * 2)
		h := call(kernel32, "GlobalAlloc", 2, n)
		if p := call(kernel32, "GlobalLock", h); p != 0 {
			call(kernel32, "RtlMoveMemory", p, uintptr(unsafe.Pointer(&u[0])), n)
			call(kernel32, "GlobalUnlock", h)
			if call(user32, "SetClipboardData", 13, h) == 0 {
				call(kernel32, "GlobalFree", h)
			}
		}
		call(user32, "CloseClipboard")
		clipOwn = call(user32, "GetClipboardSequenceNumber")
	})
}

// watchClipboard gives the text copied on the PC, now and later
func watchClipboard(stop chan struct{}, send func(string)) {
	last := ^uintptr(0)
	for {
		s := ""
		onClip(func() {
			n := call(user32, "GetClipboardSequenceNumber")
			if n != last && n != clipOwn {
				s = getClip()
			}
			last = n
		})
		if s != "" && len(s) <= 1<<20 {
			send(s)
		}
		select {
		case <-stop:
			return
		case <-time.After(250 * time.Millisecond):
		}
	}
}
