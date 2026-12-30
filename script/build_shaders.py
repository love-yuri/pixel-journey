#!/usr/bin/env python3
"""把 shaders.cppm 中的 GLSL 源码编译为 SPIR-V，并回写该文件里标记区间内的字节数组。

依赖 glslc 与 spirv-val。只修改 "// ---- generated:begin ----" 与 "// ---- generated:end ----"
之间的内容，GLSL 源码本身保持不变。
"""

import pathlib
import re
import struct
import subprocess
import tempfile

TARGET = pathlib.Path(__file__).resolve().parent.parent / "src/graphics/rhi/vulkan/shaders.cppm"
BEGIN = "// ---- generated:begin ----"
END = "// ---- generated:end ----"
SOURCE = re.compile(r'constexpr std::string_view k(\w+)Glsl = R"glsl\((.*?)\)glsl";', re.S)


def compile_array(name: str, source: str, directory: pathlib.Path) -> str:
    stage = name[-4:].lower()
    if stage not in ("vert", "frag"):
        raise SystemExit(f"无法从名称 {name} 推断着色器阶段")
    glsl = directory / f"{name}.{stage}"
    spv = directory / f"{name}.spv"
    # #version 之前只允许空白和注释，源码开头的换行因此保留
    glsl.write_text(source.lstrip("\n"), encoding="utf-8")
    subprocess.run(["glslc", "-O", f"-fshader-stage={stage}", str(glsl), "-o", str(spv)], check=True)
    subprocess.run(["spirv-val", str(spv)], check=True)
    data = spv.read_bytes()
    words = struct.unpack(f"<{len(data) // 4}I", data)
    # 数组位于 export 块内，不需要再写 export
    lines = [f"constexpr std::array<std::uint32_t, {len(words)}> k{name}Spv {{"]
    for index in range(0, len(words), 8):
        chunk = ", ".join(f"0x{word:08X}u" for word in words[index:index + 8])
        lines.append(f"  {chunk},")
    lines.append("};")
    print(f"{name}: {len(words)} words")
    return "\n".join(lines)


def main() -> None:
    text = TARGET.read_text(encoding="utf-8")
    begin = text.index(BEGIN)
    end = text.index(END)
    arrays = []
    with tempfile.TemporaryDirectory() as tmp:
        for match in SOURCE.finditer(text):
            arrays.append(compile_array(match.group(1), match.group(2), pathlib.Path(tmp)))
    if not arrays:
        raise SystemExit("没有找到 GLSL 源码")
    notice = "// 以下字节码由 script/build_shaders.py 自动生成，请勿手动修改。请修改上方 GLSL 源码。"
    TARGET.write_text(
        text[:begin] + BEGIN + "\n" + notice + "\n" + "\n\n".join(arrays) + "\n" + text[end:],
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
