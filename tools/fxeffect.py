"""Compile-checks a shader the way the game does: whole file as fx_2_0, flags 0, no entry point (ShaderCompiler.cpp).

Usage:  py -3 tools/fxeffect.py <file.fx.hlsl>
"""
import ctypes, sys
d=ctypes.WinDLL('d3dcompiler_47.dll')
path=sys.argv[1]; src=open(path,'rb').read()
code=ctypes.c_void_p(); err=ctypes.c_void_p()
hr=d.D3DCompile(src, len(src), path.encode(), None, ctypes.c_void_p(1), None, b'fx_2_0', 0, 0, ctypes.byref(code), ctypes.byref(err))
print('OK' if hr==0 else 'FAIL %x'%(hr&0xffffffff))
if err.value:
    vt=ctypes.cast(ctypes.cast(err,ctypes.POINTER(ctypes.c_void_p))[0],ctypes.POINTER(ctypes.c_void_p))
    gp=ctypes.WINFUNCTYPE(ctypes.c_void_p,ctypes.c_void_p)(vt[3]); gs=ctypes.WINFUNCTYPE(ctypes.c_size_t,ctypes.c_void_p)(vt[4])
    m=ctypes.string_at(gp(err),gs(err)).decode(errors='replace')
    print('\n'.join(l.split('Effects\\')[-1] for l in m.splitlines() if 'error' in l.lower())[:1200])
