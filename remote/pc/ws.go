//go:build windows

package main

import (
	"bufio"
	"crypto/sha1"
	"encoding/base64"
	"encoding/binary"
	"errors"
	"io"
	"net"
	"net/http"
	"strings"
	"sync"
	"time"
)

// wsConn is the server's side of a websocket: binary messages, one page
type wsConn struct {
	net.Conn
	in   *bufio.Reader
	lock sync.Mutex
}

func upgrade(w http.ResponseWriter, r *http.Request) (*wsConn, error) {
	key := r.Header.Get("Sec-WebSocket-Key")
	if key == "" || !strings.EqualFold(r.Header.Get("Upgrade"), "websocket") || r.Header.Get("Origin") == "" {
		http.Error(w, "websocket only", http.StatusBadRequest)
		return nil, errors.New("not a websocket")
	}
	h, ok := w.(http.Hijacker)
	if !ok {
		return nil, errors.New("no hijacking")
	}
	c, rw, err := h.Hijack()
	if err != nil {
		return nil, err
	}
	sum := sha1.Sum([]byte(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))
	_, err = io.WriteString(c, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"+
		"Sec-WebSocket-Accept: "+base64.StdEncoding.EncodeToString(sum[:])+"\r\n\r\n")
	return &wsConn{Conn: c, in: rw.Reader}, err
}

func (c *wsConn) frame(op byte, b []byte) error {
	h := []byte{0x80 | op, 0}
	switch n := len(b); {
	case n < 126:
		h[1] = byte(n)
	case n < 1<<16:
		h[1] = 126
		h = binary.BigEndian.AppendUint16(h, uint16(n))
	default:
		h[1] = 127
		h = binary.BigEndian.AppendUint64(h, uint64(n))
	}
	c.lock.Lock()
	defer c.lock.Unlock()
	c.SetWriteDeadline(time.Now().Add(10 * time.Second))
	v := net.Buffers{h, b}
	_, err := v.WriteTo(c.Conn)
	return err
}

func (c *wsConn) send(b []byte) error { return c.frame(2, b) }
func (c *wsConn) ping() error         { return c.frame(9, nil) }

// read returns the next binary message
func (c *wsConn) read() ([]byte, error) {
	for {
		var h [2]byte
		if _, err := io.ReadFull(c.in, h[:]); err != nil {
			return nil, err
		}
		n := uint64(h[1] & 127)
		var x [8]byte
		if n == 126 {
			if _, err := io.ReadFull(c.in, x[:2]); err != nil {
				return nil, err
			}
			n = uint64(binary.BigEndian.Uint16(x[:2]))
		} else if n == 127 {
			if _, err := io.ReadFull(c.in, x[:]); err != nil {
				return nil, err
			}
			n = binary.BigEndian.Uint64(x[:])
		}
		if h[1]&128 == 0 || n > 2<<20 {
			return nil, errors.New("bad frame")
		}
		b := make([]byte, 4+n)
		if _, err := io.ReadFull(c.in, b); err != nil {
			return nil, err
		}
		mask, d := b[:4], b[4:]
		for i := range d {
			d[i] ^= mask[i&3]
		}
		switch h[0] & 15 {
		case 2:
			return d, nil
		case 8:
			return nil, io.EOF
		}
	}
}
