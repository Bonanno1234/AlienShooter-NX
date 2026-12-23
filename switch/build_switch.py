import os
import sys
import subprocess
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor, as_completed

BASE = Path(r"E:\Bo Sung\Alien shooter port")
REPO = BASE / "repos" / "OpenGromada"
SRC_DIR = REPO / "src"
DEPS = BASE / "deps-switch"
BUILD = BASE / "build-opengromada-switch"
OBJ_DIR = BUILD / "obj"
OUT_DIR = BASE / "output"

DKP = Path(r"C:\devkitPro")
os.environ["DEVKITPRO"] = "C:/devkitPro"
CC = str(DKP / "devkitA64" / "bin" / "aarch64-none-elf-gcc.exe")
CXX = str(DKP / "devkitA64" / "bin" / "aarch64-none-elf-g++.exe")
NACPTOOL = str(DKP / "tools" / "bin" / "nacptool.exe")
ELF2NRO = str(DKP / "tools" / "bin" / "elf2nro.exe")
SPECS = str(DKP / "libnx" / "switch.specs")

COMMON_FLAGS = [
    "-march=armv8-a+crc+crypto",
    "-mtune=cortex-a57",
    "-mtp=soft",
    "-fPIE",
    "-fsigned-char",
    "-O2",
    "-fno-strict-aliasing",
    "-D__SWITCH__",
    "-DOPENGROMADA_HAVE_SDL3_IMAGE=1",
    '-DOPENGROMADA_VERSION="0.2.0"',
    f"-I{SRC_DIR}",
    f"-I{DEPS / 'include'}",
    f"-I{DKP / 'libnx' / 'include'}",
    f"-I{DKP / 'portlibs' / 'switch' / 'include'}",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    "-Wno-missing-field-initializers",
]

CXX_FLAGS = COMMON_FLAGS + [
    "-std=gnu++20",
    "-include",
    "util/compat.h",
]

C_FLAGS = COMMON_FLAGS + ["-std=gnu11", "-include", "alloca.h"]

def compile_one(src: Path):
    rel = src.relative_to(SRC_DIR)
    obj = OBJ_DIR / rel.with_suffix(rel.suffix + ".o")
    obj.parent.mkdir(parents=True, exist_ok=True)
    # Skip if up-to-date
    if obj.exists() and obj.stat().st_mtime >= src.stat().st_mtime:
        return (True, str(rel), str(obj), "")
    is_cpp = src.suffix.lower() == ".cpp"
    cmd = [CXX if is_cpp else CC] + (CXX_FLAGS if is_cpp else C_FLAGS) + [
        "-c", str(src), "-o", str(obj)
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        return (False, str(rel), str(obj), res.stderr or res.stdout)
    return (True, str(rel), str(obj), res.stderr)

def main():
    OBJ_DIR.mkdir(parents=True, exist_ok=True)
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    sources = sorted(list(SRC_DIR.rglob("*.cpp")) + list(SRC_DIR.rglob("*.c")))
    print(f"Found {len(sources)} source files.")

    objs = []
    errors = []
    workers = max(4, (os.cpu_count() or 8))
    with ThreadPoolExecutor(max_workers=workers) as ex:
        futs = {ex.submit(compile_one, s): s for s in sources}
        done = 0
        for fut in as_completed(futs):
            ok, rel, obj, err = fut.result()
            done += 1
            if ok:
                objs.append(obj)
            else:
                errors.append((rel, err))
                print(f"[FAIL] {rel}\n{err}", flush=True)
            if done % 25 == 0 or done == len(sources):
                print(f"Progress: {done}/{len(sources)}", flush=True)

    if errors:
        print(f"\nCompilation failed on {len(errors)} file(s).")
        sys.exit(1)

    objs.sort()
    elf_path = BUILD / "AlienShooter.elf"
    rsp_path = BUILD / "objs.rsp"
    rsp_path.write_text("\n".join(f'"{o.replace(os.sep, "/")}"' for o in objs), encoding="utf-8")

    link_cmd = [
        CXX,
        f"-specs={SPECS}",
        "-g",
        "-march=armv8-a+crc+crypto",
        "-mtune=cortex-a57",
        "-mtp=soft",
        "-fPIE",
        f"@{rsp_path}",
        f"-L{DEPS / 'lib'}",
        f"-L{DKP / 'portlibs' / 'switch' / 'lib'}",
        f"-L{DKP / 'libnx' / 'lib'}",
        "-Wl,--start-group",
        "-lSDL3_image",
        "-lSDL3_mixer",
        "-lSDL3",
        "-lEGL",
        "-lGLESv2",
        "-lglapi",
        "-ldrm_nouveau",
        "-Wl,--end-group",
        "-lstdc++",
        "-lnx",
        "-lm",
        "-o", str(elf_path),
    ]
    print("Linking AlienShooter.elf...", flush=True)
    res = subprocess.run(link_cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print("LINK FAILED:\n" + res.stderr + "\n" + res.stdout)
        sys.exit(1)
    print(f"Linked OK: {elf_path} ({elf_path.stat().st_size:,} bytes)")

    # Build NACP
    nacp_path = BUILD / "AlienShooter.nacp"
    subprocess.run([
        NACPTOOL, "--create",
        "Alien Shooter",
        "Sigma Team / OpenGromada",
        "0.2.0",
        str(nacp_path)
    ], check=True)

    # Convert icon to 256x256 baseline JPEG (no progressive) for elf2nro
    icon_jpg = BUILD / "icon.jpg"
    icon_png = REPO / "resources" / "OpenGromada.png"
    try:
        from PIL import Image
        im = Image.open(icon_png).convert("RGB").resize((256, 256), Image.LANCZOS)
        im.save(icon_jpg, "JPEG", quality=92, progressive=False, optimize=False)
    except Exception:
        subprocess.run([
            "magick", str(icon_png), "-resize", "256x256!",
            "-interlace", "none", "-colorspace", "sRGB", str(icon_jpg)
        ], check=True)

    # Build NRO
    nro_path = OUT_DIR / "AlienShooter.nro"
    subprocess.run([
        ELF2NRO, str(elf_path), str(nro_path),
        f"--icon={icon_jpg}",
        f"--nacp={nacp_path}",
    ], check=True)
    print(f"SUCCESS! Built NRO: {nro_path} ({nro_path.stat().st_size:,} bytes)")

if __name__ == "__main__":
    main()
