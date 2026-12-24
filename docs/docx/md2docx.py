# -*- coding: utf-8 -*-
"""把 docs/ 下三份硬件方案 Markdown 转成带排版与图片的 docx（唯一事实源为 .md）。"""
import re
import subprocess
from pathlib import Path

from docx import Document
from docx.enum.table import WD_ALIGN_VERTICAL, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor
from docx.text.paragraph import Paragraph

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs"
OUT = DOCS / "docx"
FILES = ["电磁检测方案.md", "调理板设计方案.md", "主板设计方案.md"]

USABLE_CM = 16.6  # A4 21 cm - 左右边距 2.2 cm x 2
HEADING_COLOR = RGBColor(0x1F, 0x38, 0x64)
SUBHEAD_COLOR = RGBColor(0x2F, 0x54, 0x96)


def set_fonts(style, ascii_font, east_font, size=None, bold=None, color=None):
    style.font.name = ascii_font
    if size is not None:
        style.font.size = Pt(size)
    if bold is not None:
        style.font.bold = bold
    if color is not None:
        style.font.color.rgb = color
    rpr = style.element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.insert(0, rfonts)
    for attr in ("w:ascii", "w:hAnsi", "w:cs"):
        rfonts.set(qn(attr), ascii_font)
    rfonts.set(qn("w:eastAsia"), east_font)


PPR_ORDER = [
    "w:pStyle", "w:keepNext", "w:keepLines", "w:pageBreakBefore", "w:framePr",
    "w:widowControl", "w:numPr", "w:suppressLineNumbers", "w:pBdr", "w:shd",
    "w:tabs", "w:suppressAutoHyphens", "w:kinsoku", "w:wordWrap",
    "w:overflowPunct", "w:topLinePunct", "w:autoSpaceDE", "w:autoSpaceDN",
    "w:bidi", "w:adjustRightInd", "w:snapToGrid", "w:spacing", "w:ind",
    "w:contextualSpacing", "w:mirrorIndents", "w:suppressOverlap", "w:jc",
    "w:textDirection", "w:textAlignment", "w:textboxTightWrap",
    "w:outlineLvl", "w:divId", "w:cnfStyle", "w:rPr", "w:sectPr",
    "w:pPrChange",
]


def add_shading(style_or_el, fill):
    """给段落样式或 tcPr 加底纹。"""
    if hasattr(style_or_el, "get_or_add_pPr"):
        ppr = style_or_el.get_or_add_pPr()
    else:
        ppr = style_or_el
    shd = ppr.find(qn("w:shd"))
    if shd is None:
        shd = OxmlElement("w:shd")
        ppr.append(shd)
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), fill)


def style_document(doc):
    styles = {s.name: s for s in doc.styles}

    normal = styles["Normal"]
    set_fonts(normal, "Times New Roman", "宋体", 10.5)
    normal.paragraph_format.line_spacing = 1.2
    normal.paragraph_format.space_after = Pt(3)

    for name in ("Body Text", "First Paragraph", "Compact"):
        st = styles[name]
        set_fonts(st, "Times New Roman", "宋体", 10.5)
        pf = st.paragraph_format
        if name != "Compact":
            pf.line_spacing = 1.2
            pf.space_after = Pt(3)
        else:
            pf.line_spacing = 1.15
            pf.space_after = Pt(1)
        pf.space_before = Pt(0)

    h1 = styles["Heading 1"]
    set_fonts(h1, "SimHei", "黑体", 20, bold=True, color=HEADING_COLOR)
    h1.paragraph_format.alignment = WD_ALIGN_PARAGRAPH.CENTER
    h1.paragraph_format.space_before = Pt(0)
    h1.paragraph_format.space_after = Pt(8)
    h1.paragraph_format.keep_with_next = True

    h2 = styles["Heading 2"]
    set_fonts(h2, "SimHei", "黑体", 14, bold=True, color=HEADING_COLOR)
    h2.paragraph_format.space_before = Pt(8)
    h2.paragraph_format.space_after = Pt(3)
    h2.paragraph_format.keep_with_next = True

    h3 = styles["Heading 3"]
    set_fonts(h3, "SimHei", "黑体", 12, bold=True, color=SUBHEAD_COLOR)
    h3.paragraph_format.space_before = Pt(6)
    h3.paragraph_format.space_after = Pt(2)
    h3.paragraph_format.keep_with_next = True

    sc = styles["Source Code"]
    set_fonts(sc, "NSimSun", "NSimSun", 8.5)
    sc.paragraph_format.line_spacing = 1.0
    sc.paragraph_format.space_before = Pt(3)
    sc.paragraph_format.space_after = Pt(4)
    sc.paragraph_format.keep_together = True
    add_shading(sc.element, "F2F2F2")
    if sc.element.pPr is not None:
        reorder_children(sc.element.pPr, PPR_ORDER)

    if "Verbatim Char" in styles:
        vc = styles["Verbatim Char"]
        set_fonts(vc, "NSimSun", "NSimSun", 8.5)


