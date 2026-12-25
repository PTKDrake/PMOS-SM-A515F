#!/usr/bin/python3
"""Bridge between the A51's modem and ModemManager.

The Shannon modem speaks Samsung IPC on /dev/umts_ipc0 (SIM slot 1) and
/dev/umts_ipc1 (slot 2).  ModemManager has no idea of that protocol, but its
generic plugin runs any modem that understands AT commands.  So this program
starts the modem, orders flight mode for both slots, and answers the AT
commands ModemManager sends to a socket.

The radio of slot 1 follows AT+CFUN, that is ModemManager's enable and disable.
Slot 2 stays in flight mode.

Message formats: libsamsung-ipc (GPL-2.0-or-later, https://git.replicant.us/)
and docs/re/modem.md.  Nothing personal is ever logged: no numbers, texts,
identities or network names, only message numbers and lengths.
"""
import collections
import glob
import json
import os
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import threading
import time

SOCKET = '/run/a51-modemd/at'
NV = '/usr/libexec/samsung-a51/modem-nv'
STATE = os.environ.get('STATE_DIRECTORY', '/var/lib/a51-modemd')
EXEC, GET, SET = 1, 2, 3

PWR_STATE = 0x0107
CALL_OUTGOING, CALL_INCOMING, CALL_RELEASE, CALL_ANSWER = 0x0201, 0x0202, 0x0203, 0x0204
CALL_STATUS, CALL_LIST, CALL_BURST_DTMF = 0x0205, 0x0206, 0x0207
SMS_SEND, SMS_INCOMING, SMS_REPORT = 0x0401, 0x0402, 0x0406
SMS_READY, SMS_CENTER = 0x0407, 0x040a
SEC_PIN, SEC_APDU = 0x0501, 0x0506
DISP_ICON, DISP_RSSI = 0x0701, 0x0706
NET_SERVING, NET_REGIST = 0x0803, 0x0805
MISC_VERSION, MISC_IMSI, MISC_SN = 0x0a01, 0x0a02, 0x0a03
GEN_RES = 0x8001


def log(*args):
    print(*args, flush=True)


class IpcError(Exception):
    pass


class Slot:
    """One SIM slot's message channel"""

    def __init__(self, path):
        self.name = os.path.basename(path)
        self.fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)
        self.seq = 0
        self.ordered = False    # flight mode, at the first message
        self.power = None

    def send(self, cmd, kind, data=b''):
        self.seq = self.seq % 250 + 1
        os.write(self.fd, struct.pack('<HBBBBB', 7 + len(data), self.seq, 0xff,
                                      cmd >> 8, cmd & 0xff, kind) + data)
        return self.seq


