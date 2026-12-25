// The screen, the input and the panels. The program around this page passes the
// websocket "screen" on to the phone as it is (messages: a51-remote-screen.c).
const $ = s => document.querySelector(s);
const cv = $('#screen'), cx = cv.getContext('2d', { alpha: false, desynchronized: true }), note = $('#note');
const native = (name, ...a) => window[name]?.(...a);

const saved = { quality: '1600:24', top: false, sound: false, reverse: false, speed: 1 };
Object.assign(saved, await fetch('settings').then(r => r.json()).catch(() => ({})));
const keep = () => fetch('settings', { method: 'POST', body: JSON.stringify(saved) });

async function answer(r) {
	const a = await r.json();
	if (a.error) throw new Error(a.error);
	return a;
}
const ask = q => fetch('agent', { method: 'POST', body: JSON.stringify(q) }).then(answer);

function toast(text, { bad, action, run, stay } = {}) {
	const t = document.createElement('div');
	t.textContent = text;
	if (bad) t.className = 'bad';
	if (action) {
		const b = document.createElement('button');
		b.textContent = action;
		b.onclick = run;
		t.append(b);
	}
	$('#toasts').append(t);
	const gone = () => t.remove();
	if (!stay) setTimeout(gone, action ? 7000 : 3500);
	return gone;
}
const failed = what => e => toast(what + ': ' + e.message, { bad: true });

// --- the screen -------------------------------------------------------------
const stats = window.stats = { frames: 0, errors: 0, on: -1, delay: [], sent: [] };
let ws, dec, waiting = [], lastOut = 0, on = 1, live = false, shape = '';

function send(type, a = 0, b = 0, x = 0, y = 0) {
	if (ws?.readyState !== 1) return;
	const d = new DataView(new ArrayBuffer(8));
	d.setUint8(0, type); d.setUint8(1, a); d.setUint16(2, b, true); d.setUint16(4, x, true); d.setUint16(6, y, true);
	ws.send(d.buffer);
	if (stats.sent.length < 5000 && type !== 4) stats.sent.push([type, a, b, x, y]);
}
const shown = () => { if (waiting.length) { waiting.shift(); send(4); } };

function sized(w, h) {
	cv.width = w; cv.height = h;
	const s = w > h ? 'wide' : 'tall';
	if (s !== shape) { shape = s; fit(); }
}
// the window takes the shape of the screen; its longer side stays
let long = 0;
function fit() {
	const r = cv.getBoundingClientRect(), k = devicePixelRatio;
	if (!long) long = Math.min(screen.availHeight * .88, 1000);
	else if (!document.body.classList.contains('full')) long = Math.max(r.width, r.height);
	const z = long / Math.max(cv.width, cv.height);
	native('winFit', Math.round((cv.width * z + $('#bar').offsetWidth) * k), Math.round(cv.height * z * k));
}
function decoder() {
	dec = new VideoDecoder({
		output(f) {
			if (cv.width !== f.displayWidth || cv.height !== f.displayHeight || !shape) sized(f.displayWidth, f.displayHeight);
			cx.drawImage(f, 0, 0);
			f.close();
			stats.frames++;
			lastOut = performance.now();
			if (waiting.length) { stats.delay.push(lastOut - waiting[0]); if (stats.delay.length > 300) stats.delay.shift(); }
			shown();
		},
		error(e) { stats.errors++; console.error(e); ws.close(); }
	});
	dec.configure({ codec: 'avc1.42C02A', optimizeForLatency: true });
}
const quality = () => { const [side, qp] = saved.quality.split(':').map(Number); send(6, qp, side); };

