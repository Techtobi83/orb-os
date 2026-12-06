"""32 frames, a quarter tooth each: frame 0 the full plate, 1..31 tiles of the gear window."""
import os, importlib.util
spec = importlib.util.spec_from_file_location('rost', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rost.py'))
r = importlib.util.module_from_spec(spec); spec.loader.exec_module(r)
OUT = os.path.join(r.OUT, 'tiles'); os.makedirs(OUT, exist_ok=True)
N_FR, X, Y, T = 32, 153, 220, 162
st = r.build_static()
for i in range(N_FR):
    p = r.plate_frame(st, i * r.FRAMES / N_FR).convert('RGBA')
    if i == 0: p.save(os.path.join(OUT, 'clock_plate.png'), optimize=True)
    else: p.crop((X, Y, X + T, Y + T)).save(os.path.join(OUT, 'clock_plate_%02d.png' % i), optimize=True)
    print(i, end=' ', flush=True)
