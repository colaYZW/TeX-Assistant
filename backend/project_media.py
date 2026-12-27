"""In-memory figure recipes for the project writer. No script evaluation or file I/O.

The transaction, not the renderer, resolves and verifies each source. Imported
panels are decoded and re-encoded so a PDF cannot carry through an attachment,
action, hidden page, uncropped pixels or photo metadata.
"""
from __future__ import annotations

from io import BytesIO
import math
import re
import threading
from typing import Callable

from project_store import MAX_FILE_BYTES, ProjectFileError


_RENDER_LOCK = threading.Lock()  # MuPDF must not run concurrently on two worker threads.
_MAX_PIXELS = 16_000_000
_INK = (0.12, 0.20, 0.29)
_PALETTE = ('235789', 'B55321', '137A6A', '764E94', '986E08', '944061')


class _MediaError(ValueError):
    """Safe-to-display validation errors without filenames or document contents."""


def _require(condition, message):
    if not condition:
        raise _MediaError(message)


def _integer(value, low, high):
    _require(type(value) is int and low <= value <= high, f'请填写 {low} 至 {high} 之间的整数。')
    return value


def _numbers(values, count):
    _require(isinstance(values, list) and len(values) == count and
             all(type(x) in (int, float) and abs(x) <= 1e30 and math.isfinite(x) for x in values),
             '坐标或数据序列包含无效数值，或长度不一致。')
    return values


def _label(value):
    if isinstance(value, str):
        value = value.replace('\u3000', ' ')
    _require(isinstance(value, str) and len(value) <= 160 and value.isprintable(),
             '标题和图注请使用不超过 160 字的单行文字。')
    return value.strip()


def _dimensions(width, height):
    _require(width > 0 and height > 0 and max(width, height) <= 6000 and width * height <= _MAX_PIXELS,
             '输出画布过大或过小，请调整尺寸或分栏。')


def _source(panel, read_source, budget, pdf, image, as_pdf, dpi):
    name = panel.get('source')
    _require(isinstance(name, str) and name.strip() and len(name) <= 1024,
             '每个分图都需要提供项目中的图片或 PDF。')
    try:
        data = read_source(name)
    except ProjectFileError:
        raise
    except ValueError as exc:
        # The project controller explains changes to named files and pasted
        # attachments. Preserve those checks separately from decoder errors.
        raise _MediaError(str(exc)) from None
    _require(isinstance(data, bytes) and 0 < len(data) <= MAX_FILE_BYTES, '源文件为空或超过 32 MiB。')
    budget[0] -= len(data)
    _require(budget[0] >= 0, '本次组图读取的文件总量超过 96 MiB。')
    page_no = _integer(panel.get('page', 1), 1, 10000)
    x0, y0, x1, y1 = _numbers(panel.get('crop', [0, 0, 1, 1]), 4)
    _require(0 <= x0 < x1 <= 1 and 0 <= y0 < y1 <= 1, '裁剪范围请按左、上、右、下给出 0 到 1 的比例。')
    is_pdf = data.startswith(b'%PDF-')
    try:
        if is_pdf:
            with pdf.open(stream=data, filetype='pdf') as doc:
                _require(not doc.needs_pass and page_no <= len(doc) <= 10000 and doc.xref_length() <= 100000,
                         '源 PDF 加密、页码无效或对象过多。')
                page = doc[page_no - 1]
                w, h = page.rect.width, page.rect.height
                _require(0 < min(w, h) and max(w, h) <= 14400, '源 PDF 页面尺寸异常。')
                pixels = sum(row[2] * row[3] for row in page.get_images())
        else:
            _require(page_no == 1, '普通图片只有第 1 页。')
            with image.open(BytesIO(data), formats=['JPEG', 'PNG']) as im:
                w, h = im.size
                pixels = w * h
                _require(getattr(im, 'n_frames', 1) == 1, '请使用静态 PNG 或 JPEG。')
                if im.getexif().get(274, 1) in (5, 6, 7, 8):
                    w, h = h, w
    except _MediaError:
        raise
    except Exception:
        raise _MediaError('无法读取分图，请检查是否为有效 PNG、JPEG 或 PDF。') from None
    budget[1] -= pixels
    _require(pixels <= 40_000_000 and budget[1] >= 0, '分图解码尺寸超过限制，请先缩小源图片。')
    panel_w, panel_h = (x1 - x0) * w, (y1 - y0) * h
    _require(min(panel_w, panel_h) >= 0.5, '分图裁剪范围太小。')
    ratio = panel_w / panel_h
    _require(0.03 <= ratio <= 32, '分图过窄或过长，请检查裁剪范围。')

    def raster(width, height):
        _dimensions(width, height)
        if is_pdf:
            with pdf.open(stream=data, filetype='pdf') as doc:
                page = doc[page_no - 1]
                rect = pdf.Rect(w * x0, h * y0, w * x1, h * y1)
                scale = min(width / rect.width, height / rect.height)
                pix = page.get_pixmap(matrix=pdf.Matrix(scale, scale), clip=rect, annots=False)
                out = image.frombytes('RGB', (pix.width, pix.height), pix.samples)
        else:
            from PIL import ImageOps
            with image.open(BytesIO(data), formats=['JPEG', 'PNG']) as im:
                box = (round(w * x0), round(h * y0), round(w * x1), round(h * y1))
                _require(box[0] < box[2] and box[1] < box[3], '裁剪后分图不足一个像素。')
                oriented = ImageOps.exif_transpose(im) if im.getexif().get(274,1) != 1 else im
                out = oriented.crop(box)
                out = out.convert('RGBA' if 'A' in out.getbands() or 'transparency' in out.info else 'RGB')
        out.info.clear()
        if out.size != (width, height):
            out = out.resize((width, height), image.Resampling.LANCZOS)
        output = BytesIO()
        if as_pdf and out.mode == 'RGB' and not out.getcolors(1024):
            out.save(output, 'JPEG', quality=94, subsampling=0)
        else:
            out.save(output, 'PNG', dpi=(dpi,dpi))
        return output.getvalue()

    return ratio, _label(panel.get('caption', '')), raster