def setup_page(doc):
    sec = doc.sections[0]
    sec.page_width = Cm(21)
    sec.page_height = Cm(29.7)
    sec.left_margin = sec.right_margin = Cm(2.2)
    sec.top_margin = Cm(2.3)
    sec.bottom_margin = Cm(2.2)
    sec.header_distance = Cm(1.4)
    sec.footer_distance = Cm(1.25)
    sec.gutter = Cm(0)

    # 页脚页码：第 X 页 / 共 Y 页
    footer_p = sec.footer.paragraphs[0]
    footer_p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    footer_p.paragraph_format.space_before = Pt(0)

    def add_field(paragraph, instr):
        run = paragraph.add_run()
        fld_begin = OxmlElement("w:fldChar")
        fld_begin.set(qn("w:fldCharType"), "begin")
        instr_el = OxmlElement("w:instrText")
        instr_el.set(qn("xml:space"), "preserve")
        instr_el.text = f" {instr} "
        fld_sep = OxmlElement("w:fldChar")
        fld_sep.set(qn("w:fldCharType"), "separate")
        fld_end = OxmlElement("w:fldChar")
        fld_end.set(qn("w:fldCharType"), "end")
        run._r.append(fld_begin)
        run._r.append(instr_el)
        run._r.append(fld_sep)
        run._r.append(fld_end)

    def add_text(text):
        r = footer_p.add_run(text)
        r.font.size = Pt(9)
        r.font.color.rgb = RGBColor(0x59, 0x59, 0x59)

    add_text("第 ")
    add_field(footer_p, "PAGE")
    add_text(" 页 / 共 ")
    add_field(footer_p, "NUMPAGES")
    add_text(" 页")


def disp_width(text):
    width = 0

    for ch in text:
        if ord(ch) > 127:
            width += 2
        else:
            width += 1
    return width


TBL_PR_ORDER = [
    "w:tblStyle", "w:tblpPr", "w:tblOverlap", "w:bidiVisual",
    "w:tblStyleRowBandSize", "w:tblStyleColBandSize", "w:tblW", "w:jc",
    "w:tblCellSpacing", "w:tblInd", "w:tblBorders", "w:shd", "w:tblLayout",
    "w:tblCellMar", "w:tblLook", "w:tblCaption", "w:tblDescription",
]
TR_PR_ORDER = [
    "w:cnfStyle", "w:divId", "w:gridBefore", "w:gridAfter", "w:wBefore",
    "w:wAfter", "w:cantSplit", "w:trHeight", "w:tblHeader", "w:tblCellSpacing",
    "w:jc", "w:hidden",
]
TC_PR_ORDER = [
    "w:cnfStyle", "w:tcW", "w:gridSpan", "w:hMerge", "w:vMerge", "w:tcBorders",
    "w:shd", "w:noWrap", "w:tcMar", "w:textDirection", "w:tcFitText",
    "w:vAlign", "w:hideMark",
]


