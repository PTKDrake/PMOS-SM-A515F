// SPDX-License-Identifier: MIT
/*
 * a51-remote-screen: the phone's screen as H.264 over TCP, and touch and keys back.
 *
 * The compositor copies the screen into a dmabuf (wlr-screencopy), the GPU
 * scales it and converts it to I420, x264 encodes it in its own thread. At most
 * DEPTH frames are under way: the viewer acknowledges each one it showed, so a slow link
 * lowers the frame rate instead of adding delay.
 *
 * To the viewer:   u32 length (LE), u8 type, data
 *   type 1: video, u8 key frame, Annex B data;  type 2: u8 screen on
 *   type 3: u8 0, text copied on the phone (UTF-8)
 * From the viewer: 8 bytes: u8 type, u8 a, u16 b, u16 x, u16 y (LE)
 *   1 touch (a: 0 up 1 down 2 move, b: finger), 2 key (a: down, b: code),
 *   4 frame shown, 6 quality (a: x264 QP, b: the longer side in pixels),
 *   5 text for the clipboard (u32 length instead of x and y, the text follows)
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/uinput.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <gbm.h>
#include <wayland-client.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <sys/eventfd.h>
#include <x264.h>
#include "screencopy.h"
#include "dmabuf.h"
#include "datacontrol.h"

#define FINGERS 10
#define NBUF 2
#define DEPTH 3
#define CLIP_MAX (1 << 20)
/* marks our own selection, so that it is not sent back */
#ifndef OWN_MIME
#define OWN_MIME "application/x-a51-remote"
#endif
#ifndef PORT
#define PORT 5911
#endif

struct buf { struct gbm_bo *bo; struct wl_buffer *wl; GLuint tex; };

static struct wl_display *dpy;
static struct wl_output *output;
static struct wl_seat *seat;
static struct zwlr_screencopy_manager_v1 *copier;
static struct zwp_linux_dmabuf_v1 *dmabuf;
static struct zwlr_data_control_manager_v1 *dcm;
static struct zwlr_data_control_device_v1 *dcd;
static struct gbm_device *gbm;
static EGLDisplay egl;
static PFNEGLCREATEIMAGEKHRPROC create_image;
static PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_to_tex;
static struct buf bufs[NBUF];
static uint32_t cap_fmt, cap_w, cap_h, req_fmt, req_w, req_h;
static struct zwlr_screencopy_frame_v1 *frame;
static int cur, ready = -1, inverted, force = 1, screen_on = -1;
static uint64_t retry_at;
static int W, H, LONG = 1600, QP = 24;	/* the video, its longer side and its quality */
static int reshape;
static int turn, vid_turn = -1;	/* wl_output transform: now, and in the video */
static GLuint prog, fbo, target;
static unsigned char *yuv[2];
static x264_t *enc;
/* the encoder thread works on yuv[job]; its result is sent before the next job */
static int job, enc_busy, next_yuv = -1, enc_done, enc_key;
static uint32_t enc_us;
static sem_t enc_go;
static unsigned char *out_data;
static int out_len;
static int client = -1, inflight, want_idr, touch_fd, key_fd;
static int finger_down[FINGERS];
static unsigned char key_down[KEY_MAX + 1];

static void die(const char *m) { fprintf(stderr, "a51-remote-screen: %s: %s\n", m, strerror(errno)); exit(1); }

static uint64_t us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000ull + t.tv_nsec / 1000;
}

/* --- input ------------------------------------------------------------- */

static void ev(int fd, int type, int code, int value)
{
	struct input_event e = { .type = type, .code = code, .value = value };
	if (write(fd, &e, sizeof(e)) < 0) {}
}

static void axis(int fd, int code, int max, int res)
{
	struct uinput_abs_setup a = { .code = code, .absinfo = { .maximum = max, .resolution = res } };
	ioctl(fd, UI_SET_ABSBIT, code);
	ioctl(fd, UI_ABS_SETUP, &a);
}