class Modem:
    def __init__(self):
        self.rproc = None
        for name in glob.glob('/sys/class/remoteproc/*/name'):
            with open(name) as f:
                if f.read().strip() == 'modem':
                    self.rproc = os.path.dirname(name)
        if not self.rproc:
            raise SystemExit('no modem in this kernel')
        self.slots = []
        self.rfs = None
        self.answers = []
        self.want_radio = False
        self.notify = lambda cmd, data: None
        self.registration = {}  # domain -> (technology, status, lac, cid)
        self.bars = 0
        self.pin = None
        self.sms_ready = False

    def state(self):
        with open(self.rproc + '/state') as f:
            return f.read().strip()

    def order(self, what):
        with open(self.rproc + '/state', 'w') as f:
            f.write(what)

    def start(self):
        if self.state() != 'offline':
            raise SystemExit('the modem runs already, not started by us')
        if os.path.exists(NV):
            subprocess.run([NV, 'show'], check=True)
        try:
            self.order('start')
        except OSError as e:
            raise SystemExit('the modem did not start: %s' % e)
        finally:
            if os.path.exists(NV):
                subprocess.run([NV, 'drop'], check=False)
        self.slots = [Slot('/dev/umts_ipc0'), Slot('/dev/umts_ipc1')]
        # The modem is silent until somebody holds its file channel open
        self.rfs = os.open('/dev/umts_rfs0', os.O_RDWR | os.O_NONBLOCK)
        end = time.monotonic() + 15
        while time.monotonic() < end:
            self.pump(.3)
            if all(s.power == 1 for s in self.slots):
                log('modem started, both slots in flight mode')
                return
            if time.monotonic() > end - 10:
                for s in self.slots:
                    if s.ordered and s.power is None:
                        s.send(PWR_STATE, GET)
        raise SystemExit('the modem does not confirm flight mode')

    def stop(self):
        try:
            if self.slots and self.state() == 'running':
                self.want_radio = False
                for s in self.slots:
                    s.send(PWR_STATE, EXEC, b'\x01\x00')
                self.pump(1.5)
        except (OSError, IpcError) as e:
            log('while stopping:', e)
        if self.state() != 'offline':
            self.order('stop')
        log('modem', self.state())

    def fds(self):
        return [s.fd for s in self.slots] + ([self.rfs] if self.rfs else [])

    def pump(self, seconds):
        """Handle messages for some time"""
        end = time.monotonic() + seconds
        while True:
            left = end - time.monotonic()
            if left <= 0:
                return
            ready = select.select(self.fds(), [], [], left)[0]
            for fd in ready:
                self.read(fd)

    def read(self, fd):
        try:
            data = os.read(fd, 1 << 20)
        except BlockingIOError:
            return
        if fd == self.rfs:
            return
        slot = next(s for s in self.slots if s.fd == fd)
        if len(data) < 7:
            if not data or self.state() != 'running':
                raise IpcError('the modem stopped')
            return
        _, _, answered, group, index, kind = struct.unpack_from('<HBBBBB', data)
        cmd, body = group << 8 | index, data[7:]
        if not slot.ordered:
            slot.ordered = True
            slot.send(PWR_STATE, EXEC, b'\x01\x00')
        self.track(slot, cmd, body)
        if slot is self.slots[0]:
            self.answers.append((cmd, kind, answered, body))
            del self.answers[:-50]
            if kind != 2:
                self.notify(cmd, body)

    def track(self, slot, cmd, body):
        if cmd == PWR_STATE and body:
            slot.power = body[0]
            if body[0] == 2 and not (slot is self.slots[0] and self.want_radio):
                # At the start both come up as they please; later it is a fault
                log(slot.name, 'has its radio on, ordering flight mode')
                slot.send(PWR_STATE, EXEC, b'\x01\x00')
        if slot is not self.slots[0]:
            return
        if cmd == NET_REGIST and len(body) >= 10:
            act, domain, status, _, lac, cid = struct.unpack_from('<BBBBHI', body)
            if domain in (2, 3):
                self.registration[domain] = (act, status, lac, cid)
        elif cmd == DISP_ICON and len(body) >= 2 and body[0] & 1 and body[0] != 0xff:
            self.bars = body[1]
        elif cmd == SEC_PIN and len(body) >= 2:
            self.pin = body[:2]
        elif cmd == SMS_READY:
            self.sms_ready = True

    def ask(self, cmd, kind=GET, data=b'', timeout=5, result=None):
        """Send to slot 1 and wait: for the reply of the same number, or for
        the modem's result code when it answers with nothing else"""
        self.answers.clear()
        seq = self.slots[0].send(cmd, kind, data)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for c, k, answered, body in self.answers:
                if c == cmd and k == 2 and answered == seq:
                    return body
                if c == GEN_RES and answered == seq and len(body) >= 5:
                    code = struct.unpack_from('<H', body, 3)[0]
                    if code != 0x8000:
                        raise IpcError('%04x refused: %04x' % (cmd, code))
                    if result is None and kind != GET:
                        return b''
            self.answers.clear()
            self.pump(min(.1, max(.01, end - time.monotonic())))
        raise IpcError('no answer to %04x' % cmd)

    def radio(self, on):
        self.want_radio = on
        self.slots[0].send(PWR_STATE, EXEC, b'\x02\x02' if on else b'\x01\x00')
        end = time.monotonic() + 8
        while time.monotonic() < end:
            if self.slots[0].power == (2 if on else 1):
                log('radio of slot 1', 'on' if on else 'off')
                return
            self.pump(.1)
        raise IpcError('the radio does not follow')