def reorder_children(parent, order):
    """按 OOXML schema 顺序重排子元素，避免 Word 报文档损坏。"""
    rank = {qn(t): i for i, t in enumerate(order)}
    children = list(parent)
    children.sort(key=lambda el: rank.get(el.tag, len(order)))
    for el in children:
        parent.remove(el)
    for el in children:
        parent.append(el)


def set_table_borders(table):
    tbl_pr = table._tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        el = OxmlElement(f"w:{edge}")
        el.set(qn("w:val"), "single")
        el.set(qn("w:sz"), "4")
        el.set(qn("w:space"), "0")
        el.set(qn("w:color"), "A6A6A6")
        borders.append(el)
    tbl_pr.append(borders)

    margins = OxmlElement("w:tblCellMar")
    for side, val in (("top", 50), ("left", 90), ("bottom", 50), ("right", 90)):
        el = OxmlElement(f"w:{side}")
        el.set(qn("w:w"), str(val))
        el.set(qn("w:type"), "dxa")
        margins.append(el)
    tbl_pr.append(margins)
    reorder_children(tbl_pr, TBL_PR_ORDER)


def format_table(table):
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    set_table_borders(table)

    n_rows, n_cols = len(table.rows), len(table.columns)
    # 按列内容长度估算列宽（含每列最小宽度），避免 pandoc 默认等宽列把短列挤成多行
    weights = []
    mins_cm = []
    for c in range(n_cols):
        lens = [disp_width(table.cell(r, c).text.strip()) for r in range(n_rows)]
        if lens:
            max_len = max(lens)
            avg_len = sum(lens) / len(lens)
        else:
            max_len = 1
            avg_len = 1
        w = max(5.0, min(55.0, 0.6 * max_len + 0.4 * avg_len))
        weights.append(w)
        mins_cm.append(min(3.2, max(1.75, 0.18 * min(max_len, 16) + 0.35)))

    if sum(mins_cm) > USABLE_CM:
        widths_cm = [m * USABLE_CM / sum(mins_cm) for m in mins_cm]
    else:
        extra_cm = USABLE_CM - sum(mins_cm)
        widths_cm = [m + extra_cm * w / sum(weights) for m, w in zip(mins_cm, weights)]

    total_twips = int(USABLE_CM * 567)
    col_twips = [int(total_twips * w / USABLE_CM) for w in widths_cm]

    tbl_pr = table._tbl.tblPr
    tbl_w = tbl_pr.find(qn("w:tblW"))
    if tbl_w is not None:
        tbl_w.set(qn("w:type"), "dxa")
        tbl_w.set(qn("w:w"), str(sum(col_twips)))

    grid = table._tbl.tblGrid
    for i, col in enumerate(grid.findall(qn("w:gridCol"))):
        col.set(qn("w:w"), str(col_twips[i]))

    for r_idx, row in enumerate(table.rows):
        tr_pr = row._tr.get_or_add_trPr()
        cant_split = OxmlElement("w:cantSplit")
        tr_pr.append(cant_split)
        for c_idx, cell in enumerate(row.cells):
            tc_pr = cell._tc.get_or_add_tcPr()
            tc_w = tc_pr.find(qn("w:tcW"))
            if tc_w is None:
                tc_w = OxmlElement("w:tcW")
                tc_pr.append(tc_w)
            tc_w.set(qn("w:type"), "dxa")
            tc_w.set(qn("w:w"), str(col_twips[c_idx]))
            cell.vertical_alignment = WD_ALIGN_VERTICAL.CENTER
            reorder_children(tr_pr, TR_PR_ORDER)
            if r_idx == 0:
                add_shading(tc_pr, "DCE6F1")
            reorder_children(tc_pr, TC_PR_ORDER)
            for p in cell.paragraphs:
                p.paragraph_format.space_before = Pt(0)
                p.paragraph_format.space_after = Pt(0)
                p.paragraph_format.line_spacing = 1.05
                for run in p.runs:
                    run.font.size = Pt(9)
                    if r_idx == 0:
                        run.font.bold = True
                    if run.style is not None and run.style.name == "Verbatim Char":
                        run.font.size = Pt(8.5)


