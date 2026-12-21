"""Pair the receiver with srptools in memory. Needs libmbedtls-dev, libsodium-dev and srptools."""
import ctypes as c
import hashlib
from pathlib import Path
import subprocess
import tempfile

from srptools import SRPClientSession, SRPContext, constants

src = Path(__file__).resolve().parents[2] / "targets/muse-radio/network_audio_components/airplay2/upstream/hap"


def run(lib, salt):
    # The salt is a byte string in the AirPlay pairing message. Only set the
    # host fixture's salt. This shim is never part of a firmware build.
    lib.set_salt(salt)
    session = lib.srp_session_create()
    assert session
    try:
        assert lib.srp_start(session, b"Pair-Setup", b"3939") == 0
        assert c.string_at(lib.srp_get_salt(session), len(salt)) == salt
        size = c.c_size_t()
        key = lib.srp_get_public_key(session, c.byref(size))
        ctx = SRPContext("Pair-Setup", "3939", prime=constants.PRIME_3072,
                         generator=constants.PRIME_3072_GEN, hash_func=hashlib.sha512)
        peer = SRPClientSession(ctx)
        peer.process(c.string_at(key, size.value).hex(), salt.hex())
        public = bytes.fromhex(peer.public)
        proof = bytes.fromhex(peer.key_proof.decode())
        assert lib.srp_verify_client(session, public, len(public), proof, len(proof)) == 0, "client proof"
        assert peer.verify_proof(c.string_at(lib.srp_get_proof(session), 64).hex().encode()), "server proof"
    finally:
        lib.srp_session_free(session)


def test():
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        (tmp / "esp_err.h").write_text("typedef int esp_err_t;\n#define ESP_OK 0\n#define ESP_FAIL (-1)\n#define ESP_ERR_INVALID_ARG 1\n")
        (tmp / "esp_log.h").write_text("#define ESP_LOGE(...) ((void)0)\n#define ESP_LOGI(...) ((void)0)\n")
        (tmp / "esp_random.h").write_text("""
#include <stdlib.h>
#include <sodium.h>
static unsigned char test_salt[16];
void set_salt(const void *p) { memcpy(test_salt, p, sizeof(test_salt)); }
static void esp_fill_random(void *p, size_t n) {
  if (n == sizeof(test_salt)) memcpy(p, test_salt, n);
  else randombytes_buf(p, n);
}
""")
        out = tmp / "receiver.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-I", work, str(src / "srp.c"),
                        "-o", str(out), "-lmbedcrypto", "-lsodium"], check=True)
        lib = c.CDLL(str(out))
        ptr, n = c.c_void_p, c.c_size_t
        for name, result, args in [
            ("set_salt", None, [ptr]), ("srp_session_create", ptr, []),
            ("srp_session_free", None, [ptr]), ("srp_start", c.c_int, [ptr, ptr, ptr]),
            ("srp_get_salt", ptr, [ptr]), ("srp_get_public_key", ptr, [ptr, ptr]),
            ("srp_verify_client", c.c_int, [ptr, ptr, n, ptr, n]),
            ("srp_get_proof", ptr, [ptr]),
        ]:
            f = getattr(lib, name)
            f.restype, f.argtypes = result, args
        for zeros in (0, 1, 2, 15):
            run(lib, bytes(zeros) + bytes(range(1, 17 - zeros)))
            print("PASS both AirPlay pairing proofs, leading zero bytes in salt", zeros)


if __name__ == "__main__":
    test()
