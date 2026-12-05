import sys, runpy, os, numpy as np
from PIL import Image
g = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'design.py'))
m = g['mask']; H, W = m.shape; rng = np.random.default_rng(1)
n = rng.normal(0, 1, (H//2+1, W//2+1)).repeat(2, 0).repeat(2, 1)[:H, :W]
im = np.zeros((H, W, 3)) + [176, 128, 72.]; im += n[..., None]*18
im[m] = [32, 30, 28]; im[m] += n[m][:, None]*6
os.makedirs('build/exports/doormat', exist_ok=True)
Image.fromarray(np.clip(im, 0, 255).astype(np.uint8)).resize((W*3//8, H*3//8), Image.LANCZOS).save('build/exports/doormat/preview_mat.png')
st = np.where(m, 40, 235).astype(np.uint8)
Image.fromarray(st).resize((W*3//8, H*3//8), Image.LANCZOS).save('build/exports/doormat/preview_stencil.png')
