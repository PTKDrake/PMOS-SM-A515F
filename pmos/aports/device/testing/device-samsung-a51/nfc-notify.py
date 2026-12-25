#!/usr/bin/python3 -I
# SPDX-License-Identifier: MIT
"""Show what an NFC tag says, in any desktop.

neard reads the tags; this polls for them while the session is unlocked, so
that NFC costs nothing with the screen off, and turns a tag into a notification.
A link is opened only when the user taps the notification.
"""
import sys
import time

import gi
gi.require_version('Gio', '2.0')
from gi.repository import Gio, GLib

NEARD = 'org.neard'
SCHEMES = ('http', 'https', 'mailto', 'tel', 'sms', 'geo')
LIMIT = 300
# a tag that lies on the phone is found again and again: say it once
SAME_TAG = 20       # seconds without it until it counts as new
REPOLL = 500        # ms
REPOLL_MAX = 10000


class Notifier:
    def __init__(self):
        self.system = Gio.bus_get_sync(Gio.BusType.SYSTEM)
        self.session = Gio.bus_get_sync(Gio.BusType.SESSION)
        self.adapter = None
        self.locked = True
        self.links = {}
        self.pending = {}
        self.retry = 0
        self.last_tag = None
        self.last_seen = 0
        self.known = False
        self.wait = REPOLL

        self.session.signal_subscribe(
            'org.freedesktop.Notifications', 'org.freedesktop.Notifications',
            'ActionInvoked', None, None, 0, self.on_action)
        self.session.signal_subscribe(
            'org.freedesktop.Notifications', 'org.freedesktop.Notifications',
            'NotificationClosed', None, None, 0,
            lambda *a: self.links.pop(a[5][0], None))
        self.session.signal_subscribe(
            None, 'org.gnome.ScreenSaver', 'ActiveChanged', None, None, 0,
            lambda *a: self.set_locked(a[5][0]))
        self.system.signal_subscribe(
            NEARD, 'org.freedesktop.DBus.ObjectManager', None, None, None, 0,
            self.on_object)
        Gio.bus_watch_name_on_connection(
            self.system, NEARD, 0, self.on_neard, self.on_neard_gone)
        Gio.bus_watch_name_on_connection(
            self.session, 'org.gnome.ScreenSaver', 0, self.on_screen, None)

    def call(self, path, iface, method, args=None):
        try:
            return self.system.call_sync(NEARD, path, iface, method, args,
                                         None, 0, 10000, None)
        except GLib.Error as err:
            print(f'{method}: {err.message}', file=sys.stderr, flush=True)
            return None

    # the session

    def on_screen(self, *_):
        try:
            reply = self.session.call_sync(
                'org.gnome.ScreenSaver', '/org/gnome/ScreenSaver',
                'org.gnome.ScreenSaver', 'GetActive', None, None, 0, 5000, None)
            self.set_locked(reply[0])
        except GLib.Error:
            self.set_locked(False)

    def set_locked(self, locked):
        self.locked = locked
        self.update()

    # the adapter

    def on_neard(self, *_):
        reply = self.call('/', 'org.freedesktop.DBus.ObjectManager',
                          'GetManagedObjects')
        for path, ifaces in (reply[0] if reply else {}).items():
            if 'org.neard.Adapter' in ifaces:
                self.adapter = path
        self.update()

    def on_neard_gone(self, *_):
        self.adapter = None

    def update(self):
        if self.retry:
            GLib.source_remove(self.retry)
            self.retry = 0
        if not self.adapter:
            return
        if self.locked:
            self.power(False)
        else:
            self.power(True)
            self.poll()

    def get(self, name):
        reply = self.call(self.adapter, 'org.freedesktop.DBus.Properties',
                          'Get', GLib.Variant('(ss)', ('org.neard.Adapter', name)))
        return reply[0] if reply else None

    def power(self, on):
        if self.get('Powered') == on:
            return
        if not on and self.get('Polling'):
            self.call(self.adapter, 'org.neard.Adapter', 'StopPollLoop')
        self.call(self.adapter, 'org.freedesktop.DBus.Properties', 'Set',
                  GLib.Variant('(ssv)', ('org.neard.Adapter', 'Powered',
                                         GLib.Variant('b', on))))

    def poll(self):
        self.retry = 0
        if self.adapter and not self.locked and not self.get('Polling'):
            self.call(self.adapter, 'org.neard.Adapter', 'StartPollLoop',
                      GLib.Variant('(s)', ('Initiator',)))
        return False

    # tags

    def on_object(self, _bus, _sender, _path, _iface, signal, args):
        path, ifaces = args.unpack()
        if signal == 'InterfacesAdded':
            if 'org.neard.Adapter' in ifaces:
                self.adapter = path
                self.update()
            elif 'org.neard.Tag' in ifaces:
                tag = ifaces['org.neard.Tag']
                now = time.monotonic()
                uid = bytes(tag.get('Uid', b'')) or None
                self.known = (uid is not None and uid == self.last_tag and
                              now - self.last_seen < SAME_TAG)
                self.last_tag, self.last_seen = uid, now
                self.wait = min(self.wait * 2, REPOLL_MAX) if self.known \
                    else REPOLL
                if self.known:
                    return
                # the records follow; a tag without any gets a word too
                self.pending[path] = GLib.timeout_add(
                    1500, self.empty_tag, path, tag)
            elif 'org.neard.Record' in ifaces:
                tag = path.rsplit('/', 1)[0]
                if tag in self.pending:
                    GLib.source_remove(self.pending.pop(tag))
                if not self.known:
                    self.show_record(ifaces['org.neard.Record'])
        elif signal == 'InterfacesRemoved':
            if 'org.neard.Adapter' in ifaces:
                self.adapter = None
            elif 'org.neard.Tag' in ifaces:
                if path in self.pending:
                    GLib.source_remove(self.pending.pop(path))
                self.last_seen = time.monotonic()
                # neard stops polling when it finds a tag
                if not self.retry:
                    self.retry = GLib.timeout_add(self.wait, self.poll)

    def empty_tag(self, path, tag):
        self.pending.pop(path, None)
        kind = tag.get('Protocol') or tag.get('Type') or 'unknown'
        self.notify('NFC card', f'Type {kind}, nothing readable on it')
        return False

    def show_record(self, record):
        kind = record.get('Type', '')
        if record.get('URI'):
            self.notify('NFC tag: link', record['URI'], record['URI'])
        elif record.get('Representation'):
            self.notify('NFC tag: text', record['Representation'])
        elif kind == 'WiFi':
            self.notify('NFC tag: Wi-Fi', record.get('SSID', ''))
        elif kind != 'SmartPoster':     # its link and title come by themselves
            self.notify('NFC tag', kind or record.get('MIMEType', ''))

    def notify(self, title, body, link=None):
        # what a tag says is not to be trusted: no markup, no odd schemes
        if len(body) > LIMIT:
            body = body[:LIMIT] + '…'
        actions = []
        if link and link.split(':', 1)[0].lower() in SCHEMES:
            actions = ['default', 'Open', 'open', 'Open']
        try:
            reply = self.session.call_sync(
                'org.freedesktop.Notifications', '/org/freedesktop/Notifications',
                'org.freedesktop.Notifications', 'Notify',
                GLib.Variant('(susssasa{sv}i)', (
                    'NFC', 0, 'nfc-symbolic', title,
                    GLib.markup_escape_text(body), actions, {}, -1)),
                None, 0, 5000, None)
        except GLib.Error as err:
            print(f'Notify: {err.message}', file=sys.stderr, flush=True)
            return
        if actions:
            self.links[reply[0]] = link

    def on_action(self, _bus, _sender, _path, _iface, _signal, args):
        link = self.links.pop(args[0], None)
        if link and args[1] in ('default', 'open'):
            try:
                Gio.AppInfo.launch_default_for_uri(link, None)
            except GLib.Error as err:
                print(f'Open: {err.message}', file=sys.stderr, flush=True)


Notifier()
GLib.MainLoop().run()
