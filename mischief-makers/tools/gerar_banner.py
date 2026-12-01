"""Banner (256x128) e icone (48x48) da .cia do Mischief Makers 3DS: arte original (espaco, planeta, estrelas,
nome em letras proprias). Sem logotipo oficial nem personagens do jogo. [Claude] 01/12/2026.
Uso: python -I gerar_banner.py  ->  platform/3ds/cia/banner.png, platform/3ds/icon.png (+ previa testes/banner_previa.png)
"""
import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter, ImageFont

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
P3 = os.path.join(BASE_DIR, "..", "platform", "3ds")
FONTE = r"C:\Windows\Fonts\COOPBL.TTF"      # Cooper Black: redonda, cara de jogo de plataforma dos anos 90
FONTE2 = r"C:\Windows\Fonts\ariblk.ttf"
S = 4                                         # desenha em 4x e reduz (bordas suaves)


def gradiente_v(w, h, cima, baixo):
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / max(1, h - 1)
        d.line([(0, y), (w, y)], fill=tuple(int(cima[i] + (baixo[i] - cima[i]) * t) for i in range(3)) + (255,))
    return im


def fundo(w, h, semente):
    im = gradiente_v(w, h, (18, 10, 58), (60, 24, 110))
    d = ImageDraw.Draw(im)
    rnd = random.Random(semente)
    for _ in range(w * h // 2600):
        x, y = rnd.randrange(w), rnd.randrange(h)
        r = rnd.choice([1, 1, 1, 2, 3]) * S // 2
        c = rnd.choice([(255, 255, 255), (255, 240, 180), (180, 220, 255)])
        d.ellipse([x - r, y - r, x + r, y + r], fill=c + (rnd.randrange(140, 255),))
    # nebulosa suave
    neb = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    dn = ImageDraw.Draw(neb)
    for cx, cy, rr, c in [(0.15, 0.3, 0.35, (90, 160, 255, 70)), (0.85, 0.75, 0.4, (255, 90, 200, 60))]:
        dn.ellipse([w * (cx - rr), h * (cy - rr * 2), w * (cx + rr), h * (cy + rr * 2)], fill=c)
    im.alpha_composite(neb.filter(ImageFilter.GaussianBlur(w // 18)))
    return im


def planeta(im, cx, cy, rx, ry):
    """Planeta laranja-vermelho com faixas e anel, atras do nome."""
    w, h = im.size
    p = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(p)
    for i in range(40, 0, -1):          # corpo com degrade radial
        t = i / 40
        c = (int(255 - 70 * t), int(150 - 100 * t), int(40 + 10 * t), 255)
        d.ellipse([cx - rx * t, cy - ry * t, cx + rx * t, cy + ry * t], fill=c)
    faixas = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    df = ImageDraw.Draw(faixas)
    for k in range(-3, 4):
        y = cy + k * ry * 0.28
        df.ellipse([cx - rx * 1.1, y - ry * 0.06, cx + rx * 1.1, y + ry * 0.06], fill=(255, 220, 120, 70))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
    p.alpha_composite(Image.composite(faixas, Image.new("RGBA", (w, h), (0, 0, 0, 0)), mask))
    brilho = Image.new("RGBA", (w, h), (0, 0, 0, 0))   # brilho em cima a esquerda
    ImageDraw.Draw(brilho).ellipse([cx - rx * 0.7, cy - ry * 0.85, cx - rx * 0.05, cy - ry * 0.35], fill=(255, 255, 230, 110))
    p.alpha_composite(Image.composite(brilho.filter(ImageFilter.GaussianBlur(rx // 10)), Image.new("RGBA", (w, h), (0, 0, 0, 0)), mask))
    im.alpha_composite(p)
    anel = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    da = ImageDraw.Draw(anel)
    da.ellipse([cx - rx * 1.55, cy - ry * 0.28, cx + rx * 1.55, cy + ry * 0.28], outline=(255, 235, 160, 210), width=max(2, int(ry * 0.07)))
    im.alpha_composite(anel)


def texto_jogo(im, txt, fonte, cx, cy, cima, baixo, contorno, sombra, ondula):
    """Letras uma a uma, com degrade vertical, contorno grosso, sombra e leve sobe-desce."""
    w, h = im.size
    larg = [fonte.getbbox(c)[2] - fonte.getbbox(c)[0] for c in txt]
    esp = -fonte.size * 0.02
    total = sum(larg) + esp * (len(txt) - 1)
    x = cx - total / 2
    asc, desc = fonte.getmetrics()
    for i, c in enumerate(txt):
        dy = math.sin(i * 1.1) * ondula
        ang = math.sin(i * 1.7 + 0.5) * 6
        bb = fonte.getbbox(c)
        cw, ch = bb[2] - bb[0], asc + desc
        pad = int(contorno * 2 + sombra + 4)
        cel = Image.new("RGBA", (cw + pad * 2, ch + pad * 2), (0, 0, 0, 0))
        m = Image.new("L", cel.size, 0)
        ImageDraw.Draw(m).text((pad - bb[0], pad), c, font=fonte, fill=255)
        borda = m.filter(ImageFilter.MaxFilter(int(contorno) * 2 + 1))
        som = Image.new("RGBA", cel.size, (0, 0, 0, 0))
        som.putalpha(borda.point(lambda v: v * 0.6))
        cel.alpha_composite(som, (int(sombra), int(sombra)))
        cel.alpha_composite(Image.composite(Image.new("RGBA", cel.size, contorno_cor + (255,)), Image.new("RGBA", cel.size, (0, 0, 0, 0)), borda))
        g = gradiente_v(cel.size[0], cel.size[1], cima, baixo)
        cel.alpha_composite(Image.composite(g, Image.new("RGBA", cel.size, (0, 0, 0, 0)), m))
        reflexo = Image.new("L", cel.size, 0)   # brilho branco no topo da letra
        ImageDraw.Draw(reflexo).rectangle([0, 0, cel.size[0], pad + ch * 0.38], fill=90)
        cel.alpha_composite(Image.composite(Image.new("RGBA", cel.size, (255, 255, 255, 255)),
                                            Image.new("RGBA", cel.size, (0, 0, 0, 0)), Image.composite(reflexo, Image.new("L", cel.size, 0), m)))
        cel = cel.rotate(ang, resample=Image.BICUBIC, expand=True)
        im.alpha_composite(cel, (int(x - (cel.size[0] - cw) / 2), int(cy - ch / 2 + dy - (cel.size[1] - ch) / 2)))
        x += larg[i] + esp


contorno_cor = (40, 14, 70)


def banner():
    W, H = 256 * S, 128 * S
    im = fundo(W, H, 7)
    planeta(im, W * 0.5, H * 0.52, W * 0.30, H * 0.36)
    f1 = ImageFont.truetype(FONTE, int(46 * S))
    f2 = ImageFont.truetype(FONTE, int(30 * S))
    texto_jogo(im, "Mischief", f1, W * 0.5, H * 0.34, (190, 255, 90), (40, 170, 40), 3.2 * S, 2.5 * S, 2.0 * S)
    texto_jogo(im, "Makers", f2, W * 0.5, H * 0.70, (255, 236, 90), (255, 140, 20), 2.8 * S, 2.2 * S, 1.6 * S)
    d = ImageDraw.Draw(im)
    f3 = ImageFont.truetype(FONTE2, int(9 * S))
    tag = "New 3DS"
    tw = d.textlength(tag, font=f3)
    x0, y0 = W - tw - 12 * S, H - 17 * S
    d.rounded_rectangle([x0 - 4 * S, y0 - 1 * S, x0 + tw + 4 * S, y0 + 12 * S], radius=5 * S, fill=(230, 30, 60, 235))
    d.text((x0, y0), tag, font=f3, fill=(255, 255, 255, 255))
    return im.resize((256, 128), Image.LANCZOS)


def icone():
    W = 48 * S
    im = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    disco = fundo(W, W, 3)
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, W - 1], radius=10 * S, fill=255)
    im.paste(disco, (0, 0), mask)
    planeta(im, W * 0.5, W * 0.56, W * 0.30, W * 0.30)
    f = ImageFont.truetype(FONTE, int(24 * S))
    texto_jogo(im, "MM", f, W * 0.5, W * 0.46, (190, 255, 90), (40, 170, 40), 2.4 * S, 1.6 * S, 1.2 * S)
    return im.resize((48, 48), Image.LANCZOS)


b, i = banner(), icone()
os.makedirs(os.path.join(P3, "cia"), exist_ok=True)
b.save(os.path.join(P3, "cia", "banner.png"))
i.save(os.path.join(P3, "icon.png"))
prev = Image.new("RGBA", (256 * 3 + 20 + 48 * 4, 128 * 3), (40, 40, 40, 255))
prev.alpha_composite(b.resize((768, 384), Image.NEAREST))
prev.alpha_composite(i.resize((192, 192), Image.NEAREST), (788, 0))
prev.save(os.path.join(BASE_DIR, "..", "testes", "banner_previa.png"))
assert b.size == (256, 128) and i.size == (48, 48)
print("ok")