static int device(const char *name, int touch)
{
	struct uinput_setup s = { .id = { .bustype = BUS_VIRTUAL, .vendor = 1, .product = 1 + touch } };
	int fd = open("/dev/uinput", O_WRONLY | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0) die("/dev/uinput");
	ioctl(fd, UI_SET_EVBIT, EV_KEY);
	if (touch) {
		ioctl(fd, UI_SET_EVBIT, EV_ABS);
		ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
		ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
		axis(fd, ABS_X, 65535, 963);
		axis(fd, ABS_Y, 65535, 433);
		axis(fd, ABS_MT_POSITION_X, 65535, 963);
		axis(fd, ABS_MT_POSITION_Y, 65535, 433);
		axis(fd, ABS_MT_SLOT, FINGERS - 1, 0);
		axis(fd, ABS_MT_TRACKING_ID, 65535, 0);
	} else {
		for (int i = 1; i < 248; i++) ioctl(fd, UI_SET_KEYBIT, i);
	}
	strcpy(s.name, name);
	if (ioctl(fd, UI_DEV_SETUP, &s) || ioctl(fd, UI_DEV_CREATE)) die("uinput");
	return fd;
}

static void touch(int action, int id, int x, int y)
{
	static int track;
	int any = 0;
	if (id >= FINGERS || (action != 1 && !finger_down[id])) return;
	ev(touch_fd, EV_ABS, ABS_MT_SLOT, id);
	if (action == 1) ev(touch_fd, EV_ABS, ABS_MT_TRACKING_ID, track = (track + 1) & 0xffff);
	if (action == 0) ev(touch_fd, EV_ABS, ABS_MT_TRACKING_ID, -1);
	else {
		ev(touch_fd, EV_ABS, ABS_MT_POSITION_X, x);
		ev(touch_fd, EV_ABS, ABS_MT_POSITION_Y, y);
		ev(touch_fd, EV_ABS, ABS_X, x);
		ev(touch_fd, EV_ABS, ABS_Y, y);
	}
	finger_down[id] = action != 0;
	for (int i = 0; i < FINGERS; i++) any |= finger_down[i];
	ev(touch_fd, EV_KEY, BTN_TOUCH, any);
	ev(touch_fd, EV_SYN, SYN_REPORT, 0);
}

static void key(int code, int down)
{
	if (code < 1 || code >= 248 || key_down[code] == down) return;
	key_down[code] = down;
	ev(key_fd, EV_KEY, code, down);
	ev(key_fd, EV_SYN, SYN_REPORT, 0);
}

/* The PC's keys count as a keyboard only while a PC is here: the one on the
 * screen then stays away unless asked for. (Phosh sees the key device all the
 * time, and our default, ignore-hw-keyboards, makes it look past that.) */
static void pc_keyboard(int here)
{
	char *set[] = { "gsettings", "set", "sm.puri.phosh.osk", "ignore-hw-keyboards", "false", NULL };
	char *reset[] = { "gsettings", "reset", "sm.puri.phosh.osk", "ignore-hw-keyboards", NULL };
	pid_t pid;

	/* waited for, so that leaving and coming back keep their order */
	if (!posix_spawnp(&pid, "gsettings", NULL, NULL, here ? set : reset, environ))
		waitpid(pid, NULL, 0);
}

static void drop_client(void)
{
	if (client < 0) return;
	close(client);
	client = -1;
	for (int i = 0; i < FINGERS; i++) touch(0, i, 0, 0);
	for (int i = 1; i < 248; i++) key(i, 0);
	fprintf(stderr, "viewer left\n");
	pc_keyboard(0);
}

/* from the picture as one holds it to the panel, both 0 to 65535 */
static void to_panel(int *x, int *y)
{
	int px = *x, py = *y;
	switch (vid_turn) {
	case WL_OUTPUT_TRANSFORM_90: *x = py; *y = 65535 - px; break;
	case WL_OUTPUT_TRANSFORM_180: *x = 65535 - px; *y = 65535 - py; break;
	case WL_OUTPUT_TRANSFORM_270: *x = 65535 - py; *y = px; break;
	}
}

