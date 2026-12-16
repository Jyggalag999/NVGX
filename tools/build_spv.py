#!/usr/bin/env python3
"""Compile the DXVK extension's compute shaders (src/core/Compute/*.comp) to SPIR-V
headers next to them. The headers are committed, so only a shader change needs this.
Uses glslang from the Vulkan SDK or MSYS2 (mingw64); set GLSLANG to override."""
import os, pathlib, shutil, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent / "src" / "core" / "Compute"
tool = os.environ.get("GLSLANG") or shutil.which("glslang") or shutil.which("glslangValidator") \
	or r"C:\msys64\mingw64\bin\glslang.exe"
env = dict(os.environ)
env["PATH"] = os.path.dirname(tool) + os.pathsep + env.get("PATH", "")

for source in sorted(root.glob("*.comp")):
	out = source.with_suffix(".spv.h")
	name = "Spv" + source.stem
	result = subprocess.run([tool, "-V", "--target-env", "vulkan1.3", "--vn", name, "-o", str(out), str(source)], env=env)
	if result.returncode:
		sys.exit(result.returncode)
	out.write_bytes(out.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
