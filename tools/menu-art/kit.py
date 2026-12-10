import random
from common import page
from logos import logo_slant
INK='#f4efe4'; DIM='#cfc6b4'; MUTE='#9c9384'; GOLD='#ffd23f'; CYAN='#29e3ff'; PINK='#ff4fd8'; GREEN='#3ddc6a'
PANEL='background: rgba(12,11,16,0.80); border: 1px solid rgba(239,230,210,0.13); border-radius: 12px; box-shadow: 0 24px 60px rgba(0,0,0,0.5)'
def bg(seed=3, table=False):
    random.seed(seed); o=[]
    if table:
        o.append('<div style="position: absolute; inset: 0; background: linear-gradient(180deg, #120c1c 0%, #0c0912 52%, #1a1310 52.2%, #0d0a08 100%)"></div>')
    else:
        o.append('<div style="position: absolute; inset: 0; background: radial-gradient(ellipse at 70% 10%, #24163a 0%, #110c1a 45%, #07060a 85%)"></div>')
    for k in range(14):
        x=random.randint(-40,1300); y=random.randint(-60,300); r=random.randint(30,110)
        c=random.choice(['255,79,216','41,227,255','255,210,63','161,91,255']); a=random.uniform(.10,.22)
        o.append(f'<div style="position: absolute; left: {x-r}px; top: {y-r}px; width: {2*r}px; height: {2*r}px; border-radius: 50%; background: radial-gradient(circle, rgba({c},{a:.2f}) 0%, rgba({c},{a*0.6:.2f}) 55%, rgba({c},0) 72%); filter: blur(4px)"></div>')
    o.append('<div style="position: absolute; inset: 0; background: radial-gradient(ellipse at 50% 50%, rgba(0,0,0,0) 50%, rgba(0,0,0,0.55) 100%)"></div>')
    return '\n'.join(o)
def header(kicker, title, x=64, y=44):
    return f'''<div style="position: absolute; left: {x}px; top: {y}px">
    <div style="font-size: 15px; font-weight: 600; letter-spacing: 5px; color: {GOLD}">{kicker}</div>
    <h1 style="margin: 4px 0 0; font-family: 'Big Shoulders Display', sans-serif; font-weight: 900; font-size: 68px; line-height: .9; letter-spacing: 1px; color: {INK}">{title}</h1>
  </div>'''
def chip(inner, right=56, top=52):
    return f'<div style="position: absolute; right: {right}px; top: {top}px; display: flex; align-items: center; gap: 10px; padding: 9px 16px; background: rgba(10,9,14,0.78); border: 1px solid rgba(239,230,210,0.14); border-radius: 22px; font-size: 16px; font-weight: 600; letter-spacing: 1.5px; color: {DIM}">{inner}</div>'
def coin(sz=20):
    return f'<svg width="{sz}" height="{sz}" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="10" fill="#d89a1e"/><circle cx="12" cy="12" r="7.5" fill="none" stroke="#ffe08a" stroke-width="1.5"/><path d="M12 7.5v9M14.5 9.5c-.6-.8-1.5-1.2-2.5-1.2-1.4 0-2.4.8-2.4 1.8 0 2.4 5 1.2 5 3.7 0 1.1-1.1 1.9-2.6 1.9-1.1 0-2.1-.5-2.7-1.3" fill="none" stroke="#3a2600" stroke-width="1.6" stroke-linecap="round"/></svg>'
def money(v): return chip(f'{coin()}<span style="font-size: 20px; font-weight: 700; color: #ffe08a">{v}</span>')
def star(fill=True, sz=18):
    f=GOLD if fill else 'rgba(255,255,255,0.06)'; st=GOLD if fill else 'rgba(255,255,255,0.3)'
    return f'<svg width="{sz}" height="{sz}" viewBox="0 0 24 24" aria-hidden="true"><path d="M12 2l2.9 6.6 7.1.6-5.4 4.7 1.6 7L12 17.3 5.8 20.9l1.6-7L2 9.2l7.1-.6z" fill="{f}" stroke="{st}" stroke-width="1.4"/></svg>'
