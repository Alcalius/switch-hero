# Renders the main menu's pre-drawn layers for the game (assets/menu/*).
import asyncio, math, re, sys
sys.path.insert(0,'/home/claude/premium')
from playwright.async_api import async_playwright
from turntable import turntable
from logos import logo_slant
import gen_main_bg
OUT='/home/claude/premium/assets_out/'
FONTS='/home/claude/src/switch-hero/assets/fonts/'
FACE=f'''@font-face{{font-family:'Big Shoulders Display';font-weight:100 900;src:url(file://{FONTS}BigShouldersDisplay-Black.ttf)}}
@font-face{{font-family:'Barlow Condensed';font-weight:100 900;src:url(file://{FONTS}BarlowCondensed-SemiBold.ttf)}}
body{{margin:0;background:transparent}}'''
TT=turntable()
TRANSFORM='perspective(1500px) rotateX(30deg) rotateZ(-10deg) scale(.9)'
def projected(hide_css):
    return f'''<html><head><style>{FACE}{hide_css}</style></head><body>
<div style="position:absolute;left:650px;top:110px;width:540px;height:420px;transform:{TRANSFORM};transform-origin:50% 50%">
<svg width="540" height="420" viewBox="0 0 540 420">{TT}</svg></div></body></html>'''
def flat(show, vb, w, h):
    return f'''<html><head><style>{FACE} svg > :not(defs):not({show}){{visibility:hidden}} .armshadow,.arm{{transform:none}}</style></head><body>
<svg width="{w}" height="{h}" viewBox="{vb}">{TT}</svg></body></html>'''
async def shot(pg, html, path, w=1280, h=720, clip=None, omit=True):
    await pg.set_viewport_size({'width':w,'height':h})
    open('/tmp/asset_page.html','w').write(html)
    await pg.goto('file:///tmp/asset_page.html'); await pg.wait_for_timeout(600)
    kw={'path':path,'omit_background':omit}
    if clip: kw['clip']=clip
    await pg.screenshot(**kw)
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(); pg=await b.new_page()
        await shot(pg, projected('.spin,.sheen,.front,.arm,.armshadow,.cap{visibility:hidden}'), OUT+'tt_body.png')
        await shot(pg, projected('svg > :not(defs):not(.sheen):not(.front){visibility:hidden}'), OUT+'tt_sheen.png')
        await shot(pg, projected('svg > :not(defs):not(.cap){visibility:hidden}'), OUT+'tt_cap.png')
        await shot(pg, projected(''), OUT+'tt_full.png')
        # record, flat, the 360x360 square around the spindle at (232,212)
        await shot(pg, flat('.spin','52 32 360 360',512,512), OUT+'record.png', 512, 512)
        # tonearm and its shadow, flat, around the pivot at (468,86)
        await shot(pg, flat('.arm','360 40 160 300',320,600), OUT+'arm.png', 320, 600)
        await shot(pg, flat('.armshadow','360 40 160 300',320,600), OUT+'armshadow.png', 320, 600)
        # logo
        await shot(pg, f'<html><head><style>{FACE}</style></head><body><div style="position:absolute;left:30px;top:20px">{logo_slant(1.0)}</div></body></html>', OUT+'logo.png', 520, 300)
        # backgrounds
        await shot(pg, f'<html><head><style>{FACE}</style></head><body>{gen_main_bg.table_bg()}</body></html>', OUT+'bg_table.png', omit=False)
        await shot(pg, f'<html><head><style>{FACE}</style></head><body>{gen_main_bg.stage_bg()}</body></html>', OUT+'bg_stage.png', omit=False)
        await b.close()
asyncio.run(main())
