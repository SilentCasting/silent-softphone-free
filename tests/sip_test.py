#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the app's real SIP stack (--sip-probe) against a small SIP server on localhost.

    python3 tests/sip_test.py <app binary>

Checks what the mock backend can't: registration with a password, calls over UDP, TCP and
TLS, certificate checks, SRTP, an outbound proxy and STUN. Needs Python 3.8+ and the
openssl command. The server knows just enough SIP for these checks; it is not a PBX.
"""
import base64
import hashlib
import os
import re
import socket
import socketserver
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

USER, PASSWORD = "1001", "correct horse"
PUBLIC_ADDRESS = "203.0.113.7"  # what the STUN server claims (a documentation address)


class Message:
    def __init__(self, data):
        head, _, self.body = data.decode("utf-8", "replace").partition("\r\n\r\n")
        lines = head.split("\r\n")
        self.start = lines[0]
        self.headers = [tuple(part.strip() for part in line.split(":", 1)) for line in lines[1:]]

    def all(self, name):
        return [value for key, value in self.headers if key.lower() == name.lower()]

    def get(self, name):
        return next(iter(self.all(name)), "")

    @property
    def method(self):
        return self.start.split(" ", 1)[0]

    @property
    def uri(self):
        return self.start.split(" ")[1]


class SipServer:
    """A registrar that also answers calls. srtp: whether it accepts encrypted audio."""

    def __init__(self, transport, certificate=None, srtp=False):
        self.transport, self.srtp, self.seen = transport, srtp, []
        server = self

        class Stream(socketserver.BaseRequestHandler):
            def handle(self):
                buffer = b""
                while True:
                    try:
                        chunk = self.request.recv(65536)
                    except OSError:
                        return
                    if not chunk:
                        return
                    buffer += chunk
                    while b"\r\n\r\n" in buffer:
                        buffer = buffer.lstrip(b"\r\n")  # keep-alives
                        head, separator, rest = buffer.partition(b"\r\n\r\n")
                        if not separator:
                            break
                        length = int(re.search(rb"(?im)^(?:content-length|l)\s*:\s*(\d+)", head).group(1))
                        if len(rest) < length:
                            break
                        server.reply(head + separator + rest[:length], self.client_address, self.request.sendall)
                        buffer = rest[length:]

        class Datagram(socketserver.BaseRequestHandler):
            def handle(self):
                data, sock = self.request
                if data.strip(b"\r\n\0"):
                    server.reply(data, self.client_address, lambda answer: sock.sendto(answer, self.client_address))

        class TcpServer(socketserver.ThreadingTCPServer):
            daemon_threads = True

            def handle_error(self, request, client_address):
                pass  # refused TLS handshakes are part of the tests

            def finish_request(self, request, client_address):
                if certificate:
                    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                    context.load_cert_chain(certificate)
                    request = context.wrap_socket(request, server_side=True)
                super().finish_request(request, client_address)

        class UdpServer(socketserver.ThreadingUDPServer):
            daemon_threads = True

        self.server = (UdpServer if transport == "udp" else TcpServer)(
            ("127.0.0.1", 0), Datagram if transport == "udp" else Stream)
        self.port = self.server.server_address[1]
        self.address = "127.0.0.1:%d" % self.port
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def requests(self, method):
        return [message for message in self.seen if message.method == method]

    def reply(self, data, client, send):
        message = Message(data)
        self.seen.append(message)
        if message.method in ("ACK", "SIP/2.0"):
            return
        extra, body, status = [], "", "200 OK"
        if message.method == "REGISTER":
            if not self.authorized(message):
                status = "401 Unauthorized"
                extra.append('WWW-Authenticate: Digest realm="test", nonce="0123456789", algorithm=MD5')
            else:
                extra += ["Contact: " + message.get("Contact"), "Expires: 300"]
        elif message.method == "INVITE":
            body = self.answer(message.body)
            if body:
                extra += ["Contact: <sip:server@%s;transport=%s>" % (self.address, self.transport),
                          "Content-Type: application/sdp"]
            else:
                status = "488 Not Acceptable Here"
        vias = message.all("Via")
        vias[0] = re.sub(r";rport(?=;|$)", ";rport=%d" % client[1], vias[0]) + ";received=" + client[0]
        to = message.get("To")
        lines = ["SIP/2.0 " + status] + ["Via: " + via for via in vias] + [
            "From: " + message.get("From"),
            "To: " + (to if ";tag=" in to else to + ";tag=server"),
            "Call-ID: " + message.get("Call-ID"),
            "CSeq: " + message.get("CSeq")] + extra + ["Content-Length: %d" % len(body)]
        send(("\r\n".join(lines) + "\r\n\r\n" + body).encode())

    @staticmethod
    def authorized(message):
        digest = dict(re.findall(r'(\w+)="?([^",]+)"?', message.get("Authorization")))
        md5 = lambda text: hashlib.md5(text.encode()).hexdigest()
        expected = md5(":".join((md5("%s:test:%s" % (USER, PASSWORD)), "0123456789",
                                 md5("REGISTER:" + digest.get("uri", "")))))
        return digest.get("response") == expected

    def answer(self, offer):
        """SDP answer with PCMA, or an empty string if the encryption doesn't fit."""
        protocol = re.search(r"m=audio \d+ (\S+)", offer).group(1)
        crypto = re.search(r"a=crypto:(\d+) AES_CM_128_HMAC_SHA1_80 ", offer)
        if protocol != "RTP/AVP" and not self.srtp:
            return ""
        lines = ["v=0", "o=- 1 1 IN IP4 127.0.0.1", "s=-", "c=IN IP4 127.0.0.1", "t=0 0",
                 "m=audio 40000 %s 8" % protocol, "a=rtpmap:8 PCMA/8000", "a=sendrecv"]
        if self.srtp and crypto:
            lines.append("a=crypto:%s AES_CM_128_HMAC_SHA1_80 inline:%s"
                         % (crypto.group(1), base64.b64encode(os.urandom(30)).decode()))
        return "\r\n".join(lines) + "\r\n"