function connect() {
	let key = false, opened = performance.now();
	waiting = [];
	decoder();
	ws = new WebSocket(new URL('screen', location.href.replace('http', 'ws')));
	ws.binaryType = 'arraybuffer';
	ws.onmessage = e => {
		const b = new Uint8Array(e.data);
		if (!live && b[0] !== 9) { live = true; quality(); refresh(); if (saved.sound) sound(true); }
		if (b[0] === 9) note.textContent = 'Đang chờ điện thoại…\nCắm cáp USB và mở máy.';
		if (b[0] === 2) {
			stats.on = on = b[1];
			note.textContent = on ? '' : 'Màn hình điện thoại đang tắt.\nBấm vào đây để bật.';
		}
		if (b[0] !== 1) return;
		waiting.push(performance.now());
		if (b[1]) key = true;
		if (!key || dec.state !== 'configured') { shown(); return; }
		dec.decode(new EncodedVideoChunk({ type: b[1] ? 'key' : 'delta', timestamp: performance.now() * 1000, data: b.subarray(2) }));
	};
	ws.onclose = () => {
		if (dec.state !== 'closed') dec.close();
		live = false;
		note.textContent = 'Mất kết nối, đang thử lại…';
		held.clear(); fingers.clear(); wheel = pinch = null;
		buttons();
		setTimeout(connect, performance.now() - opened > 2000 ? 100 : 1000);
	};
}
// a decoder that holds frames back must not stop the stream
setInterval(() => { const t = performance.now(); while (waiting.length && t - Math.max(waiting[0], lastOut) > 150) shown(); }, 100);

// --- touch ------------------------------------------------------------------
// left: a finger. right: a finger that stays long enough for a long press.
// middle: the overview. wheel: a finger that drags. ctrl+wheel: two that pinch.
const MAX = 65535, clamp = (v, a, b) => Math.max(a, Math.min(b, v));
function box() {
	const r = cv.getBoundingClientRect(), k = Math.min(r.width / cv.width, r.height / cv.height);
	return { w: cv.width * k, h: cv.height * k, x: r.x + (r.width - cv.width * k) / 2, y: r.y + (r.height - cv.height * k) / 2 };
}
const pos = e => { const b = box(); return [clamp((e.clientX - b.x) / b.w, 0, 1), clamp((e.clientY - b.y) / b.h, 0, 1)]; };
const finger = (what, id, x, y) => send(1, what, id, Math.round(clamp(x, 0, 1) * MAX), Math.round(clamp(y, 0, 1) * MAX));
const LONG_PRESS = 750, WHEEL = 8, SECOND = 9;
const fingers = new Map();

cv.addEventListener('pointerdown', e => {
	e.preventDefault();
	document.activeElement?.blur();
	panel();
	if (!on) return key(116);
	if (e.button === 1) return key(125);
	if (e.button === 3) return key(56, 105);
	if (e.button !== 0 && e.button !== 2) return;
	let id = 0;
	const used = [...fingers.values()].map(f => f.id);
	while (used.includes(id)) id++;
	if (id >= WHEEL || fingers.has(e.pointerId)) return;
	fingers.set(e.pointerId, { id, since: performance.now(), stay: e.button === 2 });
	cv.setPointerCapture(e.pointerId);
	finger(1, id, ...pos(e));
});
cv.addEventListener('pointermove', e => {
	const f = fingers.get(e.pointerId);
	if (f && !f.ending) finger(2, f.id, ...pos(e));
});
function lift(e) {
	const f = fingers.get(e.pointerId);
	if (!f || f.ending) return;
	f.ending = true;
	const end = () => { if (fingers.get(e.pointerId) === f) { finger(0, f.id, 0, 0); fingers.delete(e.pointerId); } };
	const left = f.stay ? LONG_PRESS - (performance.now() - f.since) : 0;
	left > 0 ? setTimeout(end, left) : end();
}
cv.addEventListener('pointerup', lift);
cv.addEventListener('pointercancel', lift);
addEventListener('contextmenu', e => e.preventDefault());
addEventListener('auxclick', e => e.preventDefault());