static void message(const unsigned char *m)
{
	int b = m[2] | m[3] << 8, x = m[4] | m[5] << 8, y = m[6] | m[7] << 8;
	switch (m[0]) {
	case 1: to_panel(&x, &y); touch(m[1], b, x, y); break;
	case 2: key(b, !!m[1]); break;
	case 4: if (inflight) inflight--; break;
	case 6:
		if (m[1] >= 10 && m[1] <= 45) QP = m[1];
		if (b >= 480 && b <= 2400) LONG = b & ~15;
		reshape = force = 1;
		break;
	}
}

static void send_msg(int type, int flag, void *data, size_t size)
{
	unsigned char h[6] = { 0 };
	struct iovec v[2] = { { h, 6 }, { data, size } };
	struct msghdr mh = { .msg_iov = v, .msg_iovlen = 1 + !!size };
	uint32_t len = 2 + size;
	memcpy(h, &len, 4);
	h[4] = type;
	h[5] = flag;
	while (client >= 0 && mh.msg_iovlen) {
		ssize_t n = sendmsg(client, &mh, MSG_NOSIGNAL);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) { drop_client(); return; }
		while (mh.msg_iovlen && (size_t)n >= mh.msg_iov->iov_len) {
			n -= mh.msg_iov->iov_len;
			mh.msg_iov++;
			mh.msg_iovlen--;
		}
		if (mh.msg_iovlen) {
			mh.msg_iov->iov_base = (char *)mh.msg_iov->iov_base + n;
			mh.msg_iov->iov_len -= n;
		}
	}
}

/* --- clipboard ----------------------------------------------------------- */

struct offer { int text, own; };
struct text { size_t len; int fd; char data[]; };

static struct text *clip;		/* what the viewer copied */
static struct zwlr_data_control_source_v1 *clip_src;
static char paste[CLIP_MAX];		/* what the phone copied, while it comes in */
static size_t paste_len;
static int paste_fd = -1;

static void o_offer(void *d, struct zwlr_data_control_offer_v1 *o, const char *mime)
{
	struct offer *i = d;
	if (!strcmp(mime, "text/plain;charset=utf-8")) i->text = 1;
	if (!strcmp(mime, OWN_MIME)) i->own = 1;
}
static const struct zwlr_data_control_offer_v1_listener offer_l = { o_offer };

static void drop_offer(struct zwlr_data_control_offer_v1 *o)
{
	free(zwlr_data_control_offer_v1_get_user_data(o));
	zwlr_data_control_offer_v1_destroy(o);
}

static void d_offer(void *d, struct zwlr_data_control_device_v1 *v, struct zwlr_data_control_offer_v1 *o)
{
	zwlr_data_control_offer_v1_add_listener(o, &offer_l, calloc(1, sizeof(struct offer)));
}
static void d_selection(void *d, struct zwlr_data_control_device_v1 *v, struct zwlr_data_control_offer_v1 *o)
{
	struct offer *i;
	int p[2];
	if (!o) return;
	i = zwlr_data_control_offer_v1_get_user_data(o);
	/* only what is copied while somebody watches */
	if (client >= 0 && i->text && !i->own && !pipe2(p, O_CLOEXEC)) {
		zwlr_data_control_offer_v1_receive(o, "text/plain;charset=utf-8", p[1]);
		wl_display_flush(dpy);
		close(p[1]);
		if (paste_fd >= 0) close(paste_fd);
		paste_fd = p[0];
		fcntl(paste_fd, F_SETFL, O_NONBLOCK);
		paste_len = 0;
	}
	drop_offer(o);
}
static void d_finished(void *d, struct zwlr_data_control_device_v1 *v) { dcd = NULL; }
static void d_primary(void *d, struct zwlr_data_control_device_v1 *v, struct zwlr_data_control_offer_v1 *o)
{
	if (o) drop_offer(o);
}
static const struct zwlr_data_control_device_v1_listener device_l = { d_offer, d_selection, d_finished, d_primary };

static void read_paste(void)
{
	ssize_t n = read(paste_fd, paste + paste_len, CLIP_MAX - paste_len);
	if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
	if (n > 0 && (paste_len += n) < CLIP_MAX) return;
	close(paste_fd);
	paste_fd = -1;
	/* too long: better nothing than a part */
	if (n == 0 && paste_len) send_msg(3, 0, paste, paste_len);
}

