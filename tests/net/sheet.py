"""Each machine's screenshots side by side, a row a shot: sheet.py OUT PNG"""
import glob, os, sys
from PIL import Image
out = sys.argv[1]
cols = [sorted(glob.glob(os.path.join(out, 'shots_%s' % r, '*.png'))) for r in 'abc']
cols = [c for c in cols if c]
n = max(len(c) for c in cols)
sheet = Image.new('RGB', (416 * len(cols), 276 * n))
for j, c in enumerate(cols):
    for i, f in enumerate(c):
        sheet.paste(Image.open(f).convert('RGB').resize((416, 276)), (j * 416, i * 276))
sheet.save(sys.argv[2])
print(' '.join(str(len(c)) for c in cols))
