#!/usr/bin/env python3
"""Triagem de pixel art do SmallTV. Rode com --help para ver os formatos."""

import argparse
from collections import Counter
from dataclasses import asdict, dataclass, field
from functools import lru_cache
from glob import glob
from itertools import groupby
import json
from pathlib import Path
import re
import sys


HEX = re.compile(r"#?([0-9a-fA-F]{6})")
DIRS = [(dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]
WEIGHTS = {"fora_paleta": 8, "limite_cores": 8, "orfao": 1,
           "jaggy": 2, "baixo_contraste": 2, "pisca": 3}


def rgb(value):
    match = HEX.fullmatch(value) if isinstance(value, str) else None
    if not match:
        raise ValueError(f"cor inválida {value!r}; use #rrggbb")
    return int(match[1], 16)


def rgb565(value):
    return ((value >> 16) & 248) << 8 | ((value >> 8) & 252) << 3 | (value & 255) >> 3


@lru_cache(maxsize=8192)
def lightness(value, display):
    if display:
        packed = rgb565(value)
        channels = ((packed >> 11) / 31, ((packed >> 5) & 63) / 63, (packed & 31) / 31)
    else:
        channels = tuple(((value >> shift) & 255) / 255 for shift in (16, 8, 0))
    linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
              for c in channels]
    y = sum(c * weight for c, weight in zip(linear, (0.2126, 0.7152, 0.0722)))
    return 116 * y ** (1 / 3) - 16 if y > 216 / 24389 else (24389 / 27) * y


def lines(path):
    for number, raw in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        line = re.split(r"\s+#\s", raw, maxsplit=1)[0].strip()
        if line and not line.startswith("#"):
            yield number, line


def palette(path):
    colors = {}
    for number, line in lines(path):
        match = re.fullmatch(r"cor\s+(\S)\s+(\S+)", line)
        if not match or match[1] == ".":
            raise ValueError(f"{path}:{number}: esperava cor <símbolo> #rrggbb")
        colors[match[1]] = rgb(match[2])
    return colors


def read_txt(path):
    colors, frames = {}, []
    for number, line in lines(path):
        match = re.fullmatch(r"cor\s+(\S)\s+(\S+)", line)
        if match and match[1] != ".":
            colors[match[1]] = rgb(match[2])
        elif match := re.fullmatch(r"paleta\s+([^/\\\s:]+)", line):
            colors.update(palette(path.parent / "paletas" / (match[1] + ".txt")))
        elif match := re.fullmatch(r"fundo\s+(\S+)", line):
            rgb(match[1])
        elif re.fullmatch(r"ms\s+\d+", line):
            continue
        elif line == "quadro":
            frames.append([])
        elif not any(ch.isspace() for ch in line):
            if not frames:
                frames.append([])
            frames[-1].append(line)
        else:
            raise ValueError(f"linha {number}: diretiva inválida {line!r}")
    return frames, colors


@dataclass
class Finding:
    tipo: str
    total: int = 0
    quadro: int | None = None
    xy: tuple | None = None
    detalhe: str = ""


@dataclass
class Result:
    nome: str
    largura: int
    altura: int
    quadros: int
    cores: int = 0
    pixels_opacos: int = 0
    avisos: dict = field(default_factory=dict)

    def add(self, kind, frame=None, point=None, detail="", count=1, key=None):
        entry = (kind, key)
        if entry not in self.avisos:
            self.avisos[entry] = Finding(kind, quadro=frame, xy=point, detalhe=detail)
        self.avisos[entry].total += count

    def report(self):
        counts = Counter()
        for finding in self.avisos.values():
            counts[finding.tipo] += finding.total
        score = 100 * sum(WEIGHTS[k] * n for k, n in counts.items()) / max(64, self.pixels_opacos)
        return {
            "nome": self.nome, "largura": self.largura, "altura": self.altura,
            "quadros": self.quadros, "cores": self.cores, "pixels_opacos": self.pixels_opacos,
            "score": round(score, 3), "contagens": dict(counts),
            "avisos": [asdict(finding) for finding in self.avisos.values()],
        }


