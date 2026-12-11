# python eyes.py <room_pose.log> <manifest out> then lines "name|plot|roombox|view|phase|cmds_on|cmds_off" on stdin -> prints EYES and SETS
import sys, math, re
pose = {}
for l in open(sys.argv[1], encoding='utf-8', errors='ignore'):
    m = re.search(r'JEEBINT house (\S+) at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) yaw (-?[\d.]+):', l)
    if m and m.group(1) not in pose: pose[m.group(1)] = tuple(map(float, m.groups()[1:]))
def eye(plot, view, phase, box, mask='0'):
    if plot == 'WORLD': return view + '_' + phase + '_' + mask
    hx, hy, hz, hyaw = pose[plot]
    x0, y0, x1, y1 = box
    th = math.radians(hyaw)
    def world(lx, ly): return hx + lx*math.cos(th) - ly*math.sin(th), hy + lx*math.sin(th) + ly*math.cos(th)
    cx = (x0+x1)/2
    if view == 'door':   ex, ey, h, tx, ty, tz = cx, y1-40, 165, cx-60, y0, 80
    elif view == 'beam': ex, ey, h, tx, ty, tz = cx+120, (y0+y1)/2+40, 160, cx-40, y0, 230
    elif view == 'mid':  ex, ey, h, tx, ty, tz = x1-150, (y0+y1)/2, 175, x0, (y0+y1)/2-40, 90
    elif view == 'west': ex, ey, h, tx, ty, tz = x1-40, y1-50, 185, x0, y0+60, 70
    else:                ex, ey, h, tx, ty, tz = x0+40, y1-50, 185, x1, y0+60, 70
    wx, wy = world(ex, ey)
    d = math.hypot(tx-ex, ty-ey)
    yaw = hyaw + math.degrees(math.atan2(ty-ey, tx-ex)); pitch = -math.degrees(math.atan2(h-tz, d))
    return "%.0f_%.0f_A%.0f_%.0f_%.0f_%s_%s" % (wx, wy, hz+h, yaw, pitch, phase, mask)
eyes, sets, man = [], ["*:jeeb.Cloud.Cover=1"], []
for l in sys.stdin:
    l = l.strip()
    if not l or l.startswith('#'): continue
    name, plot, box, view, phase, on, off = (l.split('|') + ['', ''])[:7]
    mask = '0'
    if '@' in phase: phase, mask = phase.split('@')
    i = len(eyes)
    eyes.append(eye(plot, view, phase, list(map(float, box.split(','))) if plot != 'WORLD' else None, mask))
    man.append("%d|%s|%s|%s|%s" % (i, name, plot, view, phase))
    for c in on.split('&'):
        if c: sets.append("%d:exec=%s" % (i, c))
    for c in off.split('&'):
        if c: sets.append("%d:exec=%s" % (i+1, c))
open(sys.argv[2], 'w').write("\n".join(man) + "\n")
print("+".join(eyes)); print(";".join(sets))