def stars(n, sz=18, gap=2): return f'<span style="display: inline-flex; gap: {gap}px">'+''.join(star(i<n,sz) for i in range(5))+'</span>'
def btn(letter, label):
    return f'<span style="display: flex; align-items: center; gap: 8px"><span style="display: inline-grid; place-items: center; width: 26px; height: 26px; border-radius: 50%; background: #efe6d2; color: #110f0e; font-size: 14px; font-weight: 700">{letter}</span>{label}</span>'
def hints(pairs, right=''):
    return f'''<div style="position: absolute; left: 64px; right: 56px; bottom: 24px; display: flex; justify-content: space-between; align-items: center; font-size: 16px; font-weight: 600; letter-spacing: 1.5px; color: {DIM}">
    <div style="display: flex; gap: 26px">{''.join(btn(a,b) for a,b in pairs)}</div><div style="font-size: 14px; color: {MUTE}">{right}</div></div>'''
def row(i, title, sub='', on=False, right='', h=56, big=30, num=True, locked=False):
    n=f'<span style="font-size: 14px; font-weight: 700; letter-spacing: 1px; width: 24px; color: {GOLD if on else "rgba(244,239,228,0.35)"}">{i:02d}</span>' if num else ''
    col='#ffffff' if on else ('rgba(244,239,228,0.32)' if locked else 'rgba(244,239,228,0.68)')
    style=(f'background: linear-gradient(90deg, rgba(255,210,63,0.30), rgba(255,210,63,0.08) 70%, rgba(255,210,63,0)); border-left: 4px solid {GOLD};' if on
           else 'border-left: 4px solid transparent; border-top: 1px solid rgba(244,239,228,0.08);')
    subh=f'<div style="font-size: 16px; font-weight: 500; color: {DIM if on else MUTE}; margin-top: 3px">{sub}</div>' if sub else ''
    return f'''<li style="list-style: none; display: flex; align-items: center; gap: 16px; min-height: {h}px; padding: 6px 18px 6px 16px; box-sizing: border-box; {style}">
      {n}<div style="flex: 1; min-width: 0"><div style="font-family: 'Big Shoulders Display', sans-serif; font-weight: {900 if on else 800}; font-size: {big}px; line-height: 1; letter-spacing: 1px; color: {col}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{title}</div>{subh}</div>
      <div style="font-size: 16px; font-weight: 600; color: {DIM if on else MUTE}; white-space: nowrap">{right}</div></li>'''
def label(t): return f'<div style="font-size: 13px; font-weight: 600; letter-spacing: 3px; color: {MUTE}">{t}</div>'
def bar(pct, color=CYAN, h=6):
    return f'<div style="height: {h}px; background: rgba(255,255,255,0.12); border-radius: {h}px"><div style="width: {pct}%; height: {h}px; background: {color}; border-radius: {h}px; box-shadow: 0 0 10px {color}"></div></div>'
def cover(c1, c2, size, text=''):
    return f'<div style="width: {size}px; height: {size}px; border-radius: 8px; background: linear-gradient(135deg, {c1}, {c2}); box-shadow: 0 20px 50px rgba(0,0,0,0.6); position: relative; overflow: hidden"><div style="position: absolute; inset: 0; background: radial-gradient(circle at 30% 25%, rgba(255,255,255,0.35), rgba(255,255,255,0) 45%)"></div><div style="position: absolute; left: 16px; bottom: 14px; font-family: \'Big Shoulders Display\', sans-serif; font-weight: 900; font-size: {size*0.11:.0f}px; color: rgba(255,255,255,0.9); line-height: .9">{text}</div></div>'
def board(body_inner, title, extra_css=''):
    return page(title, f'''<div style="width: 1280px; height: 720px; position: relative; overflow: hidden; background: #08070c; font-family: 'Barlow Condensed', sans-serif; color: {INK}">
{body_inner}
</div>''', extra_css)
