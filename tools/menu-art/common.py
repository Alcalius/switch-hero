FONTLINK='https://fonts.googleapis.com/css2?family=Big+Shoulders+Display:wght@700;800;900&amp;family=Barlow+Condensed:ital,wght@0,400;0,500;0,600;0,700;1,600&amp;display=swap'
def page(title, body, extra_css=''):
    return f'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>{title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link href="{FONTLINK}" rel="stylesheet">
<style>
body{{margin:0}}
a{{color:#bdb3a0}}a:hover{{color:#efe6d2}}
@keyframes sway{{0%,100%{{transform:rotate(-5deg)}}50%{{transform:rotate(5deg)}}}}
@keyframes pulse{{0%,100%{{opacity:.55}}50%{{opacity:1}}}}
.beam{{animation:sway 8s ease-in-out infinite}}
.pulse{{animation:pulse 1.6s ease-in-out infinite}}
{extra_css}
</style>
</helmet>
{body}
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":1280,"height":720}}}}'>
class Component extends DCLogic {{
renderVals() {{
return {{}};
}}
}}
</script>
</body>
</html>
'''
def stage_bg(dim=0.6):
    o=['<svg width="1280" height="720" viewBox="0 0 1280 720" style="position: absolute; inset: 0" aria-hidden="true"><defs>',
       '<linearGradient id="bgsky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#07060d"/><stop offset=".5" stop-color="#170d29"/><stop offset="1" stop-color="#050407"/></linearGradient>',
       '<linearGradient id="bgbeam" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".5"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>',
       '<filter id="bgblur" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="30"/></filter>',
       '<filter id="bgglow" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="6"/></filter></defs>',
       '<rect width="1280" height="720" fill="url(#bgsky)"/>']
    for i in range(16):
        hue=['#6b2bd9','#c02aa8','#2a5bd9','#8a2be2'][i%4]
        o.append(f'<rect x="{220+i*54}" y="90" width="46" height="230" fill="{hue}" opacity="{.10+.18*((i*7)%5)/5:.2f}" filter="url(#bgblur)"/>')
    o.append('<rect x="0" y="34" width="1280" height="10" fill="#1d1a24"/>')
    for lx,lc in zip([140,420,700,980,1180],['#ff4fd8','#29e3ff','#ffd23f','#ff4fd8','#29e3ff']):
        o.append(f'<g class="beam" style="transform-origin: {lx}px 50px"><polygon points="{lx-10},50 {lx+10},50 {lx+190},720 {lx-190},720" fill="url(#bgbeam)" opacity=".10" style="mix-blend-mode: screen"/><polygon points="{lx-10},50 {lx+10},50 {lx+70},720 {lx-70},720" fill="{lc}" opacity=".08" style="mix-blend-mode: screen"/></g>')
        o.append(f'<circle cx="{lx}" cy="50" r="13" fill="{lc}" filter="url(#bgglow)" class="pulse"/><circle cx="{lx}" cy="50" r="5" fill="#fff"/>')
    o.append('<ellipse cx="640" cy="420" rx="600" ry="120" fill="#7a4bd0" opacity=".16" filter="url(#bgblur)"/>')
    o.append(f'<rect width="1280" height="720" fill="#05040a" opacity="{dim}"/>')
    o.append('</svg>')
    return '\n'.join(o)
def btn(letter, label):
    return f'<span style="display: flex; align-items: center; gap: 8px"><span style="display: inline-grid; place-items: center; width: 26px; height: 26px; border-radius: 50%; background: #efe6d2; color: #110f0e; font-size: 14px; font-weight: 700">{letter}</span>{label}</span>'
