import ssl, socket, http.client, tempfile, zipfile, pathlib, subprocess, sys, signal
with tempfile.TemporaryDirectory() as d:
    app=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else 'sessoes.py').resolve()
    p=subprocess.Popen([sys.executable,str(app),'--bind','127.0.0.1'],cwd=d,stdout=subprocess.PIPE,text=True)
    try:
        assert 'PRONTO' in p.stdout.readline()
        path=next(pathlib.Path(d).glob('Sessao-*.zip'))
        with zipfile.ZipFile(path) as z:
            base='switch/ReXGlue-Sessions/'
            expected={base+n for n in ('lab.txt','server.txt','lab.pem')}
            if app.suffix=='.pyz':
                with zipfile.ZipFile(app) as original:
                    expected.add(base+'ReXGlue-Sessions.nro')
                    assert z.read(base+'ReXGlue-Sessions.nro')==original.read('ReXGlue-Sessions.nro')
            assert set(z.namelist())==expected
            token=z.read(base+'lab.txt').decode().strip()
            ctx=ssl.create_default_context(cadata=z.read(base+'lab.pem').decode())
        ctx.maximum_version=ssl.TLSVersion.TLSv1_2
        def call(method,path,expected,auth=True):
            with socket.create_connection(('127.0.0.1',28617),timeout=5) as sock, ctx.wrap_socket(sock,server_hostname="sessions.test") as tls:
                extra='Authorization: Bearer '+token+'\r\n' if auth else ''
                tls.sendall((method+' '+path+' HTTP/1.0\r\nHost: sessions.test\r\n'+extra+'Content-Length: 0\r\nConnection: close\r\n\r\n').encode())
                response=http.client.HTTPResponse(tls)
                response.begin()
                assert response.status==expected,response.status
                print('PASS',method,expected)
                return response.read()
        route='/v1/sessions'
        call('POST',route,401,False)
        sid=call('POST',route,201).decode()
        assert len(sid)==32
        target=route+'/'+sid
        assert call('GET',target,200)==b'active'
        assert call('DELETE',target,204)==b''
        assert call('GET',target,404)==b'not found'
    finally:
        p.send_signal(signal.SIGINT)
        p.wait(timeout=5)
    assert not path.exists()
    print('PASS cleanup')