let wheel = null, pinch = null;
cv.addEventListener('wheel', e => {
	e.preventDefault();
	if (!on || !live) return;
	const unit = e.deltaMode === 1 ? 33 : e.deltaMode === 2 ? 400 : 1, b = box(), [x, y] = pos(e);
	if (e.ctrlKey) {
		if (!pinch) {
			pinch = { x: clamp(x, .2, .8), y, d: .1, to: .1, ratio: b.w / b.h };
			spread(1);
			requestAnimationFrame(pinching);
		}
		pinch.to = clamp(pinch.to * Math.exp(-e.deltaY * unit / 400), .025, .4);
		pinch.last = performance.now();
		return;
	}
	const s = saved.speed * (saved.reverse ? -1 : 1);
	let dx = -e.deltaX * unit * s / b.w, dy = -e.deltaY * unit * s / b.h;
	if (e.shiftKey && !e.deltaX) [dx, dy] = [dy * b.h / b.w, 0];
	if (!wheel) {
		// not on the edges, where a drag means something else
		wheel = { x: clamp(x, .08, .92), y: clamp(y, .1, .9), left: [0, 0] };
		wheel.from = [wheel.x, wheel.y];
		finger(1, WHEEL, wheel.x, wheel.y);
		requestAnimationFrame(wheeling);
	}
	wheel.left[0] += dx;
	wheel.left[1] += dy;
	wheel.last = performance.now();
}, { passive: false });

function wheeling() {
	const w = wheel;
	if (!w) return;
	const step = w.left.map(v => Math.abs(v) < .0008 ? v : v * .32);
	w.left = w.left.map((v, i) => v - step[i]);
	w.x += step[0];
	w.y += step[1];
	const still = !step[0] && !step[1];
	if (!still) finger(2, WHEEL, w.x, w.y);
	if (w.x < .03 || w.x > .97 || w.y < .06 || w.y > .94) {
		// no room left: put the finger down again where it began
		finger(0, WHEEL, 0, 0);
		[w.x, w.y] = w.from;
		finger(1, WHEEL, w.x, w.y);
	}
	if (still && performance.now() - w.last > 120) {
		finger(0, WHEEL, 0, 0);
		wheel = null;
		return;
	}
	requestAnimationFrame(wheeling);
}
function spread(what) {
	finger(what, WHEEL, pinch.x - pinch.d, pinch.y);
	finger(what, SECOND, pinch.x + pinch.d, pinch.y);
}
function pinching() {
	if (!pinch) return;
	const move = pinch.to - pinch.d;
	pinch.d += move * .3;
	if (Math.abs(move) > .0005) spread(2);
	else if (performance.now() - pinch.last > 250) { spread(0); pinch = null; return; }
	requestAnimationFrame(pinching);
}

// --- keys -------------------------------------------------------------------
const K = { Escape: 1, Minus: 12, Equal: 13, Backspace: 14, Tab: 15, BracketLeft: 26, BracketRight: 27, Enter: 28, ControlLeft: 29, Semicolon: 39, Quote: 40, Backquote: 41, ShiftLeft: 42, Backslash: 43, Comma: 51, Period: 52, Slash: 53, ShiftRight: 54, NumpadMultiply: 55, AltLeft: 56, Space: 57, CapsLock: 58, NumLock: 69, NumpadSubtract: 74, NumpadAdd: 78, NumpadDecimal: 83, IntlBackslash: 86, NumpadEnter: 96, ControlRight: 97, NumpadDivide: 98, AltRight: 100, Home: 102, ArrowUp: 103, PageUp: 104, ArrowLeft: 105, ArrowRight: 106, End: 107, ArrowDown: 108, PageDown: 109, Insert: 110, Delete: 111, MetaLeft: 125, MetaRight: 126 };
'1234567890'.split('').forEach((c, i) => K['Digit' + c] = 2 + i);
[['QWERTYUIOP', 16], ['ASDFGHJKL', 30], ['ZXCVBNM', 44]].forEach(([r, s]) => r.split('').forEach((c, i) => K['Key' + c] = s + i));
[[7, 71], [8, 72], [9, 73], [4, 75], [5, 76], [6, 77], [1, 79], [2, 80], [3, 81], [0, 82]].forEach(([n, c]) => K['Numpad' + n] = c);
for (let i = 1; i <= 10; i++) K['F' + i] = 58 + i;