def dimensions(frames):
    if not isinstance(frames, list) or not frames or not isinstance(frames[0], list):
        raise ValueError("esperava lista de quadros com linhas de pixels")
    height = len(frames[0])
    if not height or not isinstance(frames[0][0], (str, list)) or not frames[0][0]:
        raise ValueError("quadro vazio ou linha inválida")
    width = len(frames[0][0])
    for number, frame in enumerate(frames, 1):
        if (not isinstance(frame, list) or len(frame) != height
                or any(not isinstance(row, (str, list)) or len(row) != width for row in frame)):
            raise ValueError(f"dimensões inconsistentes no quadro {number}")
    return width, height


def lint_symbols(name, frames, colors, limit, contrast, declared_limit=False):
    width, height = dimensions(frames)
    used = set()
    result = Result(name, width, height, len(frames))
    for number, frame in enumerate(frames, 1):
        for y, row in enumerate(frame):
            if not isinstance(row, str):
                raise ValueError(f"quadro {number}: esperava linhas de texto")
            for x, symbol in enumerate(row):
                if symbol in colors:
                    used.add(symbol)
                elif symbol != ".":
                    result.add("fora_paleta", number, (x, y), repr(symbol), key=symbol)
    pixels = [[[colors.get(symbol) for symbol in row] for row in frame] for frame in frames]
    count = len(used)
    check_count = max(len(colors), count) if declared_limit else count
    return lint_pixels(result, pixels, limit, contrast, count, check_count, display=True)


def contour_jaggies(frame, color=None):
    """Procura degraus irregulares de 1 px em trechos monotônicos de um contorno."""
    points = set()
    for transpose in (False, True):
        rows = list(zip(*frame)) if transpose else frame
        bounds = []
        for row in rows:
            occupied = [i for i, value in enumerate(row)
                        if value is not None and (color is None or value == color)]
            bounds.append((occupied[0], occupied[-1]) if occupied else (None, None))
        for side in (0, 1):
            runs = []
            start = 0
            for value, group in groupby(pair[side] for pair in bounds):
                length = sum(1 for _ in group)
                runs.append((value, start, length))
                start += length
            for left, middle, right in zip(runs, runs[1:], runs[2:]):
                a, b, c = left[0], middle[0], right[0]
                if None in (a, b, c) or b - a != c - b or abs(b - a) != 1:
                    continue
                sizes = left[2], middle[2], right[2]
                if (sizes[1] == 1 and min(sizes[0], sizes[2]) >= 2
                        or sizes[0] == sizes[2] == 1 and sizes[1] >= 3):
                    along = middle[1] + middle[2] // 2
                    points.add((along, b) if transpose else (b, along))
    return points


def lint_pixels(result, frames, limit, contrast, count, check_count, display):
    result.cores = count
    if check_count > limit:
        result.add("limite_cores", detail=f"{check_count} cores; limite {limit}",
                   count=check_count - limit)
    contacts = Counter()
    first_contact = {}
    for index, frame in enumerate(frames):
        for y, row in enumerate(frame):
            for x, color in enumerate(row):
                if color is None:
                    continue
                result.pixels_opacos += 1
                neighbors = nearby(result, x, y)
                if all(frame[ny][nx] != color for nx, ny in neighbors):
                    result.add("orfao", index + 1, (x, y), f"#{color:06x}")
                for nx, ny in ((x + 1, y), (x, y + 1)):
                    if nx >= result.largura or ny >= result.altura:
                        continue
                    other = frame[ny][nx]
                    if other is not None and color != other:
                        pair = tuple(sorted((color, other)))
                        contacts[pair] += 1
                        first_contact.setdefault(pair, (index + 1, (x, y)))
        points = contour_jaggies(frame)
        # Em sprites de paleta curta, procure também nas linhas internas de cada cor.
        colors = {color for row in frame for color in row if color is not None}
        if 1 < len(colors) <= 15:
            for color in colors:
                points.update(contour_jaggies(frame, color))
        for point in sorted(points, key=lambda p: (p[1], p[0])):
            result.add("jaggy", index + 1, point, "degrau irregular no contorno")
    for pair, edges in contacts.items():
        if edges < 2:
            continue
        a, b = pair
        delta = abs(lightness(a, display) - lightness(b, display))
        if delta < contrast:
            frame, point = first_contact[pair]
            result.add("baixo_contraste", frame, point,
                       f"#{a:06x} / #{b:06x}: ΔL* {delta:.1f}, {edges} contatos", key=pair)
    if len(frames) > 1:
        lint_blink(result, frames, display)
    return result.report()


