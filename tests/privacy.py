"""Fail-closed release scanner. Scope: all shipped files, direct and delayed PE imports."""
from pathlib import Path
import os, re, sys, hashlib, zipfile, json, functools
import pefile

allowed = {
    "localphotos.exe",
    "licenses/webp/copying", "licenses/webp/patents",
    "licenses/plutovg/license", "licenses/lunasvg/license",
    "licenses/libde265/copying",
    "licenses/aom/license", "licenses/aom/patents",
    "licenses/libheif/copying",
    "register.ps1",
}
system = set("""kernel32 user32 shell32 ole32 oleaut32 gdi32 advapi32 comdlg32
shlwapi propsys windowscodecs dxgi d2d1 d3d11 dwrite dwmapi comctl32
msvcrt ucrtbase ntdll bcrypt crypt32 version imm32 winspool usp10""".split())
denied = re.compile(r"winhttp|wininet|ws2_32|winsock|wsock|dnsapi|urlmon|webio|webview|cloudfiles|cldapi|cfhydrate|onedrive|icloud|telemetry|tracking|tracelogging|eventregister|eventwrite|eventsetinformation|eventunregister|etwevent|traceevent|firmwaretable|smbios|directml|onnx|ortgetapi|oneocr|windows\.ai|winml|msquic|socket|inetaddr|internetopen|downloadtofile|wlanapi|wtsapi|createremotethread|shellexecute|createprocess|winexec",re.I)

def require(ok,reason):
    if not ok: raise ValueError(reason)

def check(dll, symbol):
    require(symbol and dll.lower().endswith((".dll",".drv")), f"unknown/ordinal {dll}:{symbol}")
    lib=dll.lower().rsplit(".",1)[0]
    require(lib in system or re.fullmatch(r"api-ms-win-crt-[a-z]+-l1-1-0",lib),dll)
    require(not denied.search(dll+"!"+symbol),dll+"!"+symbol)
    return lib+"!"+symbol

@functools.lru_cache(None)
def export_names(dll):
    require(dll in {x+".dll" for x in system}, "unknown import by ordinal "+dll)
    table=pefile.PE(str(Path(os.environ["SystemRoot"])/"System32"/dll),fast_load=True)
    table.parse_data_directories(directories=[0])
    return {s.ordinal:s.name.decode("ascii") for s in table.DIRECTORY_ENTRY_EXPORT.symbols
            if s.name and not s.forwarder}

def imports(data):
    pe=pefile.PE(data=data,fast_load=True)
    require(pe.FILE_HEADER.Machine==0x8664,"not x64")
    pe.parse_data_directories(directories=[1,13])
    result=[]
    for idx,attr in [(1,"DIRECTORY_ENTRY_IMPORT"),(13,"DIRECTORY_ENTRY_DELAY_IMPORT")]:
        entries=getattr(pe,attr,[])
        require(not pe.OPTIONAL_HEADER.DATA_DIRECTORY[idx].Size or entries,"invalid import table")
        for d in entries:
            require(d.imports,"empty import descriptor")
            for i in d.imports:
                dll=d.dll.decode("ascii").lower()
                sym=i.name.decode("ascii") if i.name else export_names(dll).get(i.ordinal)
                result.append((idx,check(dll,sym)))
    require(result,"no imports")
    return sorted(result)

def scan(files):
    require(set(files)==allowed, f"unexpected or missing payload: {set(files)^allowed}")
    for name,data in files.items():
        require(len(data)>0,name)
        if name=="localphotos.exe":
            rows=imports(data)
            for idx,item in rows: print(idx,item)
            baseline=Path(__file__).with_name("msvc-imports.txt")
            if "--msvc" in sys.argv:
                extra={item.lower() for _,item in rows}-set(baseline.read_text().splitlines())
                require(not extra, f"unreviewed imports {extra}")
                verify_dumpbin(rows)
        else:
            require(not data.startswith((b"MZ",b"PK")),name)
        if name.endswith((".exe",".ps1")):
            for token in ("onnxruntime","webview2loader","cfhydrateplaceholder","directml.dll","https://","winhttp.dll","ws2_32.dll","windows.ai.","telemetry.dll"):
                for enc in ("ascii","utf-16le"):
                    payload=data.lower().replace(b"https://github.com/llvm/llvm-project.git ",b"")
                    require(token.encode(enc) not in payload,name+" "+token)
    return {k:hashlib.sha256(v).hexdigest() for k,v in files.items()}

def verify_dumpbin(rows):
    output=Path("imports.txt").read_text(errors="replace").lower()
    for _,sym in rows:
        lib=sym.split("!")[0]
        suffix=".drv" if lib=="winspool" else ".dll"
        require(lib+suffix in output,"DUMPBIN mismatch "+lib)

def audit_sources():
    # A CRT may require dynamic loading. Explicit calls in our application are not allowed.
    project=Path(__file__).resolve().parent.parent
    for p in [*(project/"src").glob("*"),project/"scripts"/"register.ps1",project/"CMakeLists.txt"]:
        if p.name=="app.manifest": continue
        text=p.read_text(encoding="utf-8")
        if p.name=="local.cpp":
            # Only the explicit rejected directory components may mention cloud products.
            text=text.replace('L"OneDrive"','').replace('L"OneDrive - "','')
        marker=re.search(r"\b(?:GetProcAddress|LoadLibrary\w*|WinHttp\w*|InternetOpen\w*|ShellExecute\w*|CreateProcess\w*|GetSystemFirmwareTable|CfHydratePlaceholder|EventWrite\w*|TraceLogging\w*|URLDownload\w*|GetAddrInfo\w*|DirectML|ONNX\w*|OneDrive|WebView2\w*|OpenProcess|Invoke-WebRequest|Start-Process)\b",text,re.I)
        require(not marker,f"{p.name} forbidden source reference: {marker and marker.group()}")

def test(exe):
    require(export_names("d2d1.dll").get(1)=="D2D1CreateFactory","D2D1 ordinal mismatch")
    require(check("KERNEL32.dll","ReadFile")=="kernel32!ReadFile","clean")
    for dll,sym in [("winhttp","WinHttpOpen"),("ws2_32","socket"),("kernel32","GetSystemFirmwareTable"),
                    ("advapi32","EventWriteTransfer"),("kernel32","CfHydratePlaceholder"),
                    ("onnxruntime","OrtGetApiBase"),("kernel32",None),("newlib","Unknown")]:
        try: check(dll+".dll",sym)
        except ValueError: continue
        raise AssertionError(dll)
    data=Path(exe).read_bytes()
    imports(data)
    for path in ("unknown.dll","hidden.onnxe","payload.png"):
        try: scan({path:data})
        except ValueError: continue
        raise AssertionError(path)
    for bad in [b"MZ",data[:100],re.sub(b"kernel32.dll",b"wininet.dll\x00",data,flags=re.I)]:
        try: imports(bad)
        except (ValueError,pefile.PEFormatError): continue
        raise AssertionError("bad PE accepted")
    print("privacy fixtures passed")

if __name__=="__main__":
    if sys.argv[1]=="--test":
        test(sys.argv[2])
    else:
        audit_sources()
        root=Path(sys.argv[1])
        src={p.relative_to(root).as_posix().lower():p.read_bytes() for p in root.rglob("*") if p.is_file()}
        hashes=scan(src)
        with zipfile.ZipFile(sys.argv[2]) as z:
            names=[n for n in z.namelist() if not n.endswith("/")]
            require(len(names)==len(hashes),"extra ZIP members")
            require(scan({n.lower():z.read(n) for n in names})==hashes,"ZIP mismatch")
        print(json.dumps(hashes))