/* a thread, because the reader may be slow */
static void *give(void *arg)
{
	struct text *t = arg;
	for (size_t i = 0; i < t->len;) {
		ssize_t n = write(t->fd, t->data + i, t->len - i);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		i += n;
	}
	close(t->fd);
	free(t);
	return NULL;
}
static void s_send(void *d, struct zwlr_data_control_source_v1 *s, const char *mime, int32_t fd)
{
	pthread_t th;
	struct text *t = clip && strcmp(mime, OWN_MIME) ? malloc(sizeof(*t) + clip->len) : NULL;
	if (!t) { close(fd); return; }
	t->len = clip->len;
	t->fd = fd;
	memcpy(t->data, clip->data, clip->len);
	if (pthread_create(&th, NULL, give, t)) { close(fd); free(t); }
	else pthread_detach(th);
}
static void s_cancelled(void *d, struct zwlr_data_control_source_v1 *s)
{
	if (s == clip_src) clip_src = NULL;
	zwlr_data_control_source_v1_destroy(s);
}
static const struct zwlr_data_control_source_v1_listener source_l = { s_send, s_cancelled };

static void set_clipboard(struct text *t)
{
	static const char *const mimes[] = { "text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "TEXT", "STRING", OWN_MIME };
	free(clip);
	clip = t;
	if (!dcd) return;
	clip_src = zwlr_data_control_manager_v1_create_data_source(dcm);
	zwlr_data_control_source_v1_add_listener(clip_src, &source_l, NULL);
	for (size_t i = 0; i < sizeof(mimes) / sizeof(*mimes); i++) zwlr_data_control_source_v1_offer(clip_src, mimes[i]);
	zwlr_data_control_device_v1_set_selection(dcd, clip_src);
	/* before the paste keys that follow */
	wl_display_roundtrip(dpy);
}

static void set_screen(int on)
{
	if (screen_on == on) return;
	screen_on = on;
	send_msg(2, on, NULL, 0);
}

/* --- GPU and encoder ---------------------------------------------------- */

static GLuint shader(GLenum type, const char *src)
{
	GLuint s = glCreateShader(type);
	GLint ok;
	char log[1000];
	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(s, sizeof(log), NULL, log);
		fprintf(stderr, "%s\n", log);
		exit(1);
	}
	return s;
}

/* Four bytes of I420 in each RGBA pixel: Y, below it U (left) and V (right) */
static const char vert[] = "#version 300 es\n"
	"void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);"
	" gl_Position = vec4(p * 4.0 - 1.0, 0, 1); }";
static const char frag[] = "#version 300 es\n"
	"precision highp float; uniform sampler2D t; uniform vec2 size; uniform float flip; uniform int turn; out vec4 o;\n"
	"vec3 at(vec2 p) { p /= size;\n"
	" if (turn == 1) p = vec2(p.y, 1.0 - p.x); else if (turn == 2) p = 1.0 - p; else if (turn == 3) p = vec2(1.0 - p.y, p.x);\n"
	" if (flip > 0.5) p.y = 1.0 - p.y; return texture(t, p).rgb; }\n"
	"void main() {\n"
	" vec2 c = floor(gl_FragCoord.xy); vec4 r;\n"
	" if (c.y < size.y) {\n"
	"  for (int i = 0; i < 4; i++) r[i] = 0.0627 + dot(at(vec2(c.x * 4.0 + float(i) + 0.5, c.y + 0.5)), vec3(0.1826, 0.6142, 0.0620));\n"
	" } else {\n"
	"  float h = size.x / 8.0; bool v = c.x >= h; if (v) c.x -= h;\n"
	"  vec3 k = v ? vec3(0.4392, -0.3989, -0.0403) : vec3(-0.1006, -0.3386, 0.4392);\n"
	"  for (int i = 0; i < 4; i++) r[i] = 0.5020 + dot(at(vec2(c.x * 8.0 + float(i) * 2.0 + 1.0, (c.y - size.y) * 2.0 + 1.0)), k);\n"
	" }\n o = r; }\n";