class _Canvas:
    """Layout in output pixels, physical size in PDF points."""
    def __init__(self, doc, pdf, width, height, dpi, as_pdf):
        _dimensions(width, height)
        self.w, self.h = width, height
        self.scale = 72 / dpi if as_pdf else 1
        self.page = doc.new_page(width=width*self.scale, height=height*self.scale)
        self.pdf = pdf
        self.font = None

    def point(self, x, y):
        return x*self.scale, y*self.scale

    def text(self, x, y, text, size, span, align='center'):
        if not text:
            return
        if self.font is None:
            self.font = self.pdf.Font('china-s')
            self.page.insert_font(fontname='FigureText', fontbuffer=self.font.buffer)
        _require(all(self.font.has_glyph(ord(ch)) for ch in text), '字体不支持标题或图注中的个别字符。')
        advance = self.font.text_length(text, fontsize=1)
        size = min(size, span/max(advance, 0.01))
        _require(size >= self.w*0.010, '图中文字过长，请缩短图注、图例或减少列数。')
        x -= advance * size * {'left': 0, 'center': .5, 'right': 1}[align]
        self.page.insert_text(self.point(x, y + .34*size), text, fontname='FigureText',
                              fontsize=size*self.scale, color=_INK)


def _figure(spec, read_source, doc, pdf, image, width, height, dpi, as_pdf):
    panels = spec.get('panels', [spec])
    _require(isinstance(panels, list) and 1 <= len(panels) <= 12 and
             all(isinstance(p, dict) for p in panels) and not ('panels' in spec and 'source' in spec),
             '请提供 1 至 12 个分图，单图 source 和 panels 二选一。')
    columns = _integer(spec.get('columns', min(2, len(panels))), 1, 6)
    title = _label(spec.get('title', ''))
    gap = round(width*.018)
    header = round(width*.068) if title else 0
    budget = [96*1024*1024, 120_000_000]
    rows = []
    for start in range(0, len(panels), columns):
        row = [_source(panel, read_source, budget, pdf, image, as_pdf, dpi)
               for panel in panels[start:start+columns]]
        row_h = (width-gap*(len(row)-1)) / sum(item[0] for item in row)
        if rows and len(row) < columns:
            row_h = min(row_h, rows[-1][1])
        rows.append((row, row_h, round(width*.046) if any(p[1] for p in row) else 0))
    fixed = header + sum(r[2] for r in rows) + gap*(len(rows)-1)
    total = sum(r[1] for r in rows)
    height = height if height is not None else round(fixed+total)
    _dimensions(width, height)
    factor = min(1, (height-fixed)/total)
    _require(factor > 0, '图高不足，请增加高度或省略 height。')
    if len(panels) == 1 and not fixed and not as_pdf and abs(total-height) < 1:
        return rows[0][0][0][2](width, height)
    canvas = _Canvas(doc, pdf, width, height, dpi, as_pdf)
    offset = (height-fixed-total*factor)/2
    canvas.text(width/2, offset+header*.42, title, width*.035, width*.98)
    y = offset+header
    for row, natural_h, bottom in rows:
        h = natural_h*factor
        x = (width-sum(p[0]*h for p in row)-gap*(len(row)-1))/2
        for ratio, caption, render in row:
            w = ratio*h
            data = render(round(w), round(h))
            box = pdf.Rect(*canvas.point(x,y), *canvas.point(x+w,y+h))
            canvas.page.insert_image(box, stream=data, keep_proportion=False)
            canvas.text(x+w/2, y+h+bottom*.52, caption, width*.024, w*.97)
            x += w+gap
        y += h+bottom+gap


