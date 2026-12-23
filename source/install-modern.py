"""Install the optional DiffSinger renderer for the current Windows user."""
import hashlib
import ctypes
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request
import venv
import zipfile

ROOT = Path(os.environ["LOCALAPPDATA"]) / "Angel" / "Modern"
PYTHON = ROOT/"runtime"/"Scripts"/"python.exe"
BANKS = [
    ("TIGER", "spicytigermeat/tiger_diffsinger/releases/download/v106/TIGER_DS_v106_PACK.zip",
     "b19d498f46f05f58f049ec2ec0ee2b569a01a4fbda41667922d7c773f1196c19",
     "dsacoustic/acoustic.onnx"),
    ("LIEE", "julieraptor/DIFFSINGER-LIEE-Immortal-Idol/releases/download/MM2.8/Diffsinger.LIEE.Immortal.Idol.MM.2.8.JubiLIEE.2025.1.1.zip",
     "d9fd90e61186f6397c148e3817832bd547d1f13b2ba7ba3d812efe020328fa12",
     "*/mm_ac_2.8.liee.onnx"),
]


def install_bank(name, location, digest, pattern):
    target = ROOT/name
    if next(target.glob(pattern),None) and next(target.glob("**/dsvocoder/*.onnx"),None):
        return
    archive = ROOT/location.split("/")[-1]
    def verified(path):
        with path.open("rb") as f:
            return hashlib.file_digest(f,"sha256").hexdigest()==digest
    if not archive.exists() or not verified(archive):
        print("Downloading",name,flush=True)
        tmp = archive.with_suffix(".download")
        urllib.request.urlretrieve("https://github.com/"+location,tmp)
        if not verified(tmp):
            raise RuntimeError(f"Checksum mismatch for {name}. Please retry setup.")
        tmp.replace(archive)
    with zipfile.ZipFile(archive) as outer:
        inner, = [n for n in outer.namelist() if n.endswith(".zip")]
        with zipfile.ZipFile(io.BytesIO(outer.read(inner))) as z:
            z.extractall(target)


def detect_nvidia():
    try:
        driver = ctypes.WinDLL("nvcuda.dll", winmode=0x800)
        version = ctypes.c_int()
        if driver.cuInit(0) or driver.cuDriverGetVersion(ctypes.byref(version)) or version.value < 12000:
            return False
        nv = ctypes.WinDLL("nvml.dll", winmode=0x800)
        if nv.nvmlInit_v2():
            return False
        try:
            device = ctypes.c_void_p()
            memory = (ctypes.c_uint64*3)()
            return (not nv.nvmlDeviceGetHandleByIndex_v2(0,ctypes.byref(device))
                    and not nv.nvmlDeviceGetMemoryInfo(device,ctypes.byref(memory))
                    and memory[0] >= 1800*1024**2)
        finally:
            nv.nvmlShutdown()
    except (OSError,AttributeError):
        return False


def install_cuda():
    gpu = ROOT/"gpu"
    if not (gpu/"onnxruntime").exists():
        subprocess.run([PYTHON,"-I","-m","pip","install","--disable-pip-version-check",
                        "--target",gpu,"--no-deps","onnxruntime-gpu==1.24.4",
                        "nvidia-cudnn-cu12==9.12.0.46","nvidia-cublas-cu12==12.9.1.4",
                        "nvidia-cuda-runtime-cu12==12.9.79","nvidia-cufft-cu12==11.4.1.4",
                        "nvidia-cuda-nvrtc-cu12==12.9.86","nvidia-nvjitlink-cu12==12.9.86"],check=True)
    # Probe in a child process so missing CUDA DLLs cannot take down setup.
    subprocess.run([PYTHON,"-I","-c","""
import sys
sys.path.insert(0,sys.argv[1])
import onnxruntime as rt
from onnx import helper as h
rt.preload_dlls(directory="")
x,y = [h.make_tensor_value_info(name,1,[1]) for name in ("x","y")]
graph = h.make_graph([h.make_node("Relu",["x"],["y"])],"probe",[x],[y])
model = h.make_model(graph,ir_version=9,opset_imports=[h.make_opsetid("",17)])
session = rt.InferenceSession(model.SerializeToString(),providers=["CUDAExecutionProvider"])
if session.get_providers()[0] != "CUDAExecutionProvider" or session.run(None,{"x":[1.]})[0][0]!=1:
    sys.exit("CUDA unavailable")
""",gpu],check=True,timeout=90)


if __name__=="__main__":
    if sys.version_info[:2] != (3,14) or sys.maxsize < 2**32:
        sys.exit("Install 64-bit Python 3.14 for Windows and try again.")
    print("Angel Modern uses two separately licensed voicebanks.")
    print("TIGER requires permission for commercial use. See https://github.com/spicytigermeat/tiger_diffsinger")
    print("LIEE terms including AI restrictions https://github.com/julieraptor/DIFFSINGER-LIEE-Immortal-Idol#terms-of-use")
    ROOT.mkdir(parents=True,exist_ok=True)
    print("Preparing the local Python environment...", flush=True)
    venv.create(ROOT/"runtime",with_pip=True)
    subprocess.run([PYTHON,"-I","-m","pip","install","--disable-pip-version-check",
                    "onnxruntime==1.24.4","numpy==2.5.5","cmudict==1.1.3","onnx==1.24.0"],check=True)
    subprocess.run([PYTHON,"-I","-c","import cmudict, numpy, onnx, onnxruntime"],check=True)
    cuda = "--cuda" in sys.argv or ("--cpu" not in sys.argv and detect_nvidia())
    if cuda:
        print("Setting up NVIDIA acceleration...",flush=True)
        try:
            install_cuda()
        except (OSError,subprocess.SubprocessError) as error:
            print("CUDA setup failed. Continuing on CPU.",error)
            cuda = False
    for bank in BANKS:
        install_bank(*bank)
    if cuda:
        (ROOT/"cpu-only").unlink(missing_ok=True)
    else:
        (ROOT/"cpu-only").touch()
    shutil.copyfile(Path(__file__).with_name("modern.py"),ROOT/"modern18.py")
    print("Installed Angel Modern in", ROOT, "using", "NVIDIA CUDA" if cuda else "CPU")