const held = new Set();
const sleep = ms => new Promise(r => setTimeout(r, ms));
// text and keys keep their order, although text takes another way
let queue = null;
const later = f => { queue = (queue ?? Promise.resolve()).then(f).catch(e => console.error(e)); const q = queue; q.then(() => { if (queue === q) queue = null; }); };
const raw = (d, c) => queue ? later(() => send(2, d, c)) : send(2, d, c);
function key(...codes) {
	codes.forEach(c => raw(1, c));
	setTimeout(() => codes.reverse().forEach(c => raw(0, c)), 80);
}
let text = '';
function type(s) {
	text += s;
	if (text.length > s.length) return;
	later(() => { const t = text; text = ''; return ask({ op: 'type', text: t }); });
}
const inPanel = e => e.target.closest?.('#panel') || e.target.matches?.('input,select');

function sendText(t) {
	const d = new TextEncoder().encode(t);
	if (!d.length || d.length > 1 << 20 || ws?.readyState !== 1) return;
	const m = new Uint8Array(8 + d.length);
	m[0] = 5;
	new DataView(m.buffer).setUint32(4, d.length, true);
	m.set(d, 8);
	ws.send(m);
}
// Ctrl+V: the PC's text goes to the phone first, then the key
let pasting = 0;
const pasteKey = () => { if (!pasting) return; clearTimeout(pasting); pasting = 0; raw(1, 47); raw(0, 47); };
addEventListener('paste', e => {
	if (inPanel(e)) return;
	e.preventDefault();
	const files = [...e.clipboardData.files];
	if (files.length) { clearTimeout(pasting); pasting = 0; upload(files); return; }
	sendText(e.clipboardData.getData('text/plain').replace(/\r\n/g, '\n'));
	pasteKey();
});
const shortcuts = { F11: () => full(), KeyF: () => full(), KeyS: () => shot(), KeyR: () => record(), KeyT: () => top_(), KeyH: () => key(125), KeyP: () => key(116), KeyO: () => osk(), KeyL: () => rotate(), KeyE: () => files() };

addEventListener('keydown', e => {
	if (inPanel(e)) return;
	if (e.code === 'F11' || (e.ctrlKey && e.altKey && !e.getModifierState('AltGraph') && shortcuts[e.code])) {
		e.preventDefault();
		if (!e.repeat) { release(); shortcuts[e.code](); }
		return;
	}
	const c = K[e.code];
	// what a Vietnamese keyboard program or a dead key makes has no key code here
	if (!e.ctrlKey && !e.altKey && !e.metaKey && [...e.key].length === 1 && (!c || e.key > '~')) { e.preventDefault(); type(e.key); return; }
	if (!c) return;
	if (c === 47 && !e.shiftKey && (e.ctrlKey || pasting)) { if (!e.repeat && !pasting) pasting = setTimeout(pasteKey, 300); return; }
	e.preventDefault();
	if (e.repeat) return;
	held.add(c);
	raw(1, c);
	// such programs send whole key strokes in no time, and the phone would miss some
	if (e.key === 'Backspace' && queue) later(() => sleep(5));
});
addEventListener('keyup', e => {
	const c = K[e.code];
	if (!c || !held.delete(c)) return;
	e.preventDefault();
	raw(0, c);
});
const release = () => { held.forEach(c => raw(0, c)); held.clear(); };
addEventListener('blur', release);

// --- what the buttons do ------------------------------------------------------
let state = {}, isFull = false, recorder = null, audio = null;

async function refresh() {
	try {
		state = await ask({ op: 'info' });
		native('winTitle', state.battery == null ? 'Galaxy A51' : `Galaxy A51 · ${state.battery}%${state.charging ? ' ⚡' : ''}`);
	} catch { state = {}; }
	buttons();
}
const change = q => ask({ op: 'set', ...q }).then(s => { state = s; buttons(); }).catch(failed('Không chỉnh được'));
const osk = () => change({ osk: !state.osk });
const rotate = () => change({ rotation: state.rotation === 'normal' ? '90' : 'normal' });
let volumeWait = 0;
function volume(by) {
	state.volume = clamp((state.volume ?? 30) + by, 0, 100);
	clearTimeout(volumeWait);
	volumeWait = setTimeout(() => change({ volume: state.volume, mute: false }).then(() => toast('Âm lượng ' + state.volume + '%')), 120);
}
function full() {
	isFull = !isFull;
	document.body.classList.toggle('full', isFull);
	native('winFull', isFull ? 1 : 0, 0);
	buttons();
}
addEventListener('mousemove', e => document.body.classList.toggle('near', innerWidth - e.clientX < (document.body.classList.contains('near') ? 60 : 6)));
function top_() { saved.top = !saved.top; native('winTop', saved.top ? 1 : 0, 0); keep(); buttons(); }

