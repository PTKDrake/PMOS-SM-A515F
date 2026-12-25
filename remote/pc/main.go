//go:build windows

// The Galaxy A51 in a window on the PC, over the USB cable.
//
// The phone runs a51-remote-screen (H.264 out, touches and keys in) and
// a51-remote-agent (files, sound, settings). The window is a WebView2 page,
// which decodes the video on the GPU; this program finds the phone and passes
// everything between the two. The page is served on 127.0.0.1 under a random
// path, so no other page or program finds its way to the phone.
package main

import (
	"bufio"
	"bytes"
	"crypto/rand"
	"embed"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"sync/atomic"
	"time"

	webview2 "github.com/jchv/go-webview2"
	"golang.org/x/sys/windows"
)

const (
	phoneIP    = "fe80::57:aff:fe00:1"
	screenPort = 5911
	agentPort  = 5912
	title      = "Galaxy A51"
)

//go:embed web
var web embed.FS

var phone atomic.Value // the address with its zone, "" while unknown

func addr(port int) string {
	a, _ := phone.Load().(string)
	return net.JoinHostPort(a, strconv.Itoa(port))
}

// find asks every network interface for the phone: its number changes each time
func find() net.Conn {
	ifs, err := net.Interfaces()
	if err != nil {
		return nil
	}
	found := make(chan net.Conn, len(ifs))
	for _, i := range ifs {
		go func() {
			if i.Flags&net.FlagUp == 0 || i.Flags&net.FlagLoopback != 0 {
				found <- nil
				return
			}
			a := phoneIP + "%" + strconv.Itoa(i.Index)
			c, err := net.DialTimeout("tcp6", net.JoinHostPort(a, strconv.Itoa(screenPort)), 1500*time.Millisecond)
			if err != nil {
				c = nil
			}
			found <- c
		}()
	}
	var hit net.Conn
	for range ifs {
		if c := <-found; c != nil {
			if hit != nil {
				c.Close()
				continue
			}
			hit = c
			host, _, _ := net.SplitHostPort(c.RemoteAddr().String())
			phone.Store(host)
		}
	}
	return hit
}

// --- the page's connections ------------------------------------------------

// screen passes video to the page and touches, keys and text to the phone
func screen(w http.ResponseWriter, r *http.Request) {
	ws, err := upgrade(w, r)
	if err != nil {
		return
	}
	defer ws.Close()
	var p net.Conn
	for told := false; p == nil; {
		if p = find(); p == nil {
			if !told && ws.send([]byte("\x09\x00")) != nil {
				return
			}
			told = true
			// the page answers each second, so a closed one is noticed
			if ws.ping() != nil {
				return
			}
			time.Sleep(700 * time.Millisecond)
		}
	}
	defer p.Close()
	t := p.(*net.TCPConn)
	t.SetNoDelay(true)
	// a pulled cable says nothing: ask, and give up after some 5 s
	t.SetKeepAliveConfig(net.KeepAliveConfig{Enable: true, Idle: 2 * time.Second, Interval: time.Second, Count: 3})
	var lock sync.Mutex
	toPhone := func(b []byte) error {
		lock.Lock()
		defer lock.Unlock()
		_, err := p.Write(b)
		return err
	}
	stop := make(chan struct{})
	defer close(stop)
	go watchClipboard(stop, func(s string) {
		b := make([]byte, 8, 8+len(s))
		b[0] = 5
		binary.LittleEndian.PutUint32(b[4:], uint32(len(s)))
		toPhone(append(b, s...))
	})
	go func() {
		defer ws.Close()
		defer p.Close()
		in := bufio.NewReaderSize(p, 1<<18)
		var h [4]byte
		for {
			if _, err := io.ReadFull(in, h[:]); err != nil {
				return
			}
			n := binary.LittleEndian.Uint32(h[:])
			if n < 2 || n > 16<<20 {
				return
			}
			b := make([]byte, n)
			if _, err := io.ReadFull(in, b); err != nil {
				return
			}
			if b[0] == 3 {
				setClipboard(string(b[2:]))
				continue
			}
			if ws.send(b) != nil {
				return
			}
		}
	}()
	for {
		b, err := ws.read()
		if err != nil || toPhone(b) != nil {
			return
		}
	}
}

var errAway = errors.New("chưa thấy điện thoại")

