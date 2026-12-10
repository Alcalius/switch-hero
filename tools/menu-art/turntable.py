import math
def turntable(pre='tt', iso=False):
    PH=490 if iso else 420  # plinth depth; the isometric one leaves room below the platter
    o=[]; A=o.append
    A(f'''<defs>
<linearGradient id="{pre}-plinth" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2b2830"/><stop offset="1" stop-color="#131116"/></linearGradient>
<linearGradient id="{pre}-chrome" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#f2f4f7"/><stop offset=".35" stop-color="#9aa0a8"/><stop offset=".55" stop-color="#4c5058"/><stop offset=".8" stop-color="#c9ced6"/><stop offset="1" stop-color="#6b7078"/></linearGradient>
<radialGradient id="{pre}-label" cx=".4" cy=".35" r=".8"><stop offset="0" stop-color="#ff8be6"/><stop offset=".55" stop-color="#d43bb5"/><stop offset="1" stop-color="#6b1d8f"/></radialGradient>
<radialGradient id="{pre}-sheen" cx="0" cy="0" r="1"><stop offset="0" stop-color="#fff" stop-opacity=".0"/><stop offset=".45" stop-color="#fff" stop-opacity=".16"/><stop offset="1" stop-color="#fff" stop-opacity=".02"/></radialGradient>
<radialGradient id="{pre}-light" cx=".2" cy=".1" r="1"><stop offset="0" stop-color="#fff" stop-opacity=".10"/><stop offset=".6" stop-color="#fff" stop-opacity="0"/></radialGradient>
<filter id="{pre}-blur" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="18"/></filter>
<filter id="{pre}-glow" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="3"/></filter>
<pattern id="{pre}-brush" width="4" height="4" patternUnits="userSpaceOnUse"><rect width="4" height="4" fill="#1d1b21"/><rect width="4" height="1" fill="#24222a"/></pattern>
</defs>''')
    # body thickness, feet and the top with light falling from the upper left
    A('<g class="plinth">')
    if not iso:
        for fx,fy in ((40,400),(500,400),(40,40),(500,40)):
            A(f'<circle cx="{fx}" cy="{fy+44}" r="24" fill="#030203"/>')
        A('<rect x="0" y="30" width="540" height="420" rx="22" fill="#060507"/>')
        A('<rect x="0" y="22" width="540" height="420" rx="22" fill="#121015"/>')
        A('<rect x="0" y="12" width="540" height="420" rx="22" fill="#24212a"/>')
        A('<rect x="0" y="6" width="540" height="420" rx="22" fill="#34303b"/>')
    A(f'<rect x="0" y="0" width="540" height="{PH}" rx="22" fill="url(#{pre}-plinth)"/>')
    A(f'<rect x="8" y="8" width="524" height="{PH-16}" rx="18" fill="url(#{pre}-brush)" opacity=".7"/>')
    A(f'<rect x="0" y="0" width="540" height="{PH}" rx="22" fill="url(#{pre}-light)"/>')
    A('<rect x="4" y="1" width="532" height="2" rx="1" fill="#6a6574"/>')
    A('</g>')
    cx,cy=232,212
    # platter with strobe dots
    if not iso:
        A(f'<circle cx="{cx+4}" cy="{cy+12}" r="196" fill="#000" opacity=".6" filter="url(#{pre}-glow)"/>')
        A(f'<circle cx="{cx}" cy="{cy+7}" r="194" fill="#3a3d44"/>')
    A(f'<circle cx="{cx}" cy="{cy}" r="194" fill="url(#{pre}-chrome)"/>')
    for k in range(60):
        a=k*6*math.pi/180
        A(f'<circle cx="{cx+math.cos(a)*190:.1f}" cy="{cy+math.sin(a)*190:.1f}" r="1.6" fill="#2a2d33"/>')
    A(f'<circle cx="{cx}" cy="{cy}" r="185" fill="#0a0a0c"/>')
    # record (spins)
    A(f'<circle cx="{cx+3}" cy="{cy+6}" r="180" fill="#000" opacity=".7" filter="url(#{pre}-glow)"/>')
    A(f'<g class="spin" style="transform-origin: {cx}px {cy}px">')
    A(f'<circle cx="{cx}" cy="{cy}" r="180" fill="#0c0c0f"/>')
    r=74
    i=0
    while r<177:
        A(f'<circle cx="{cx}" cy="{cy}" r="{r:.1f}" fill="none" stroke="{"#1b1b21" if i%2 else "#08080a"}" stroke-width="1.3"/>')
        r+=2.6; i+=1
    for rr in (104,134,158):
        A(f'<circle cx="{cx}" cy="{cy}" r="{rr}" fill="none" stroke="#2c2c33" stroke-width="2.2"/>')
    A(f'<circle cx="{cx}" cy="{cy}" r="64" fill="url(#{pre}-label)"/>')
    A(f'<circle cx="{cx}" cy="{cy}" r="64" fill="none" stroke="#000" stroke-opacity=".3" stroke-width="2"/>')
    # label text follows the curve of the label, so it reads naturally while it spins
    A(f'<circle cx="{cx}" cy="{cy}" r="30" fill="none" stroke="#ffe6fa" stroke-opacity=".35" stroke-width="1"/>')
    A(f'<path id="{pre}-arcT" d="M{cx-47},{cy} A47,47 0 0 1 {cx+47},{cy}" fill="none"/>')
    A(f'<path id="{pre}-arcB" d="M{cx-52},{cy} A52,52 0 0 0 {cx+52},{cy}" fill="none"/>')
    A(f'<text font-family="Big Shoulders Display, sans-serif" font-weight="900" font-size="17" fill="#ffffff" letter-spacing="2"><textPath href="#{pre}-arcT" startOffset="50%" text-anchor="middle">SWITCH HERO</textPath></text>')
    A(f'<text font-family="Barlow Condensed, sans-serif" font-weight="600" font-size="10" fill="#ffe6fa" letter-spacing="2.5" dominant-baseline="hanging"><textPath href="#{pre}-arcB" startOffset="50%" text-anchor="middle">SIDE A · 33⅓ RPM</textPath></text>')
    A(f'<text x="{cx}" y="{cy+22}" text-anchor="middle" font-family="Barlow Condensed, sans-serif" font-weight="700" font-size="9" fill="#ffe6fa" opacity=".8" letter-spacing="1.5">ALCALIUS ED.</text>')
    A('</g>')
    # sheen (static) — two opposite wedges
    A('<g class="sheen">')
    for a0 in (-60,120):
        a1=a0+38
        p0=(cx+180*math.cos(math.radians(a0)), cy+180*math.sin(math.radians(a0)))
        p1=(cx+180*math.cos(math.radians(a1)), cy+180*math.sin(math.radians(a1)))
        A(f'<path d="M{cx},{cy} L{p0[0]:.1f},{p0[1]:.1f} A180,180 0 0 1 {p1[0]:.1f},{p1[1]:.1f} Z" fill="#ffffff" opacity=".07"/>')
    A(f'<circle cx="{cx}" cy="{cy}" r="6" fill="url(#{pre}-chrome)"/>')
    A('</g>')
    # controls (in front of the record's edge); the isometric build raises its own
    A('<g class="front">' if not iso else '<g class="front" style="display:none">')
    A('<rect x="26" y="360" width="64" height="34" rx="6" fill="#0e0d11" stroke="#3a3741"/><text x="58" y="382" text-anchor="middle" font-family="Barlow Condensed, sans-serif" font-weight="600" font-size="12" fill="#bdb6c6" letter-spacing="1">START</text>')
    for k,(lbl,on) in enumerate((("33",True),("45",False))):
        x=104+k*46
        A(f'<rect x="{x}" y="368" width="38" height="22" rx="5" fill="#0e0d11" stroke="#3a3741"/><text x="{x+19}" y="383" text-anchor="middle" font-family="Barlow Condensed, sans-serif" font-weight="600" font-size="12" fill="#bdb6c6">{lbl}</text>')
        A(f'<circle cx="{x+19}" cy="360" r="3" fill="{"#29e3ff" if on else "#2a2d33"}"/>')
        if on: A(f'<circle cx="{x+19}" cy="360" r="6" fill="#29e3ff" opacity=".6" filter="url(#{pre}-glow)"/>')
    A('</g>')
    # pitch slider
    A('<rect x="488" y="240" width="26" height="150" rx="6" fill="#0e0d11" stroke="#3a3741"/>')
    for k in range(9):
        A(f'<rect x="494" y="{252+k*15}" width="{14 if k==4 else 8}" height="1.5" fill="#55525e"/>')
    if not iso: A(f'<rect x="483" y="300" width="36" height="16" rx="3" fill="url(#{pre}-chrome)"/>')
    # tonearm
    bx,by=468,86
    if not iso: A(f'<rect x="{bx-14}" y="{by-58}" width="28" height="34" rx="6" fill="url(#{pre}-chrome)"/>')
    A(f'<circle cx="{bx}" cy="{by}" r="36" fill="#0e0d11" stroke="#3a3741" stroke-width="2"/>')
    A(f'<circle cx="{bx}" cy="{by}" r="24" fill="url(#{pre}-chrome)"/>')
    if not iso: A('<rect x="471" y="200" width="14" height="14" rx="3" fill="url(#'+pre+'-chrome)"/>')
    arm=f'M{bx},{by} L{bx-8},{by+120} Q{bx-14},{by+170} {bx-60},{by+214}'
    hx,hy=bx-60,by+214
    head=f'<g transform="rotate(42 {hx} {hy})"><rect x="{hx-14}" y="{hy-6}" width="34" height="18" rx="3" fill="url(#{pre}-chrome)"/><rect x="{hx-10}" y="{hy+8}" width="16" height="10" rx="2" fill="#16151a"/><rect x="{hx-4}" y="{hy+16}" width="4" height="5" fill="#ff8a2a"/></g>'
    # shadow drifts further away while the arm is lifted
    A(f'<g class="armshadow" style="transform-origin: {bx}px {by}px">')
    A(f'<path d="{arm}" fill="none" stroke="#000" stroke-opacity=".5" stroke-width="10" filter="url(#{pre}-glow)"/>')
    A(f'<g opacity=".45" filter="url(#{pre}-glow)">{head}</g>')
    A('</g>')
    A(f'<g class="arm" style="transform-origin: {bx}px {by}px">')
    A(f'<path d="{arm}" fill="none" stroke="url(#{pre}-chrome)" stroke-width="8" stroke-linecap="round"/>')
    A(f'<path d="{arm}" fill="none" stroke="#ffffff" stroke-opacity=".6" stroke-width="1.6" transform="translate(-2,0)"/>')
    A(head)
    A('</g>')
    # pivot cap sits above the arm
    A(f'<circle class="cap" cx="{bx}" cy="{by}" r="14" fill="url(#{pre}-chrome)" stroke="#2a2d33" stroke-width="1"/>')
    return '\n'.join(o)