static void gpu_init(void)
{
	static const EGLint attr[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE };
	int fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
	EGLContext ctx;
	if (fd < 0 || !(gbm = gbm_create_device(fd))) die("renderD128");
	egl = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, NULL);
	if (!eglInitialize(egl, NULL, NULL)) die("eglInitialize");
	eglBindAPI(EGL_OPENGL_ES_API);
	ctx = eglCreateContext(egl, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attr);
	if (!eglMakeCurrent(egl, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) die("eglMakeCurrent");
	create_image = (void *)eglGetProcAddress("eglCreateImageKHR");
	image_to_tex = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
	prog = glCreateProgram();
	glAttachShader(prog, shader(GL_VERTEX_SHADER, vert));
	glAttachShader(prog, shader(GL_FRAGMENT_SHADER, frag));
	glLinkProgram(prog);
	glUseProgram(prog);
	fprintf(stderr, "GPU: %s\n", glGetString(GL_RENDERER));
}

static void *encoder(void *arg)
{
	uint64_t one = 1;
	x264_picture_t in, out;
	x264_nal_t *nal;
	int n;
	for (;;) {
		while (sem_wait(&enc_go)) {}
		uint64_t t = us();
		unsigned char *p = yuv[job];
		x264_picture_init(&in);
		in.img.i_csp = X264_CSP_I420;
		in.img.i_plane = 3;
		for (int i = 0; i < 3; i++) in.img.i_stride[i] = W;
		in.img.plane[0] = p;
		in.img.plane[1] = p + W * H;
		in.img.plane[2] = p + W * H + W / 2;
		in.i_type = enc_key ? X264_TYPE_IDR : X264_TYPE_AUTO;
		in.i_pts = t;
		out_len = x264_encoder_encode(enc, &nal, &n, &in, &out);
		if (out_len < 0) die("x264");
		out_data = out_len ? nal[0].p_payload : NULL;
		enc_key = out_len && out.b_keyframe;
		enc_us = us() - t;
		if (write(enc_done, &one, 8) < 0) die("eventfd");
	}
	return NULL;
}

/* The video for the way the screen is turned; the encoder thread must be idle */
static void shape(void)
{
	x264_param_t p;
	int side = turn & 1, w = side ? cap_h : cap_w, h = side ? cap_w : cap_h;
	if (enc) {
		x264_encoder_close(enc);
		glDeleteFramebuffers(1, &fbo);
		glDeleteTextures(1, &target);
		free(yuv[0]);
		free(yuv[1]);
	}
	vid_turn = turn;
	reshape = 0;
	W = w > h ? LONG : (w * LONG / h + 4) & ~7;
	H = w > h ? (h * LONG / w + 4) & ~7 : LONG;
	want_idr = 1;
	glGenTextures(1, &target);
	glBindTexture(GL_TEXTURE_2D, target);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W / 4, H * 3 / 2);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) die("framebuffer");
	glViewport(0, 0, W / 4, H * 3 / 2);
	glUniform2f(glGetUniformLocation(prog, "size"), W, H);
	glUniform1i(glGetUniformLocation(prog, "turn"), turn);
	yuv[0] = malloc(W * H * 3 / 2);
	yuv[1] = malloc(W * H * 3 / 2);

	x264_param_default_preset(&p, "ultrafast", "zerolatency");
	p.i_width = W;
	p.i_height = H;
	p.i_csp = X264_CSP_I420;
	p.i_log_level = X264_LOG_ERROR;
	p.i_threads = 4;
	p.i_fps_num = 60;
	p.i_fps_den = 1;
	p.b_vfr_input = 0;
	p.i_keyint_max = X264_KEYINT_MAX_INFINITE;
	p.i_scenecut_threshold = 0;
	p.b_repeat_headers = 1;
	p.b_annexb = 1;
	p.i_level_idc = 42;
	p.rc.i_rc_method = X264_RC_CQP;
	p.rc.i_qp_constant = QP;
	p.vui.b_fullrange = 0;
	p.vui.i_colorprim = p.vui.i_transfer = p.vui.i_colmatrix = 1;
	x264_param_apply_profile(&p, "baseline");
	if (!(enc = x264_encoder_open(&p))) die("x264");
	fprintf(stderr, "screen %ux%u turned %d, video %dx%d\n", cap_w, cap_h, turn, W, H);
}