// ask sends one request to the agent; body follows the request if there is one
func ask(q map[string]any, body io.Reader) (net.Conn, *bufio.Reader, map[string]any, error) {
	if a, _ := phone.Load().(string); a == "" {
		return nil, nil, nil, errAway
	}
	c, err := net.DialTimeout("tcp6", addr(agentPort), 3*time.Second)
	if err != nil {
		return nil, nil, nil, errAway
	}
	line, _ := json.Marshal(q)
	c.Write(append(line, '\n'))
	if body != nil {
		if _, err = io.Copy(c, body); err != nil {
			c.Close()
			return nil, nil, nil, err
		}
	}
	in := bufio.NewReaderSize(c, 1<<18)
	var a map[string]any
	c.SetReadDeadline(time.Now().Add(30 * time.Second))
	b, err := in.ReadBytes('\n')
	if err == nil {
		err = json.Unmarshal(b, &a)
	}
	c.SetReadDeadline(time.Time{})
	if err == nil && a["error"] != nil {
		err = fmt.Errorf("%v", a["error"])
	}
	if err != nil {
		c.Close()
		return nil, nil, nil, err
	}
	return c, in, a, nil
}

func reply(w http.ResponseWriter, v any, err error) {
	w.Header().Set("Content-Type", "application/json")
	if err != nil {
		w.WriteHeader(http.StatusBadGateway)
		v = map[string]string{"error": err.Error()}
	}
	json.NewEncoder(w).Encode(v)
}

func agent(w http.ResponseWriter, r *http.Request) {
	var q map[string]any
	if err := json.NewDecoder(io.LimitReader(r.Body, 1<<20)).Decode(&q); err != nil {
		reply(w, nil, err)
		return
	}
	c, in, a, err := ask(q, nil)
	if err != nil {
		reply(w, nil, err)
		return
	}
	defer c.Close()
	if q["op"] == "shot" {
		w.Header().Set("Content-Type", "image/png")
		io.CopyN(w, in, int64(a["size"].(float64)))
		return
	}
	reply(w, a, nil)
}

func upload(w http.ResponseWriter, r *http.Request) {
	q := map[string]any{"op": "put", "name": r.URL.Query().Get("name"), "path": r.URL.Query().Get("path"), "size": r.ContentLength}
	c, _, a, err := ask(q, r.Body)
	if err == nil {
		c.Close()
	}
	reply(w, a, err)
}

// folder is where files from the phone go
func folder() string {
	d, err := windows.KnownFolderPath(windows.FOLDERID_Downloads, 0)
	if err != nil {
		d = os.TempDir()
	}
	d = filepath.Join(d, "Galaxy A51")
	os.MkdirAll(d, 0o755)
	return d
}

func store(name string, in io.Reader, size int64) (string, error) {
	name = strings.Map(func(c rune) rune {
		if c < 32 || strings.ContainsRune(`<>:"/\|?*`, c) {
			return '_'
		}
		return c
	}, name)
	name = strings.TrimRight(name, ". ")
	if name == "" {
		name = "tep"
	}
	ext := filepath.Ext(name)
	stem := strings.TrimSuffix(name, ext)
	var f *os.File
	var err error
	for i := 1; ; i++ {
		if i > 1 {
			name = fmt.Sprintf("%s (%d)%s", stem, i, ext)
		}
		f, err = os.OpenFile(filepath.Join(folder(), name), os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0o644)
		if err == nil || !os.IsExist(err) {
			break
		}
	}
	if err != nil {
		return "", err
	}
	if size >= 0 {
		_, err = io.CopyN(f, in, size)
	} else {
		_, err = io.Copy(f, in)
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		os.Remove(f.Name())
		return "", err
	}
	return f.Name(), nil
}

func save(w http.ResponseWriter, r *http.Request) {
	p, err := store(r.URL.Query().Get("name"), r.Body, -1)
	reply(w, map[string]string{"path": p}, err)
}

func fetch(w http.ResponseWriter, r *http.Request) {
	c, in, a, err := ask(map[string]any{"op": "get", "path": r.URL.Query().Get("path")}, nil)
	if err != nil {
		reply(w, nil, err)
		return
	}
	defer c.Close()
	p, err := store(a["name"].(string), in, int64(a["size"].(float64)))
	reply(w, map[string]string{"path": p}, err)
}

