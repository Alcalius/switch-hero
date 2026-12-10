# Isometric turntable layers for the main menu (assets/menu/turntable-*.png).
import asyncio, math, sys
sys.path.insert(0,'/home/claude/premium')
from playwright.async_api import async_playwright
from turntable import turntable
OUT='/home/claude/premium/assets_out/'
FONTS='/home/claude/src/switch-hero/assets/fonts/'
FACE=f'''@font-face{{font-family:'Big Shoulders Display';font-weight:100 900;src:url(file://{FONTS}BigShouldersDisplay-Black.ttf)}}
@font-face{{font-family:'Barlow Condensed';font-weight:100 900;src:url(file://{FONTS}BarlowCondensed-SemiBold.ttf)}}
body{{margin:0;background:transparent}}'''
RX,RZ,S,L,T=56,-32,.9,630,112
TRANSFORM=f'rotateX({RX}deg) rotateZ({RZ}deg) scale({S})'
TT=turntable(iso=True)
PH=490
def project(x,y,z=0):
    px,py=(x-270)*S,(y-210)*S
    a=math.radians(RZ); px,py=px*math.cos(a)-py*math.sin(a), px*math.sin(a)+py*math.cos(a)
    py=py*math.cos(math.radians(RX))-z*S*math.sin(math.radians(RX))
    return L+270+px, T+210+py
def box(x,y,w,h,z,top,side_l,side_d,r=0):
    # A raised block: its visible sides, then its top, all in screen space.
    pts=rounded(x,y,w,h,r,4) if r else [(x,y),(x+w,y),(x+w,y+h),(x,y+h)]
    B=[project(px,py,0) for px,py in pts]; Tp=[project(px,py,z) for px,py in pts]; o=[]
    for i in range(len(pts)):
        a,b=B[i],B[(i+1)%len(pts)]; ta,tb=Tp[i],Tp[(i+1)%len(pts)]
        ex,ey=b[0]-a[0],b[1]-a[1]; nx,ny=ey,-ex
        if ny<=0: continue
        k=max(0.0,min(1.0,.5+.5*nx/math.hypot(nx,ny)))
        c=tuple(int(side_l[j]*k+side_d[j]*(1-k)) for j in range(3))
        o.append(f'<polygon points="{ta[0]:.1f},{ta[1]:.1f} {tb[0]:.1f},{tb[1]:.1f} {b[0]:.1f},{b[1]:.1f} {a[0]:.1f},{a[1]:.1f}" fill="rgb{c}" stroke="rgb{c}" stroke-width=".6"/>')
    o.append('<polygon points="'+' '.join(f'{p[0]:.1f},{p[1]:.1f}' for p in Tp)+f'" fill="{top}"/>')
    return ''.join(o)
def label_on(x,y,z,txt,size=12,color='#cfc6d8'):
    # Text lying on a face at height z: the flat layer shifted up.
    return x,y,z,txt,size,color
def rounded(x0,y0,w,h,r,n=8):
    pts=[]
    for cx,cy,a0 in ((x0+w-r,y0+r,-90),(x0+w-r,y0+h-r,0),(x0+r,y0+h-r,90),(x0+r,y0+r,180)):
        for i in range(n+1):
            a=math.radians(a0+90*i/n); pts.append((cx+math.cos(a)*r, cy+math.sin(a)*r))
    return pts
def extrude(pts, depth, light, dark, close=True):
    P=[project(*p) for p in pts]; o=[]
    for i in range(len(P)):
        a=P[i]; b=P[(i+1)%len(P)]
        ex,ey=b[0]-a[0],b[1]-a[1]
        nx,ny=ey,-ex   # outward for a clockwise loop on screen
        if ny<=0: continue
        k=max(0.0,min(1.0,.5+.5*nx/math.hypot(nx,ny)))
        c=tuple(int(light[j]*k+dark[j]*(1-k)) for j in range(3))
        o.append(f'<polygon points="{a[0]:.1f},{a[1]:.1f} {b[0]:.1f},{b[1]:.1f} {b[0]:.1f},{b[1]+depth:.1f} {a[0]:.1f},{a[1]+depth:.1f}" fill="rgb{c}" stroke="rgb{c}" stroke-width=".8"/>')
    return ''.join(o)