const stamp = () => { const d = new Date(), z = n => String(n).padStart(2, '0'); return `A51 ${d.getFullYear()}-${z(d.getMonth() + 1)}-${z(d.getDate())} ${z(d.getHours())}${z(d.getMinutes())}${z(d.getSeconds())}`; };
const reveal = path => () => fetch('folder?path=' + encodeURIComponent(path));
const store = (name, body) => fetch('save?name=' + encodeURIComponent(name), { method: 'POST', body }).then(answer);
async function shot() {
	try {
		const r = await fetch('agent', { method: 'POST', body: '{"op":"shot"}' });
		if (!r.ok) await answer(r);
		const png = await r.blob(), { path } = await store(stamp() + '.png', png);
		const copied = await navigator.clipboard.write([new ClipboardItem({ 'image/png': png })]).then(() => true, () => false);
		toast(copied ? 'Đã chụp, ảnh cũng ở trong bộ nhớ tạm.' : 'Đã chụp.', { action: 'Mở thư mục', run: reveal(path) });
	} catch (e) { failed('Không chụp được')(e); }
}
function record() {
	if (recorder) { recorder.stop(); return; }
	const s = cv.captureStream(60), kind = ['video/mp4;codecs=avc1.42E033,mp4a.40.2', 'video/webm;codecs=vp9,opus', 'video/webm'].find(t => MediaRecorder.isTypeSupported(t));
	if (audio) audio.out.stream.getAudioTracks().forEach(t => s.addTrack(t));
	const parts = [];
	try {
		recorder = new MediaRecorder(s, { mimeType: kind, videoBitsPerSecond: 12e6 });
	} catch (e) { failed('Không quay được')(e); return; }
	recorder.ondataavailable = e => { if (e.data.size) parts.push(e.data); };
	recorder.onstop = async () => {
		recorder = null;
		buttons();
		try {
			const { path } = await store(stamp() + (kind.includes('mp4') ? '.mp4' : '.webm'), new Blob(parts, { type: kind }));
			toast('Đã lưu video.', { action: 'Mở thư mục', run: reveal(path) });
		} catch (e) { failed('Không lưu được video')(e); }
	};
	recorder.start(1000);
	// a still screen sends no frames, and the recorder wants some
	const tick = () => { if (!recorder) return; cx.fillStyle = 'rgba(0,0,0,0.004)'; cx.fillRect(0, 0, 1, 1); setTimeout(tick, 200); };
	tick();
	toast('Đang quay. Bấm lại để dừng.');
	buttons();
}

// the phone's sound: raw samples into a short buffer, late ones are dropped
const worklet = `registerProcessor('a51', class extends AudioWorkletProcessor {
	constructor() { super(); this.q = []; this.n = 0; this.at = 0; this.go = false; this.port.onmessage = e => { const b = new Int16Array(e.data); this.q.push(b); this.n += b.length / 2; while (this.n > 9600) { this.n -= this.q.shift().length / 2 - this.at; this.at = 0; } }; }
	process(_, [[l, r]]) {
		if (!this.go && this.n >= 1920) this.go = true;
		for (let i = 0; this.go && i < l.length; i++) {
			const b = this.q[0];
			if (!b) { this.go = false; break; }
			l[i] = b[this.at * 2] / 32768; r[i] = b[this.at * 2 + 1] / 32768;
			this.n--;
			if (++this.at * 2 >= b.length) { this.q.shift(); this.at = 0; }
		}
		return true;
	} });`;
