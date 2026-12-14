import socketserver,socket,ssl,threading,subprocess,tempfile,pathlib,os,stat,collections
from contextlib import contextmanager
scratch=tempfile.TemporaryDirectory(); root=pathlib.Path(scratch.name); data=root/'server'; data.mkdir(); out=root/'out'; out.mkdir(); (data/'deep').mkdir(); (data/'deep'/'dir').mkdir(); (data/'deep'/'empty').mkdir(); (data/'deep'/'dir'/'.hidden').write_bytes(b'hidden');
for i in range(24): (data/'deep'/'dir'/f'f {i:02}.txt').write_bytes((str(i)*10).encode())
(data/'deep'/'other').mkdir()
for i in range(24): (data/'deep'/'other'/f'g {i:02}.txt').write_bytes(bytes([i])*31)
cert=root/'cert.pem'; key=root/'key.pem'; subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-keyout',str(key),'-out',str(cert),'-days','1','-nodes','-subj','/CN=localhost'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(cert,key)
counts=collections.Counter(); lock=threading.Lock()
class Handler(socketserver.BaseRequestHandler):
 def handle(self):
  conn=self.request; conn.settimeout(4); cwd=data; passive=None; prot=False; tls=False; buf=b''
  with lock: counts['CONNECT']+=1
  def send(msg): conn.sendall((msg+'\r\n').encode())
  def path(x):
   p=(data/x.lstrip('/') if x.startswith('/') else cwd/x).resolve(); assert p.is_relative_to(data); return p
  def xfer(payload=None, dest=None):
   nonlocal passive
   if not passive: send('425 no passive'); return
   send('150 opening data'); d,_=passive.accept(); passive.close(); passive=None; d.settimeout(3)
   if prot: d=ctx.wrap_socket(d,server_side=True)
   try:
    if dest is not None:
     with open(dest,'wb') as f:
      while (b:=d.recv(65536)): f.write(b)
    else: d.sendall(payload)
    if prot:
     try: d.unwrap()
     except (OSError,ssl.SSLError): pass
   finally: d.close()
   send('226 done')
  try:
   send('220 test ready')
   while True:
    while b'\n' not in buf:
     b=conn.recv(4096)
     if not b: return
     buf+=b
    raw,buf=buf.split(b'\n',1); line=raw.decode().strip('\r'); cmd,_,arg=line.partition(' '); cmd=cmd.upper()
    with lock: counts[cmd]+=1
    if cmd=='AUTH': send('234 TLS'); conn=ctx.wrap_socket(conn,server_side=True); tls=True
    elif cmd=='PBSZ': send('200 PBSZ')
    elif cmd=='PROT': prot=arg=='P'; send('200 PROT')
    elif cmd=='USER': send('331 pass')
    elif cmd=='PASS': send('230 logged in')
    elif cmd=='PWD': send('257 "/'+str(cwd.relative_to(data)).replace('.','',1) +'"')
    elif cmd=='SYST': send('215 UNIX Type: L8')
    elif cmd=='FEAT': send('211 End')
    elif cmd=='CWD':
     p=path(arg)
     if p.is_dir(): cwd=p; send('250 cwd')
     else: send('550 no dir')
    elif cmd=='TYPE': send('200 type')
    elif cmd in ('EPSV','PASV'):
     if passive: passive.close()
     passive=socket.socket(); passive.bind(('127.0.0.1',0)); passive.listen(1); passive.settimeout(3); port=passive.getsockname()[1]
     send(f'229 Entering Extended Passive Mode (|||{port}|)' if cmd=='EPSV' else f'227 Entering Passive Mode (127,0,0,1,{port//256},{port%256})')
    elif cmd=='SIZE':
     p=path(arg); send(f'213 {p.stat().st_size}' if p.is_file() else '550 missing')
    elif cmd=='RETR':
     p=path(arg)
     if p.is_file(): xfer(p.read_bytes())
     else: send('550 missing')
    elif cmd=='STOR': xfer(dest=path(arg))
    elif cmd in ('LIST','NLST','MLSD'):
     files=sorted(cwd.iterdir()); lines=[]
     if cmd=='NLST' and not files: send('550 empty'); continue
     for p in files:
      if p.name.startswith('.') and '-a' not in arg: continue
      if cmd=='NLST': lines.append(p.name)
      elif cmd=='MLSD': lines.append(f'type={"dir" if p.is_dir() else "file"}; {p.name}')
      else: lines.append(f'{stat.filemode(p.stat().st_mode)} 1 test test {p.stat().st_size} Dec 12 12:00 {p.name}')
     xfer(('\r\n'.join(lines)+ ('\r\n' if lines else '')).encode())
    elif cmd=='DELE':
     p=path(arg)
     if p.is_file(): p.unlink(); send('250 deleted')
     else: send('550 missing')
    elif cmd=='MKD': path(arg).mkdir(); send('257 made')
    elif cmd=='RMD': path(arg).rmdir(); send('250 removed')
    elif cmd=='SITE':
     op,mode,p=arg.split(' ',2)
     if op!='CHMOD' or not path(p).exists(): send('550 no target')
     else: path(p).chmod(int(mode,8)); send('200 chmod')
    elif cmd=='QUIT': send('221 bye'); return
    elif cmd=='NOOP': send('200 ok')
    else: send('502 unsupported')
  except (OSError,ssl.SSLError,AssertionError): return
  finally:
   if passive: passive.close()
   conn.close()