static void setup(void)
{
	pthread_t th;
	if (cap_w) die("the screen changed its size");
	cap_fmt = req_fmt; cap_w = req_w; cap_h = req_h;
	for (int i = 0; i < NBUF; i++) {
		struct buf *b = &bufs[i];
		struct zwp_linux_buffer_params_v1 *bp = zwp_linux_dmabuf_v1_create_params(dmabuf);
		int fd;
		b->bo = gbm_bo_create(gbm, cap_w, cap_h, cap_fmt, GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
		if (!b->bo) die("gbm_bo_create");
		fd = gbm_bo_get_fd(b->bo);
		zwp_linux_buffer_params_v1_add(bp, fd, 0, 0, gbm_bo_get_stride(b->bo), 0, 0);
		b->wl = zwp_linux_buffer_params_v1_create_immed(bp, cap_w, cap_h, cap_fmt, 0);
		zwp_linux_buffer_params_v1_destroy(bp);
		EGLint a[] = { EGL_WIDTH, cap_w, EGL_HEIGHT, cap_h, EGL_LINUX_DRM_FOURCC_EXT, cap_fmt,
			EGL_DMA_BUF_PLANE0_FD_EXT, fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
			EGL_DMA_BUF_PLANE0_PITCH_EXT, gbm_bo_get_stride(b->bo), EGL_NONE };
		EGLImageKHR img = create_image(egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
		if (!img) die("eglCreateImage");
		glGenTextures(1, &b->tex);
		glBindTexture(GL_TEXTURE_2D, b->tex);
		image_to_tex(GL_TEXTURE_2D, img);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		close(fd);
	}
	sem_init(&enc_go, 0, 0);
	enc_done = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	if (pthread_create(&th, NULL, encoder, NULL)) die("thread");
}

static uint64_t tg, tr, te, since;
static int frames;
static size_t bytes;

static void encode(int i)
{
	job = i;
	enc_busy = 1;
	enc_key = want_idr;
	want_idr = 0;
	sem_post(&enc_go);
}

static void encoded(void)
{
	uint64_t v, t = us();
	if (read(enc_done, &v, 8) != 8) return;
	enc_busy = 0;
	if (out_len && client >= 0) {
		inflight++;
		send_msg(1, enc_key, out_data, out_len);
	}
	frames++;
	te += enc_us;
	bytes += out_len;
	if (!since) since = t;
	if (t - since > 5000000) {
		fprintf(stderr, "%d frames in %.1f s, GPU %.1f + %.1f ms, encoder %.1f ms, %zu kB a frame\n", frames,
			(t - since) / 1e6, tg / 1e3 / frames, tr / 1e3 / frames, te / 1e3 / frames, bytes / 1000 / frames);
		since = frames = tg = tr = te = bytes = 0;
	}
	if (next_yuv >= 0) {
		encode(next_yuv);
		next_yuv = -1;
	}
}

static void convert(struct buf *b)
{
	int i = enc_busy ? !job : 0;
	uint64_t t0 = us(), t1;
	glBindTexture(GL_TEXTURE_2D, b->tex);
	glUniform1f(glGetUniformLocation(prog, "flip"), inverted);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glFinish();
	t1 = us();
	glReadPixels(0, 0, W / 4, H * 3 / 2, GL_RGBA, GL_UNSIGNED_BYTE, yuv[i]);
	tg += t1 - t0;
	tr += us() - t1;
	if (enc_busy) next_yuv = i;
	else encode(i);
}

/* --- compositor ---------------------------------------------------------- */

static void f_buffer(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c, uint32_t e) {}
static void f_flags(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t flags) { inverted = flags & 1; }
static void f_ready(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c)
{
	zwlr_screencopy_frame_v1_destroy(f);
	frame = NULL;
	ready = cur;
	cur = (cur + 1) % NBUF;
}
static void f_failed(void *d, struct zwlr_screencopy_frame_v1 *f)
{
	zwlr_screencopy_frame_v1_destroy(f);
	frame = NULL;
	force = 1;
	retry_at = us() + 200000;
	set_screen(0);
}
static void f_damage(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c, uint32_t e) {}
static void f_dmabuf(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fmt, uint32_t w, uint32_t h)
{
	req_fmt = fmt; req_w = w; req_h = h;
}
static void f_done(void *d, struct zwlr_screencopy_frame_v1 *f)
{
	if (req_fmt != cap_fmt || req_w != cap_w || req_h != cap_h) setup();
	if (force) zwlr_screencopy_frame_v1_copy(f, bufs[cur].wl);
	else zwlr_screencopy_frame_v1_copy_with_damage(f, bufs[cur].wl);
	force = 0;
}
static const struct zwlr_screencopy_frame_v1_listener frame_l = {
	f_buffer, f_flags, f_ready, f_failed, f_damage, f_dmabuf, f_done };

static void out_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sub,
	const char *make, const char *model, int32_t transform)
{
	turn = transform & 3;
}
static void out_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) {}
static const struct wl_output_listener output_l = { .geometry = out_geometry, .mode = out_mode };

