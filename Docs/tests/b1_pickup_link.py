"""Loopback test link. Only complete pickup frames are delayed, repeated or lost."""
import contextlib
import select
import socket
import struct
import threading


class PickupLink:
    def __init__(self, observe_host=None):
        self.observe_host = observe_host
        self.listener = socket.socket()
        self.listener.bind(("127.0.0.1", 0))
        self.listener.listen()
        self.listener.settimeout(.2)
        self.port = self.listener.getsockname()[1]
        self.stop = threading.Event()
        self.seen = threading.Event()
        self.release = threading.Event()
        self.mode = None
        self.failure = None
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def arm(self, mode):
        self.seen.clear()
        self.release.clear()
        self.mode = mode

    def run(self):
        try:
            while not self.stop.is_set():
                try:
                    client, _ = self.listener.accept()
                except socket.timeout:
                    continue
                with client, socket.create_connection(("127.0.0.1",5447)) as host:
                    host.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
                    client.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
                    self.session(client, host)
        except OSError as exc:
            if not self.stop.is_set():
                self.failure = exc

    def session(self, client, host):
        buffers = {client:bytearray(), host:bytearray()}
        held = None
        try:
            while not self.stop.is_set():
                if held and self.release.is_set():
                    host.sendall(held)
                    held = None
                for src in select.select(list(buffers),[],[],.04)[0]:
                    data = src.recv(65536)
                    if not data:
                        return
                    dest = host if src is client else client
                    buf = buffers[src]
                    buf.extend(data)
                    while len(buf)>=4:
                        size,kind=struct.unpack_from("<HH",buf)
                        if len(buf)<size+4:
                            break
                        frame=bytes(buf[:size+4])
                        del buf[:size+4]
                        if src is host and self.observe_host is not None:
                            self.observe_host(kind,frame[4:])
                        if src is host and kind==15 and self.mode=="hold_snapshot":
                            self.mode=None
                            self.seen.set()
                            if not self.release.wait(15):
                                raise TimeoutError("snapshot test did not release the manifest")
                        if kind==38 and size>=37:
                            op=frame[4]
                            if src is host and op==2 and size==37 and self.mode=="observe_empty_harvest":
                                self.mode=None
                                self.seen.set()
                            if src is client and op==1 and self.mode=="repeat_harvest":
                                dest.sendall(frame)
                                self.mode=None
                                self.seen.set()
                            if ((src is host and op==4 and self.mode=="lose_harvest") or
                                (src is client and op==6 and self.mode=="lose_harvest_ack")):
                                self.mode=None
                                self.seen.set()
                                return
                        if kind==36 and 80<=size<=8081:
                            phase=frame[4]
                            if src is client and ((phase==3 and self.mode=="hold_withdraw") or
                                                  (phase==0 and self.mode=="hold_intent")):
                                held=frame
                                self.mode=None
                                self.seen.set()
                                continue
                            if src is client and phase==3 and self.mode=="repeat_withdraw":
                                dest.sendall(frame)
                                self.mode=None
                                self.seen.set()
                            if ((src is client and phase==3 and self.mode=="lose_withdraw") or
                                (src is host and phase==5 and self.mode=="lose_commit")):
                                self.mode=None
                                self.seen.set()
                                return
                        if src is client and kind==30 and self.mode=="hold_request":
                            held=frame
                            self.mode=None
                            self.seen.set()
                            continue
                        if src is client and ((kind==30 and self.mode=="repeat_request") or
                                              (kind==34 and self.mode=="repeat_shot")):
                            dest.sendall(frame)
                            self.mode=None
                            self.seen.set()
                        if ((src is host and kind==31 and self.mode=="lose_result") or
                            (src is client and kind==32 and self.mode=="lose_ack")):
                            self.mode=None
                            self.seen.set()
                            return
                        dest.sendall(frame)
        except (ConnectionResetError,ConnectionAbortedError,BrokenPipeError):
            return

    def close(self):
        self.stop.set()
        self.thread.join(3)
        with contextlib.suppress(OSError):
            self.listener.close()
        if self.failure:
            raise self.failure
