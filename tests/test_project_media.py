"""Local, synthetic media only. All inputs and outputs stay in memory."""
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from project_media import render_media
from project_store import ProjectFileError

try:
    import pymupdf as pdf
    from PIL import Image, PngImagePlugin
except ImportError:
    pdf = None


def tiles(fmt='PNG'):
    canvas = Image.new('RGB', (240, 120), (200, 15, 15))
    canvas.paste((15, 15, 200), (120, 0, 240, 120))
    output = BytesIO()
    info = PngImagePlugin.PngInfo()
    info.add_text('Comment', 'SENSITIVE-METADATA')
    canvas.save(output, fmt, pnginfo=info)
    return output.getvalue()


def reference():
    with pdf.open() as source:
        first = source.new_page(width=200, height=100)
        first.insert_text((25, 42), 'Page not selected')
        page = source.new_page(width=200, height=100)
        page.draw_rect((0, 0, 100, 100), color=None, fill=(0, .7, 0))
        page.insert_text((120, 42), 'Off panel')
        page.insert_link({'kind': pdf.LINK_URI, 'from': pdf.Rect(0, 0, 90, 80), 'uri': 'https://example.invalid/'})
        source.set_metadata({'author': 'SENSITIVE-METADATA'})
        source.embfile_add('entry.txt', b'embedded private content')
        return source.tobytes()


