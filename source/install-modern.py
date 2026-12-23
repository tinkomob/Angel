"""Install the optional DiffSinger renderer for the current Windows user."""
import hashlib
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
    if not archive.exists():
        print("Downloading",name,flush=True)
        tmp = archive.with_suffix(".download")
        urllib.request.urlretrieve("https://github.com/"+location,tmp)
        tmp.replace(archive)
    with archive.open("rb") as f:
        if hashlib.file_digest(f,"sha256").hexdigest()!=digest:
            raise RuntimeError(f"Unexpected download, check {archive}")
    with zipfile.ZipFile(archive) as outer:
        inner, = [n for n in outer.namelist() if n.endswith(".zip")]
        with zipfile.ZipFile(io.BytesIO(outer.read(inner))) as z:
            z.extractall(target)


if __name__=="__main__":
    if sys.version_info[:2] != (3,14) or sys.maxsize < 2**32:
        sys.exit("Install 64-bit Python 3.14 for Windows and try again.")
    print("Angel Modern uses two separately licensed voicebanks.")
    print("TIGER requires permission for commercial use. See https://github.com/spicytigermeat/tiger_diffsinger")
    print("LIEE terms including AI restrictions https://github.com/julieraptor/DIFFSINGER-LIEE-Immortal-Idol#terms-of-use")
    if input("Review both sets of terms. Type INSTALL to proceed > ")!="INSTALL":
        sys.exit("Cancelled")
    ROOT.mkdir(parents=True,exist_ok=True)
    if not PYTHON.exists():
        venv.create(ROOT/"runtime",with_pip=True)
    subprocess.run([PYTHON,"-m","pip","install","--disable-pip-version-check",
                    "onnxruntime==1.24.4","numpy==2.5.5","cmudict==1.1.3","onnx==1.24.0"],check=True)
    if "--cuda" in sys.argv and not (ROOT/"gpu"/"onnxruntime").exists():
        subprocess.run([PYTHON,"-m","pip","install","--disable-pip-version-check",
                        "--target",ROOT/"gpu","--no-deps","onnxruntime-gpu==1.24.4",
                        "nvidia-cudnn-cu12==9.12.0.46","nvidia-cublas-cu12==12.9.1.4",
                        "nvidia-cuda-runtime-cu12==12.9.79","nvidia-cufft-cu12==11.4.1.4",
                        "nvidia-cuda-nvrtc-cu12==12.9.86","nvidia-nvjitlink-cu12==12.9.86"],check=True)
    subprocess.run([PYTHON,"-I","-c","import cmudict, numpy, onnx, onnxruntime"],check=True)
    for bank in BANKS:
        install_bank(*bank)
    if "--cpu" in sys.argv:
        (ROOT/"cpu-only").touch()
    elif "--cuda" in sys.argv:
        (ROOT/"cpu-only").unlink(missing_ok=True)
    shutil.copyfile(Path(__file__).with_name("modern.py"),ROOT/"modern18.py")
    print("Installed Angel Modern in", ROOT)
