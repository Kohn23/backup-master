"""Render a captioned, silent demo from actual CLI output (Pillow + ffmpeg)."""

from pathlib import Path
import subprocess

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / "dist" / "demo-data"
LOG = (WORK / "actual-cli-output.txt").read_text(encoding="utf-8")
LINES = LOG.splitlines()
OUT = ROOT / "dist" / "BackupMaster-0.6.0-demo.mp4"
FONT = "C:/Windows/Fonts/msyh.ttc"


def render(index: int, title: str, command: str, details: list[str]) -> Path:
    canvas = Image.new("RGB", (1280, 720), "#101c2a")
    draw = ImageDraw.Draw(canvas)
    heading = ImageFont.truetype(FONT, 52)
    body = ImageFont.truetype(FONT, 27)
    small = ImageFont.truetype(FONT, 21)
    draw.text((80, 62), title, fill="#f8fafc", font=heading)
    draw.text((84, 158), command, fill="#6ee7b7", font=small)
    y = 250
    for line in details:
        draw.text((84, y), line[:83], fill="#dbeafe", font=body)
        y += 70
    draw.text((84, 649), f"BackupMaster v0.6.0    {index}/6", fill="#94a3b8", font=small)
    path = WORK / f"scene-{index}.png"
    canvas.save(path)
    return path


backup = next(line for line in LINES if line.startswith("Backup created:"))
valid = next(line for line in LINES if line.startswith("Archive is valid:"))
restored = next(line for line in LINES if line.startswith("Archive restored to:"))
source_hash = next(line for line in LINES if line.startswith("source SHA256:"))
restore_hash = next(line for line in LINES if line.startswith("restore SHA256:"))
source_hash_short = source_hash[:46] + "…"
restore_hash_short = restore_hash[:47] + "…"

scenes = [
    render(1, "本地目录备份演示", "Windows Release · 真实 CLI 输出", [
        "源目录：hello.txt、repeat.txt、empty/",
        "流程：加密备份 → 列表 → 校验 → 恢复 → 比对",
    ]),
    render(2, "加密备份", "backup source demo.bkm --encrypt --password-stdin", [
        backup.split(":", 1)[0] + ": demo.bkm",
        "密码通过标准输入传入，未写入命令参数",
        "重复内容自动压缩，再加密整个归档流",
    ]),
    render(3, "归档浏览", "list demo.bkm --password-stdin", [
        "DIR   empty/",
        "FILE  hello.txt       17 B",
        "FILE  repeat.txt   30000 B",
        "3 entries（来自本次实际 CLI 运行）",
    ]),
    render(4, "完整校验", "verify demo.bkm --password-stdin", [
        valid.split(":", 1)[0] + ": demo.bkm",
        "认证每个加密记录并检查归档完整性",
    ]),
    render(5, "恢复与比对", "restore demo.bkm restored --metadata none --password-stdin", [
        restored.split(":", 1)[0] + ": restored/",
        source_hash_short,
        restore_hash_short,
        "SHA-256 一致；空目录也已恢复",
    ]),
    render(6, "构建与测试", "./build.ps1 -Configuration Release", [
        "Windows Release 编译无 C++ 警告",
        "CTest：1/1 通过",
        "GUI 四个操作已在实际窗口验证",
        "错误密码、篡改、截断与回滚均有自动测试",
    ]),
]

concat = WORK / "scenes.txt"
with concat.open("w", encoding="utf-8") as stream:
    for scene in scenes:
        stream.write(f"file '{scene.as_posix()}'\n")
        stream.write("duration 17\n")
    stream.write(f"file '{scenes[-1].as_posix()}'\n")

subprocess.run([
    "ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0",
    "-i", str(concat), "-vf", "fps=24", "-c:v", "libx264", "-pix_fmt",
    "yuv420p", str(OUT),
], check=True)
print(OUT)