async function sound(want = !audio) {
	if (!!audio === want) return;
	if (!want) { audio.ws.onclose = null; audio.ws.close(); audio.ctx.close(); audio = null; buttons(); return; }
	try {
		const ctx = new AudioContext({ sampleRate: 48000, latencyHint: 'interactive' });
		await ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([worklet], { type: 'text/javascript' })));
		const node = new AudioWorkletNode(ctx, 'a51', { numberOfInputs: 0, outputChannelCount: [2] }), out = ctx.createMediaStreamDestination();
		node.connect(ctx.destination);
		node.connect(out);
		const s = new WebSocket(new URL('sound', location.href.replace('http', 'ws')));
		s.binaryType = 'arraybuffer';
		s.onmessage = e => { stats.sound = (stats.sound ?? 0) + e.data.byteLength; node.port.postMessage(e.data, [e.data]); };
		audio = { ctx, ws: s, out };
		s.onclose = () => { ctx.close(); audio = null; buttons(); };
		if (ctx.state === 'suspended') addEventListener('pointerdown', () => ctx.resume(), { once: true });
	} catch (e) { failed('Không nghe được')(e); }
	buttons();
}

// --- files ----------------------------------------------------------------------
let folder = '';
const size = n => n < 1024 ? n + ' B' : n < 1 << 20 ? (n / 1024).toFixed(0) + ' KB' : n < 1 << 30 ? (n / (1 << 20)).toFixed(1) + ' MB' : (n / (1 << 30)).toFixed(2) + ' GB';
async function upload(list, path = 'Downloads') {
	for (const f of list) {
		const done = toast('Đang gửi ' + f.name + '…', { stay: true });
		try {
			const a = await fetch('upload?name=' + encodeURIComponent(f.name) + '&path=' + encodeURIComponent(path), { method: 'POST', body: f }).then(answer);
			toast('Đã gửi vào ' + a.path);
		} catch (e) { failed('Không gửi được ' + f.name)(e); }
		done();
	}
	if (panel.now === 'files') files(folder);
}
const holdsFiles = e => [...e.dataTransfer?.types ?? []].includes('Files');
let depth = 0;
addEventListener('dragenter', e => { if (holdsFiles(e)) { depth++; document.body.classList.add('dropping'); } });
addEventListener('dragleave', () => { if (depth && !--depth) document.body.classList.remove('dropping'); });
addEventListener('dragover', e => e.preventDefault());
addEventListener('drop', e => {
	e.preventDefault();
	depth = 0;
	document.body.classList.remove('dropping');
	upload([...e.dataTransfer.files], panel.now === 'files' ? folder || '.' : 'Downloads');
});
$('#pick').onchange = e => { upload([...e.target.files], panel.now === 'files' ? folder || '.' : 'Downloads'); e.target.value = ''; };
async function download(path, name) {
	const done = toast('Đang tải ' + name + '…', { stay: true });
	try {
		const a = await fetch('fetch?path=' + encodeURIComponent(path)).then(answer);
		toast('Đã tải ' + name, { action: 'Mở thư mục', run: reveal(a.path) });
	} catch (e) { failed('Không tải được ' + name)(e); }
	done();
}

