#!/usr/bin/env python3
"""把 src/graphics/rhi/dx11/shaders.cppm 中的 HLSL 源码编译为 DXBC 字节码，并回写标记区间内的字节数组。

依赖 Windows SDK 自带的 fxc.exe。只修改 "// ---- generated:begin ----" 与 "// ---- generated:end ----"
之间的内容，HLSL 源码本身保持不变。
"""

import pathlib
import re
import shutil
import subprocess
import tempfile

TARGET = pathlib.Path(__file__).resolve().parent.parent / "src/graphics/rhi/dx11/shaders.cppm"
BEGIN = "// ---- generated:begin ----"
END = "// ---- generated:end ----"
SOURCE = re.compile(r'constexpr std::string_view k(\w+)Hlsl = R"hlsl\((.*?)\)hlsl";', re.S)


def find_fxc() -> str:
    found = shutil.which("fxc")
    if found:
        return found
    kits_bin = pathlib.Path(r"C:\Program Files (x86)\Windows Kits\10\bin")
    if kits_bin.is_dir():
        versions = sorted(
            (p for p in kits_bin.iterdir() if p.is_dir() and p.name.startswith("10.")),
            reverse=True,
        )
        for ver in versions:
            candidate = ver / "x64" / "fxc.exe"
            if candidate.is_file():
                return str(candidate)
        fallback = kits_bin / "x64" / "fxc.exe"
        if fallback.is_file():
            return str(fallback)
    raise SystemExit("找不到 Windows SDK 的 fxc.exe，请安装 Windows 10/11 SDK 或将其加入 PATH")


def compile_array(fxc: str, name: str, source: str, directory: pathlib.Path) -> str:
    stage = name[-4:].lower()
    if stage == "vert":
        profile = "vs_5_0"
    elif stage == "frag":
        profile = "ps_5_0"
    else:
        raise SystemExit(f"无法从名称 {name} 推断着色器阶段")

    hlsl = directory / f"{name}.hlsl"
    dxbc = directory / f"{name}.dxbc"
    hlsl.write_text(source.lstrip("\n"), encoding="utf-8")
    subprocess.run(
        [fxc, "/nologo", "/T", profile, "/E", "main", "/O3", "/WX", "/Fo", str(dxbc), str(hlsl)],
        check=True,
    )
    data = dxbc.read_bytes()
    lines = [f"constexpr std::array<std::uint8_t, {len(data)}> k{name}Dxbc {{"]
    # 每行 14 个字节是 clang-format 在 100 列限制下的排版，脚本直接按它输出，生成后无需再格式化
    per_line = 14
    for index in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{byte:02X}u" for byte in data[index : index + per_line])
        lines.append(f"  {chunk},")
    lines.append("};")
    print(f"{name}: {len(data)} bytes")
    return "\n".join(lines)


def main() -> None:
    fxc = find_fxc()
    text = TARGET.read_text(encoding="utf-8")
    begin = text.index(BEGIN)
    end = text.index(END)
    arrays = []
    with tempfile.TemporaryDirectory() as tmp:
        for match in SOURCE.finditer(text):
            arrays.append(compile_array(fxc, match.group(1), match.group(2), pathlib.Path(tmp)))
    if not arrays:
        raise SystemExit("没有找到 HLSL 源码")
    notice = "// 以下字节码由 script/build_dx11_shaders.py 自动生成，请勿手动修改。请修改上方 HLSL 源码。"
    TARGET.write_text(
        text[:begin] + BEGIN + "\n" + notice + "\n" + "\n\n".join(arrays) + "\n" + text[end:],
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