def screen_svg(inner): return f'<svg style="position:absolute;left:0;top:0" width="1280" height="720" viewBox="0 0 1280 720">{inner}</svg>'
N=[0]
def flat(hide):
    N[0]+=1; sc=f'f{N[0]}'
    import re
    rules=[]
    for rule in hide.split('}'):
        if '{' not in rule: continue
        sel,body_=rule.split('{',1)
        sel=','.join(f'.{sc} '+x.strip() for x in sel.split(','))
        rules.append(sel+'{'+body_+'}')
    hide=''.join(rules)
    return f'''<div class="{sc}" style="position:absolute;left:{L}px;top:{T}px;width:540px;height:490px;transform:{TRANSFORM};transform-origin:270px 210px">
<style>{hide}</style><svg width="540" height="490" viewBox="0 0 540 490">{TT}</svg></div>'''
def body():
    feet=''
    for fx,fy in ((46,46),(494,46),(46,PH-46),(494,PH-46)):
        x,y=project(fx,fy)
        feet+=f'<ellipse cx="{x:.1f}" cy="{y+40:.1f}" rx="26" ry="12" fill="#050407"/>'
    shadow_pts=' '.join(f'{x:.1f},{y+44:.1f}' for x,y in (project(*p) for p in rounded(0,0,540,PH,22)))
    base=screen_svg(f'<defs><filter id="b"><feGaussianBlur stdDeviation="18"/></filter></defs><polygon points="{shadow_pts}" fill="#000" opacity=".55" filter="url(#b)"/>'+feet+extrude(rounded(0,0,540,PH,22),34,(70,66,78),(22,20,26)))
    rim=screen_svg(extrude([(232+194*math.cos(math.radians(a)),212+194*math.sin(math.radians(a))) for a in range(0,360,4)],11,(210,214,222),(70,74,82)))
    # Raised controls: START and the speed buttons in the free corner below the
    # platter, the pitch slider's knob and the arm rest post.
    ctr=''
    ctr+=box(474,198,10,18,30,'#d8dde5',(200,206,214),(70,74,82),r=4)
    ctr+=box(481,300,40,16,12,'#cfd4dc',(200,206,214),(70,74,82),r=3)
    ctr+=box(26,430,66,32,8,'#1c1b22',(64,60,72),(16,15,20),r=6)
    ctr+=box(104,434,40,24,8,'#1c1b22',(64,60,72),(16,15,20),r=5)
    ctr+=box(154,434,40,24,8,'#1c1b22',(64,60,72),(16,15,20),r=5)
    led=project(98,447,0)
    ctr+=f'<circle cx="{led[0]:.1f}" cy="{led[1]:.1f}" r="7" fill="#29e3ff" opacity=".35"/><circle cx="{led[0]:.1f}" cy="{led[1]:.1f}" r="3" fill="#bff6ff"/>'
    lifted=8*S*math.sin(math.radians(RX))
    labels=f'''<div style="position:absolute;left:{L}px;top:{T-lifted:.2f}px;width:540px;height:490px;transform:{TRANSFORM};transform-origin:270px 210px">
<svg width="540" height="490" viewBox="0 0 540 490" style="font-family:'Barlow Condensed';font-weight:600;letter-spacing:1px">
<text x="59" y="451" text-anchor="middle" font-size="14" fill="#cfc6d8">START</text>
<text x="124" y="451" text-anchor="middle" font-size="14" fill="#29e3ff">33</text>
<text x="174" y="451" text-anchor="middle" font-size="14" fill="#8a8494">45</text></svg></div>'''
    return base+flat('svg > :not(defs):not(.plinth){visibility:hidden}')+rim+flat('.plinth,.spin,.sheen,.front,.arm,.armshadow,.cap{visibility:hidden}')+screen_svg(ctr)+labels
def layer(css): return flat(css)
async def shot(pg, inner, path, w=1280, h=720):
    html=f'<html><head><style>{FACE}</style></head><body><div style="position:relative;width:{w}px;height:{h}px">{inner}</div></body></html>'
    open('/tmp/iso_page.html','w').write(html)
    await pg.set_viewport_size({'width':w,'height':h})
    await pg.goto('file:///tmp/iso_page.html'); await pg.wait_for_timeout(500)
    await pg.screenshot(path=path, omit_background=True)
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(); pg=await b.new_page()
        await shot(pg, body(), OUT+'iso_body.png')
        await shot(pg, layer('svg > :not(defs):not(.sheen){visibility:hidden}'), OUT+'iso_sheen.png')
        await shot(pg, layer('svg > :not(defs):not(.cap){visibility:hidden}'), OUT+'iso_cap.png')
        await shot(pg, body()+layer('svg > :not(defs):not(.sheen):not(.front):not(.spin):not(.arm):not(.cap){visibility:hidden} .arm{transform:rotate(14deg)}'), OUT+'iso_full.png')
        await b.close()
asyncio.run(main())
for pt in [(232,212),(468,86)]: print(pt, project(*pt))