class StunServer:
    """Answers RFC 5389 binding requests with PUBLIC_ADDRESS and ignores older ones."""

    def __init__(self):
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("127.0.0.1", 0))
        self.address = "127.0.0.1:%d" % self.socket.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            try:
                data, client = self.socket.recvfrom(2048)
            except OSError:
                continue  # Windows reports a closed client port here
            if data[:2] != b"\0\1" or data[4:8] != b"\x21\x12\xa4\x42":
                continue
            address = bytes(a ^ b for a, b in zip(socket.inet_aton(PUBLIC_ADDRESS), data[4:8]))
            mapped = struct.pack("!HHBBH", 0x0020, 8, 0, 1, client[1] ^ 0x2112) + address
            self.socket.sendto(struct.pack("!HH", 0x0101, len(mapped)) + data[4:20] + mapped, client)


def closed_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def probe(binary, **options):
    arguments = [binary, "--sip-probe", "user=" + USER, "password=" + PASSWORD]
    arguments += ["%s=%s" % item for item in options.items()]
    environment = dict(os.environ, QT_FORCE_STDERR_LOGGING="1")
    result = subprocess.run(arguments, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=environment, timeout=90)
    return result.stderr.decode("utf-8", "replace")


class Checks:
    def __init__(self, binary, certificate):
        self.binary, self.certificate = binary, certificate

    # Each check returns the probe's output and a list of (what, passed).

    def udp(self):
        server = SipServer("udp")
        output = probe(self.binary, domain=server.address, call="1002")
        offer = (server.requests("INVITE") or [Message(b"")])[0].body
        return output, [("registered with the password", "probe registration: ok" in output),
                        ("connected without encryption", "probe call: connected, not encrypted, PCMA" in output),
                        ("offered audio only", re.findall(r"m=(\w+)", offer) == ["audio"])]

    def tcp(self):
        server = SipServer("tcp")
        output = probe(self.binary, domain=server.address, transport="tcp", call="1002")
        return output, [("registered", "probe registration: ok" in output),
                        ("the call went over TCP", bool(server.requests("INVITE"))),
                        ("connected", "probe call: connected" in output),
                        ("hung up over TCP", bool(server.requests("BYE")))]

    def tls_required(self):
        server = SipServer("tls", self.certificate, srtp=True)
        output = probe(self.binary, domain="localhost:%d" % server.port, transport="tls", ca=self.certificate,
                       encryption="required", call="1002")
        offer = "".join(message.body for message in server.requests("INVITE"))
        return output, [("registered", "probe registration: ok" in output),
                        ("offered SRTP only", "RTP/SAVP " in offer and "RTP/AVP " not in offer),
                        ("connected with encryption", "probe call: connected, encrypted, PCMA" in output),
                        ("hung up over TLS", bool(server.requests("BYE"))),
                        ("no keys in the log", "inline:***" in output
                         and not re.search(r"(inline:|key=)(?!\*\*\*)", output))]

    def tls_optional(self):
        server = SipServer("tls", self.certificate, srtp=True)
        output = probe(self.binary, domain="localhost:%d" % server.port, transport="tls", ca=self.certificate,
                       encryption="optional", call="1002")
        return output, [("connected with encryption", "probe call: connected, encrypted" in output)]

    def tls_optional_plain_pbx(self):
        server = SipServer("tls", self.certificate)
        output = probe(self.binary, domain="localhost:%d" % server.port, transport="tls", ca=self.certificate,
                       encryption="optional", call="1002")
        return output, [("connected without encryption", "probe call: connected, not encrypted" in output)]

    def tls_required_plain_pbx(self):
        server = SipServer("tls", self.certificate)
        output = probe(self.binary, domain="localhost:%d" % server.port, transport="tls", ca=self.certificate,
                       encryption="required", call="1002")
        return output, [("the call was refused", "probe call: rejected: 488" in output),
                        ("never connected", "probe call: connected" not in output)]

    def tls_unknown_issuer(self):
        server = SipServer("tls", self.certificate)
        output = probe(self.binary, domain="localhost:%d" % server.port, transport="tls")
        return output, [("refused with a reason", "failed: the certificate of localhost is not trusted" in output),
                        ("nothing was sent", not server.seen)]

    def tls_wrong_name(self):
        server = SipServer("tls", self.certificate)
        output = probe(self.binary, domain=server.address, transport="tls", ca=self.certificate)
        return output, [("refused with a reason", "issued for another name, not for 127.0.0.1" in output),
                        ("nothing was sent", not server.seen)]

    def tls_missing_ca_file(self):
        output = probe(self.binary, domain="localhost", transport="tls", ca="no-such-file.pem")
        return output, [("explained", "failed: the CA certificate file could not be opened" in output)]

    def proxy(self, transport):
        server = SipServer(transport, self.certificate if transport == "tls" else None, srtp=True)
        options = {"ca": self.certificate, "encryption": "required"} if transport == "tls" else {}
        output = probe(self.binary, domain="pbx.invalid", proxy="localhost:%d" % server.port, transport=transport,
                       call="1002", **options)
        first = server.seen[0] if server.seen else Message(b"")
        supported = ",".join(first.all("Supported"))
        invite = (server.requests("INVITE") or [Message(b"")])[0]
        return output, [("registered", "probe registration: ok" in output),
                        ("the address keeps the domain", "sip:1001@pbx.invalid" in first.get("From")),
                        ("supports the proxy's Path header", "path" in supported),
                        ("the call keeps the domain", "sip:1002@pbx.invalid" in invite.start),
                        ("the proxy is in the route", "localhost:%d" % server.port in invite.get("Route")),
                        ("connected", "probe call: connected, " + ("encrypted" if options else "not encrypted")
                         in output)]

    def proxy_unreachable(self):
        address = "127.0.0.1:%d" % closed_port()
        output = probe(self.binary, domain="pbx.invalid", proxy=address, transport="tcp")
        return output, [("explained", "failed: no connection to the SIP proxy " + address in output)]

    def stun(self):
        server, stun = SipServer("udp"), StunServer()
        output = probe(self.binary, domain=server.address, stun=stun.address, call="1002")
        offer = "".join(message.body for message in server.requests("INVITE"))
        registrations = [message for message in server.requests("REGISTER") if message.get("Expires") != "0"]
        return output, [("connected", "probe call: connected" in output),
                        ("the public address is offered for audio", "c=IN IP4 " + PUBLIC_ADDRESS in offer),
                        ("registered only once", len(registrations) == 2)]  # without and with the password

    def stun_silent(self):
        server = SipServer("udp")
        silent = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        silent.bind(("127.0.0.1", 0))
        output = probe(self.binary, domain=server.address, stun="127.0.0.1:%d" % silent.getsockname()[1], call="1002")
        return output, [("connected without STUN", "probe call: connected" in output)]


