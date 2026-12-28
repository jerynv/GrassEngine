import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Unreal/Scripts'))
import valley


# Write even-numbered frames first. The first frame is incomplete until
# the odd-numbered frames and the last bytes of that PNG have arrived.
WRITER = """
from pathlib import Path
import sys
base=Path(sys.argv[1])
data=(base/'input.png').read_bytes()
out=base/sys.argv[-1].split('=',1)[1]
def frame(i): return out/('test-%04d.png'%i)
frame(0).write_bytes(data[:-12])
for n in range(2,108,2):
    frame(n).write_bytes(data)
for n in range(1,107,2):
    frame(n).write_bytes(data)
frame(107).write_bytes(data if sys.argv[2]=='complete' else data[:-12])
frame(0).write_bytes(data)
"""


@unittest.skipUnless(shutil.which('ffmpeg') and shutil.which('ffprobe'),'ffmpeg and ffprobe required')
class ValleyMovie(unittest.TestCase):
    def capture(self,root,mode):
        subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','color=green:size=64x36',
                        '-frames:v','1',root/'input.png'],check=True)
        with patch.dict(valley.MOVIES,{'test':(108,'Test.mp4')}):
            valley.stream_movie([sys.executable,'-c',WRITER,root,mode],'test',root,root,36,os.environ)

    def test_frame_order_and_retention(self):
        with tempfile.TemporaryDirectory() as scratch:
            root=Path(scratch)
            self.capture(root,'complete')
            self.assertEqual((root/'test-00.png').read_bytes(),(root/'input.png').read_bytes())
            self.assertTrue((root/'Test.mp4').stat().st_size)
            self.assertEqual(len(list(root.iterdir())),3)

    def test_reject_incomplete_image(self):
        with tempfile.TemporaryDirectory() as scratch:
            root=Path(scratch)
            with self.assertRaisesRegex(RuntimeError,'test-0107'):
                self.capture(root,'truncated')
            self.assertEqual(list(root.iterdir()),[root/'input.png'])