static void global(void *d, struct wl_registry *r, uint32_t n, const char *i, uint32_t v)
{
	if (!strcmp(i, "wl_output") && !output) {
		output = wl_registry_bind(r, n, &wl_output_interface, 1);
		wl_output_add_listener(output, &output_l, NULL);
	}
	else if (!strcmp(i, "wl_seat") && !seat) seat = wl_registry_bind(r, n, &wl_seat_interface, 1);
	else if (!strcmp(i, "zwlr_screencopy_manager_v1")) copier = wl_registry_bind(r, n, &zwlr_screencopy_manager_v1_interface, 3);
	else if (!strcmp(i, "zwp_linux_dmabuf_v1")) dmabuf = wl_registry_bind(r, n, &zwp_linux_dmabuf_v1_interface, 3);
	else if (!strcmp(i, "zwlr_data_control_manager_v1")) dcm = wl_registry_bind(r, n, &zwlr_data_control_manager_v1_interface, 2);
}
static void global_gone(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { global, global_gone };

int main(int argc, char **argv)
{
	struct sockaddr_in6 a = { .sin6_family = AF_INET6, .sin6_port = htons(PORT) };
	int one = 1, srv = socket(AF_INET6, SOCK_STREAM | SOCK_CLOEXEC, 0);
	unsigned char in[8 * 64];
	size_t have = 0, text_have = 0;
	struct text *text = NULL;	/* coming in from the viewer */
	gid_t groups[] = { 27, 29 };	/* video, render */

	signal(SIGPIPE, SIG_IGN);
	if (argc != 3) {
		fprintf(stderr, "usage: a51-remote-screen INTERFACE UID\n");
		return 2;
	}
	setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	if (bind(srv, (void *)&a, sizeof(a)) || listen(srv, 4)) die("listen");
	touch_fd = device("a51-remote-touch", 1);
	key_fd = device("a51-remote-keys", 0);
	/* root was only for uinput */
	uid_t uid = atoi(argv[2]);
	if (setgroups(2, groups) || setgid(uid) || setuid(uid)) die("setuid");
	/* in case the last run ended with a PC connected */
	pc_keyboard(0);

	if (!(dpy = wl_display_connect(NULL))) die("compositor");
	wl_registry_add_listener(wl_display_get_registry(dpy), &reg_l, NULL);
	wl_display_roundtrip(dpy);
	wl_display_roundtrip(dpy);
	if (!output || !copier || !dmabuf) die("the compositor lacks a protocol");
	if (dcm) {
		dcd = zwlr_data_control_manager_v1_get_data_device(dcm, seat);
		zwlr_data_control_device_v1_add_listener(dcd, &device_l, NULL);
	}
	gpu_init();

	/* the fast cores, and close to their top speed while there is work */
	cpu_set_t cpus;
	CPU_ZERO(&cpus);
	for (int i = 4; i < 8; i++) CPU_SET(i, &cpus);
	if (sched_setaffinity(0, sizeof(cpus), &cpus)) perror("affinity");

	for (;;) {
		int under_way = !!frame + (ready >= 0) + (next_yuv >= 0) + enc_busy + inflight;
		if (client >= 0 && !frame && ready < 0 && under_way < DEPTH && us() >= retry_at) {
			frame = zwlr_screencopy_manager_v1_capture_output(copier, 0, output);
			zwlr_screencopy_frame_v1_add_listener(frame, &frame_l, NULL);
		}
		while (wl_display_prepare_read(dpy)) wl_display_dispatch_pending(dpy);
		wl_display_flush(dpy);
		struct pollfd p[5] = { { wl_display_get_fd(dpy), POLLIN }, { srv, POLLIN }, { client, POLLIN },
			{ enc ? enc_done : -1, POLLIN }, { paste_fd, POLLIN } };
		int wait = ready >= 0 && next_yuv < 0 ? 0 : client >= 0 && !frame && us() < retry_at ? 50 : -1;
		if (poll(p, 5, wait) < 0 && errno != EINTR) die("poll");
		if (p[0].revents & POLLIN) wl_display_read_events(dpy);
		else wl_display_cancel_read(dpy);
		if (p[0].revents & (POLLERR | POLLHUP) || wl_display_dispatch_pending(dpy) < 0) die("compositor gone");

		if (p[3].revents & POLLIN) encoded();
		if (p[4].revents && p[4].fd == paste_fd) read_paste();
		if (client >= 0 && p[2].revents) {
			ssize_t n = recv(client, in + have, sizeof(in) - have, MSG_DONTWAIT);
			if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) drop_client();
			else if (n > 0) {
				size_t i = 0;
				have += n;
				for (;;) {
					if (text) {
						size_t k = text->len - text_have;
						if (k > have - i) k = have - i;
						memcpy(text->data + text_have, in + i, k);
						text_have += k;
						i += k;
						if (text_have < text->len) break;
						set_clipboard(text);
						text = NULL;
					}
					if (have - i < 8) break;
					if (in[i] == 5) {
						uint32_t len;
						memcpy(&len, in + i + 4, 4);
						if (len > CLIP_MAX || !(text = malloc(sizeof(*text) + len))) { drop_client(); break; }
						text->len = len;
						text_have = 0;
					} else message(in + i);
					i += 8;
				}
				memmove(in, in + i, have -= i);
			}
		}
		if (p[1].revents & POLLIN) {
			struct sockaddr_in6 from;
			socklen_t len = sizeof(from);
			char name[IF_NAMESIZE];
			int c = accept4(srv, (void *)&from, &len, SOCK_CLOEXEC);
			/* bound to no address, because usb0 comes and goes; anyone else is turned away */
			if (c >= 0 && (!IN6_IS_ADDR_LINKLOCAL(&from.sin6_addr) ||
				       !if_indextoname(from.sin6_scope_id, name) || strcmp(name, argv[1]))) {
				close(c);
				c = -1;
			}
			struct timeval tv = { .tv_sec = 5 };
			if (c >= 0) {
				drop_client();
				client = c;
				setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
				setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
				have = inflight = 0;
				free(text);
				text = NULL;
				want_idr = force = 1;
				screen_on = -1;
				/* a capture that waits for a change would show nothing */
				if (frame) zwlr_screencopy_frame_v1_destroy(frame);
				frame = NULL;
				fprintf(stderr, "viewer here\n");
				pc_keyboard(1);
			}
		}
		if (ready >= 0 && next_yuv < 0 && ((turn == vid_turn && !reshape) || !enc_busy)) {
			int b = ready;
			ready = -1;
			if (client >= 0) {
				set_screen(1);
				/* the next copy runs while this one is converted */
				if (!frame && 2 + enc_busy + inflight < DEPTH) {
					frame = zwlr_screencopy_manager_v1_capture_output(copier, 0, output);
					zwlr_screencopy_frame_v1_add_listener(frame, &frame_l, NULL);
					wl_display_flush(dpy);
				}
				if (turn != vid_turn || reshape) shape();
				convert(&bufs[b]);
			}
		}
	}
}
