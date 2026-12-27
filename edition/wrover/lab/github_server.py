"""Local GitHub release fixture for ESP-EMU in an isolated Linux namespace.

Generate a throwaway CA and leaf once outside the checkout with Python and
cryptography. Do not install the CA on a host. Only the local ESP-EMU build
should trust it. The CA private key is never written to disk.
"""
import argparse
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from ipaddress import ip_address
import os
from pathlib import Path
import re
from socketserver import TCPServer
import ssl
import threading


HOST, PORT = '10.89.0.1', 8443
BASE = '/RASPIAUDIO/MuseRadio-DEMO/releases/download/'
BOARDS = '(?:muse-luxe|mangacast-wrover|muse-proto)'
RELEASE = re.compile(re.escape(BASE) + rf'(?:wrover-updates/{BOARDS}\.ota|wrover-b([1-9][0-9]{{1,5}})/{BOARDS}\.bin)')
ASSET = re.compile(rf'/assets/({BOARDS}\.(?:ota|bin))\?sig=x{{900}}')


def generate(directory):
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

    def name(cn):
        return x509.Name([x509.NameAttribute(NameOID.ORGANIZATION_NAME, 'Isolated ESP-EMU fixture'),
                          x509.NameAttribute(NameOID.COMMON_NAME, cn)])

    issuer = name('RaspiAudio ESP-EMU test CA')
    ca_key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)

    def certificate(subject, pubkey, ca):
        return (x509.CertificateBuilder().subject_name(subject).issuer_name(issuer)
                .public_key(pubkey).serial_number(x509.random_serial_number())
                .not_valid_before(datetime(2024, 1, 1, tzinfo=timezone.utc))
                .not_valid_after(datetime(2035, 1, 1, tzinfo=timezone.utc))
                .add_extension(x509.BasicConstraints(ca, 0 if ca else None), critical=True)
                .add_extension(x509.KeyUsage(not ca, False, not ca, False, False, ca, ca, False, False),
                               critical=True)
                .add_extension(x509.SubjectKeyIdentifier.from_public_key(pubkey), critical=False)
                .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(ca_key.public_key()),
                               critical=False))

    ca = certificate(issuer, ca_key.public_key(), True).sign(ca_key, hashes.SHA256())
    leaf = (certificate(name('github.com'), key.public_key(), False)
            .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), critical=False)
            .add_extension(x509.SubjectAlternativeName([x509.DNSName('github.com'),
                                                        x509.IPAddress(ip_address(HOST))]), critical=False)
            .sign(ca_key, hashes.SHA256()))
    dest = Path(directory).resolve()
    if Path(__file__).resolve().parents[3] in dest.parents:
        raise ValueError('Keep test keys outside the firmware checkout.')
    dest.mkdir(parents=True, mode=0o700, exist_ok=False)
    pem = serialization.Encoding.PEM
    with os.fdopen(os.open(dest/'server.key', os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), 'wb') as f:
        f.write(key.private_bytes(pem, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    (dest/'ca.pem').write_bytes(ca.public_bytes(pem))
    (dest/'server.pem').write_bytes(leaf.public_bytes(pem))


class _Download(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, fmt, *args):
        pass

    def reply(self, status, size=0, location=None):
        self.send_response(status)
        if location:
            self.send_header('Location', location)
        self.send_header('Content-Length', str(size))
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('Connection', 'close')
        self.end_headers()

    def do_GET(self):
        fixture = self.server
        if self.path == '/livemeta/pull/7' and fixture.tracks:
            if fixture.hold_next.is_set():
                fixture.hold_next.clear()
                fixture.in_track.set()
                fixture.release_track.wait(4)
                fixture.in_track.clear()
            body = (b'{"stationId":7,"levels":[{"items":["a"],"position":0}],'
                    b'"steps":{"a":{"embedType":"song","title":"Test","authors":"Band"}}}')
            self.reply(200, len(body))
            return self.wfile.write(body)
        fixture.requests.append(self.path)
        release = RELEASE.fullmatch(self.path)
        asset = ASSET.fullmatch(self.path)
        if release:
            v = release[1]
            if v and (int(v) < 64 or fixture.version is not None and int(v) != fixture.version):
                return self.reply(404)
            name = self.path.rsplit('/', 1)[1]
        elif asset:
            name = asset[1]
        else:
            return self.reply(404)
        source = fixture.assets / name
        if not source.is_file() or source.is_symlink():
            return self.reply(404)
        mode = fixture.mode if fixture.target in ('both', source.suffix[1:]) else 'ok'
        if release:
            if mode == 'forbidden':
                return self.reply(403)
            scheme = 'http' if mode == 'downgrade' else 'https'
            # Even a client following the wrong host stays inside the namespace.
            host = '127.0.0.1' if mode == 'reject' else HOST
            return self.reply(302, location=f'{scheme}://{host}:{PORT}/assets/{name}?sig=' + 'x'*900)
        data = source.read_bytes()
        if mode == 'oversized':
            data += b'\x00' * (4194305 if name.endswith('.bin') else 4096)
        if mode == 'corrupt' and data:
            i = len(data)//2
            data = data[:i] + bytes([data[i] ^ 1]) + data[i+1:]
        self.reply(200, len(data))
        if mode == 'truncated':
            data = data[:min(32768, len(data)//2)]
        self.wfile.write(data)


class GitHubServer(ThreadingHTTPServer):
    """Local HTTPS fixture. Requests are recorded with their complete query.

    Use as 'with GitHubServer(tls_dir, assets_dir) as server'. The flat assets
    directory contains <board>.ota and <board>.bin. The default fault target
    is 'bin'. Set server.target to 'ota' for the manifest, or 'both'.
    server.mode may change between tests. 'reject' redirects to an untrusted
    loopback host, 'downgrade' redirects to HTTP, 'forbidden' sends 403.
    'oversized', 'truncated' and 'corrupt' alter the redirected asset body.
    Optionally pin the expected release path with server.version = 65.
    """
    def __init__(self, tls_dir, assets_dir, mode='ok', target='bin', version=None):
        if any(row.split()[1] == '00000000' for row in Path('/proc/net/route').read_text().splitlines()[1:]):
            raise RuntimeError('Run under unshare -Urn, without a default route.')
        self.assets = Path(assets_dir).resolve(strict=True)
        self.requests = []
        self.tracks = False
        self.hold_next = threading.Event()
        self.in_track = threading.Event()
        self.release_track = threading.Event()
        self.overlap = threading.Event()
        self.mode = mode
        self.target = target
        self.version = version
        self.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.tls.minimum_version = self.tls.maximum_version = ssl.TLSVersion.TLSv1_2
        self.tls.load_cert_chain(Path(tls_dir)/'server.pem', Path(tls_dir)/'server.key')
        super().__init__((HOST, PORT), _Download)

    def server_bind(self):
        # Skip HTTPServer's reverse DNS lookup in the air-gapped test network.
        TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address

    def finish_request(self, request, client_address):
        if self.in_track.is_set():
            self.overlap.set()
        request.settimeout(45)
        try:
            with self.tls.wrap_socket(request, server_side=True) as tls:
                super().finish_request(tls, client_address)
        except (ConnectionError, ssl.SSLError, TimeoutError):
            # Negative tests intentionally close a connection early.
            pass

    def __enter__(self):
        self.worker = threading.Thread(target=self.serve_forever, args=(.05,), daemon=True)
        self.worker.start()
        return self

    def __exit__(self, *exc):
        self.shutdown()
        self.worker.join()
        self.server_close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--generate', type=Path, required=True, help='New directory outside the repository')
    generate(parser.parse_args().generate)
