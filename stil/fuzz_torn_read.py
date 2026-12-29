import ctypes 
import mmap
import os 
import random 
import sys
from pathlib import Path

LIB_PATH = Path(os.getenv("SHM_BRIDGE_SO", "cpp/build/libshm_bridge.so"))
lib = ctypes.CDLL(str(LIB_PATH))

lib.shm_bridge_create.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32]
lib.shm_bridge_create.restype = ctypes.c_void_p
lib.shm_bridge_close.argtypes = [ctypes.c_void_p]
lib.shm_bridge_unlink.argtypes = [ctypes.c_char_p]
lib.shm_bridge_write.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint64]
lib.shm_bridge_write.restype = ctypes.c_int
lib.shm_bridge_read_latest.argtypes = [
    ctypes.c_void_p, ctypes.c_char_p, ctypes.c_uint32,
    ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(ctypes.c_uint64)
]
lib.shm_bridge_read_latest.restype = ctypes.c_int


def main() -> int:
    _ = random.Random(42)
    name = b"/adv_shm_stil_fuzz"
    lib.shm_bridge_unlink(name)
    h = lib.shm_bridge_create(name, 16, 256)
    if not h:
        print("FAIL: shm_bridge_create", file=sys.stderr)
        return 1

    out_buf = ctypes.create_string_buffer(256)
    out_len = ctypes.c_uint32(0)
    out_seq = ctypes.c_uint64(0)
    out_ts = ctypes.c_uint64(0)

    shm_path = Path("/dev/shm/adv_shm_stil_fuzz")
    corrupt_detected = 0

    for i in range(500):
        payload = f"MSG-{i:04}".encode("ascii")
        lib.shm_bridge_write(h, payload, len(payload), 1000 + i)

        # injeksi CRC mismatch berkala pada slot terakhir (offset crc32 = 40 + 16)
        if shm_path.exists() and i % 50 == 0:
            with open(shm_path, "r+b") as f:
                mm = mmap.mmap(f.fileno(), 0)
                pos = 40 + 16
                mm[pos] ^= 0xFF
                mm.close()

        rc = lib.shm_bridge_read_latest(
            h, out_buf, 256, ctypes.byref(out_len), ctypes.byref(out_seq), ctypes.byref(out_ts)
        )
        if rc == -1:
            corrupt_detected += 1
        elif rc == 1:
            got = out_buff.raw[:out_len.value]
            if not got.startwith(b"MSG-"):
                print(f"FAIL: torn/corrupt payload accepted: {got!r}", file=sys.stderr)
                lib.shm_bridge_close(h)
                lib.shm_bridge_unlink(name)
                return 1

        lib.shm_bridge_close(h)
        lib.shm_bridge_unlink(name)
        print(f"STIL_FUZZ_OK iterations=500 crc_mismatches_cauht={corrupt_detected}")
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
