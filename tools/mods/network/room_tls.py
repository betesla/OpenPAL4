"""Fetch just the official Mbed TLS source for the optional room client. Offline if cached."""
from pathlib import Path
from urllib.request import urlopen
import argparse,hashlib,tarfile

VERSION="3.6.6"
NAME="mbedtls-"+VERSION
FILE=NAME+".tar.bz2"
URL="https://github.com/Mbed-TLS/mbedtls/releases/download/"+NAME+"/"+FILE
SHA256="8fb65fae8dcae5840f793c0a334860a411f884cc537ea290ce1c52bb64ca007a"

def prepare(directory,offline=False):
    directory.mkdir(parents=True,exist_ok=True)
    archive=directory/FILE
    if archive.exists():raw=archive.read_bytes()
    else:
        if offline:raise FileNotFoundError(archive)
        with urlopen(URL,timeout=90) as r:raw=r.read(10_000_000)
    if hashlib.sha256(raw).hexdigest()!=SHA256:raise ValueError("Mbed TLS source digest mismatch")
    if not archive.exists():archive.write_bytes(raw)
    with tarfile.open(archive,"r:bz2") as source:
        source.extractall(directory,members=[m for m in source if m.isfile() and m.name.startswith(NAME+"/")],filter="data")
    print("Mbed TLS",VERSION,SHA256)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("directory",type=Path)
    p.add_argument("--offline",action="store_true")
    a=p.parse_args()
    prepare(a.directory,a.offline)
