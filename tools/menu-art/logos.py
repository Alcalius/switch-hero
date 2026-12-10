# three logo treatments; each returns HTML for a 520x220 box
def logo_slant(scale=1.0, edition=True):
    ed=f'<div style="display: flex; align-items: center; gap: 12px; margin-top: {10*scale:.0f}px; margin-left: {6*scale:.0f}px"><span style="width: {34*scale:.0f}px; height: 2px; background: #ffd23f"></span><span style="font-family: \'Barlow Condensed\', sans-serif; font-size: {17*scale:.0f}px; font-weight: 600; letter-spacing: {5*scale:.1f}px; color: #ffd23f">VINYL EDITION</span><span style="font-family: \'Barlow Condensed\', sans-serif; font-size: {14*scale:.0f}px; font-weight: 600; letter-spacing: {3*scale:.1f}px; color: #cfc6b4">BY ALCALIUS</span></div>' if edition else ''
    return f'''<div style="transform: skewX(-9deg); transform-origin: left bottom">
      <div style="position: relative; font-family: 'Big Shoulders Display', sans-serif; font-weight: 900; font-size: {104*scale:.0f}px; line-height: .8; letter-spacing: {1*scale:.1f}px; color: #f4efe4">SWITCH</div>
      <div style="position: relative; display: flex; align-items: center; gap: {12*scale:.0f}px">
        <span style="font-family: 'Big Shoulders Display', sans-serif; font-weight: 900; font-size: {104*scale:.0f}px; line-height: .8; letter-spacing: {1*scale:.1f}px; color: transparent; -webkit-text-stroke: {2.5*scale:.1f}px #f4efe4">HERO</span>
        <span style="flex: 1; min-width: {40*scale:.0f}px; height: {8*scale:.0f}px; background: #29e3ff; box-shadow: 0 0 {14*scale:.0f}px rgba(41,227,255,0.8)"></span>
      </div>
    </div>{ed}'''
def logo_pick(scale=1.0, edition=True):
    pick=f'''<svg width="{96*scale:.0f}" height="{110*scale:.0f}" viewBox="0 0 96 110" aria-hidden="true"><defs><linearGradient id="pickg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#ffe08a"/><stop offset=".55" stop-color="#ffd23f"/><stop offset="1" stop-color="#c8901a"/></linearGradient></defs><path d="M48 106 C30 86 4 58 4 32 C4 12 24 4 48 4 C72 4 92 12 92 32 C92 58 66 86 48 106 Z" fill="url(#pickg)"/><path d="M48 98 C33 80 11 56 11 33 C11 16 28 10 48 10" fill="none" stroke="#fff" stroke-opacity=".55" stroke-width="2"/><text x="48" y="58" text-anchor="middle" font-family="Big Shoulders Display, sans-serif" font-weight="900" font-size="44" fill="#14120f">SH</text></svg>'''
    ed=f'<div style="font-family: \'Barlow Condensed\', sans-serif; font-size: {16*scale:.0f}px; font-weight: 600; letter-spacing: {5*scale:.1f}px; color: #ffd23f; margin-top: {6*scale:.0f}px">VINYL EDITION BY ALCALIUS</div>' if edition else ''
    return f'''<div style="display: flex; align-items: center; gap: {18*scale:.0f}px">{pick}<div>
      <div style="font-family: 'Big Shoulders Display', sans-serif; font-weight: 900; font-size: {74*scale:.0f}px; line-height: .82; letter-spacing: {3*scale:.1f}px; color: #f4efe4">SWITCH<br>HERO</div>{ed}</div></div>'''
def logo_record(scale=1.0, edition=True):
    s=scale
    return f'''<div style="display: flex; align-items: center; gap: {18*s:.0f}px">
      <svg width="{150*s:.0f}" height="{150*s:.0f}" viewBox="0 0 150 150" aria-hidden="true">
        <defs><path id="arcT" d="M75,75 m-58,0 a58,58 0 1,1 116,0"/><radialGradient id="lblg" cx=".4" cy=".35" r=".8"><stop offset="0" stop-color="#ff8be6"/><stop offset="1" stop-color="#7a2bd9"/></radialGradient></defs>
        <circle cx="75" cy="75" r="72" fill="#0c0c0f" stroke="#2c2c33" stroke-width="2"/>
        <circle cx="75" cy="75" r="62" fill="none" stroke="#1b1b21" stroke-width="10"/>
        <circle cx="75" cy="75" r="46" fill="none" stroke="#1b1b21" stroke-width="6"/>
        <text font-family="Barlow Condensed, sans-serif" font-weight="600" font-size="11" letter-spacing="3" fill="#ffd23f"><textPath href="#arcT" startOffset="50%" text-anchor="middle">VINYL EDITION BY ALCALIUS</textPath></text>
        <circle cx="75" cy="75" r="30" fill="url(#lblg)"/><circle cx="75" cy="75" r="3" fill="#fff"/>
        <text x="75" y="70" text-anchor="middle" font-family="Big Shoulders Display, sans-serif" font-weight="900" font-size="13" fill="#fff">SWITCH</text>
        <text x="75" y="90" text-anchor="middle" font-family="Big Shoulders Display, sans-serif" font-weight="900" font-size="13" fill="#fff">HERO</text>
      </svg>
      <div style="font-family: 'Big Shoulders Display', sans-serif; font-weight: 900; font-size: {82*s:.0f}px; line-height: .82; letter-spacing: {2*s:.1f}px; color: #f4efe4">SWITCH<br><span style="color: #ff4fd8">HERO</span></div>
    </div>'''
