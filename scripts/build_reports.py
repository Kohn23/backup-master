"""Create course PDF reports from the repository Markdown sources.

Run with the Codex bundled Python runtime, which includes ReportLab.
"""

from html import escape
from pathlib import Path
import re

from reportlab.lib import colors
from reportlab.lib.enums import TA_LEFT
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (
    KeepTogether, Paragraph, SimpleDocTemplate, Spacer, Table, TableStyle,
)


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "dist" / "release"
OUTPUT.mkdir(parents=True, exist_ok=True)
pdfmetrics.registerFont(TTFont("YaHei", "C:/Windows/Fonts/msyh.ttc", subfontIndex=0))

BASE = dict(fontName="YaHei", textColor=colors.HexColor("#1f2937"),
            alignment=TA_LEFT, wordWrap="CJK")
STYLES = {
    "title": ParagraphStyle("title", fontSize=21, leading=31, spaceAfter=18, **BASE),
    "h2": ParagraphStyle("h2", fontSize=14, leading=23, spaceBefore=16,
                         spaceAfter=8, **BASE),
    "h3": ParagraphStyle("h3", fontSize=11.5, leading=18, spaceBefore=12,
                         spaceAfter=6, **BASE),
    "body": ParagraphStyle("body", fontSize=9.8, leading=17, spaceAfter=8,
                           **BASE),
    "table": ParagraphStyle("table", fontSize=8.1, leading=12, **BASE),
    "code": ParagraphStyle("code", fontSize=7.7, leading=12,
                           backColor=colors.HexColor("#f1f5f9"),
                           borderPadding=6, spaceAfter=8, **BASE),
}


def inline(value: str) -> str:
    value = escape(value)
    value = re.sub(r"\*\*(.*?)\*\*", r"<b>\1</b>", value)
    value = re.sub(r"`([^`]+)`", r"<font color='#0f766e'>\1</font>", value)
    value = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", value)
    return value


def table_from(lines: list[str]) -> Table:
    rows = []
    for line in lines:
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if all(re.fullmatch(r":?-{2,}:?", cell) for cell in cells):
            continue
        rows.append([Paragraph(inline(cell), STYLES["table"]) for cell in cells])
    cols = max(len(row) for row in rows)
    for row in rows:
        row.extend([Paragraph("", STYLES["table"])] * (cols - len(row)))
    widths = {2: [145, 362], 3: [65, 133, 309],
              4: [55, 190, 207, 55]}.get(cols, [507 / cols] * cols)
    result = Table(rows, colWidths=widths, repeatRows=1, hAlign="LEFT")
    result.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#dbeafe")),
        ("GRID", (0, 0), (-1, -1), 0.35, colors.HexColor("#cbd5e1")),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 6),
        ("RIGHTPADDING", (0, 0), (-1, -1), 6),
        ("TOPPADDING", (0, 0), (-1, -1), 5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
    ]))
    return result


def diagram_from(code: list[str]):
    first = code[0] if code else ""
    if first.startswith("flowchart LR"):
        rows = [["CLI / GUI", "→", "ArchiveService", "→", "扫描、格式、RLE、加密"],
                ["", "", "↓", "", "元数据、链接、清单校验"]]
        widths = [95, 25, 115, 25, 247]
    elif first.startswith("classDiagram"):
        rows = [["BackupOptions", "→", "ArchiveService", "←", "RestoreOptions"],
                ["归档、筛选、密码", "", "backup / restore\nlist / verify", "",
                 "元数据模式、密码"]]
        widths = [125, 25, 207, 25, 125]
    elif first.startswith("sequenceDiagram"):
        rows = [["用户", "CLI / GUI", "ArchiveService", "编解码器"],
                ["发起备份 →", "传递选项 →", "扫描、筛选 →", "写入记录"],
                ["← 结果或错误", "← 归档路径", "← 最终归档", ""]]
        widths = [85, 130, 147, 145]
    else:
        rows = [["扫描条目", "→", "识别文件类型", "→", "验证引用目标"],
                ["普通文件 / 文件 ID", "→", "筛选后分组", "→", "首路径保存数据"],
                ["符号链接 / 联接", "→", "归档内目标", "→", "恢复时重映射"]]
        widths = [130, 25, 125, 25, 202]
    data = []
    for row in rows:
        data.append([Paragraph(escape(cell).replace("\n", "<br/>"),
                               STYLES["table"]) for cell in row])
    visual = Table(data, colWidths=widths, hAlign="LEFT")
    visual.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), colors.HexColor("#e0f2fe")),
        ("BOX", (0, 0), (-1, -1), 0.7, colors.HexColor("#94a3b8")),
        ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
        ("TOPPADDING", (0, 0), (-1, -1), 11),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 11),
    ]))
    return KeepTogether([visual, Spacer(1, 12)])


def elements(source: str):
    lines = source.splitlines()
    story = []
    index = 0
    while index < len(lines):
        line = lines[index].strip()
        if not line:
            index += 1
            continue
        if line.startswith("```"):
            language = line[3:].strip()
            code = []
            index += 1
            while index < len(lines) and not lines[index].startswith("```"):
                code.append(escape(lines[index]))
                index += 1
            if language == "mermaid" and code:
                story.append(diagram_from(code))
            elif code:
                story.append(Paragraph("<br/>".join(code), STYLES["code"]))
            index += 1
            continue
        if line.startswith("|"):
            block = []
            while index < len(lines) and lines[index].strip().startswith("|"):
                block.append(lines[index])
                index += 1
            story.extend([table_from(block), Spacer(1, 10)])
            continue
        if line.startswith("# "):
            story.append(Paragraph(inline(line[2:]), STYLES["title"]))
        elif line.startswith("## "):
            story.append(Paragraph(inline(line[3:]), STYLES["h2"]))
        elif line.startswith("### "):
            story.append(Paragraph(inline(line[4:]), STYLES["h3"]))
        elif line.startswith("- "):
            story.append(Paragraph("•  " + inline(line[2:]), STYLES["body"]))
        else:
            paragraph = [line]
            while index + 1 < len(lines) and lines[index + 1].strip() and not (
                lines[index + 1].startswith(("#", "|", "```", "- "))
            ):
                index += 1
                paragraph.append(lines[index].strip())
            story.append(Paragraph(inline(" ".join(paragraph)), STYLES["body"]))
        index += 1
    return story


def page_footer(canvas, document):
    canvas.saveState()
    canvas.setFont("YaHei", 8)
    canvas.setFillColor(colors.HexColor("#64748b"))
    canvas.drawString(45, 29, "BackupMaster · 软件开发综合实验")
    canvas.drawRightString(A4[0] - 45, 29, str(document.page))
    canvas.restoreState()


for stem in ("requirements", "system-design", "test-report", "traceability"):
    target = OUTPUT / f"BackupMaster-0.6.0-{stem}.pdf"
    document = SimpleDocTemplate(str(target), pagesize=A4, leftMargin=45,
                                 rightMargin=43, topMargin=45, bottomMargin=49)
    source = (ROOT / "docs" / f"{stem}.md").read_text(encoding="utf-8")
    document.build(elements(source), onFirstPage=page_footer,
                   onLaterPages=page_footer)
    print(target)
