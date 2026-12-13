import ctypes as C, ctypes.util, socket, threading, subprocess, tempfile, pathlib, hashlib, base64, os, struct, stat, time, collections, traceback
lib=C.CDLL(ctypes.util.find_library('ssh'))
P=C.c_void_p; I=C.c_int; S=C.c_char_p; U=C.c_uint32

def fn(name,res,args):
 f=getattr(lib,name); f.restype=res; f.argtypes=args; return f
for name,res,args in [
 ('ssh_init',I,[]),('ssh_bind_new',P,[]),('ssh_bind_options_set',I,[P,I,P]),('ssh_bind_accept_fd',I,[P,P,I]),('ssh_bind_free',None,[P]),('ssh_new',P,[]),('ssh_free',None,[P]),('ssh_handle_key_exchange',I,[P]),('ssh_get_error',S,[P]),('ssh_message_get',P,[P]),('ssh_message_type',I,[P]),('ssh_message_subtype',I,[P]),('ssh_message_free',None,[P]),('ssh_message_auth_user',S,[P]),('ssh_message_auth_password',S,[P]),('ssh_message_auth_pubkey',P,[P]),('ssh_message_auth_publickey_state',I,[P]),('ssh_message_auth_set_methods',I,[P,I]),('ssh_message_auth_reply_success',I,[P,I]),('ssh_message_auth_reply_pk_ok_simple',I,[P]),('ssh_message_reply_default',I,[P]),('ssh_message_service_reply_success',I,[P]),('ssh_message_channel_request_open_reply_accept',P,[P]),('ssh_message_channel_request_subsystem',S,[P]),('ssh_message_channel_request_reply_success',I,[P]),('ssh_channel_read',I,[P,P,U,I]),('ssh_channel_write',I,[P,P,U]),('ssh_channel_free',None,[P]),('ssh_channel_close',I,[P]),('ssh_disconnect',None,[P]),('ssh_pki_import_privkey_file',I,[S,S,P,P,C.POINTER(P)]),('ssh_pki_export_pubkey_base64',I,[P,C.POINTER(P)]),('ssh_key_free',None,[P]),('ssh_key_cmp',I,[P,P,I]),('ssh_string_free_char',None,[P])]:
 globals()[name]=fn(name,res,args)
ssh_init()

def key_import(path,passphrase=None):
 key=P(); assert ssh_pki_import_privkey_file(os.fsencode(path),passphrase,None,None,C.byref(key))==0
 return key

def key_fingerprint(key):
 s=P(); assert ssh_pki_export_pubkey_base64(key,C.byref(s))==0
 b=C.string_at(s); ssh_string_free_char(s)
 return base64.b64encode(hashlib.sha256(base64.b64decode(b)).digest()).decode()

def u(n): return struct.pack('>I',n)
def q(n): return struct.pack('>Q',n)
def st(b):
 if isinstance(b,str):b=b.encode()
 return u(len(b))+b
class Reader:
 def __init__(self,b):self.b=b;self.i=0
 def take(self,n):
  b=self.b[self.i:self.i+n];self.i+=n
  if len(b)!=n:raise ValueError('truncated packet')
  return b
 def u(self):return struct.unpack('>I',self.take(4))[0]
 def q(self):return struct.unpack('>Q',self.take(8))[0]
 def st(self):return self.take(self.u())

def attrs(path):
 a=path.lstat();return u(15)+q(a.st_size)+u(a.st_uid)+u(a.st_gid)+u(a.st_mode)+u(int(a.st_atime))+u(int(a.st_mtime))