// --- panels -----------------------------------------------------------------------
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
function panel(name, title, body = [], ...tools) {
	const p = $('#panel');
	panel.now = name;
	p.hidden = !name;
	if (name) p.replaceChildren(el('header', {}, el('span', { textContent: title }), ...tools, el('button', { textContent: 'Đóng', onclick: () => panel() })), el('div', { className: 'body' }, ...body));
	buttons();
}
async function files(path = folder) {
	try {
		const a = await ask({ op: 'ls', path });
		folder = a.path;
		const at = n => (folder ? folder + '/' : '') + n;
		const row = (icon, name, info, run) => el('li', {}, el('button', { onclick: run, title: name }, svg(icon), el('b', { textContent: name }), el('small', { textContent: info })));
		const rows = a.files.map(f => f.dir ? row('folder', f.name, '', () => files(at(f.name))) : row('file', f.name, size(f.size), () => download(at(f.name), f.name)));
		if (folder) rows.unshift(row('up', 'Thư mục trên', '', () => files(folder.split('/').slice(0, -1).join('/'))));
		panel('files', folder || 'Tệp trên điện thoại', [el('ul', { className: 'files' }, ...rows), ...(a.files.length ? [] : [el('div', { className: 'empty', textContent: 'Thư mục trống. Kéo tệp vào cửa sổ để gửi sang.' })])],
			el('button', { textContent: 'Gửi tệp…', onclick: () => $('#pick').click() }));
	} catch (e) { failed('Không mở được thư mục')(e); }
}
async function options() {
	await refresh();
	const row = (name, input) => el('label', { className: 'row' }, name, input);
	const range = (value, run) => { const i = el('input', { type: 'range', min: 0, max: 100, value: value ?? 0, disabled: value == null }); i.onchange = () => run(+i.value); return i; };
	const check = (value, run) => { const i = el('input', { type: 'checkbox', checked: value }); i.onchange = () => run(i.checked); return i; };
	const choice = (value, list, run) => { const s = el('select', {}, ...list.map(([v, t]) => el('option', { value: v, textContent: t, selected: v === String(value) }))); s.onchange = () => run(s.value); return s; };
	const keys = [['Chuột trái', 'chạm, kéo để vuốt'], ['Chuột phải', 'nhấn giữ'], ['Chuột giữa', 'màn hình tổng quan'], ['Nút Back của chuột', 'quay lại'], ['Con lăn', 'cuộn; giữ Shift để cuộn ngang'], ['Ctrl + con lăn', 'phóng to, thu nhỏ'], ['Ctrl + C, Ctrl + V', 'chép, dán giữa hai máy'],
		['Ctrl + Alt + H', 'tổng quan'], ['Ctrl + Alt + P', 'nút nguồn'], ['Ctrl + Alt + O', 'bàn phím ảo'], ['Ctrl + Alt + L', 'xoay'], ['Ctrl + Alt + S', 'chụp màn hình'], ['Ctrl + Alt + R', 'quay màn hình'], ['Ctrl + Alt + E', 'tệp'], ['Ctrl + Alt + T', 'luôn ở trên'], ['F11', 'toàn màn hình']];
	panel('options', 'Cài đặt', [
		el('h3', { textContent: 'Điện thoại' }),
		row('Âm lượng', range(state.volume, v => change({ volume: v, mute: false }))),
		row('Độ sáng', range(state.brightness, v => change({ brightness: v }))),
		row('Hướng màn hình', choice(state.rotation, [['normal', 'Dọc'], ['90', 'Ngang trái'], ['270', 'Ngang phải'], ['180', 'Ngược']], v => change({ rotation: v }))),
		row('Bộ nhớ còn trống', el('span', { textContent: state.free ? size(state.free) : '?' })),
		el('h3', { textContent: 'Hình ảnh' }),
		row('Chất lượng', choice(saved.quality, [['2400:20', 'Nét nhất'], ['1600:24', 'Cân bằng'], ['1200:28', 'Mượt nhất']], v => { saved.quality = v; quality(); keep(); })),
		row('Cửa sổ vừa khít màn hình', el('button', { textContent: 'Chỉnh', onclick: fit })),
		el('h3', { textContent: 'Con lăn chuột' }),
		row('Tốc độ', choice(saved.speed, [['0.6', 'Chậm'], ['1', 'Vừa'], ['1.7', 'Nhanh']], v => { saved.speed = +v; keep(); })),
		row('Đảo chiều', check(saved.reverse, v => { saved.reverse = v; keep(); })),
		el('h3', { textContent: 'Chuột và phím tắt' }),
		el('dl', {}, ...keys.flatMap(([k, t]) => [el('dt', { textContent: k }), el('dd', { textContent: t })])),
	]);
}

