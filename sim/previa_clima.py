# Junta os quadros do sim/previa_clima.cpp em GIF (antes | depois) e mede o "piscar" de cada mostrador.
# Uso: python sim/previa_clima.py <pasta antes/out> <pasta depois/out> <saída>
import sys, struct, os
import numpy as np
from PIL import Image

def load(path):
    with open(path, 'rb') as f:
        n = struct.unpack('<I', f.read(4))[0]
        a = np.frombuffer(f.read(), dtype='<u2').reshape(n, 240, 240)
    r = ((a >> 11) & 31).astype(np.uint16) * 255 // 31
    g = ((a >> 5) & 63).astype(np.uint16) * 255 // 63
    b = (a & 31).astype(np.uint16) * 255 // 31
    return np.stack([r, g, b], -1).astype(np.uint8), a

def piscar(raw, ms=50):
    # por pixel: quantas trocas de cor por segundo e quantas vezes voltou à cor de dois quadros antes (A/B/A)
    d = raw[1:] != raw[:-1]
    seg = len(raw) * ms / 1000
    trocas = d.sum(0) / seg
    # A/B/A em janela de 2 trocas: alternância
    alt = 1.5 * 2  # 1,5 Hz de alternância = 3 trocas/s
    area = (trocas > alt).sum()
    return trocas.max(), area, (trocas > 0).sum()

def gif(frames, path, ms=50, scale=1):
    imgs, durs = [], []
    for fr in frames:
        if imgs and np.array_equal(fr, imgs[-1]):
            durs[-1] += ms
            continue
        imgs.append(fr)
        durs.append(ms)
    pil = [Image.fromarray(x).resize((x.shape[1] * scale, x.shape[0] * scale), Image.NEAREST) for x in imgs]
    pil[0].save(path, save_all=True, append_images=pil[1:], duration=durs, loop=0, optimize=False, disposal=1)
    return len(imgs), os.path.getsize(path)

antes, depois, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
for nome in sys.argv[4:] or ('clima', 'matriz', 'cartoes', 'lcd'):
    a, _ = load(f'{antes}/previa_{nome}.bin')
    d, raw = load(f'{depois}/previa_{nome}.bin')
    sep = np.full((len(d), 240, 8, 3), 40, np.uint8)
    lado = np.concatenate([a, sep, d], 2)
    print(nome, 'antes|depois 1x:', gif(lado, f'{out}/{nome}_antes-depois.gif'))
    print(nome, 'depois 2x:', gif(d, f'{out}/{nome}_depois-2x.gif', scale=2))
    mx, area, mexe = piscar(raw)
    print(f'{nome}: troca máxima {mx:.2f}/s por pixel ({mx/2:.2f} Hz de alternância); pixels acima de 1,5 Hz: {area}; pixels que mudam: {mexe}')
    p, _ = load(f'{depois}/previa_{nome}_parado.bin')
    Image.fromarray(np.concatenate(list(p), 1)).save(f'{out}/{nome}_parado.png')