def main():
    binary = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as directory:
        certificate = os.path.join(directory, "localhost.pem")
        key = os.path.join(directory, "key.pem")
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
                        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                        "-keyout", key, "-out", certificate], check=True, stderr=subprocess.DEVNULL)
        with open(key) as source, open(certificate, "a") as target:
            target.write(source.read())

        checks = Checks(binary, certificate)
        cases = {
            "UDP": checks.udp,
            "TCP": checks.tcp,
            "TLS, encryption required": checks.tls_required,
            "TLS, encryption optional": checks.tls_optional,
            "TLS, optional, PBX without SRTP": checks.tls_optional_plain_pbx,
            "TLS, required, PBX without SRTP": checks.tls_required_plain_pbx,
            "TLS, unknown issuer": checks.tls_unknown_issuer,
            "TLS, wrong host name": checks.tls_wrong_name,
            "TLS, missing CA file": checks.tls_missing_ca_file,
            "Proxy over UDP": lambda: checks.proxy("udp"),
            "Proxy over TCP": lambda: checks.proxy("tcp"),
            "Proxy over TLS": lambda: checks.proxy("tls"),
            "Unreachable proxy": checks.proxy_unreachable,
            "STUN": checks.stun,
            "Silent STUN server": checks.stun_silent,
        }
        failed = 0
        with ThreadPoolExecutor(4) as pool:
            for name, case in [(name, pool.submit(case)) for name, case in cases.items()]:
                output, results = case.result()
                bad = [what for what, passed in results if not passed]
                failed += bool(bad)
                print("%-6s %s%s" % ("FAILED" if bad else "ok", name, ": " + ", ".join(bad) if bad else ""))
                if bad:
                    print("\n".join("    | " + line for line in output.splitlines()))
                sys.stdout.flush()
        print("%d of %d SIP checks failed" % (failed, len(cases)) if failed else "all %d SIP checks passed" % len(cases))
        return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