class Messages:
    """Received texts, kept until ModemManager deletes them"""

    def __init__(self):
        self.path = STATE + '/sms.json'
        try:
            with open(self.path) as f:
                self.all = {int(k): v for k, v in json.load(f).items()}
        except (OSError, ValueError):
            self.all = {}

    def save(self):
        fd = os.open(self.path + '.new', os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, 'w') as f:
            json.dump(self.all, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(self.path + '.new', self.path)

    def add(self, pdu):
        index = next(i for i in range(1, len(self.all) + 2) if i not in self.all)
        self.all[index] = [0, pdu.hex().upper()]
        self.save()
        return index

    def delete(self, index):
        if self.all.pop(index, None) is not None:
            self.save()


class AtError(Exception):
    def __init__(self, text='ERROR'):
        super().__init__(text)
        self.text = text


def tpdu_length(pdu_hex):
    """The length AT+CMGR gives: without the service center"""
    return len(pdu_hex) // 2 - 1 - int(pdu_hex[:2], 16)


class At:
    # Samsung's access technologies in 3GPP TS 27.007's numbers
    ACT = {0: 0, 1: 0, 2: 0, 3: 3, 4: 2, 5: 4, 6: 5, 7: 6, 33: 7}
    REG = {1: 0, 2: 1, 3: 2, 4: 0, 5: 4, 6: 5}
    CLCC = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5}
    CSQ = (2, 7, 12, 17, 23, 30)

    def __init__(self, modem):
        self.modem = modem
        self.messages = Messages()
        self.conn = None
        self.creg = {2: 0, 3: 0}
        self.cops_format = 0
        self.sms_wait = None
        self.calls = collections.OrderedDict()  # id -> direction
        modem.notify = self.event

    # towards ModemManager

    def write(self, text):
        if self.conn:
            try:
                self.conn.sendall(text.encode())
            except OSError:
                pass

    def line(self, text):
        self.write('\r\n%s\r\n' % text)

    def regist(self, domain, full):
        act, status, lac, cid = self.modem.registration.get(domain, (0, 1, 0, 0))
        stat = self.REG.get(status, 4)
        if full and stat in (1, 5):
            return '%d,"%04X","%08X",%d' % (stat, lac, cid, self.ACT.get(act, 2))
        return str(stat)

    def event(self, cmd, body):
        """Something the modem told by itself"""
        if cmd == NET_REGIST and len(body) >= 3 and body[1] in (2, 3):
            mode = self.creg[body[1]]
            if mode:
                self.line('%s: %s' % ({2: '+CREG', 3: '+CGREG'}[body[1]],
                                      self.regist(body[1], mode > 1)))
        elif cmd == SMS_INCOMING and len(body) > 6:
            length = body[5]
            pdu = body[6:6 + length]
            if len(pdu) != length or tpdu_length(pdu.hex()) <= 0:
                log('a text of a length I do not understand')
                return
            index = self.messages.add(pdu)
            # Only now that it is on the disk: the network sends it again else
            self.modem.slots[0].send(SMS_REPORT, SET,
                                     struct.pack('<BHBB', 1, 0, body[4], 0))
            log('text received, %d bytes' % length)
            self.line('+CMTI: "ME",%d' % index)
        elif cmd == CALL_INCOMING and len(body) >= 3:
            self.calls[body[2]] = 1
            log('call coming in')
            self.line('RING')
        elif cmd == CALL_STATUS and len(body) >= 4:
            if body[3] != 4:
                self.calls.setdefault(body[2], 0)
            elif self.calls.pop(body[2], None) is not None:
                log('call ended')
                self.line('NO CARRIER')

    # from ModemManager

    def handle(self, line):
        text = line.strip()
        if not text.upper().startswith('AT'):
            return
        body = text[2:]
        out = []
        try:
            if body[:1].upper() == 'D':
                out += self.dial(body[1:])
            else:
                for part in re.findall(r'(?:[^;"]|"[^"]*")+', body):
                    out += self.command(part)
        except AtError as e:
            self.line(e.text)
            return
        except IpcError as e:
            log('AT%s:' % re.split(r'[=?]', body)[0][:10], e)
            self.line('ERROR')
            return
        if out == ['> ']:
            self.write('\r\n> ')
            return
        for o in out:
            self.line(o)
        self.line('OK')

    def command(self, part):
        m = re.match(r'([A-Za-z&]\d*|\+[A-Za-z]+)(=\?|\?|=)?(.*)$', part.strip())
        if not m:
            return []
        name, op, arg = m.group(1).upper(), m.group(2) or '', m.group(3)
        if name[0] != '+':
            if name[0] == 'A':
                self.modem.ask(CALL_ANSWER, EXEC)
                return []
            if name[0] == 'H':
                return self.hangup()
            if name[0] in 'ZEVXSQ&I':
                return []
            raise AtError()
        f = getattr(self, 'at_' + name[1:].lower(), None)
        if not f:
            raise AtError()
        return f(op, arg)

    def hangup(self):
        try:
            self.modem.ask(CALL_RELEASE, EXEC)
        except IpcError:
            pass    # there was no call, ModemManager asks to see whether we know ATH
        return []

    def at_chup(self, op, arg):
        return self.hangup()

    def dial(self, arg):
        number = arg.rstrip(';').strip()
        if not arg.endswith(';') or not re.fullmatch(r'\+?[0-9*#]{1,40}', number):
            raise AtError()
        prefix = 0
        if number[0] == '+':
            number, prefix = number[1:], 0x11
        self.modem.ask(CALL_OUTGOING, EXEC,
                       struct.pack('<BBBBB86s', 0, 1, 0, len(number), prefix,
                                   number.encode()))
        return []

    def at_clcc(self, op, arg):
        if op == '=?':
            return []
        body = self.modem.ask(CALL_LIST)
        out, at = [], 1
        for n in range(body[0] if body else 0):
            _, kind, _, term, status, mpty, length, _ = struct.unpack_from('8B', body, at)
            number = body[at + 8:at + 8 + length].decode('ascii', 'replace')
            at += 8 + length
            out.append('+CLCC: %d,%d,%d,%d,%d,"%s",%d' %
                       (n + 1, term == 2, self.CLCC.get(status, 0), kind != 1,
                        mpty == 1, number, 145 if number.startswith('+') else 129))
        return out

    def at_vts(self, op, arg):
        tone = arg.strip('"')[:1]
        if op != '=' or tone not in '0123456789*#ABCD':
            raise AtError()
        self.modem.ask(CALL_BURST_DTMF, EXEC, bytes([1, 1]) + tone.encode())
        return []

    def at_clip(self, op, arg):
        return ['+CLIP: 1,1'] if op == '?' else []

    at_crc = at_ccwa = at_cssn = at_cmee = at_clip

    def at_cfun(self, op, arg):
        if op == '=?':
            return ['+CFUN: (0,1,4),(0)']
        if op == '?':
            return ['+CFUN: %d' % (1 if self.modem.slots[0].power == 2 else 4)]
        on = arg.split(',')[0] == '1'
        if (self.modem.slots[0].power == 2) != on:
            self.modem.radio(on)
        return []

    def at_cpin(self, op, arg):
        if op == '=':
            pin = arg.strip('"').encode()
            if not 4 <= len(pin) <= 8:
                raise AtError()
            self.modem.ask(SEC_PIN, SET, struct.pack('<BBB8s8s', 3, len(pin), 0, pin, b''))
            return []
        if op == '=?':
            return []
        status = self.modem.ask(SEC_PIN)
        if status[0] in (0, 0x82, 0x83):
            return ['+CPIN: READY']
        if status[0] == 3 and status[1] in (1, 2):
            return ['+CPIN: ' + ('SIM PIN' if status[1] == 1 else 'SIM PUK')]
        raise AtError('+CME ERROR: 10' if status[0] == 0x80 else '+CME ERROR: 14')

    def at_cgmi(self, op, arg):
        return ['Samsung'] if not op else []

    def at_cgmm(self, op, arg):
        return ['Shannon'] if not op else []

    def at_cgmr(self, op, arg):
        if op:
            return []
        body = self.modem.ask(MISC_VERSION, GET, b'\x01')
        return [body[1:33].split(b'\0')[0].decode('ascii', 'replace')]

    def at_cgsn(self, op, arg):
        if op:
            return []
        body = self.modem.ask(MISC_SN, GET, b'\x01')
        return [body[2:2 + body[1]].split(b'\0')[0].decode('ascii', 'replace')]

    def at_cimi(self, op, arg):
        if op:
            return []
        body = self.modem.ask(MISC_IMSI)
        return [body[1:1 + body[0]].split(b'\0')[0].decode('ascii', 'replace')]

    # Where the files MM reads live; the others are in the USIM application
    ROOT_FILES = (0x2fe2, 0x2f00, 0x2f05)

    def apdu(self, data):
        """One command to the SIM, returns the data and the status word"""
        body = self.modem.ask(SEC_APDU, GET, bytes([0, len(data)]) + data, result=True)
        if len(body) < 4 or len(body) != 2 + body[1]:
            raise IpcError('odd answer from the SIM')
        return body[2:-2], body[-2:]

    def at_crsm(self, op, arg):
        if op == '=?':
            return []
        v = [x.strip().strip('"') for x in arg.split(',')]
        cmd, fid, p1, p2, p3 = (int(x or 0) for x in (v + ['0'] * 5)[:5])
        # Reading only: nothing here has a reason to write to the SIM
        if cmd not in (0xb0, 0xb2):
            raise AtError()
        # On a channel of our own, so that the modem's selection stays as it is
        opened, sw = self.apdu(bytes.fromhex('0070000001'))
        if sw != b'\x90\x00' or not opened:
            raise AtError()
        ch = opened[0]
        try:
            path = struct.pack('>H', fid)
            if fid not in self.ROOT_FILES:
                sw = self.apdu(bytes([ch]) + bytes.fromhex('a4040407a0000000871002'))[1]
                path = b'\x7f\xff' + path
            if sw[0] in (0x90, 0x61):
                sw = self.apdu(bytes([ch, 0xa4, 8, 4, len(path)]) + path)[1]
            data = b''
            if sw[0] in (0x90, 0x61):
                data, sw = self.apdu(bytes([ch, cmd, p1, p2, p3]))
                if sw[0] == 0x6c:
                    data, sw = self.apdu(bytes([ch, cmd, p1, p2, sw[1]]))
        finally:
            self.apdu(bytes([0, 0x70, 0x80, ch, 0]))
        return ['+CRSM: %d,%d%s' % (sw[0], sw[1], ',"%s"' % data.hex().upper() if data else '')]

    def at_csim(self, op, arg):
        """Only the question how many tries a PIN or PUK has left"""
        m = re.fullmatch(r'10,"(00(20|2C)00[0-9A-F]{2}00)"', arg)
        if op != '=' or not m:
            raise AtError()
        data, sw = self.apdu(bytes.fromhex(m.group(1)))
        text = (data + sw).hex().upper()
        return ['+CSIM: %d,"%s"' % (len(text), text)]

    def at_csq(self, op, arg):
        if op == '=?':
            return ['+CSQ: (0-31,99),(99)']
        return ['+CSQ: %d,99' % (self.CSQ[min(self.modem.bars, 5)]
                                 if self.modem.slots[0].power == 2 else 99)]

    def at_creg(self, op, arg, domain=2, name='+CREG'):
        if op == '=?':
            return [name + ': (0,1,2)']
        if op == '=':
            self.creg[domain] = int(arg)
            return []
        self.modem.slots[0].send(NET_REGIST, GET, bytes([0xff, domain]))
        self.modem.pump(.2)
        return ['%s: %d,%s' % (name, self.creg[domain],
                               self.regist(domain, self.creg[domain] > 1))]

    def at_cgreg(self, op, arg):
        return self.at_creg(op, arg, 3, '+CGREG')

    def at_cops(self, op, arg):
        if op == '=?':
            raise AtError()     # a search takes minutes: not offered
        if op == '=':
            v = arg.split(',')
            if v[0] == '3' and len(v) > 1:
                self.cops_format = int(v[1])
            elif v[0] != '0':
                raise AtError()
            return []
        act, status = self.modem.registration.get(2, (0, 1))[:2]
        if self.REG.get(status) not in (1, 5):
            return ['+COPS: 0']
        body = self.modem.ask(NET_SERVING)
        plmn = body[3:9].decode('ascii', 'replace').rstrip('#\0 ')
        return ['+COPS: 0,%d,"%s",%d' % (self.cops_format, plmn, self.ACT.get(act, 2))]

    def at_cscs(self, op, arg):
        return {'=?': ['+CSCS: ("IRA")'], '?': ['+CSCS: "IRA"']}.get(op, [])

    def at_cmgf(self, op, arg):
        if op == '=' and arg != '0':
            raise AtError()
        return {'=?': ['+CMGF: (0)'], '?': ['+CMGF: 0']}.get(op, [])

    def at_cpms(self, op, arg):
        n = len(self.messages.all)
        if op == '=?':
            return ['+CPMS: ("ME"),("ME"),("ME")']
        if op == '?':
            return ['+CPMS: "ME",%d,200,"ME",%d,200,"ME",%d,200' % (n, n, n)]
        return ['+CPMS: %d,200,%d,200,%d,200' % (n, n, n)]

    def at_cnmi(self, op, arg):
        return ['+CNMI: (0-2),(0,1),(0),(0),(0)'] if op == '=?' else []

    def at_cmgl(self, op, arg):
        if op == '=?':
            return ['+CMGL: (0-4)']
        out = []
        for i, (read, pdu) in sorted(self.messages.all.items()):
            out.append('+CMGL: %d,%d,,%d\r\n%s' % (i, read, tpdu_length(pdu), pdu))
        return out

    def at_cmgr(self, op, arg):
        m = self.messages.all.get(int(arg or -1))
        if not m:
            raise AtError('+CMS ERROR: 321')
        return ['+CMGR: %d,,%d\r\n%s' % (m[0], tpdu_length(m[1]), m[1])]

    def at_cmgd(self, op, arg):
        if op == '=':
            self.messages.delete(int(arg.split(',')[0]))
        return []

    def at_csca(self, op, arg):
        if op != '?':
            raise AtError()
        center = self.center()
        digits = ''.join('%x%x' % (b & 15, b >> 4) for b in center[1:]).rstrip('f')
        return ['+CSCA: "%s%s",%d' % ('+' if center[0] == 0x91 else '', digits, center[0])]

    def center(self):
        body = self.modem.ask(SMS_CENTER)
        center = body[1:1 + body[0]]
        if len(center) < 2:
            raise AtError('+CMS ERROR: 330')
        return center

    def at_cmgs(self, op, arg):
        if op != '=':
            return []
        self.sms_wait = int(arg)
        return ['> ']

    def text(self, raw):
        """The PDU after AT+CMGS, ended by Ctrl-Z"""
        want, self.sms_wait = self.sms_wait, None
        try:
            pdu = bytes.fromhex(raw.strip())
            center, tpdu = pdu[1:1 + pdu[0]], pdu[1 + pdu[0]:]
            if len(tpdu) != want:
                raise ValueError
            center = center or self.center()
            body = bytes([len(center)]) + center + tpdu
            answer = self.modem.ask(SMS_SEND, EXEC, bytes([2, 2, 0, len(body)]) + body,
                                    timeout=60, result=True)
            ack, ref = struct.unpack_from('<xHB', answer)
            if ack:
                log('text refused: %04x' % ack)
                raise AtError('+CMS ERROR: 500')
        except AtError as e:
            self.line(e.text)
        except (IpcError, ValueError, IndexError, struct.error) as e:
            log('text not sent:', type(e).__name__, e if isinstance(e, IpcError) else '')
            self.line('+CMS ERROR: 500')
        else:
            log('text sent')
            self.line('+CMGS: %d' % ref)
            self.line('OK')


