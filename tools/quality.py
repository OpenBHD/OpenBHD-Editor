"""Run the native test suite with LLVM coverage and sanitizers on Linux."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

os.chdir(Path(__file__).resolve().parents[1])
game = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
native = Path(os.environ["OPENBHD_ENGINE"]) / "native"
deps = ["sdl3", "fontconfig", "freetype2"]


def pkg(option):
    return shlex.split(subprocess.check_output(["pkg-config", option, *deps], text=True))


def run(*args, **kw):
    subprocess.run(args, check=True, timeout=240, **kw)


sanitize = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
            "-fno-omit-frame-pointer"]
coverage = ["-fprofile-instr-generate", "-fcoverage-mapping"]
flags = ["clang++", "-std=c++17", "-pthread", "-O1", "-gline-tables-only",
         "-Wall", "-Wextra", "-Wformat=2", "-Werror=format-security", "-ffp-contract=off",
         "-DOPENBHD_ENGINE", "-DOPENBHD_MCP", "-I", native, "-I", os.environ["JSON_INCLUDE"],
         *pkg("--cflags"), *sanitize]
libs = pkg("--libs")
if os.environ.get("ASSIMP_ROOT"):
    sdk = Path(os.environ["ASSIMP_ROOT"])
    flags.extend(["-DOPENBHD_ASSIMP", "-I", sdk / "include"])
    libs.extend(["-L", sdk / "lib", "-lassimp", "-lzlibstatic"])
elif subprocess.run(["pkg-config", "--exists", "assimp"]).returncode == 0:
    deps.append("assimp")
    flags.extend(["-DOPENBHD_ASSIMP", *pkg("--cflags")])
    libs = pkg("--libs")


def compile_unit(path):
    obj = root / (path.parent.name + "-" + path.stem + ".o")
    extra = coverage if path.parent.name == "src" else []
    run(*flags, *extra, "-c", path, "-o", obj)
    return obj


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    os.environ.update(LLVM_PROFILE_FILE=str(root / "%p.profraw"),
                      SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                      XDG_DATA_HOME=directory, XDG_CONFIG_HOME=directory,
                      ASAN_OPTIONS="detect_leaks=1:halt_on_error=1")
    sources = sorted(Path("src").glob("*.cpp"))
    sources.remove(Path("src/main.cpp"))
    sources.extend(native / (name + ".cpp") for name in
                   "runtime world scene events routes wac landscape".split())
    tests = [p for p in sorted(Path("tests").glob("*.cpp"))
             if p.stem not in {"gpu", "render"} and
             (game or p.stem not in {"simulation", "debugger", "preview_play"})]
    with ThreadPoolExecutor(int(os.environ.get("JOBS", 4))) as pool:
        objects = list(pool.map(compile_unit, sources))
        units = list(pool.map(compile_unit, [Path("src/main.cpp"), *tests]))
    binaries = []
    for unit in units:
        name = unit.stem.split("-", 1)[1]
        binary = root / name
        run(*flags, *coverage, *objects, unit, *libs, "-o", binary)
        binaries.append(binary)
        work = root / ("work-" + name)
        work.mkdir()
        print("Checking", name, flush=True)
        if name == "main":
            if game:
                for script in ["tests/mcp.py", "tests/live.py", "tests/assets_mcp.py", "tests/studio.py", "tests/routes_mcp.py"]:
                    run(sys.executable, script, binary, game)
        elif name == "workspace":
            run(binary, work, *([game] if game else []))
        elif name in {"debugger", "simulation", "preview_play"} or (game and name in {"view","weather","atlas"}):
            run(binary, game)
        elif name in {"appearance", "bindings", "compound", "history", "land",
                      "learn", "paint", "texture", "versions", "cinema", "scene_tools"}:
            run(binary, work)
        else:
            run(binary)
    profile = root / "coverage.profdata"
    run("llvm-profdata", "merge", "-sparse", *root.glob("*.profraw"), "-o", profile)
    result = subprocess.check_output(["llvm-cov", "report", binaries[0], "-instr-profile=" + str(profile),
        "-ignore-filename-regex=(/tests/|/native/|/usr/|/nlohmann/|tools/preview.cpp)",
        *[arg for path in binaries[1:] for arg in ("-object", path)]], text=True)
    print(result, end="")
    if game:
        total = next(line for line in result.splitlines() if line.startswith("TOTAL"))
        if float(total.split()[9].rstrip("%")) < 85:
            sys.exit("Installed campaign suite is below 85% line coverage")