class Server:
 def __init__(self,base):
  self.base=pathlib.Path(base);self.root=self.base/'root';self.root.mkdir();self.counts=collections.Counter();self.errors=[]
  self.host=self.base/'host.pem';self.client=self.base/'client.pem'
  for p in (self.host,self.client):subprocess.run(['openssl','genrsa','-traditional','-out',str(p),'2048'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
  self.hostkey=key_import(self.host);self.clientkey=key_import(self.client);self.pin=key_fingerprint(self.hostkey)
  self.b=ssh_bind_new();assert self.b
  assert ssh_bind_options_set(self.b,5,C.c_char_p(os.fsencode(self.host)))==0,ssh_get_error(self.b)
  self.sock=socket.socket();self.sock.bind(('127.0.0.1',0));self.sock.listen();self.sock.settimeout(.2)
  self.port=self.sock.getsockname()[1];self.stop=False
  self.thread=threading.Thread(target=self.loop,daemon=True);self.thread.start()
 def loop(self):
  while not self.stop:
   try:c,_=self.sock.accept()
   except socket.timeout:continue
   except OSError:return
   fd=c.detach();threading.Thread(target=self.handle,args=(fd,),daemon=True).start()
 def handle(self,fd):
  s=ssh_new();channel=None
  try:
   assert ssh_bind_accept_fd(self.b,s,fd)==0,ssh_get_error(self.b)
   if ssh_handle_key_exchange(s)!=0:return
   authed=False
   while True:
    m=ssh_message_get(s)
    if not m:return
    try:
     typ,sub=ssh_message_type(m),ssh_message_subtype(m)
     if typ==4: ssh_message_service_reply_success(m)
     elif typ==1:
      user=ssh_message_auth_user(m)
      if user==b'test' and sub==2 and ssh_message_auth_password(m)==b'testpass':
       ssh_message_auth_reply_success(m,0);authed=True;self.counts['password']+=1
      elif user==b'test' and sub==4 and ssh_key_cmp(ssh_message_auth_pubkey(m),self.clientkey,0)==0:
       state=ssh_message_auth_publickey_state(m)
       if state==0:ssh_message_auth_reply_pk_ok_simple(m)
       elif state==1:ssh_message_auth_reply_success(m,0);authed=True;self.counts['key']+=1
       else:ssh_message_reply_default(m)
      else:ssh_message_auth_set_methods(m,2|4);ssh_message_reply_default(m)
     elif typ==2 and authed and not channel:channel=ssh_message_channel_request_open_reply_accept(m)
     elif typ==3 and channel and ssh_message_channel_request_subsystem(m)==b'sftp':
      ssh_message_channel_request_reply_success(m);break
     else:ssh_message_reply_default(m)
    finally:ssh_message_free(m)
   self.sftp(channel)
  except Exception as e:self.errors.append(repr(e));traceback.print_exc()
  finally:
   if channel:ssh_channel_close(channel);ssh_channel_free(channel)
   ssh_disconnect(s);ssh_free(s)
 def sftp(self,ch):
  def read(n):
   out=b''
   while len(out)<n:
    b=C.create_string_buffer(n-len(out));count=ssh_channel_read(ch,b,len(b),0)
    if count<=0:raise EOFError
    out+=b.raw[:count]
   return out
  def send(t,b):
   packet=bytes([t])+b;data=u(len(packet))+packet
   while data:
    n=ssh_channel_write(ch,data,len(data));assert n>0;data=data[n:]
  def path(b):
   p=(self.root/b.decode().lstrip('/')).resolve()
   if not p.is_relative_to(self.root):raise PermissionError
   return p
  def name_record(p,n):
   a=p.lstat();long=f'{stat.filemode(a.st_mode)} 1 test test {a.st_size} Dec 13 12:00 {n}'
   return st(n)+st(long)+attrs(p)
  def setattrs(p,r):
   flags=r.u()
   if flags&1:os.truncate(p,r.q())
   if flags&2:r.u();r.u()
   if flags&4:os.chmod(p,r.u()&0o7777)
   if flags&8:os.utime(p,(r.u(),r.u()))
  handles={};nextid=0
  try:
   while True:
    n=struct.unpack('>I',read(4))[0];assert 0<n<2**22;packet=read(n);t=packet[0];r=Reader(packet[1:]);self.counts[t]+=1
    if t==1:assert r.u()>=3;send(2,u(3));continue
    id=r.u()
    def status(code,msg=''):send(101,u(id)+u(code)+st(msg)+st(''))
    def handle(value):
     nonlocal nextid
     nextid+=1;h=str(nextid).encode();handles[h]=value;send(102,u(id)+st(h))
    try:
     if t==16: # REALPATH
      p=path(r.st());remote='/'+str(p.relative_to(self.root));remote='/' if remote=='/.' else remote
      send(104,u(id)+u(1)+name_record(p,remote))
     elif t in (7,17):send(105,u(id)+attrs(path(r.st())))
     elif t==8:send(105,u(id)+attrs(handles[r.st()][1]))
     elif t==11:
      p=path(r.st());handle(['dir',p,iter(sorted(p.iterdir()))])
     elif t==12:
      h=handles[r.st()];entries=list(h[2]);send(104,u(id)+u(len(entries))+b''.join(name_record(p,p.name) for p in entries)) if entries else status(1,'EOF')
     elif t==3:
      p=path(r.st());flags=r.u();r.u();f=os.O_RDWR if flags&2 else os.O_RDONLY
      if flags&8:f|=os.O_CREAT
      if flags&16:f|=os.O_TRUNC
      if flags&32:f|=os.O_EXCL
      if flags&4:f|=os.O_APPEND
      fd=os.open(p,f,0o644);handle(['file',p,fd])
     elif t==4:
      h=handles.pop(r.st());
      if h[0]=='file':os.close(h[2])
      status(0)
     elif t==5:
      h=handles[r.st()];off=r.q();size=r.u();b=os.pread(h[2],size,off);send(103,u(id)+st(b)) if b else status(1,'EOF')
     elif t==6:
      h=handles[r.st()];off=r.q();b=r.st();assert os.pwrite(h[2],b,off)==len(b);status(0)
     elif t==9:setattrs(path(r.st()),r);status(0)
     elif t==10:setattrs(handles[r.st()][1],r);status(0)
     elif t==13:path(r.st()).unlink();status(0)
     elif t==14:path(r.st()).mkdir();status(0)
     elif t==15:path(r.st()).rmdir();status(0)
     else:status(8,'unsupported')
    except FileNotFoundError:status(2,'not found')
    except PermissionError:status(3,'permission denied')
    except OSError as e:status(4,str(e))
  except EOFError:pass
  finally:
   for h in handles.values():
    if h[0]=='file':os.close(h[2])
 def close(self):
  self.stop=True;self.sock.close();self.thread.join(1);ssh_bind_free(self.b);ssh_key_free(self.hostkey);ssh_key_free(self.clientkey)
