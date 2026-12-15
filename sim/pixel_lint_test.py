import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest

from pixel_lint import lint_symbols, main, read_txt, rgb565

try:
    from PIL import Image
except ImportError:
    Image = None


class PixelLintTest(unittest.TestCase):
    def run_case(self, frames, colors=None, limit=15):
        if colors is None:
            colors = {"a": 0x202020, "b": 0xFFFFFF}
        return lint_symbols("teste", frames, colors, limit, 8)

    def test_rgb565_matches_primary_colors(self):
        self.assertEqual([rgb565(c) for c in (0xFF0000, 0x00FF00, 0x0000FF)],
                         [0xF800, 0x07E0, 0x001F])

    def test_orphan_diagonal_and_unknown(self):
        result = self.run_case([["a..z", ".a..", "...b"]])
        self.assertEqual(result["contagens"], {"fora_paleta": 1, "orfao": 1})
        self.assertEqual(result["avisos"][0]["xy"], (3, 0))

    def test_jaggy_and_regular_staircase(self):
        jagged = ["aaaaa", "aaaaa", ".aaaa", "..aaa", "..aaa"]
        regular = ["aaaaa", "aaaaa", ".aaaa", ".aaaa", "..aaa", "..aaa"]
        self.assertGreater(self.run_case([jagged])["contagens"]["jaggy"], 0)
        self.assertNotIn("jaggy", self.run_case([regular])["contagens"])
        interior = [row.replace(".", "b") for row in jagged]
        self.assertIn("jaggy", self.run_case([interior])["contagens"])

    def test_color_limit_and_collision(self):
        result = self.run_case([["aabb", "aabb"]], {"a": 0x202020, "b": 0x212121}, 1)
        self.assertEqual(result["cores"], 2)
        self.assertEqual(result["contagens"], {"limite_cores": 1, "baixo_contraste": 1})
        self.assertIn("ΔL* 0.0", result["avisos"][1]["detalhe"])

    def test_blink_at_wrap_and_coherent_animation(self):
        off = ["aaaa", "aaaa", "aaaa"]
        dot = ["aaaa", "abaa", "aaaa"]
        cluster = ["aaaa", "abba", "aaaa"]
        result = self.run_case([dot, off, off])
        finding = next(item for item in result["avisos"] if item["tipo"] == "pisca")
        self.assertEqual((finding["quadro"], finding["xy"]), (1, (1, 1)))
        self.assertNotIn("pisca", self.run_case([cluster, off, off])["contagens"])
        self.assertEqual(self.run_case([off, dot])["contagens"]["pisca"], 1)

    def test_invalid_rows(self):
        for frames in ([["aa", "a"]], [[[{}]]], [[]], [None]):
            with self.subTest(frames=frames), self.assertRaises(ValueError):
                self.run_case(frames)

    def test_txt_directives_and_override(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "paletas").mkdir()
            (root / "paletas/teste.txt").write_text("cor a #123456 # original\n", encoding="utf-8")
            path = root / "sprite.txt"
            path.write_text("paleta teste\ncor a #ffffff\nfundo #000000\nms 200\nquadro\na.\n"
                            "quadro\n.a # troca\n", encoding="utf-8-sig")
            self.assertEqual(read_txt(path), ([["a."], [".a"]], {"a": 0xFFFFFF}))

    def test_facepacks_catalog_and_sprite_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "catalog.json").write_text('{"format": 1, "faces": []}', encoding="utf-8")
            (root / "pack.json").write_text(json.dumps({
                "format": 2, "sprites": {"bom": {"px": ["aa"], "pal": {"a": "#ffffff"}},
                                         "ruim": {"frames": [["a"], []], "pal": {}}},
            }), encoding="utf-8")
            status, results = self.cli(str(root / "*.json"))
            self.assertEqual(status, 1)
            self.assertEqual(len(results), 1)
            self.assertEqual(results[0]["sprites"][0]["nome"], "bom")
            self.assertIn("ruim", results[0]["erros"][0])

    @unittest.skipIf(Image is None, "Pillow opcional")
    def test_png_allowed_palette_background_and_rgb565(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            path = root / "sprite.png"
            colors = root / "cores.txt"
            colors.write_text("cor r #ff0202\n", encoding="utf-8")
            image = Image.new("RGBA", (2, 2))
            image.putdata([(255, 0, 0, 255), (0, 255, 0, 255), (9, 9, 9, 0), (0, 0, 0, 255)])
            image.save(path)
            status, results = self.cli(str(path), "--paleta", str(colors), "--rgb565", "--fundo", "000000")
            self.assertEqual(status, 0)
            sprite = results[0]["sprites"][0]
            self.assertEqual(sprite["cores"], 2)
            self.assertEqual(sprite["contagens"]["fora_paleta"], 1)

    @unittest.skipIf(Image is None, "Pillow opcional")
    def test_apng_skips_cover_and_checks_loop(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "loop.png"
            cover = Image.new("RGB", (3, 3), "red")
            off = Image.new("RGB", (3, 3), "black")
            dot = off.copy()
            dot.putpixel((1, 1), (255, 255, 255))
            cover.save(path, save_all=True, append_images=[off, dot], default_image=True)
            status, results = self.cli(str(path))
            self.assertEqual(status, 0)
            sprite = results[0]["sprites"][0]
            self.assertEqual((sprite["quadros"], sprite["cores"]), (2, 2))
            self.assertEqual(sprite["contagens"]["pisca"], 1)

    def cli(self, *args):
        with contextlib.redirect_stdout(io.StringIO()) as stdout:
            status = main(["--json", *args])
        return status, json.loads(stdout.getvalue())


if __name__ == "__main__":
    unittest.main()
