"""Measure binary blade masks from -GrassCoverage without changing the captured files."""
from pathlib import Path
import json
import sys
import numpy as np
from PIL import Image


def read_mask(path):
    pixels = np.asarray(Image.open(path).convert('RGB')).astype('int16')
    if pixels.shape != (900,1600,3):
        raise ValueError(f'Unexpected capture size {pixels.shape} in {path}')
    if (np.ptp(pixels,axis=2)>8).mean()>.005 or ((pixels[:,:,0]>35) & (pixels[:,:,0]<215)).mean()>.01:
        raise ValueError(f'{path.name} is not a white-on-black mask. Warm the shaders and recapture.')
    mask = pixels[:,:,0]>=128
    if not .05 < mask.mean() < .99:
        raise ValueError('Missing foreground or background in '+str(path))
    return mask


def compare(folder):
    results = {}
    for i,view in enumerate(('eye','hill','overhead')):
        adaptive,full = [read_mask(folder/f'coverage-{2*i+offset}.png') for offset in (0,1)]
        # Global coverage alone can hide a narrow ring at an LOD threshold.
        # Also compare each 80 x 50 pixel window against its own reference.
        difference = adaptive.astype(float) - full.astype(float)
        windows = difference.reshape(18,50,20,80).mean(axis=(1,3))
        results[view] = {
            'adaptive_pct': round(float(100*adaptive.mean()),3),
            'full_pct': round(float(100*full.mean()),3),
            'difference_pp': round(float(100*difference.mean()),3),
            'largest_local_drop_pp': round(float(max(0,-100*windows.min())),3),
            'silhouette_iou': round(float((adaptive & full).sum()/(adaptive | full).sum()),4),
        }
    return results


if __name__ == '__main__':
    folder = Path(sys.argv[1])
    data = compare(folder)
    (folder/'coverage.json').write_text(json.dumps(data,indent=2)+'\n')
    print(data)