// --- the bar ------------------------------------------------------------------------
const icons = {
	home: '<rect x="3" y="4" width="8" height="16" rx="2"/><rect x="14" y="7" width="7" height="10" rx="2"/>',
	keyboard: '<rect x="2" y="6" width="20" height="12" rx="2"/><path d="M6 10h.01M10 10h.01M14 10h.01M18 10h.01M7 14h10"/>',
	rotate: '<rect x="8" y="3" width="8" height="13" rx="2"/><path d="M4 14a8 6 0 0 0 14 4M18 21v-3h-3"/>',
	power: '<path d="M12 3v8M6.5 7a8 8 0 1 0 11 0"/>',
	louder: '<path d="M4 9v6h4l5 4V5L8 9zM17 12h5M19.500 9.500v5"/>',
	quieter: '<path d="M4 9v6h4l5 4V5L8 9zM17 12h5"/>',
	sound: '<path d="M4 13a8 8 0 0 1 16 0M4 13v4a2 2 0 0 0 3 0v-3a2 2 0 0 0-3-1zM20 13v4a2 2 0 0 1-3 0v-3a2 2 0 0 1 3-1z"/>',
	shot: '<path d="M4 8h4l2-3h4l2 3h4v11H4z"/><circle cx="12" cy="13" r="3.500"/>',
	record: '<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="3" fill="currentColor"/>',
	files: '<path d="M3 6h6l2 2h10v11H3z"/><path d="M12 11v5M9.500 13.500 12 11l2.500 2.500"/>',
	folder: '<path d="M3 6h6l2 2h10v11H3z"/>', file: '<path d="M6 3h8l4 4v14H6zM14 3v4h4"/>', up: '<path d="M12 19V6M6 12l6-6 6 6"/>',
	top: '<path d="M9 4h6l-1 6 3 3H7l3-3zM12 13v7"/>',
	full: '<path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"/>',
	options: '<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/>',
};
function svg(name) { const t = document.createElement('template'); t.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true">' + icons[name] + '</svg>'; return t.content; }
const list = [
	['home', 'Tổng quan (Ctrl+Alt+H)', () => key(125)],
	['keyboard', 'Bàn phím ảo (Ctrl+Alt+O)', osk, () => !!state.osk],
	['rotate', 'Xoay màn hình (Ctrl+Alt+L)', rotate, () => !!state.rotation && state.rotation !== 'normal'],
	['power', 'Nút nguồn: bật, tắt màn hình (Ctrl+Alt+P)', () => key(116)],
	null,
	['louder', 'Tăng âm lượng', () => volume(5)],
	['quieter', 'Giảm âm lượng', () => volume(-5)],
	['sound', 'Nghe tiếng của điện thoại trên máy tính', () => { saved.sound = !audio; keep(); sound(); }, () => !!audio],
	null,
	['shot', 'Chụp màn hình (Ctrl+Alt+S)', shot],
	['record', 'Quay màn hình (Ctrl+Alt+R)', record, () => !!recorder],
	['files', 'Tệp: xem, tải về, gửi sang (Ctrl+Alt+E)', () => panel.now === 'files' ? panel() : files(), () => panel.now === 'files'],
	'gap',
	['top', 'Luôn ở trên các cửa sổ khác (Ctrl+Alt+T)', top_, () => saved.top, true],
	['full', 'Toàn màn hình (F11)', full, () => isFull, true],
	['options', 'Cài đặt và phím tắt', () => panel.now === 'options' ? panel() : options(), () => panel.now === 'options', true],
];
const made = [];
for (const b of list) {
	if (!b) { $('#bar').append(el('hr')); continue; }
	if (b === 'gap') { $('#bar').append(el('div', { className: 'gap' })); continue; }
	const [name, tip, run, pressed, always] = b, e = el('button', { title: tip, ariaLabel: tip, className: name === 'record' ? 'rec' : '' }, svg(name));
	// the keys stay with the phone
	e.addEventListener('mousedown', x => x.preventDefault());
	e.onclick = () => run();
	$('#bar').append(e);
	made.push({ e, pressed, always });
}
function buttons() {
	for (const { e, pressed, always } of made) {
		if (pressed) e.setAttribute('aria-pressed', pressed());
		e.disabled = !live && !always;
	}
}
setInterval(() => { if (live && on) refresh(); }, 15000);
if (saved.top) native('winTop', 1, 0);
buttons();
connect();