def _plot(spec, doc, pdf, width, height, dpi, as_pdf):
    series = spec.get('series')
    _require(isinstance(series, list) and 1 <= len(series) <= len(_PALETTE) and
             all(isinstance(s, dict) for s in series), '请提供 1 至 6 组数据。')
    bars = spec.get('kind') == 'bar'
    _require(spec.get('kind','line') in ('line','bar'), '图表仅支持 line 折线图和 bar 柱状图。')
    x = spec.get('x')
    _require(isinstance(x,list) and 2 <= len(x) <= (50 if bars else 2000), '横坐标数量不在可用范围。')
    _numbers(x, len(x))
    _require(all(a<b for a,b in zip(x,x[1:])), '横坐标必须严格递增。')
    curves = [_numbers(s.get('y'), len(x)) for s in series]
    height = height if height is not None else round(width*.62)
    _require(.45 <= height/width <= 2, '图表高宽比应在 0.45 至 2 之间。')
    canvas = _Canvas(doc, pdf, width, height, dpi, as_pdf)
    title, xlabel, ylabel = (_label(spec.get(k,'')) for k in ('title','xlabel','ylabel'))
    canvas.text(.5*width,.035*width,title,.034*width,.96*width)
    legends = (len(series)+2)//3
    top = width*(.07 + (.062 if title else 0) + legends*.044)
    bottom = height - width*(.096 if xlabel else .054)
    left, right = width*.133, width*.954
    canvas.text(left,top-.026*width,ylabel,.022*width,right-left,'left')
    canvas.text((left+right)/2,height-.024*width,xlabel,.023*width,right-left)
    lo,hi = min(map(min,curves)), max(map(max,curves))
    if bars:
        lo,hi = min(0,lo),max(0,hi)
    if lo==hi:
        span = max(abs(lo)*.1,1)
        lo,hi = lo-span,hi+span
    py = lambda val: bottom - (bottom-top)*(val-lo)/(hi-lo)
    step = (right-left)/len(x)
    px = lambda i: left+step*(i+.5) if bars else left+(right-left)*(x[i]-x[0])/(x[-1]-x[0])
    point, unit = canvas.point,width*canvas.scale
    def line(a,b,color,thickness):
        canvas.page.draw_line(point(*a),point(*b),color=color,width=unit*thickness)
    for i in range(5):
        v = lo+(hi-lo)*i/4
        line((left,py(v)),(right,py(v)),(.82,.86,.90),.0011)
        canvas.text(left-.012*width,py(v),f'{v:.5g}',.020*width,.112*width,'right')
    line((left,top),(left,bottom),_INK,.0016)
    baseline = py(0) if bars else bottom
    line((left,baseline),(right,baseline),_INK,.0016)
    ticks = min(len(x),6)
    for i in range(ticks):
        idx = round((len(x)-1)*i/(ticks-1))
        v = x[idx] if bars else x[0]+(x[-1]-x[0])*i/(ticks-1)
        tx = px(idx) if bars else left+(right-left)*i/(ticks-1)
        canvas.text(tx,bottom+.023*width,f'{v:.5g}',width*.020,width*.088)
    for j,entry in enumerate(series):
        hexcolor = str(entry.get('color',_PALETTE[j])).removeprefix('#')
        _require(re.fullmatch('[a-fA-F0-9]{6}',hexcolor), '曲线颜色应为六位十六进制色值。')
        color = tuple(int(hexcolor[k:k+2],16)/255 for k in (0,2,4))
        label = _label(entry.get('label','' if len(series)==1 else f'系列 {j+1}'))
        if label:
            dx = width*.90/min(len(series),3)
            lx = width*.10+dx*(j%3)
            ly = width*((.087 if title else .024)+.044*(j//3))
            line((lx,ly),(lx+.033*width,ly),color,.005)
            canvas.text(lx+.045*width,ly,label,.022*width,dx-.059*width,'left')
        points = [point(px(k),py(v)) for k,v in enumerate(curves[j])]
        if bars:
            bar = step*.78/len(series)
            for k,v in enumerate(curves[j]):
                if v:
                    x0 = px(k)+bar*(j-len(series)/2)
                    rect = pdf.Rect(*point(x0,baseline),*point(x0+.92*bar,py(v))).normalize()
                    canvas.page.draw_rect(rect,color=None,fill=color)
        else:
            canvas.page.draw_polyline(points, color=color, width=unit*.0034, lineJoin=1)
            if len(x)<=20:
                for xy in points:
                    canvas.page.draw_circle(xy,unit*.005,color=color,fill=(1,1,1),width=unit*.0024)


def render_media(spec: dict, extension: str, read_source: Callable[[str], bytes]) -> bytes:
    """Return a fresh, one-page PDF or PNG. All source reads go through the transaction."""
    _require(extension in ('.pdf','.png') and isinstance(spec,dict) and spec.get('op') in ('figure','plot'),
             '请使用 figure 或 plot 生成 PDF 或 PNG。')
    width = _integer(spec.get('width',1800),32,6000)
    height = _integer(spec['height'],32,6000) if 'height' in spec else None
    dpi = _integer(spec.get('dpi',300),72,600)
    as_pdf = extension=='.pdf'
    try:
        import pymupdf as pdf
        from PIL import Image
    except ImportError:
        raise ValueError('生成组图需要当前 Python 环境中的 PyMuPDF 和 Pillow。') from None
    try:
        with _RENDER_LOCK, pdf.open() as doc:
            return _render(spec, read_source, pdf, Image, doc, width, height, dpi, as_pdf)
    except (ProjectFileError, _MediaError):
        raise
    except Exception:
        raise ValueError('无法生成图件，请检查分图、源文件和输出参数。') from None


def _render(spec, read_source, pdf, image, doc, width, height, dpi, as_pdf):
    data = None
    if spec['op'] == 'plot':
        _plot(spec, doc, pdf, width, height, dpi, as_pdf)
    else:
        data = _figure(spec, read_source, doc, pdf, image, width, height, dpi, as_pdf)
    if data is None:
        if as_pdf:
            if doc[0].get_fonts():
                doc.subset_fonts()
            data = doc.tobytes(garbage=4, deflate=True, no_new_id=True)
        else:
            pix = doc[0].get_pixmap(annots=False)
            pix.set_dpi(dpi, dpi)
            data = pix.tobytes('png')
    _require(0 < len(data) <= MAX_FILE_BYTES, '输出文件超过 32 MiB，请缩小尺寸。')
    return data