class Server(socketserver.ThreadingTCPServer): allow_reuse_address=True; daemon_threads=True
srv=Server(('127.0.0.1',0),Handler); threading.Thread(target=srv.serve_forever,daemon=True).start(); base=f'ftp://127.0.0.1:{srv.server_address[1]}'
from urllib.parse import quote
for tls in (False,True):
 auth=['--ftp-pasv','--connect-timeout','2','--max-time','10','-u','test:test']+(['--ssl-reqd','-k'] if tls else [])
 def run(args): return subprocess.run(['curl','-q','-s','-S','--globoff']+args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=30)
 def segment(i,args): return ['--globoff','--write-out',f'%{{stderr}}\\nFTPCLIENT_STATUS_{i}:%{{exitcode}}\\n']+args
 def batch(jobs):
  args=[]
  for i,j in enumerate(jobs): args+= (['--next'] if i else [])+segment(i,j)
  return run(args)
 def check(p,n):
  assert all(f'FTPCLIENT_STATUS_{i}:0'.encode() in p.stdout.splitlines() for i in range(n)),(p.returncode,p.stdout,p.stderr)
 c=counts['CONNECT']; p=batch([['--ftp-method','singlecwd','-o',str(out/'list'),'--request','LIST -a']+auth+[base+'/deep/dir/'],['--ftp-method','singlecwd','-o',str(out/'names'),'--list-only','--request','NLST -a']+auth+[base+'/deep/dir/']]); check(p,2); assert b'.hidden' in (out/'names').read_bytes() and b'f 23.txt' in (out/'list').read_bytes(); assert counts['CONNECT']-c==1,counts
 print('FTPS' if tls else 'FTP','paired LIST/NLST: 2 successful, 1 control connection',flush=True)
 # Group two independent directory pairs in one curl process; never mix output files.
 c=counts['CONNECT']; jobs=[]
 for folder in ('dir','other'):
  for verb in ('LIST','NLST'):
   jobs.append(['--ftp-method','singlecwd','-o',str(out/(folder+verb))]+(['--list-only'] if verb=='NLST' else [])+['--request',verb+' -a']+auth+[base+'/deep/'+folder+'/'])
 p=batch(jobs);check(p,4);assert counts['CONNECT']-c==1
 assert b'f 23.txt' in (out/'dirNLST').read_bytes() and b'g 23.txt' in (out/'otherNLST').read_bytes()
 assert b'g 23.txt' not in (out/'dirLIST').read_bytes() and b'f 23.txt' not in (out/'otherLIST').read_bytes()
 print('Grouped sibling LIST/NLST: 4 successful, isolated results, 1 control connection',flush=True)
 c=counts['CONNECT']; p=run(['--fail-early','--ftp-method','singlecwd','--write-out','%{stderr}\\nFTPCLIENT_STATUS_%{urlnum}:%{exitcode}\\n']+auth+sum((['--url',base+'/deep/dir/'+quote(f'f {i:02}.txt'),'-o',str(out/f'd{i}')] for i in range(24)),[])); check(p,24); assert counts['CONNECT']-c==1; assert all((out/f'd{i}').read_bytes()==(data/'deep'/'dir'/f'f {i:02}.txt').read_bytes() for i in range(24)); print('24 sequential RETR: byte-for-byte, 1 control connection',flush=True)
 paths=[(f'deep/dir/f {i:02}.txt' if i%2==0 else f'deep/other/g {i:02}.txt') for i in range(24)]
 c=counts['CONNECT']; p=run(['--fail-early','--ftp-method','singlecwd','--write-out','%{stderr}\\nFTPCLIENT_STATUS_%{urlnum}:%{exitcode}\\n']+auth+sum((['--url',base+'/'+quote(name),'-o',str(out/f'cross{i}')] for i,name in enumerate(paths)),[])); check(p,24); assert counts['CONNECT']-c==1; assert all((out/f'cross{i}').read_bytes()==(data/name).read_bytes() for i,name in enumerate(paths)); print('24 cross-directory RETR: byte-for-byte, 1 control connection',flush=True)
 # test missing transfer results, not treated as success
 p=run(['--fail-early','--ftp-method','singlecwd','--write-out','%{stderr}\\nFTPCLIENT_STATUS_%{urlnum}:%{exitcode}\\n']+auth+['--url',base+'/deep/dir/f%2000.txt','-o',str(out/'good'),'--url',base+'/deep/dir/missing','-o',str(out/'bad'),'--url',base+'/deep/dir/f%2001.txt','-o',str(out/'notattempted')]); assert b'FTPCLIENT_STATUS_0:0' in p.stdout and b'FTPCLIENT_STATUS_1:0' not in p.stdout and b'FTPCLIENT_STATUS_2:0' not in p.stdout
 # upload/delete preserve independent statuses, no mutation retry
 (data/'upload').mkdir(exist_ok=True); local=out/'source'; local.write_bytes(b'hello'); (data/'upload'/'u0').write_bytes(b'old'); (data/'upload'/'u0').chmod(0o600)
 p=batch([['-T',str(local),'-o',os.devnull]+auth+[base+f'/upload/u{i}'] for i in range(24)]); check(p,24); assert all((data/'upload'/f'u{i}').read_bytes()==b'hello' for i in range(24)); assert stat.S_IMODE((data/'upload'/'u0').stat().st_mode)==0o600; print('24 STOR: successful, existing mode 600 unchanged',flush=True)
 # CHMOD-only batches use the same --head, --quote and --next pattern as RemoteModeJob.
 c=counts['CONNECT']; listed=sum(counts[k] for k in ('LIST','NLST','MLSD'))
 p=batch([['--head','-Q',f'SITE CHMOD 640 upload/u{i}']+auth+[base+'/'] for i in range(24)])
 check(p,24); assert counts['CONNECT']-c==1,counts
 assert all(stat.S_IMODE((data/'upload'/f'u{i}').stat().st_mode)==0o640 for i in range(24))
 p=batch([['--head','-Q',f'SITE CHMOD {m} upload/{name}']+auth+[base+'/'] for name,m in [('u0','600'),('missing','600'),('u1','644')]])
 assert b'FTPCLIENT_STATUS_0:0' in p.stdout and b'FTPCLIENT_STATUS_1:21' in p.stdout and b'FTPCLIENT_STATUS_2:0' in p.stdout,p.stdout
 assert stat.S_IMODE((data/'upload'/'u0').stat().st_mode)==0o600 and stat.S_IMODE((data/'upload'/'u1').stat().st_mode)==0o644
 assert sum(counts[k] for k in ('LIST','NLST','MLSD'))==listed
 print('24 CHMOD: one control connection; failure isolated, no LIST/NLST/MLSD',flush=True)
 p=batch([['--head','--ftp-method','nocwd','-o',os.devnull,'-Q',f'DELE upload/u{i}']+auth+[base+'/'] for i in range(24)]); check(p,24); assert not list((data/'upload').iterdir()); print('24 DELE: successful',flush=True)
 p=batch([['--ftp-method','singlecwd','-o',str(out/'emptylist'),'--request','LIST -a']+auth+[base+'/deep/empty/'],['--ftp-method','singlecwd','-o',str(out/'emptynames'),'--list-only','--request','NLST -a']+auth+[base+'/deep/empty/']]); assert b'FTPCLIENT_STATUS_0:0' in p.stdout and b'FTPCLIENT_STATUS_1:0' not in p.stdout and (out/'emptylist').read_bytes()==b''; print('empty LIST success / NLST failure separated',flush=True)
srv.shutdown(); srv.server_close(); scratch.cleanup()