@unittest.skipIf(pdf is None, 'Media features require PyMuPDF and Pillow')
class ProjectMediaTest(unittest.TestCase):
    def setUp(self):
        self.data = {'a.png': tiles(), 'b.jpg': tiles('JPEG'), 'c.pdf': reference()}
        self.sample = dict(op='figure', columns=2, title='比较结果', width=1200, dpi=300,
                           panels=[dict(source='a.png', caption='甲组', crop=[.5, 0, 1, 1]),
                                   dict(source='c.pdf', caption='乙组', page=2, crop=[0, 0, .5, 1])])

    def test_vector_text_correct_pdf_page_and_no_leak_of_hidden_data(self):
        requests = []

        def read(name):
            requests.append(name)
            return self.data[name]

        result = render_media(self.sample, '.pdf', read)
        self.assertEqual(requests, ['a.png', 'c.pdf'])
        self.assertNotIn(b'SENSITIVE-METADATA', result)
        self.assertNotIn(b'example.invalid', result)
        with pdf.open(stream=result, filetype='pdf') as doc:
            self.assertEqual(len(doc), 1)
            self.assertEqual(doc.embfile_count(), 0)
            page = doc[0]
            self.assertAlmostEqual(page.rect.width, 288, places=2)
            self.assertEqual(page.get_text().split(), ['比较结果', '甲组', '乙组'])
            self.assertEqual(page.get_links(), [])
            self.assertEqual(len(page.get_images()), 2)
            self.assertGreater(len(page.get_fonts()), 0)
            self.assertFalse(page.get_xobjects())
            left, right = page.get_image_info()
            self.assertLess(left['bbox'][2], right['bbox'][0])
            raster = page.get_pixmap()
            blue = raster.pixel(68, 72)
            green = raster.pixel(220, 72)
            self.assertGreater(blue[2], blue[0]+120)
            self.assertGreater(green[1], green[2]+120)

    def test_single_panel_conversion_scale_and_crop(self):
        for name in ['a.png', 'b.jpg']:
            result = render_media(dict(op='figure', source=name, crop=[0, 0, .5, 1], width=120),
                                  '.png', self.data.__getitem__)
            self.assertNotIn(b'SENSITIVE-METADATA', result)
            with Image.open(BytesIO(result)) as image:
                self.assertEqual(image.size, (120, 120))
                self.assertGreater(image.getpixel((32, 60))[0], 180)
                self.assertAlmostEqual(image.info['dpi'][0], 300, places=1)

    def test_unlabelled_panel_does_not_embed_unused_font(self):
        result = render_media(dict(op='figure', source='a.png', width=240), '.pdf', self.data.get)
        with pdf.open(stream=result, filetype='pdf') as doc:
            self.assertFalse(doc[0].get_fonts())
            self.assertLess(len(result), 20000)

    def test_multi_row_png_and_requested_dimensions(self):
        example = dict(self.sample, height=1200,
                       panels=self.sample['panels'] + [dict(source='b.jpg', caption='对照组')])
        result = render_media(example, '.png', self.data.get)
        with Image.open(BytesIO(result)) as image:
            self.assertEqual(image.size, (1200, 1200))
            self.assertEqual(image.format, 'PNG')
            self.assertIsNotNone(image.getbbox())

    def test_line_and_grouped_bar_charts_are_vector_graphics(self):
        for kind in ('line', 'bar'):
            spec = dict(op='plot', kind=kind, title='方案比较', xlabel='时点', ylabel='收益',
                        x=[1, 2, 3, 4], series=[dict(label='方案甲', y=[-2, 1, 4, 3]),
                                               dict(label='方案乙', y=[0, 1, 2, 3])])
            result = render_media(spec, '.pdf', lambda _: self.fail('Chart cannot read source files'))
            with pdf.open(stream=result, filetype='pdf') as doc:
                self.assertEqual(len(doc[0].get_images()), 0)
                self.assertGreater(len(doc[0].get_drawings()), 9)
                terms = doc[0].get_text()
                for label in ('时点', '收益', '方案比较', '方案甲', '方案乙'):
                    self.assertIn(label, terms)
                for word in doc[0].get_text('words'):
                    self.assertTrue(doc[0].rect.contains(pdf.Rect(word[:4])))

    def test_constant_series_can_be_exported_to_png(self):
        spec = dict(op='plot', width=800, x=[1, 2, 3], series=[dict(y=[1, 1, 1])])
        with Image.open(BytesIO(render_media(spec, '.png', self.data.get))) as image:
            self.assertEqual(image.size, (800, 496))

    def test_unsafe_or_inconsistent_parameters_fail_before_output(self):
        for spec in [
            dict(op='figure', panels=[]), dict(op='figure', panels=[dict(source='a.png')]*13),
            dict(op='figure', source='c.pdf', page=3), dict(op='figure', source='a.png', width=6001),
            dict(op='figure', source='a.png', width=5000, height=5000),
            dict(op='figure', source='a.png', crop=[0, .2, .7, .1]),
            dict(op='figure', source='a.png', crop=[0, 0, 1, 1.5]),
            dict(op='figure', source='missing'), dict(op='figure', source='c.pdf', page=False),
            dict(op='figure', source='a.png', title='多行\n文字'),
            dict(op='plot', x=[1,2], series=[dict(y=[1])]),
            dict(op='plot', x=[1,1], series=[dict(y=[1, 2])]),
            dict(op='plot', x=[1,2], series=[dict(y=[float('nan'), 2])]),
            dict(op='plot', x=[1,2], series=[dict(y=[1, 2],color='red;script')]),
            dict(op='script', source='a.png'),
        ]:
            with self.subTest(op=spec['op']), self.assertRaises(ValueError):
                render_media(spec, '.pdf', self.data.get)
        with self.assertRaises(ValueError):
            render_media(self.sample, '.svg', self.data.get)

    def test_bad_sources_do_not_echo_paths_or_payloads(self):
        for data in [b'%PDF-1.7 broken', b'SENSITIVE-METADATA', b'<svg>unsupported</svg>',
                     self.data['a.png'][:55], b'']:
            with self.subTest(length=len(data)), self.assertRaises(ValueError) as caught:
                render_media(dict(op='figure', source='confidential.png'), '.pdf', lambda _:data)
            self.assertNotIn('confidential', str(caught.exception))
            self.assertNotIn('SENSITIVE-METADATA', str(caught.exception))

    def test_project_rejection_precedes_decoding_and_keeps_the_explanation(self):
        def deny(_):
            raise ProjectFileError('项目路径不允许访问。')
        with self.assertRaisesRegex(ProjectFileError, '项目路径不允许访问'):
            render_media(self.sample, '.png', deny)

    def test_two_concurrent_renders_use_independent_sources(self):
        def draw(index):
            spec = dict(self.sample, title='第一幅' if index==0 else '第二幅')
            return render_media(spec, '.pdf', self.data.get)

        with ThreadPoolExecutor(max_workers=2) as threads:
            one, two = threads.map(draw, [0,1])
        for output, text in ((one,'第一幅'), (two,'第二幅')):
            with pdf.open(stream=output, filetype='pdf') as doc:
                self.assertIn(text, doc[0].get_text())


if __name__ == '__main__':
    unittest.main()
