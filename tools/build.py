#!/usr/bin/env python3
"""PALMO - build senza Gradle.

  python tools/build.py web          -> build/web/index.html (gioco nel browser)
  python tools/build.py test [--mem] -> compila ed esegue le prove con node (--mem: controlla anche la memoria)
  python tools/build.py xrtest       -> build/xrtest/index.html (strato OpenXR contro un runtime finto)
  python tools/build.py apk          -> dist/palmo-<versione>.apk (Quest, arm64)
  python tools/build.py apk --emu    -> build/palmo-emu.apk (anche x86_64, per l'emulatore)

Variabili facoltative: ANDROID_HOME, ANDROID_NDK_HOME, EMSCRIPTEN_ROOT_DIR (cartella con .emscripten),
JAVA_HOME, PALMO_KEYSTORE / PALMO_KEY_ALIAS / PALMO_KEY_PASS (firma; altrimenti la debug.keystore).
"""
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import zipfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = os.path.join(ROOT, "build")
SIM = ["audio", "choices", "galaxy", "game", "gestures", "hands", "ico", "nature", "save", "sky", "wonders", "worlds"]  # senza grafica: e' quello che provano i test
GAME = SIM + ["meshes", "render"]
CXX = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers"]
NT = os.name == "nt"


def run(cmd, env=None, cwd=None):
    r = subprocess.run(cmd, env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if r.stdout.strip():
        print(r.stdout.rstrip())
    if r.returncode:
        sys.exit("errore: " + os.path.basename(str(cmd[0])) + " (" + str(r.returncode) + ")")


def compile_all(cc, flags, sources, outdir, env=None):
    """Compila in parallelo; salta gli oggetti gia' aggiornati (dipendenze da -MMD)."""
    os.makedirs(outdir, exist_ok=True)
    tag = os.path.join(outdir, "flags.txt")
    sig = hashlib.sha1(repr((cc, flags)).encode()).hexdigest()
    fresh = os.path.exists(tag) and open(tag).read() == sig

    def one(src):
        obj = os.path.join(outdir, os.path.splitext(os.path.basename(src))[0] + ".o")
        dep = obj[:-2] + ".d"
        if fresh and os.path.exists(obj) and os.path.exists(dep):
            files = re.sub(r"\\\r?\n", " ", open(dep, encoding="utf-8", errors="replace").read()).split(": ", 1)[-1]
            files = [f.replace("\\ ", " ") for f in re.split(r"(?<!\\)\s+", files) if f]
            if all(os.path.exists(f) and os.path.getmtime(f) <= os.path.getmtime(obj) for f in files):
                return obj
        extra = ["-x", "c"] if src.endswith(".c") else []
        fl = [f for f in flags if not (src.endswith(".c") and f.startswith("-std="))]
        run(cc + fl + ["-MMD", "-MF", dep] + extra + ["-c", src, "-o", obj], env)
        return obj

    with ThreadPoolExecutor(4) as ex:
        objs = list(ex.map(one, sources))
    open(tag, "w").write(sig)
    return objs


def src(*names):
    return [os.path.join(ROOT, "src", n + ".cpp") for n in names]


# ---------------------------------------------------------------- Emscripten

def emscripten():
    e = os.environ.get("EMSCRIPTEN_ROOT_DIR")
    if not e:
        c = sorted(glob.glob(r"C:\Program Files\Unity\Hub\Editor\*\Editor\Data\PlaybackEngines\WebGLSupport\BuildTools\Emscripten"))
        if not c:
            sys.exit("Emscripten non trovato: imposta EMSCRIPTEN_ROOT_DIR")
        e = c[-1]
    env = dict(os.environ, EM_CONFIG=os.path.join(e, ".emscripten"))
    for k in ("PYTHONHOME", "PYTHONPATH"):
        env.pop(k, None)
    py = os.path.join(e, "python", "python.exe" if NT else "python")
    node = os.path.join(e, "node", "node.exe" if NT else "node")
    return [py, "-E", os.path.join(e, "emscripten", "em++.py")], env, node


def web(name="web", extra_src=(), extra_flags=()):
    cc, env, _ = emscripten()
    out = os.path.join(B, name)
    srcs = src(*GAME, "flat", "main_web") if name == "web" else src(*GAME) + list(extra_src)
    objs = compile_all(cc, CXX + list(extra_flags), srcs, os.path.join(out, "obj"), env)
    run(cc + ["-O2"] + objs + ["-o", os.path.join(out, "index.html"), "--shell-file", os.path.join(ROOT, "web", "shell.html"),
              "-sSINGLE_FILE=1", "-sMIN_WEBGL_VERSION=2", "-sMAX_WEBGL_VERSION=2", "-sALLOW_MEMORY_GROWTH=1",
              "-sEXPORTED_FUNCTIONS=_main,_malloc,_free", "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,ccall"], env)
    print("ok", os.path.relpath(os.path.join(out, "index.html"), ROOT))


def xrtest():
    web("xrtest", src("xr") + [os.path.join(ROOT, "tests", "mock_openxr.cpp")],
        ["-I" + os.path.join(ROOT, "third_party", "openxr", "include")])


def test():
    cc, env, node = emscripten()
    mem = "--mem" in sys.argv  # stesse prove, ma ogni accesso alla memoria e ogni conto non valido viene segnalato
    if mem:
        sys.argv.remove("--mem")
    safe = ["-fsanitize=address,undefined"] if mem else []
    out = os.path.join(B, "test-mem" if mem else "test")
    objs = compile_all(cc, CXX + safe, src(*SIM) + [os.path.join(ROOT, "tests", "test_game.cpp")], os.path.join(out, "obj"), env)
    js = os.path.join(out, "test.js")
    run(cc + ["-O2"] + safe + objs + ["-o", js, "-sALLOW_MEMORY_GROWTH=1", "-sENVIRONMENT=node", "-sEXIT_RUNTIME=1", "-sNODERAWFS=1"], env)
    names = sys.argv[2:] or ["mondo", "presa", "partita", "bigbang", "mani", "comfort", "audio", "menu", "crescita", "trapianto", "clima", "palmi", "incrocio", "galassia", "nebulosa", "disegno", "vecchi",
                             "dasolo", "mare", "fiumi", "carezza", "impronta", "albero", "stormi", "orecchio", "vuota", "caso",
                             "puntare", "onde", "laghi", "boschi", "oasi", "cascate", "galassia2", "disegno2"]

    def one(n):  # ogni prova nel suo processo e nella sua cartella: indipendenti, quindi in parallelo
        d = os.path.join(out, "run_" + n)
        os.makedirs(d, exist_ok=True)
        r = subprocess.run([node, js, n], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
        return r.returncode, r.stdout

    bad = 0
    with ThreadPoolExecutor(4) as ex:
        for code, text in ex.map(one, names):
            print(text.rstrip())
            bad |= code
    sys.exit(1 if bad else 0)


# ---------------------------------------------------------------- Android

def newest(pattern):
    def key(p):
        return [int(x) for x in re.findall(r"\d+", os.path.basename(p))]
    c = sorted((p for p in glob.glob(pattern) if re.search(r"\d", os.path.basename(p))), key=key)
    return c[-1] if c else None


def apk(emu=False):
    sdk = os.environ.get("ANDROID_HOME") or os.path.join(os.environ.get("LOCALAPPDATA", os.path.expanduser("~")), "Android", "Sdk")
    ndk = os.environ.get("ANDROID_NDK_HOME") or newest(os.path.join(sdk, "ndk", "*"))
    bt = newest(os.path.join(sdk, "build-tools", "*"))
    jar = os.path.join(sdk, "platforms", "android-34", "android.jar")
    if not (ndk and bt and os.path.exists(jar)):
        sys.exit("servono NDK, build-tools e la piattaforma android-34 in " + sdk)
    host = glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*"))[0]
    exe = ".exe" if NT else ""
    clang = os.path.join(host, "bin", "clang++" + exe)
    glue = os.path.join(ndk, "sources", "android", "native_app_glue")
    man = os.path.join(ROOT, "android", "AndroidManifest.xml")
    ver = re.search(r'versionName="([^"]+)"', open(man, encoding="utf-8").read()).group(1)
    out = os.path.join(B, "apk")
    os.makedirs(out, exist_ok=True)

    libs = []
    for abi, target in [("arm64-v8a", "aarch64-linux-android29")] + ([("x86_64", "x86_64-linux-android29")] if emu else []):
        cc = [clang, "--target=" + target]
        fl = CXX + ["-fPIC", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections", "-DNDEBUG", "-I" + glue,
                    "-I" + os.path.join(ROOT, "third_party", "openxr", "include")]
        if abi != "arm64-v8a":
            fl.append("-DPALMO_PROVA")  # mai nella versione per il visore
        srcs = src(*GAME, "flat", "xr", "main_android") + [os.path.join(glue, "android_native_app_glue.c")]
        objs = compile_all(cc, fl, srcs, os.path.join(out, "obj-" + abi))
        loader = os.path.join(ROOT, "third_party", "openxr", "lib", abi)
        so = os.path.join(out, abi, "libpalmo.so")
        os.makedirs(os.path.dirname(so), exist_ok=True)
        run(cc + ["-shared", "-Wl,-soname,libpalmo.so", "-Wl,--no-undefined", "-Wl,--gc-sections", "-Wl,-s", "-u", "ANativeActivity_onCreate",
                  "-static-libstdc++"] + objs + ["-L" + loader, "-lopenxr_loader", "-landroid", "-llog", "-lEGL", "-lGLESv3", "-laaudio", "-lm", "-o", so])
        libs += [(so, f"lib/{abi}/libpalmo.so"), (os.path.join(loader, "libopenxr_loader.so"), f"lib/{abi}/libopenxr_loader.so")]

    aapt = os.path.join(bt, "aapt2" + exe)
    res = os.path.join(out, "res.zip")
    base = os.path.join(out, "base.apk")
    run([aapt, "compile", "--dir", os.path.join(ROOT, "android", "res"), "-o", res])
    run([aapt, "link", "-o", base, "--manifest", man, "-I", jar, res])
    with zipfile.ZipFile(base, "a", zipfile.ZIP_DEFLATED) as z:
        for f, name in libs:
            z.write(f, name)
        z.write(os.path.join(ROOT, "third_party", "openxr", "LICENSE"), "assets/licenses/OpenXR-LICENSE.txt")
    aligned = os.path.join(out, "aligned.apk")
    run([os.path.join(bt, "zipalign" + exe), "-f", "-p", "4", base, aligned])
    final = os.path.join(B, "palmo-emu.apk") if emu else os.path.join(ROOT, "dist", f"palmo-{ver}.apk")
    os.makedirs(os.path.dirname(final), exist_ok=True)
    ks = os.environ.get("PALMO_KEYSTORE") or os.path.join(os.path.expanduser("~"), ".android", "debug.keystore")
    if not os.path.exists(ks):
        sys.exit("keystore non trovata: " + ks)
    env = dict(os.environ, PALMO_KEY_PASS=os.environ.get("PALMO_KEY_PASS", "android"))
    java = os.path.join(os.environ["JAVA_HOME"], "bin", "java" + exe) if os.environ.get("JAVA_HOME") else (shutil.which("java") or "java")
    signer = [java, "-jar", os.path.join(bt, "lib", "apksigner.jar")]
    run(signer + ["sign", "--ks", ks, "--v2-signing-enabled", "true", "--ks-key-alias", os.environ.get("PALMO_KEY_ALIAS", "androiddebugkey"),
                  "--ks-pass", "env:PALMO_KEY_PASS", "--key-pass", "env:PALMO_KEY_PASS", "--out", final, aligned], env)
    run(signer + ["verify", final])
    print("ok", os.path.relpath(final, ROOT), f"{os.path.getsize(final) / 1e6:.2f} MB")


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what == "web": web()
    elif what == "test": test()
    elif what == "xrtest": xrtest()
    elif what == "apk": apk("--emu" in sys.argv)
    else: sys.exit(__doc__)