def nearby(result, x, y):
    return [(x + dx, y + dy) for dx, dy in DIRS
            if 0 <= x + dx < result.largura and 0 <= y + dy < result.altura]


def lint_blink(result, frames, display):
    if display:
        frames = [[[rgb565(c) if c is not None else None for c in row] for row in frame]
                  for frame in frames]
    for index, current in enumerate(frames):
        if len(frames) == 2 and index == 0:
            continue  # em A/B, contar a alternância uma vez
        before, after = frames[index - 1], frames[(index + 1) % len(frames)]
        for y, row in enumerate(current):
            for x, color in enumerate(row):
                old = before[y][x]
                if old == color or old != after[y][x]:
                    continue
                neighbors = nearby(result, x, y)
                if len(neighbors) >= 3 and all(
                    before[ny][nx] == current[ny][nx] == after[ny][nx] for nx, ny in neighbors
                ):
                    result.add("pisca", index + 1, (x, y), "A/B/A em vizinhança estável")


def read_png(path, options, allowed):
    try:
        from PIL import Image
    except ImportError as exc:
        raise ValueError("para ler PNG, use um Python com Pillow (já usado em sim/)") from exc
    with Image.open(path) as image:
        if image.format != "PNG":
            raise ValueError("esperava um PNG")
        width, height = image.size
        if width * height * image.n_frames > 4_000_000:
            raise ValueError("PNG grande demais; recorte a prévia")
        frames = []
        for index in range(int(image.info.get("default_image", False)), image.n_frames):
            image.seek(index)
            rgba = image.convert("RGBA")
            pixels = rgba.get_flattened_data() if hasattr(rgba, "get_flattened_data") else rgba.getdata()
            data = [None if a == 0 else r << 16 | g << 8 | b
                    for r, g, b, a in pixels]
            frames.append([data[y:y + width] for y in range(0, len(data), width)])
    result = Result(path.name, width, height, len(frames))
    transform = rgb565 if options.rgb565 else int
    accepted = {transform(color) for color in allowed} if allowed is not None else None
    background = transform(options.fundo) if options.fundo is not None else None
    used = set()
    for index, frame in enumerate(frames, 1):
        for y, row in enumerate(frame):
            for x, value in enumerate(row):
                if value is None:
                    continue
                code = transform(value)
                if code == background:
                    row[x] = None
                    continue
                used.add(code)
                if accepted is not None and code not in accepted:
                    result.add("fora_paleta", index, (x, y), f"#{value:06x}", key=code)
    return lint_pixels(result, frames, options.limite_cores, options.contraste,
                       len(used), len(used), options.rgb565)