func sound(w http.ResponseWriter, r *http.Request) {
	c, in, _, err := ask(map[string]any{"op": "sound"}, nil)
	if err != nil {
		reply(w, nil, err)
		return
	}
	defer c.Close()
	ws, err := upgrade(w, r)
	if err != nil {
		return
	}
	defer ws.Close()
	go func() { ws.read(); c.Close() }()
	b := make([]byte, 3840) // 20 ms
	for {
		if _, err := io.ReadFull(in, b); err != nil || ws.send(b) != nil {
			return
		}
	}
}

func settingsFile() string {
	d, err := os.UserConfigDir()
	if err != nil {
		d = os.TempDir()
	}
	d = filepath.Join(d, "a51-remote")
	os.MkdirAll(d, 0o755)
	return filepath.Join(d, "settings.json")
}

func settings(w http.ResponseWriter, r *http.Request) {
	if r.Method == http.MethodPost {
		b, err := io.ReadAll(io.LimitReader(r.Body, 1<<16))
		if err == nil && json.Valid(b) {
			err = os.WriteFile(settingsFile(), b, 0o644)
		}
		reply(w, map[string]string{}, err)
		return
	}
	b, err := os.ReadFile(settingsFile())
	if err != nil || !json.Valid(b) {
		b = []byte("{}")
	}
	w.Header().Set("Content-Type", "application/json")
	w.Write(bytes.TrimSpace(b))
}

func serve() (string, error) {
	l, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		return "", err
	}
	var key [16]byte
	rand.Read(key[:])
	base := "/" + hex.EncodeToString(key[:])
	host := l.Addr().String()
	files, _ := fs.Sub(web, "web")
	m := http.NewServeMux()
	m.HandleFunc("/screen", screen)
	m.HandleFunc("/sound", sound)
	m.HandleFunc("/agent", agent)
	m.HandleFunc("/upload", upload)
	m.HandleFunc("/fetch", fetch)
	m.HandleFunc("/save", save)
	m.HandleFunc("/settings", settings)
	m.HandleFunc("/folder", func(w http.ResponseWriter, r *http.Request) {
		// only what store() wrote
		p := r.URL.Query().Get("path")
		if filepath.Dir(p) == folder() {
			exec.Command("explorer.exe", "/select,", p).Start()
		} else {
			exec.Command("explorer.exe", folder()).Start()
		}
		reply(w, map[string]string{}, nil)
	})
	m.Handle("/", http.FileServerFS(files))
	in := http.StripPrefix(base, m)
	go http.Serve(l, http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		o := r.Header.Get("Origin")
		if r.Host != host || !strings.HasPrefix(r.URL.Path, base+"/") || o != "" && o != "http://"+host {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Cache-Control", "no-store")
		in.ServeHTTP(w, r)
	}))
	return "http://" + host + base + "/", nil
}

func main() {
	if !single() {
		return
	}
	phone.Store("")
	url, err := serve()
	if err != nil {
		complain("Không mở được cổng nội bộ: " + err.Error())
		return
	}
	// for tests: serve the page without a window
	if len(os.Args) > 2 && os.Args[1] == "--serve" {
		os.WriteFile(os.Args[2], []byte(url), 0o600)
		select {}
	}
	cache, err := os.UserCacheDir()
	if err != nil {
		cache = os.TempDir()
	}
	w := webview2.NewWithOptions(webview2.WebViewOptions{
		DataPath:  filepath.Join(cache, "a51-remote"),
		AutoFocus: true,
		WindowOptions: webview2.WindowOptions{Title: title, Width: 460, Height: 920, IconId: 2, Center: true},
	})
	if w == nil {
		complain("Máy tính thiếu Microsoft Edge WebView2 Runtime.\nTải ở: https://go.microsoft.com/fwlink/p/?LinkId=2124703")
		return
	}
	defer w.Destroy()
	win := &window{hwnd: windows.HWND(w.Window())}
	win.dark()
	bind := func(name string, f func(x, y int)) {
		w.Bind(name, func(x, y int) { w.Dispatch(func() { f(x, y) }) })
	}
	bind("winFit", win.fit)
	bind("winTop", func(on, _ int) { win.top(on != 0) })
	bind("winFull", func(on, _ int) { win.full(on != 0) })
	w.Bind("winTitle", func(s string) { w.Dispatch(func() { w.SetTitle(s) }) })
	w.Navigate(url)
	w.Run()
}
