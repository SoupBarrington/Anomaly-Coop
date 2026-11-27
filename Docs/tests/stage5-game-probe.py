"""Protocol 4 external client. Requires an actual loaded game host.
No local engine objects are mocked here. Echoes host appearance with an offset.
"""
import argparse, socket, struct, time

def frame(kind, body=b''):
    return struct.pack('<HH', len(body), kind)+body

def exact(s, n):
    b=b''
    while len(b)<n:
        chunk=s.recv(n-len(b))
        if not chunk: raise EOFError(f'EOF {len(b)}/{n}')
        b+=chunk
    return b

def receive(s, expected=None):
    n,kind=struct.unpack('<HH',exact(s,4))
    assert n<=8258, 'oversized frame'
    body=exact(s,n)
    if expected is not None: assert kind==expected, (kind,expected,body)
    return kind,body

def string(s):
    assert len(s)<256
    return bytes([len(s)])+s

def appearance(b):
    strings=[]; off=0
    for _ in range(5):
        n=b[off]; off+=1; strings.append(b[off:off+n]); off+=n
    return strings,b[off:]

def open_ids(level,port):
    s=socket.create_connection(('127.0.0.1',port),5); s.settimeout(15)
    s.sendall(frame(1,struct.pack('<H',4))+frame(2,struct.pack('<H',len(level))+level.encode()+bytes(8192)))
    _,b=receive(s,3); ids=struct.unpack('<7H',b)
    assert ids[4]==4 and len(set(ids[5:]))==2 and all(0<i<65535 for i in ids[5:])
    s.sendall(frame(9,b[10:14])); receive(s,9)
    _,a=receive(s,10)
    return s,ids,a

def echo_appearance(a,missing=False,unknown=False):
    fields,pose=appearance(a)
    if missing: fields[0]=b'coop_absent_actor_section'
    fields[4]=b'Stage5 probe'
    x,y,z,yaw,pitch=struct.unpack_from('<5f',pose)
    pose=struct.pack('<5f',x+2,y,z,yaw,pitch)+pose[20:]
    if unknown: pose=pose[:21]+string(b'coop_missing_clip')+string(b'')+string(b'')
    return b''.join(string(v) for v in fields)+pose,pose

def join(level,port,unknown=False):
    s,ids,a=open_ids(level,port)
    remote,pose=echo_appearance(a,unknown=unknown)
    s.sendall(frame(10,remote)); _,ready=receive(s,11)
    assert struct.unpack('<H',ready)[0]==ids[5]
    s.sendall(frame(11,struct.pack('<H',ids[6])))
    receive(s,5)
    return s,ids,pose

def leave(s):
    s.sendall(frame(7)); s.shutdown(socket.SHUT_WR)
    while True:
        try: receive(s)
        except EOFError: break
    s.close()

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('--level',default='l01_escape'); ap.add_argument('--port',type=int,default=5447)
    ap.add_argument('--hold',type=float,default=0); args=ap.parse_args()
    s,ids,pose=join(args.level,args.port)
    print('LIVE ids=',ids[5:],flush=True)
    end=time.monotonic()+max(args.hold,1)
    while time.monotonic()<end:
        s.sendall(frame(5,pose)); receive(s,5); time.sleep(.1)
    leave(s); print('PASS appearance, body handshake, bidirectional poses, Leave',flush=True)
    s,next_ids,pose=join(args.level,args.port,unknown=True)
    assert not set(ids[5:]) & set(next_ids[5:]), 'reused ids'
    s.sendall(frame(5,pose)*1000)
    receive(s,5); leave(s); print('PASS rejoin new ids, unknown animation, 1000 poses',flush=True)
    s,ids,a=open_ids(args.level,args.port)
    remote,_=echo_appearance(a,missing=True); s.sendall(frame(10,remote))
    _,reason=receive(s,4); assert reason==struct.pack('<H',4)
    s.shutdown(socket.SHUT_WR); s.close(); time.sleep(.2)
    print('PASS missing actor visual rejected',flush=True)
    s,ids,a=open_ids(args.level,args.port)
    remote,_=echo_appearance(a); s.sendall(frame(10,remote)); receive(s,11)
    s.sendall(frame(11,b'\0\0'))
    assert s.recv(1)==b''; s.close(); print('PASS invalid Ready rejected before body',flush=True)
    s,ids,pose=join(args.level,args.port)
    bad=struct.pack('<I',0x7fc00000)+pose[4:]; s.sendall(frame(5,bad))
    while True:
        try: receive(s)
        except EOFError: break
    s.close(); print('PASS NaN pose disconnect and body cleanup',flush=True)
    s,ids,pose=join(args.level,args.port); leave(s)
    print('PASS recovery after malformed peer',flush=True)
    s,ids,pose=join(args.level,args.port)
    s.sendall(frame(6)); receive(s,5)
    s.sendall(frame(6)+frame(5,pose)); receive(s,5)
    time.sleep(.3); leave(s)
    print('PASS remote death, duplicate Died, late Pose, survivor continues, Leave',flush=True)
    s,ids,pose=join(args.level,args.port); s.sendall(frame(6)); receive(s,5)
    s.close(); time.sleep(.3)
    s,ids,pose=join(args.level,args.port); leave(s)
    print('PASS dead peer EOF cleanup and fresh rejoin',flush=True)
    for version in (1,2,3):
        with socket.create_connection(('127.0.0.1',args.port),5) as s:
            s.settimeout(5); s.sendall(frame(1,struct.pack('<H',version)))
            _,reason=receive(s,4); assert reason==struct.pack('<H',1)
            s.shutdown(socket.SHUT_WR)
        time.sleep(.2)
    print('PASS old protocols 1, 2 and 3 rejected',flush=True)

if __name__=='__main__': main()