def announce():
    """Give ModemManager the socket.  It knows such ports from its own tests"""
    subprocess.run(['gdbus', 'call', '--' + os.environ.get('A51_BUS', 'system'),
                    '--dest', 'org.freedesktop.ModemManager1',
                    '--object-path', '/org/freedesktop/ModemManager1',
                    '--method', 'org.freedesktop.ModemManager1.Test.SetProfile',
                    'a51', 'generic', "['%s']" % SOCKET],
                   check=False, stdout=subprocess.DEVNULL)


def main():
    os.makedirs(os.path.dirname(SOCKET), mode=0o700, exist_ok=True)
    os.makedirs(STATE, mode=0o700, exist_ok=True)
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    modem = Modem()
    at = At(modem)
    try:
        modem.start()
        modem.pump(2)
        if os.path.exists(SOCKET):
            os.unlink(SOCKET)
        server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        server.bind(SOCKET)
        os.chmod(SOCKET, 0o600)
        server.listen(1)
        threading.Thread(target=announce, daemon=True).start()
        pending = ''
        while True:
            fds = modem.fds() + [server] + ([at.conn] if at.conn else [])
            ready = select.select(fds, [], [], 10)[0]
            if modem.state() != 'running':
                raise IpcError('the modem stopped')
            for fd in ready:
                if fd is server:
                    conn = server.accept()[0]
                    if at.conn:
                        at.conn.close()
                    at.conn, pending, at.sms_wait = conn, '', None
                elif fd is at.conn:
                    try:
                        data = fd.recv(4096)
                    except OSError:
                        data = b''
                    if not data:
                        fd.close()
                        at.conn = None
                        continue
                    pending += data.decode('latin1')
                    while True:
                        if at.sms_wait is not None:
                            m = re.search('[\x1a\x1b]', pending)
                            if not m:
                                break
                            raw, pending = pending[:m.start()], pending[m.end():]
                            if m.group() == '\x1b':
                                at.sms_wait = None
                                at.line('OK')
                            else:
                                at.text(raw)
                        elif '\r' in pending:
                            line, pending = pending.split('\r', 1)
                            at.handle(line)
                        else:
                            break
                else:
                    modem.read(fd)
    except IpcError as e:
        log(e)
        sys.exit(1)
    finally:
        modem.stop()


if __name__ == '__main__':
    main()