def add_image_captions(doc, md_text):
    alts = re.findall(r"!\[([^\]]*)\]\(([^)]+)\)", md_text)
    img_paras = [p for p in doc.paragraphs if p._p.xpath(".//w:drawing")]
    if len(alts) != len(img_paras):
        raise RuntimeError(f"图片数不一致: md {len(alts)} vs docx {len(img_paras)}")

    img_limits = {
        "参考实现线圈骨架实物图": (7.5, 9.0),
        "参考实现线圈盘建模示意图": (8.0, 9.0),
        "参考实现单通道测量电路原理图": (13.5, 12.0),
        "参考实现运放电路仿真原理图": (13.5, 12.0),
        "TB6612 四路驱动模块接口详解": (13.5, 12.0),
        "IMU963RA 接口说明": (11.0, 9.5),
        "IPS200PRO 引脚说明": (8.0, 10.0),
    }
    for shape, (alt, _) in zip(doc.inline_shapes, alts):
        width_cm = shape.width / 360000.0
        height_cm = shape.height / 360000.0
        max_w, max_h = img_limits.get(alt, (13.5, 15.0))
        scale = min(1.0, max_w / width_cm, max_h / height_cm)
        if scale < 1.0:
            shape.width = Cm(width_cm * scale)
            shape.height = Cm(height_cm * scale)

    for idx, (p, (alt, _)) in enumerate(zip(img_paras, alts), start=1):
        prev = p._p.getprevious()
        if prev is not None and prev.tag == qn("w:p"):
            prev_para = Paragraph(prev, p._parent)
            if prev_para.text.strip():
                prev_para.paragraph_format.keep_with_next = True
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        p.paragraph_format.space_before = Pt(6)
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.keep_with_next = True
        if not alt:
            continue
        cap = doc.add_paragraph()
        cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
        cap.paragraph_format.space_before = Pt(0)
        cap.paragraph_format.space_after = Pt(5)
        run = cap.add_run(f"图 {idx}  {alt}")
        run.font.size = Pt(9)
        run.font.color.rgb = RGBColor(0x59, 0x59, 0x59)
        p._p.addnext(cap._p)


def apply_paragraph_keeps(doc):
    """标题、代码块与列表/表格引导语的跨页控制（避免标题孤行与代码块被拆页）。"""
    paras = doc.paragraphs
    for p in paras:
        if p.style is not None:
            style_name = p.style.name
        else:
            style_name = ""
        if style_name in ("Heading 1", "Heading 2", "Heading 3"):
            p.paragraph_format.keep_with_next = True
        if style_name == "Source Code":
            p.paragraph_format.keep_together = True
        nxt = p._p.getnext()
        is_list_next = (
            nxt is not None
            and nxt.tag == qn("w:p")
            and nxt.xpath("./w:pPr/w:numPr")
        )
        if is_list_next and not p.text.rstrip().endswith(("。", "）", "；")):
            p.paragraph_format.keep_with_next = True


def style_version_line(doc):
    for p in doc.paragraphs:
        if p.text.startswith("版本："):
            for run in p.runs:
                run.font.size = Pt(9.5)
                run.font.color.rgb = RGBColor(0x59, 0x59, 0x59)
            break