def audit_file(path, options, allowed):
    output = {"arquivo": path.as_posix(), "sprites": [], "erros": []}
    sprites = output["sprites"]
    suffix = path.suffix.lower()
    if suffix == ".txt":
        frames, colors = read_txt(path)
        sprites.append(lint_symbols(path.stem, frames, colors, options.limite_cores, options.contraste))
    elif suffix == ".png":
        sprites.append(read_png(path, options, allowed))
    elif suffix == ".json":
        data = json.loads(path.read_text(encoding="utf-8-sig"))
        if path.name == "catalog.json" and (
            isinstance(data, list) or isinstance(data, dict) and isinstance(data.get("faces"), list)
        ):
            return None
        if not isinstance(data, dict) or data.get("format") not in (1, 2):
            raise ValueError("esperava um facepack de formato 1 ou 2")
        entries = data.get("sprites", {})
        if not isinstance(entries, dict):
            raise ValueError("sprites precisa ser um objeto")
        for name, entry in entries.items():
            try:
                if not isinstance(entry, dict) or not isinstance(entry.get("pal"), dict):
                    raise ValueError("esperava objeto de sprite com paleta")
                if any(len(key) != 1 or key == "." for key in entry["pal"]):
                    raise ValueError("a paleta exige símbolos de um caractere e reserva '.'")
                colors = {key: rgb(value) for key, value in entry["pal"].items()}
                frames = entry.get("frames", [entry.get("px")])
                sprites.append(lint_symbols(name, frames, colors, options.limite_cores,
                                            options.contraste, declared_limit=True))
            except ValueError as exc:
                output["erros"].append(f"{name}: {exc}")
    else:
        raise ValueError("extensão esperada: .txt, .png ou .json")
    output["score"] = max((sprite["score"] for sprite in sprites), default=0)
    return output


def main(argv=None):
    for stream in (sys.stdout, sys.stderr):  # console do Windows (cp1252): ΔL* e × não podem derrubar o lint
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("entradas", nargs="+", help="arquivos TXT, PNG/APNG ou facepack JSON; aceita glob")
    parser.add_argument("--paleta", type=Path, help="arquivo de cores no formato assets/paletas/ (só PNG)")
    parser.add_argument("--fundo", type=rgb, help="cor a tratar como transparente (só PNG)")
    parser.add_argument("--rgb565", action="store_true", help="compara a paleta do PNG na grade RGB565")
    parser.add_argument("--limite-cores", type=int, default=15)
    parser.add_argument("--contraste", type=float, default=8, help="limiar de ΔL* entre vizinhos")
    parser.add_argument("--json", action="store_true", help="emite resultado estruturado")
    args = parser.parse_args(argv)
    if args.limite_cores < 1 or not 0 <= args.contraste <= 100:
        parser.error("limite de cores positivo e contraste de 0 a 100 esperados")
    try:
        allowed = list(palette(args.paleta).values()) if args.paleta else None
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    paths = {}
    for pattern in args.entradas:
        matches = [pattern] if Path(pattern).is_file() else sorted(glob(pattern))
        if not matches:
            parser.error(f"nenhum arquivo para {pattern!r}")
        for match in matches:
            path = Path(match)
            paths.setdefault(path.resolve(), path)
    results = []
    for path in paths.values():
        try:
            result = audit_file(path, args, allowed)
        except (OSError, ValueError, SyntaxError) as exc:
            result = {"arquivo": path.as_posix(), "sprites": [], "score": 0, "erros": [str(exc)]}
        if result is not None:
            results.append(result)
    results.sort(key=lambda result: (-result["score"], result["arquivo"]))
    if args.json:
        print(json.dumps(results, ensure_ascii=False, indent=2))
    else:
        for result in results:
            print(f'{result["arquivo"]} ({result["score"]:.3f})')
            for error in result["erros"]:
                print(f"  erro: {error}")
            if not result["sprites"] and not result["erros"]:
                print("  sem sprites")
            for sprite in result["sprites"]:
                print(f'  {sprite["nome"]}: {sprite["cores"]} cores, {sprite["quadros"]} quadro(s)')
                for item in sprite["avisos"]:
                    location = (f'  q{item["quadro"]} {item["xy"]}' if item["xy"] is not None else "")
                    print(f'    {item["tipo"]} ×{item["total"]}{location}  {item["detalhe"]}')
    return int(any(result["erros"] for result in results))


if __name__ == "__main__":
    sys.exit(main())