def make_board_arch(png_path):
    """把主板 ASCII 架构图重绘为清晰的结构图（Code 块字体下制表符跨平台渲染不可靠）。"""
    from PIL import Image, ImageDraw, ImageFont

    W, H = 1500, 500
    im = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(im)
    font_box = ImageFont.truetype("C:/Windows/Fonts/msyh.ttc", 24, index=0)
    font_small = ImageFont.truetype("C:/Windows/Fonts/msyh.ttc", 21, index=0)
    color_line = "#2F5597"
    color_box = "#EAF1FB"
    color_text = "#1F2937"

    def box(x1, y1, x2, y2, text, font=font_box):
        d.rounded_rectangle([x1, y1, x2, y2], radius=10, fill=color_box, outline=color_line, width=3)
        d.multiline_text(((x1 + x2) / 2, (y1 + y2) / 2), text, font=font, fill=color_text, anchor="mm", align="center", spacing=4)

    def arrow_down(x, y1, y2):
        d.line([(x, y1), (x, y2 - 10)], fill=color_line, width=3)
        d.polygon([(x - 7, y2 - 12), (x + 7, y2 - 12), (x, y2)], fill=color_line)

    def line(p1, p2):
        d.line([p1, p2], fill=color_line, width=3)

    def arrow_left(x1, x2, y):
        line((x1, y), (x2, y))
        d.polygon([(x1, y), (x1 + 12, y - 7), (x1 + 12, y + 7)], fill=color_line)
        d.polygon([(x2, y), (x2 - 12, y - 7), (x2 - 12, y + 7)], fill=color_line)

    # 顶部电池
    box(520, 12, 980, 66, "3S 电池 (9.0–12.6 V)")
    line((750, 66), (750, 92))
    line((260, 92), (1085, 92))
    arrow_down(260, 92, 118)
    arrow_down(1085, 92, 118)

    # 中排
    box(50, 120, 470, 220, "TB6612\n四路版")
    box(800, 120, 1370, 220, "核心板 H750VBT6\n(5V 输入)")
    d.line([(470, 195), (800, 195)], fill=color_line, width=3)
    d.polygon([(470, 195), (482, 188), (482, 202)], fill=color_line)
    d.polygon([(800, 195), (788, 188), (788, 202)], fill=color_line)
    d.multiline_text((635, 160), "PWM×4 / DIR×8\n/ STBY", font=font_small, fill=color_text, anchor="mm", align="center", spacing=2)

    # 底排
    box(30, 330, 220, 430, "MG310×4\n电机")
    arrow_down(125, 220, 328)
    d.text((125, 255), "M1–M4", font=font_small, fill=color_text, anchor="mm")

    box(240, 330, 420, 430, "编码器×4\n(3.3V)")
    box(440, 330, 640, 430, "电磁调理板\n4 路模拟")
    box(660, 330, 770, 430, "IMU\n963")
    box(790, 330, 890, 430, "屏\nIPS")
    box(910, 330, 1010, 430, "按键")
    box(1030, 330, 1190, 430, "NRF24\n(SPI3)")
    box(1210, 330, 1390, 430, "ToF\n(I2C2)")

    # 核心板到底排各模块的总线
    line((1085, 220), (1085, 285))
    line((125, 285), (1300, 285))
    for x in (125, 330, 540, 715, 840, 960, 1110, 1300):
        arrow_down(x, 285, 328)

    im.save(png_path)


def replace_board_diagram(doc, png_path):
    for p in doc.paragraphs:
        if p.style is not None and p.style.name == "Source Code" and "3S 电池" in p.text and "TB6612" in p.text:
            for r in list(p.runs):
                r._r.getparent().remove(r._r)
            p.style = doc.styles["Body Text"]
            p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            p.paragraph_format.space_before = Pt(4)
            p.paragraph_format.space_after = Pt(6)
            p.add_run().add_picture(str(png_path), width=Cm(14.0))
            break


def convert(name):
    md_path = DOCS / name
    out_path = OUT / (md_path.stem + ".docx")
    subprocess.run(
        ["pandoc", str(md_path), "-f", "gfm", "-t", "docx", "-o", str(out_path),
         f"--resource-path={DOCS}"],
        check=True,
        cwd=str(DOCS),
    )
    md_text = md_path.read_text(encoding="utf-8")
    doc = Document(str(out_path))
    style_document(doc)
    setup_page(doc)
    for table in doc.tables:
        format_table(table)
    add_image_captions(doc, md_text)
    if md_path.stem == "主板设计方案":
        arch_png = ROOT / ".tmp" / "board_arch.png"
        arch_png.parent.mkdir(parents=True, exist_ok=True)
        make_board_arch(arch_png)
        replace_board_diagram(doc, arch_png)
    apply_paragraph_keeps(doc)
    style_version_line(doc)
    doc.save(str(out_path))
    print("built:", out_path)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        convert(name)


if __name__ == "__main__":
    main()
